#include <stdint.h>
#include "syscall.h"

uintptr_t __stack_chk_guard = 0xBADC0FFEE0DDF00DULL;

static inline int has_rdrand(void)
{
    uint32_t eax, ebx, ecx, edx;
    __asm__ volatile ("cpuid"
        : "=a"(eax), "=b"(ebx), "=c"(ecx), "=d"(edx) : "a"(1));
    return (ecx & (1 << 30)) != 0;
}

static uint64_t sp_rdrand64(void)
{
    if (!has_rdrand()) {
        uint32_t lo, hi;
        __asm__ volatile ("rdtsc" : "=a"(lo), "=d"(hi));
        return ((uint64_t)hi << 32 | lo) ^ 0x5A5A5A5A5A5A5A5AULL;
    }
    uint64_t val = 0;
    uint8_t ok = 0;
    for (int i = 0; i < 10; i++) {
        __asm__ volatile ("rdrand %0\n\t setc %1\n\t" : "=r"(val), "=qm"(ok));
        if (ok) break;
    }
    return val;
}

/*
 * Called from crt0.asm before main(), as close to process start as
 * possible -- same reasoning as the kernel side: anything that ran
 * before this (there isn't much, in practice just crt0 itself) is
 * still checked, just against the weaker startup placeholder.
 */
void __stack_chk_init(void)
{
    uint64_t g = sp_rdrand64();
    if (g == 0) g = 0x1234567890ABCDEFULL;
    g |= 0x01ULL; /* never let the low byte be 0x00 -- see kernel-side
                    * comment for why (NUL-terminated string overflow
                    * evasion) */
    __stack_chk_guard = (uintptr_t)g;
}

__attribute__((noreturn))
void __stack_chk_fail(void)
{

    static const char msg[] = "\n*** stack smashing detected ***\n";
    syscall3(SYS_WRITE, 2 /* stderr */, (uint64_t)(uintptr_t)msg,
             sizeof(msg) - 1);
    syscall1(SYS_EXIT, 134);
    for (;;) { } /* satisfy noreturn -- SYS_EXIT never actually returns,
                   * but the compiler can't know that */
}