#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include "../kernel/crypto/blake3.h"

#define PTY_BUF_SIZE 4096

typedef struct {
    uint8_t  data[PTY_BUF_SIZE];
    uint32_t head;
    uint32_t tail;
    uint32_t count;
} fuzz_pty_ring_t;

static void fuzz_ring_push(fuzz_pty_ring_t *r, uint8_t b)
{
    if (r->count >= PTY_BUF_SIZE) return;
    r->data[r->head] = b;
    r->head = (r->head + 1) % PTY_BUF_SIZE;
    r->count++;
}

static uint8_t fuzz_ring_pop(fuzz_pty_ring_t *r)
{
    if (r->count == 0) return 0;
    uint8_t b = r->data[r->tail];
    r->tail = (r->tail + 1) % PTY_BUF_SIZE;
    r->count--;
    return b;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    if (size > 65536) return 0;

    uint8_t digest_one[32];
    uint8_t digest_inc[32];
    blake3_hash(data, (uint64_t)size, digest_one);

    blake3_ctx_t ctx;
    blake3_init(&ctx);
    size_t mid = size / 2;
    if (mid > 0) blake3_update(&ctx, data, (uint64_t)mid);
    if (size > mid) blake3_update(&ctx, data + mid, (uint64_t)(size - mid));
    blake3_final(&ctx, digest_inc);

    if (memcmp(digest_one, digest_inc, 32) != 0) {
        __builtin_trap();
    }

    fuzz_pty_ring_t ring;
    memset(&ring, 0, sizeof(ring));
    for (size_t i = 0; i < size; i++) {
        if ((data[i] & 1) == 0) fuzz_ring_push(&ring, data[i]);
        else (void)fuzz_ring_pop(&ring);
        if (ring.count > PTY_BUF_SIZE) __builtin_trap();
    }

    return 0;
}
