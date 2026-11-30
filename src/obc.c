#define _POSIX_C_SOURCE 200809L

#include "can_bus.h"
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

int main(int argc, char *argv[])
{
    char obc_letter;
    const char *obc_name;
    const char *peer_name;
    uint32_t heartbeat_id;
    uint32_t peer_heartbeat_id;
    uint8_t role;
    uint8_t peer_role;
    uint8_t counter = 0U;
    uint8_t payload[2];
    struct sigaction action;
    struct can_frame received_frame;
    uint64_t next_heartbeat_ms;
    uint64_t last_peer_heartbeat_ms;
    int peer_silent = 0;
    int sock;
    int exit_status = 0;

    if (argc != 2 || (strcmp(argv[1], "A") != 0 &&
                      strcmp(argv[1], "B") != 0)) {
        fprintf(stderr, "Usage : %s A|B\n", argv[0]);
        return 1;
    }

    obc_letter = argv[1][0];
    if (obc_letter == 'A') {
        obc_name = "OBC-A";
        peer_name = "OBC-B";
        heartbeat_id = CAN_ID_HEARTBEAT_OBC_A;
        peer_heartbeat_id = CAN_ID_HEARTBEAT_OBC_B;
        role = OBC_ROLE_ACTIVE;
        peer_role = OBC_ROLE_STANDBY;
    } else {
        obc_name = "OBC-B";
        peer_name = "OBC-A";
        heartbeat_id = CAN_ID_HEARTBEAT_OBC_B;
        peer_heartbeat_id = CAN_ID_HEARTBEAT_OBC_A;
        role = OBC_ROLE_STANDBY;
        peer_role = OBC_ROLE_ACTIVE;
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

    next_heartbeat_ms = now_ms();
    last_peer_heartbeat_ms = next_heartbeat_ms;
    if (clock_failed) {
        exit_status = 1;
    }

    if (printf("%s demarre en role %s\n", obc_name,
               role == OBC_ROLE_ACTIVE ? "ACTIVE" : "STANDBY") < 0) {
        perror("printf");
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

        if (current_ms >= next_heartbeat_ms) {
            payload[0] = role;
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
            receive_timeout_ms = (int)(next_heartbeat_ms - current_ms);
        } else {
            receive_timeout_ms = 0;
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

        if (!peer_silent &&
            current_ms - last_peer_heartbeat_ms > HEARTBEAT_TIMEOUT_MS) {
            uint64_t silence_ms = current_ms - last_peer_heartbeat_ms;

            if (printf("%s silencieux depuis %" PRIu64 " ms\n",
                       peer_name, silence_ms) < 0) {
                perror("printf");
                exit_status = 1;
                break;
            }
            peer_silent = 1;
        }

        if (receive_result == 1 &&
            received_frame.can_id == peer_heartbeat_id &&
            received_frame.can_dlc == sizeof(payload) &&
            received_frame.data[0] == peer_role) {
            last_peer_heartbeat_ms = current_ms;
            if (peer_silent) {
                if (printf("%s de nouveau present\n", peer_name) < 0) {
                    perror("printf");
                    exit_status = 1;
                    break;
                }
                peer_silent = 0;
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
