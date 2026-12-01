#define _POSIX_C_SOURCE 200809L

#include "can_bus.h"
#include "codec.h"
#include "protocol.h"

#include <signal.h>
#include <stdbool.h>
#include <stdio.h>

static volatile sig_atomic_t stop_requested = 0;

static void handle_sigint(int signal_number)
{
    (void)signal_number;
    stop_requested = 1;
}

static void update_telemetry(eps_telemetry_t *telemetry, bool load_on)
{
    int16_t target_temperature = load_on ? 3000 : 2540;
    int32_t temperature_delta =
        (int32_t)target_temperature - telemetry->temp_cdeg;
    int32_t temperature_step = temperature_delta / 20;

    if (temperature_step == 0 && temperature_delta != 0) {
        temperature_step = temperature_delta > 0 ? 1 : -1;
    }

    if (telemetry->voltage_mv > 7000U) {
        telemetry->voltage_mv--;
    }
    telemetry->current_ma = load_on ? 900U : 300U;
    telemetry->temp_cdeg =
        (int16_t)(telemetry->temp_cdeg + temperature_step);
}

int main(void)
{
    struct sigaction action = {0};
    struct can_frame received_frame;
    eps_telemetry_t telemetry = {8400U, 300U, 2540};
    bool load_on = false;
    int sock;
    int exit_status = 0;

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

    puts("EPS simule en ecoute sur vcan0 (Ctrl+C pour arreter).");
    if (fflush(stdout) == EOF) {
        perror("fflush");
        can_close(sock);
        return 1;
    }

    while (!stop_requested) {
        int receive_result =
            can_receive(sock, &received_frame, 1000);

        if (receive_result == -1) {
            if (!stop_requested) {
                exit_status = 1;
            }
            break;
        }
        if (receive_result == 0) {
            continue;
        }

        if (received_frame.can_id == CAN_ID_TM_REQUEST) {
            uint8_t payload[6];

            update_telemetry(&telemetry, load_on);
            if (encode_eps_telemetry(&telemetry, payload) == -1) {
                fprintf(stderr, "Erreur : encodage de telemetrie impossible.\n");
                exit_status = 1;
                break;
            }
            if (can_send(sock, CAN_ID_EPS_TELEMETRY, payload,
                         (uint8_t)sizeof(payload)) == -1) {
                exit_status = 1;
                break;
            }
        } else if (received_frame.can_id == CAN_ID_COMMAND) {
            if (received_frame.can_dlc < 1U) {
                fprintf(stderr, "Commande invalide : octet de commande absent.\n");
                continue;
            }

            if (received_frame.data[0] == CMD_LOAD_ON) {
                load_on = true;
                puts("Commande recue : LOAD_ON");
            } else if (received_frame.data[0] == CMD_LOAD_OFF) {
                load_on = false;
                puts("Commande recue : LOAD_OFF");
            } else {
                fprintf(stderr, "Commande invalide : 0x%02X.\n",
                        received_frame.data[0]);
                continue;
            }
            if (fflush(stdout) == EOF) {
                perror("fflush");
                exit_status = 1;
                break;
            }
        }
    }

    can_close(sock);
    if (puts("EPS simule arrete.") == EOF || fflush(stdout) == EOF) {
        perror("sortie");
        exit_status = 1;
    }

    return exit_status;
}
