#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <stdlib.h>
#include <assert.h>

#define PTY_BUF_SIZE 4096
#define PTY_MAX_DEVS 16

typedef struct {
    uint8_t  data[PTY_BUF_SIZE];
    uint32_t head;
    uint32_t tail;
    uint32_t count;
} test_pty_ring_t;

static uint64_t test_ring_push(test_pty_ring_t *r, const uint8_t *src, uint64_t len)
{
    uint64_t wrote = 0;
    while (wrote < len && r->count < PTY_BUF_SIZE) {
        r->data[r->head] = src[wrote++];
        r->head = (r->head + 1) % PTY_BUF_SIZE;
        r->count++;
    }
    return wrote;
}

static uint64_t test_ring_pop(test_pty_ring_t *r, uint8_t *dst, uint64_t len)
{
    uint64_t got = 0;
    while (got < len && r->count > 0) {
        dst[got++] = r->data[r->tail];
        r->tail = (r->tail + 1) % PTY_BUF_SIZE;
        r->count--;
    }
    return got;
}

int main(void)
{
    test_pty_ring_t m2s = {0};
    const char *msg = "ls /bin\n";
    uint64_t w = test_ring_push(&m2s, (const uint8_t *)msg, strlen(msg));
    assert(w == strlen(msg));
    assert(m2s.count == strlen(msg));

    char out[32] = {0};
    uint64_t r = test_ring_pop(&m2s, (uint8_t *)out, sizeof(out) - 1);
    assert(r == strlen(msg));
    assert(strcmp(out, msg) == 0);
    assert(m2s.count == 0);

    /* Wraparound test */
    uint8_t blk[3000];
    memset(blk, 'A', sizeof(blk));
    assert(test_ring_push(&m2s, blk, sizeof(blk)) == 3000);
    uint8_t sink[2000];
    assert(test_ring_pop(&m2s, sink, sizeof(sink)) == 2000);
    assert(test_ring_push(&m2s, blk, sizeof(blk)) == 3000);
    assert(m2s.count == 4000);

    printf("PASS: test_pty ring buffer & wraparound\n");
    return 0;
}
