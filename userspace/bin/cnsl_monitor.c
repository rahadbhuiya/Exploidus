#include "../libc/syscall.h"

static void println(const char *s) { puts(s); putc('\n'); }

static void print_uint(uint64_t n)
{
    if (n == 0) { putc('0'); return; }
    char buf[21]; int i = 0;
    while (n) { buf[i++] = (char)('0' + (n % 10)); n /= 10; }
    while (i--) putc(buf[i]);
}

static void print_ipv4(uint32_t ip)
{
    print_uint(ip & 0xFF);
    putc('.');
    print_uint((ip >> 8) & 0xFF);
    putc('.');
    print_uint((ip >> 16) & 0xFF);
    putc('.');
    print_uint((ip >> 24) & 0xFF);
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

    static cnsl_list_entry_t blocked[32];
    int blocked_n = cnsl_list_ips(blocked, 32);
    uint64_t active_blocks = (blocked_n > 0) ? (uint64_t)blocked_n : 0;
    puts("Active CNSL blocks:   "); print_uint(active_blocks); putc('\n');
    for (uint64_t i = 0; i < active_blocks; i++) {
        puts("  - ");
        print_ipv4(blocked[i].ip);
        puts(" (ttl=");
        print_uint(blocked[i].ttl_secs);
        println("s)");
    }

    if (denied > 0 || forgery > 0 || active_blocks > 0) {
        println("Status: [ALERT] Security policy violations detected");
    } else {
        println("Status: [CLEAN] No active policy violations");
    }

    syscall1(SYS_EXIT, 0);
    return 0;
}
