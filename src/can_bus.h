#ifndef CAN_BUS_H
#define CAN_BUS_H

#include <linux/can.h>
#include <stdint.h>

int can_open(const char *ifname);
int can_send(int sock, uint32_t id, const uint8_t *data, uint8_t len);
int can_receive(int sock, struct can_frame *frame, int timeout_ms);
void can_close(int sock);

#endif
