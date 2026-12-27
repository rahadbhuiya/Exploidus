#pragma once
#include "syscall.h"

static inline int isatty(int fd)
{
    return (fd >= 0 && fd <= 2) ? 1 : 0;
}
