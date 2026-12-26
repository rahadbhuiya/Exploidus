#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "vfs/vfs.h"

#define PTY_BUF_SIZE 4096
#define PTY_MAX_DEVS 16

typedef struct pty_ring {
    uint8_t  data[PTY_BUF_SIZE];
    uint32_t head;
    uint32_t tail;
    uint32_t count;
} pty_ring_t;

typedef struct pty {
    uint32_t   id;
    bool       in_use;
    bool       master_open;
    bool       slave_open;
    bool       echo;
    bool       canonical;
    pty_ring_t m2s; /* master writes -> slave reads (keyboard input) */
    pty_ring_t s2m; /* slave writes -> master reads (terminal output) */
} pty_t;

int  pty_create(int *master_fd, int *slave_fd, char *slave_name_out, uint64_t name_cap);
int  pty_set_echo(pty_t *p, bool echo);
void pty_init_table(void);
