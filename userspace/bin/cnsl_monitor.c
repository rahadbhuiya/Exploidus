#include "../libc/syscall.h"

static void println(const char *s) { puts(s); putc('\n'); }

static void print_uint(uint64_t n)
{
    if (n == 0) { putc('0'); return; }
    char buf[21]; int i = 0;
    while (n) { buf[i++] = (char)('0' + (n % 10)); n /= 10; }
    while (i--) putc(buf[i]);
}

int main(void)
{
    println("=== Exploidus CNSL Defense Monitor ===");

    int64_t up = syscall0(SYS_UPTIME);
    puts("Kernel uptime ticks: ");
    print_uint(up >= 0 ? (uint64_t)up : 0);
    putc('\n');

    static audit_entry_user_t entries[64];
    int64_t n = syscall2(SYS_AUDIT_READ, (uint64_t)(uintptr_t)entries, 64);
    uint64_t total = (n > 0) ? (uint64_t)n : 0;
    uint64_t denied = 0, forgery = 0;

    for (uint64_t i = 0; i < total; i++) {
        if (entries[i].event == 1) denied++;
        if (entries[i].event == 2) forgery++;
    }

    puts("Audit events sampled: "); print_uint(total); putc('\n');
    puts("Capability denials:   "); print_uint(denied); putc('\n');
    puts("Capability forgeries: "); print_uint(forgery); putc('\n');

    if (denied > 0 || forgery > 0) {
        println("Status: [ALERT] Security policy violations detected");
    } else {
        println("Status: [CLEAN] No active policy violations");
    }

    syscall1(SYS_EXIT, 0);
    return 0;
}
