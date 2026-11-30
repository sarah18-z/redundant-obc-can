#define _DEFAULT_SOURCE

#include "can_bus.h"

#include <errno.h>
#include <linux/can/raw.h>
#include <net/if.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <unistd.h>

int can_open(const char *ifname)
{
    int sock;
    struct ifreq ifr;
    struct sockaddr_can addr;

    if (ifname == NULL || ifname[0] == '\0' || strlen(ifname) >= IFNAMSIZ) {
        errno = EINVAL;
        return -1;
    }

    sock = socket(AF_CAN, SOCK_RAW, CAN_RAW);
    if (sock == -1) {
        perror("socket");
        return -1;
    }

    memset(&ifr, 0, sizeof(ifr));
    memcpy(ifr.ifr_name, ifname, strlen(ifname) + 1U);
    if (ioctl(sock, SIOCGIFINDEX, &ifr) == -1) {
        perror("ioctl(SIOCGIFINDEX)");
        if (close(sock) == -1) {
            perror("close");
        }
        return -1;
    }

    memset(&addr, 0, sizeof(addr));
    addr.can_family = AF_CAN;
    addr.can_ifindex = ifr.ifr_ifindex;

    if (bind(sock, (struct sockaddr *)&addr, sizeof(addr)) == -1) {
        perror("bind");
        if (close(sock) == -1) {
            perror("close");
        }
        return -1;
    }

    return sock;
}

int can_send(int sock, uint32_t id, const uint8_t *data, uint8_t len)
{
    struct can_frame frame = {0};
    ssize_t written;

    if (len > CAN_MAX_DLEN || (len > 0U && data == NULL) ||
        id > CAN_EFF_MASK) {
        errno = EINVAL;
        return -1;
    }

    frame.can_id = id;
    if (id > CAN_SFF_MASK) {
        frame.can_id |= CAN_EFF_FLAG;
    }
    frame.can_dlc = len;
    if (len > 0U) {
        memcpy(frame.data, data, len);
    }

    written = write(sock, &frame, sizeof(frame));
    if (written == -1) {
        perror("write");
        return -1;
    }
    if ((size_t)written != sizeof(frame)) {
        errno = EIO;
        perror("write: trame incomplete");
        return -1;
    }

    return 0;
}

int can_receive(int sock, struct can_frame *frame, int timeout_ms)
{
    struct pollfd pfd = {0};
    ssize_t received;
    int poll_result;

    if (frame == NULL || timeout_ms < -1) {
        errno = EINVAL;
        return -1;
    }

    pfd.fd = sock;
    pfd.events = POLLIN;
    poll_result = poll(&pfd, 1, timeout_ms);
    if (poll_result == -1) {
        if (errno != EINTR) {
            perror("poll");
        }
        return -1;
    }
    if (poll_result == 0) {
        return 0;
    }
    if ((pfd.revents & (POLLERR | POLLHUP | POLLNVAL)) != 0) {
        errno = EIO;
        perror("poll: socket indisponible");
        return -1;
    }
    if ((pfd.revents & POLLIN) == 0) {
        errno = EIO;
        perror("poll: evenement inattendu");
        return -1;
    }

    received = read(sock, frame, sizeof(*frame));
    if (received == -1) {
        perror("read");
        return -1;
    }
    if ((size_t)received != sizeof(*frame)) {
        errno = EIO;
        perror("read: trame incomplete");
        return -1;
    }

    return 1;
}

void can_close(int sock)
{
    if (close(sock) == -1) {
        perror("close");
    }
}
