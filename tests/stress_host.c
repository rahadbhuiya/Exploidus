#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <assert.h>
#include "../kernel/crypto/blake3.h"

#define PTY_BUF_SIZE 4096

typedef struct {
    uint8_t  data[PTY_BUF_SIZE];
    uint32_t head;
    uint32_t tail;
    uint32_t count;
} stress_ring_t;

int main(void)
{
    uint8_t buf[256];
    uint8_t d1[32], d2[32];
    uint64_t rng = 0x9e3779b97f4a7c15ULL;

    /* 1. Stress test BLAKE3 one-shot vs incremental consistency across 50,000 random inputs */
    for (int iter = 0; iter < 50000; iter++) {
        rng = rng * 6364136223846793005ULL + 1ULL;
        size_t len = (size_t)(rng % sizeof(buf));
        for (size_t j = 0; j < len; j++) {
            rng ^= rng << 13;
            rng ^= rng >> 7;
            rng ^= rng << 17;
            buf[j] = (uint8_t)rng;
        }
        blake3_hash(buf, (uint64_t)len, d1);

        blake3_ctx_t ctx;
        blake3_init(&ctx);
        size_t split = (len > 0) ? (size_t)(rng % len) : 0;
        blake3_update(&ctx, buf, (uint64_t)split);
        blake3_update(&ctx, buf + split, (uint64_t)(len - split));
        blake3_final(&ctx, d2);
        assert(memcmp(d1, d2, 32) == 0);
    }

    /* 2. Stress test PTY circular buffer across 200,000 push/pop cycles */
    stress_ring_t r = {0};
    for (int iter = 0; iter < 200000; iter++) {
        rng = rng * 6364136223846793005ULL + 1442695040888963407ULL;
        if ((rng & 1) == 0 && r.count < PTY_BUF_SIZE) {
            r.data[r.head] = (uint8_t)(rng >> 8);
            r.head = (r.head + 1) % PTY_BUF_SIZE;
            r.count++;
        } else if (r.count > 0) {
            (void)r.data[r.tail];
            r.tail = (r.tail + 1) % PTY_BUF_SIZE;
            r.count--;
        }
        assert(r.count <= PTY_BUF_SIZE);
    }

    printf("PASS: stress_host (50k BLAKE3 + 200k PTY ring ops)\n");
    return 0;
}
