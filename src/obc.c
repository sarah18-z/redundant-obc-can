#define _POSIX_C_SOURCE 200809L

#include "can_bus.h"
#include "failover_logic.h"
#include "protocol.h"

#include <inttypes.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

static volatile sig_atomic_t stop_requested = 0;
static int clock_failed = 0;

static void handle_sigint(int signal_number)
{
    (void)signal_number;
    stop_requested = 1;
}

static uint64_t now_ms(void)
{
    struct timespec time_value;

    if (clock_gettime(CLOCK_MONOTONIC, &time_value) == -1) {
        perror("clock_gettime");
        clock_failed = 1;
        stop_requested = 1;
        return 0U;
    }

    return (uint64_t)time_value.tv_sec * 1000U +
           (uint64_t)time_value.tv_nsec / 1000000U;
}

static const char *state_name(obc_state_t state)
{
    switch (state) {
    case OBC_STATE_STARTUP:
        return "STARTUP";
    case OBC_STATE_STANDBY:
        return "STANDBY";
    case OBC_STATE_ACTIVE:
        return "ACTIVE";
    }

    return "INCONNU";
}

static int log_transition(const char *old_state, obc_state_t new_state,
                          uint64_t boot_ms, uint64_t current_ms,
                          const char *reason)
{
    if (printf("[%" PRIu64 " ms] %s -> %s : %s\n",
               current_ms - boot_ms, old_state, state_name(new_state),
               reason) < 0) {
        perror("printf");
        return -1;
    }
    if (fflush(stdout) == EOF) {
        perror("fflush");
        return -1;
    }

    return 0;
}

