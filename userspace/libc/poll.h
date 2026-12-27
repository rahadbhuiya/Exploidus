#pragma once
#include "stdint.h"
#include "syscall.h"

#define POLLIN   0x0001
#define POLLPRI  0x0002
#define POLLOUT  0x0004
#define POLLERR  0x0008
#define POLLHUP  0x0010
#define POLLNVAL 0x0020

typedef uint64_t nfds_t;

struct pollfd {
    int32_t fd;
    int16_t events;
    int16_t revents;
};

#define SYS_POLL 109

static inline int poll(struct pollfd *fds, nfds_t nfds, int timeout_ms)
{
    return (int)syscall3(SYS_POLL, (uint64_t)(uintptr_t)fds,
                         (uint64_t)nfds, (uint64_t)(int64_t)timeout_ms);
}
