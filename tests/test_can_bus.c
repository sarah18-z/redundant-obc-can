#include "../src/can_bus.h"

#include <stdio.h>
#include <string.h>

int main(void)
{
    static const uint8_t expected_data[] = {0xDE, 0xAD, 0xBE, 0xEF};
    struct can_frame received_frame;
    int sender = -1;
    int receiver = -1;
    int result = 1;

    sender = can_open("vcan0");
    if (sender == -1) {
        goto cleanup;
    }

    receiver = can_open("vcan0");
    if (receiver == -1) {
        goto cleanup;
    }

    if (can_send(sender, 0x123U, expected_data,
                 (uint8_t)sizeof(expected_data)) == -1) {
        goto cleanup;
    }

    if (can_receive(receiver, &received_frame, 1000) != 1) {
        goto cleanup;
    }

    if (received_frame.can_id != 0x123U ||
        received_frame.can_dlc != sizeof(expected_data) ||
        memcmp(received_frame.data, expected_data,
               sizeof(expected_data)) != 0) {
        goto cleanup;
    }

    result = 0;

cleanup:
    if (receiver != -1) {
        can_close(receiver);
    }
    if (sender != -1) {
        can_close(sender);
    }

    if (result == 0) {
        puts("TEST OK");
    } else {
        puts("TEST ECHEC");
    }

    return result;
}