int main(int argc, char *argv[])
{
    char obc_letter;
    const char *obc_name;
    const char *peer_name;
    uint32_t heartbeat_id;
    uint32_t peer_heartbeat_id;
    bool is_a;
    uint8_t peer_role = OBC_ROLE_STANDBY;
    uint8_t counter = 0U;
    struct sigaction action;
    struct can_frame received_frame;
    obc_state_t state = OBC_STATE_STARTUP;
    uint64_t boot_ms;
    uint64_t last_peer_heartbeat_ms;
    uint64_t next_heartbeat_ms;
    int sock;
    int exit_status = 0;

    if (argc != 2 || (strcmp(argv[1], "A") != 0 &&
                      strcmp(argv[1], "B") != 0)) {
        fprintf(stderr, "Usage : %s A|B\n", argv[0]);
        return 1;
    }

    obc_letter = argv[1][0];
    is_a = obc_letter == 'A';
    if (is_a) {
        obc_name = "OBC-A";
        peer_name = "OBC-B";
        heartbeat_id = CAN_ID_HEARTBEAT_OBC_A;
        peer_heartbeat_id = CAN_ID_HEARTBEAT_OBC_B;
    } else {
        obc_name = "OBC-B";
        peer_name = "OBC-A";
        heartbeat_id = CAN_ID_HEARTBEAT_OBC_B;
        peer_heartbeat_id = CAN_ID_HEARTBEAT_OBC_A;
    }

    memset(&action, 0, sizeof(action));
    action.sa_handler = handle_sigint;
    if (sigemptyset(&action.sa_mask) == -1) {
        perror("sigemptyset");
        return 1;
    }
    if (sigaction(SIGINT, &action, NULL) == -1) {
        perror("sigaction");
        return 1;
    }

    sock = can_open("vcan0");
    if (sock == -1) {
        return 1;
    }

    boot_ms = now_ms();
    if (clock_failed) {
        can_close(sock);
        return 1;
    }
    last_peer_heartbeat_ms = boot_ms;
    next_heartbeat_ms = boot_ms;

    if (log_transition("INIT", state, boot_ms, boot_ms,
                       "demarrage") == -1) {
        exit_status = 1;
    }

    while (!stop_requested && exit_status == 0) {
        uint64_t current_ms = now_ms();
        int receive_timeout_ms;
        int receive_result;

        if (clock_failed) {
            exit_status = 1;
            break;
        }

        if (state == OBC_STATE_STARTUP) {
            uint64_t startup_elapsed_ms = current_ms - boot_ms;

            if (startup_elapsed_ms >= HEARTBEAT_TIMEOUT_MS) {
                receive_timeout_ms = 0;
            } else {
                receive_timeout_ms =
                    HEARTBEAT_TIMEOUT_MS - (int)startup_elapsed_ms;
            }
        } else {
            uint8_t payload[2];

            if (current_ms >= next_heartbeat_ms) {
                payload[0] = state == OBC_STATE_ACTIVE ?
                             OBC_ROLE_ACTIVE : OBC_ROLE_STANDBY;
                payload[1] = counter;
                if (can_send(sock, heartbeat_id, payload,
                             (uint8_t)sizeof(payload)) == -1) {
                    exit_status = 1;
                    break;
                }
                counter = (uint8_t)(counter + 1U);
                next_heartbeat_ms = current_ms + HEARTBEAT_PERIOD_MS;
            }

            current_ms = now_ms();
            if (clock_failed) {
                exit_status = 1;
                break;
            }

            if (next_heartbeat_ms > current_ms) {
                receive_timeout_ms =
                    (int)(next_heartbeat_ms - current_ms);
            } else {
                receive_timeout_ms = 0;
            }
        }

        receive_result = can_receive(sock, &received_frame,
                                     receive_timeout_ms);
        if (receive_result == -1) {
            if (!stop_requested) {
                exit_status = 1;
            }
            break;
        }

        current_ms = now_ms();
        if (clock_failed) {
            exit_status = 1;
            break;
        }

        if (receive_result == 1 &&
            received_frame.can_id == peer_heartbeat_id &&
            received_frame.can_dlc == 2U &&
            (received_frame.data[0] == OBC_ROLE_ACTIVE ||
             received_frame.data[0] == OBC_ROLE_STANDBY)) {
            last_peer_heartbeat_ms = current_ms;
            peer_role = received_frame.data[0];
        }

        {
            bool pair_silent =
                current_ms - last_peer_heartbeat_ms > HEARTBEAT_TIMEOUT_MS;
            bool pair_active = !pair_silent &&
                               peer_role == OBC_ROLE_ACTIVE;
            bool startup_complete =
                state == OBC_STATE_STARTUP &&
                current_ms - boot_ms >= HEARTBEAT_TIMEOUT_MS;
            obc_state_t new_state =
                next_state(state, is_a, startup_complete,
                           pair_silent, pair_active);

            if (new_state != state) {
                char reason[192];
                int reason_length;

                if (state == OBC_STATE_STARTUP && pair_active) {
                    reason_length = snprintf(
                        reason, sizeof(reason),
                        "heartbeat ACTIVE recu de %s", peer_name);
                } else if (state == OBC_STATE_STARTUP) {
                    reason_length = snprintf(
                        reason, sizeof(reason),
                        "delai STARTUP termine sans heartbeat ACTIVE");
                } else if (state == OBC_STATE_STANDBY &&
                           new_state == OBC_STATE_ACTIVE) {
                    uint64_t silence_ms =
                        current_ms - last_peer_heartbeat_ms;

                    reason_length = snprintf(
                        reason, sizeof(reason),
                        "BASCULEMENT : %s devient ACTIF "
                        "(%s silencieux depuis %" PRIu64 " ms)",
                        obc_name, peer_name, silence_ms);
                } else {
                    reason_length = snprintf(
                        reason, sizeof(reason),
                        "split-brain : OBC-A prioritaire, "
                        "%s repasse STANDBY", obc_name);
                }

                if (reason_length < 0 ||
                    (size_t)reason_length >= sizeof(reason)) {
                    fprintf(stderr, "Erreur : raison de transition trop longue.\n");
                    exit_status = 1;
                    break;
                }

                if (log_transition(state_name(state), new_state, boot_ms,
                                   current_ms, reason) == -1) {
                    exit_status = 1;
                    break;
                }

                state = new_state;
                if (state == OBC_STATE_STANDBY) {
                    last_peer_heartbeat_ms = current_ms;
                }
                next_heartbeat_ms = current_ms;
            }
        }
    }

    can_close(sock);
    if (printf("%s arrete\n", obc_name) < 0) {
        perror("printf");
        exit_status = 1;
    }

    return exit_status;
}
