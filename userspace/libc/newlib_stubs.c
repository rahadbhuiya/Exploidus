#include "syscall.h"
#include "errno.h"
#include "stdlib.h"
#include <stdint.h>
#include <stddef.h>

/* isatty */

int isatty(int fd)
{
    return (fd == 0 || fd == 1 || fd == 2) ? 1 : 0;
}

int _isatty(int fd) { return isatty(fd); }

/* kill */

int kill(int pid, int sig)
{
    if (kill_raw(pid, sig) != 0) {
        errno = ESRCH; /* no such process */
        return -1;
    }
    return 0;
}

int _kill(int pid, int sig) { return kill(pid, sig); }

/* sbrk */

#define SBRK_ARENA_SIZE (4u * 1024u * 1024u) /* 4 MiB — tune as needed */

static uint8_t *g_sbrk_base = NULL;
static uint8_t *g_sbrk_cur  = NULL;
static uint8_t *g_sbrk_end  = NULL;

void *sbrk(intptr_t incr)
{
    if (!g_sbrk_base) {
        void *p = (void *)(uintptr_t)mmap(SBRK_ARENA_SIZE);
        if (!p) { errno = ENOMEM; return (void *)-1; }
        g_sbrk_base = (uint8_t *)p;
        g_sbrk_cur  = g_sbrk_base;
        g_sbrk_end  = g_sbrk_base + SBRK_ARENA_SIZE;
    }

    if (incr < 0) {
        /* Shrinking: only ever back up within what we've already
         * handed out — never below the arena's start. */
        if (g_sbrk_cur + incr < g_sbrk_base) {
            errno = EINVAL;
            return (void *)-1;
        }
        uint8_t *prev = g_sbrk_cur;
        g_sbrk_cur += incr;
        return prev;
    }

    if (g_sbrk_cur + incr > g_sbrk_end) {
        errno = ENOMEM;
        return (void *)-1;
    }
    uint8_t *prev = g_sbrk_cur;
    g_sbrk_cur += incr;
    return prev;
}

void *_sbrk(intptr_t incr) { return sbrk(incr); }

/* Thin renames for the rest of newlib's expected stub names —      */
/* Exploidus's own libc already implements the real logic for all   */
/* of these; newlib just needs the underscore-prefixed symbol names. */

int    _read(int fd, void *buf, size_t len)      { return (int)read(fd, buf, len); }
int    _write(int fd, const void *buf, size_t len) { return (int)write(fd, buf, len); }
int    _close(int fd)                             { return close(fd); }
int    _lseek(int fd, int offset, int whence)     { return (int)lseek(fd, offset, whence); }
int    _getpid(void)                              { return (int)getpid(); }
void   _exit(int status) __attribute__((noreturn));
void   _exit(int status)                          { exit(status); __builtin_unreachable(); }