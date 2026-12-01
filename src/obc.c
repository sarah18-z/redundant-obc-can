#define _POSIX_C_SOURCE 200809L

#include "can_bus.h"
#include "codec.h"
#include "failover_logic.h"
#include "protocol.h"

#include <errno.h>
#include <inttypes.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static volatile sig_atomic_t stop_requested = 0;
static int clock_failed = 0;
#define COMMAND_LINE_SIZE 32U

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

static int send_terminal_command(int sock, obc_state_t state,
                                 const char *line, size_t length)
{
    uint8_t command;
    uint8_t payload[1];

    if (length == 2U && memcmp(line, "on", 2U) == 0) {
        command = CMD_LOAD_ON;
    } else if (length == 3U && memcmp(line, "off", 3U) == 0) {
        command = CMD_LOAD_OFF;
    } else {
        fprintf(stderr, "Commande inconnue. Tapez on ou off.\n");
        return 0;
    }

    if (state != OBC_STATE_ACTIVE) {
        puts("Commande ignoree : cet OBC n'est pas ACTIVE.");
        return fflush(stdout) == EOF ? -1 : 0;
    }

    payload[0] = command;
    if (can_send(sock, CAN_ID_COMMAND, payload,
                 (uint8_t)sizeof(payload)) == -1) {
        return -1;
    }
    if (printf("Commande envoyee : %s\n",
               command == CMD_LOAD_ON ? "LOAD_ON" : "LOAD_OFF") < 0 ||
        fflush(stdout) == EOF) {
        perror("sortie");
        return -1;
    }

    return 0;
}

static int read_terminal_commands(int sock, obc_state_t state,
                                  char *line, size_t *line_length,
                                  bool *discard_line)
{
    char input[64];
    ssize_t bytes_read = read(STDIN_FILENO, input, sizeof(input));
    ssize_t index;

    if (bytes_read == -1) {
        if (errno == EINTR) {
            return 0;
        }
        perror("read(stdin)");
        return -1;
    }
    if (bytes_read == 0) {
        return 1;
    }

    for (index = 0; index < bytes_read; index++) {
        if (input[index] == '\n') {
            if (*discard_line) {
                fprintf(stderr, "Commande trop longue, ignoree.\n");
            } else {
                if (*line_length > 0U &&
                    line[*line_length - 1U] == '\r') {
                    (*line_length)--;
                }
                line[*line_length] = '\0';
                if (send_terminal_command(sock, state, line,
                                          *line_length) == -1) {
                    return -1;
                }
            }
            *line_length = 0U;
            *discard_line = false;
        } else if (!*discard_line) {
            if (*line_length + 1U >= COMMAND_LINE_SIZE) {
                *discard_line = true;
                *line_length = 0U;
            } else {
                line[(*line_length)++] = input[index];
            }
        }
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
    uint64_t next_tm_request_ms = 0U;
    char command_line[COMMAND_LINE_SIZE];
    size_t command_line_length = 0U;
    bool discard_command_line = false;
    bool stdin_enabled = true;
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
        struct pollfd descriptors[2] = {{0}, {0}};
        int poll_result;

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

            if (state == OBC_STATE_ACTIVE &&
                current_ms >= next_tm_request_ms) {
                if (can_send(sock, CAN_ID_TM_REQUEST, NULL, 0U) == -1) {
                    exit_status = 1;
                    break;
                }
                next_tm_request_ms = current_ms + TM_REQUEST_PERIOD_MS;
            }

            current_ms = now_ms();
            if (clock_failed) {
                exit_status = 1;
                break;
            }

            receive_timeout_ms = next_heartbeat_ms > current_ms ?
                (int)(next_heartbeat_ms - current_ms) : 0;
            if (state == OBC_STATE_ACTIVE &&
                next_tm_request_ms > current_ms &&
                (int)(next_tm_request_ms - current_ms) <
                    receive_timeout_ms) {
                receive_timeout_ms =
                    (int)(next_tm_request_ms - current_ms);
            }
        }

        descriptors[0].fd = sock;
        descriptors[0].events = POLLIN;
        descriptors[1].fd = stdin_enabled ? STDIN_FILENO : -1;
        descriptors[1].events = POLLIN;
        poll_result = poll(descriptors, 2U, receive_timeout_ms);
        if (poll_result == -1) {
            if (errno == EINTR && stop_requested) {
                break;
            }
            if (errno != EINTR) {
                perror("poll");
                exit_status = 1;
                break;
            }
            continue;
        }
        if ((descriptors[0].revents &
             (POLLERR | POLLHUP | POLLNVAL)) != 0) {
            fprintf(stderr, "Erreur : socket CAN indisponible.\n");
            exit_status = 1;
            break;
        }
        if ((descriptors[0].revents & POLLIN) != 0) {
            ssize_t received = read(sock, &received_frame,
                                    sizeof(received_frame));

            if (received == -1) {
                if (errno == EINTR && stop_requested) {
                    break;
                }
                if (errno != EINTR) {
                    perror("read(socket CAN)");
                    exit_status = 1;
                    break;
                }
                continue;
            }
            if ((size_t)received != sizeof(received_frame)) {
                fprintf(stderr, "Erreur : trame CAN incomplete.\n");
                exit_status = 1;
                break;
            }
        }
        if (stdin_enabled &&
            (descriptors[1].revents & (POLLIN | POLLHUP)) != 0) {
            int input_result =
                read_terminal_commands(sock, state, command_line,
                                       &command_line_length,
                                       &discard_command_line);

            if (input_result == -1) {
                exit_status = 1;
                break;
            }
            if (input_result == 1) {
                stdin_enabled = false;
            }
        } else if (stdin_enabled &&
                   (descriptors[1].revents & (POLLERR | POLLNVAL)) != 0) {
            fprintf(stderr, "Erreur : entree terminal indisponible.\n");
            exit_status = 1;
            break;
        }

        current_ms = now_ms();
        if (clock_failed) {
            exit_status = 1;
            break;
        }

        if ((descriptors[0].revents & POLLIN) != 0 &&
            received_frame.can_id == peer_heartbeat_id &&
            received_frame.can_dlc == 2U &&
            (received_frame.data[0] == OBC_ROLE_ACTIVE ||
             received_frame.data[0] == OBC_ROLE_STANDBY)) {
            last_peer_heartbeat_ms = current_ms;
            peer_role = received_frame.data[0];
        } else if ((descriptors[0].revents & POLLIN) != 0 &&
                   received_frame.can_id == CAN_ID_EPS_TELEMETRY &&
                   received_frame.can_dlc == 6U &&
                   state == OBC_STATE_ACTIVE) {
            eps_telemetry_t telemetry;

            if (decode_eps_telemetry(received_frame.data, &telemetry) == -1) {
                fprintf(stderr, "Erreur : telemetrie EPS invalide.\n");
                exit_status = 1;
                break;
            }
            if (printf("TM EPS : %.2f V, %.2f A, %.1f C\n",
                       (double)telemetry.voltage_mv / 1000.0,
                       (double)telemetry.current_ma / 1000.0,
                       (double)telemetry.temp_cdeg / 100.0) < 0 ||
                fflush(stdout) == EOF) {
                perror("sortie telemetrie");
                exit_status = 1;
                break;
            }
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
                if (state == OBC_STATE_ACTIVE) {
                    next_tm_request_ms = current_ms;
                }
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
