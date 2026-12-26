#include "../libc/syscall.h"

static void println(const char *s) { puts(s); putc('\n'); }

static void print_uint(uint64_t n)
{
    if (n == 0) { putc('0'); return; }
    char buf[21]; int i = 0;
    while (n) { buf[i++] = (char)('0' + (n % 10)); n /= 10; }
    while (i--) putc(buf[i]);
}

static uint32_t parse_u32(const char *s)
{
    uint32_t v = 0;
    while (*s >= '0' && *s <= '9') {
        v = v * 10 + (uint32_t)(*s - '0');
        s++;
    }
    return v;
}

static ip4_t parse_ip4(const char *s)
{
    uint32_t oct[4] = {127, 0, 0, 1};
    int idx = 0;
    uint32_t cur = 0;
    while (*s && idx < 4) {
        if (*s == '.') {
            oct[idx++] = cur & 0xFF;
            cur = 0;
        } else if (*s >= '0' && *s <= '9') {
            cur = cur * 10 + (uint32_t)(*s - '0');
        }
        s++;
    }
    if (idx < 4) oct[idx] = cur & 0xFF;
    return IP4(oct[0], oct[1], oct[2], oct[3]);
}

int main(int argc, char **argv)
{
    ip4_t target = IP4(127, 0, 0, 1);
    uint16_t start_port = 20;
    uint16_t end_port = 1024;
    const char *target_str = "127.0.0.1";

    if (argc >= 2 && argv && argv[1] && argv[1][0]) {
        target_str = argv[1];
        target = parse_ip4(argv[1]);
    }
    if (argc >= 3 && argv && argv[2] && argv[2][0]) {
        start_port = (uint16_t)parse_u32(argv[2]);
    }
    if (argc >= 4 && argv && argv[3] && argv[3][0]) {
        end_port = (uint16_t)parse_u32(argv[3]);
    } else {
        static const uint16_t common_ports[] = { 21, 22, 23, 25, 53, 80, 443, 3306, 5432, 8080, 9090 };
        println("=== Exploidus Network Scanner (ex-scan) ===");
        puts("Target: "); println(target_str);
        cap_token_t null_cap = {0, 0};
        int open_cnt = 0;
        for (int i = 0; i < (int)(sizeof(common_ports) / sizeof(common_ports[0])); i++) {
            uint16_t p = common_ports[i];
            int sock = xsocket(null_cap, SOCK_TCP);
            if (sock >= 0) {
                if (xconnect(null_cap, sock, target, p) == 0) {
                    puts("  [OPEN] tcp/"); print_uint(p); putc('\n');
                    open_cnt++;
                }
                xclose(sock);
            }
        }
        puts("Open ports found: "); print_uint((uint64_t)open_cnt); putc('\n');
        syscall1(SYS_EXIT, 0);
        return 0;
    }

    if (end_port < start_port) end_port = start_port;
    println("=== Exploidus Network Scanner (ex-scan) ===");
    puts("Target: "); println(target_str);

    cap_token_t null_cap = {0, 0};
    int open_cnt = 0;
    for (uint32_t p = start_port; p <= end_port; p++) {
        int sock = xsocket(null_cap, SOCK_TCP);
        if (sock < 0) continue;
        if (xconnect(null_cap, sock, target, (uint16_t)p) == 0) {
            puts("  [OPEN] tcp/"); print_uint(p); putc('\n');
            open_cnt++;
        }
        xclose(sock);
    }
    puts("Open ports found: "); print_uint((uint64_t)open_cnt); putc('\n');

    syscall1(SYS_EXIT, 0);
    return 0;
}
