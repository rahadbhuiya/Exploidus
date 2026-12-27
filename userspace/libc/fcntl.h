#pragma once
#include "syscall.h"

#ifndef O_RDONLY
#define O_RDONLY   0x0000
#define O_WRONLY   0x0001
#define O_RDWR     0x0002
#define O_CREAT    0x0040
#define O_TRUNC    0x0200
#define O_APPEND   0x0400
#endif

#define O_NONBLOCK 0x0800
#define O_CLOEXEC  0x80000

#define F_DUPFD    0
#define F_GETFD    1
#define F_SETFD    2
#define F_GETFL    3
#define F_SETFL    4

static inline int fcntl(int fd, int cmd, uint64_t arg)
{
    (void)arg;
    if (fd < 0) return -1;
    if (cmd == F_DUPFD) return dup(fd);
    if (cmd == F_GETFD || cmd == F_SETFD || cmd == F_GETFL || cmd == F_SETFL) return 0;
    return -1;
}
