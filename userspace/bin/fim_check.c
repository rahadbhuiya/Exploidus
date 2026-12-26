#include "../libc/syscall.h"

static void println(const char *s) { puts(s); putc('\n'); }

static void print_uint(uint64_t n)
{
    if (n == 0) { putc('0'); return; }
    char buf[21]; int i = 0;
    while (n) { buf[i++] = (char)('0' + (n % 10)); n /= 10; }
    while (i--) putc(buf[i]);
}

static void print_hex64(uint64_t n)
{
    const char *hex = "0123456789abcdef";
    puts("0x");
    for (int i = 60; i >= 0; i -= 4)
        putc(hex[(n >> i) & 0xF]);
}

static uint64_t fnv1a_file(const char *path, uint64_t *size_out)
{
    int fd = open(path, 0);
    if (fd < 0) return 0;
    uint64_t hash = 14695981039346656037ULL;
    uint64_t total = 0;
    uint8_t buf[512];
    int64_t n;
    while ((n = read(fd, buf, sizeof(buf))) > 0) {
        for (int64_t i = 0; i < n; i++) {
            hash ^= buf[i];
            hash *= 1099511628211ULL;
        }
        total += (uint64_t)n;
    }
    close(fd);
    if (size_out) *size_out = total;
    return hash;
}

int main(int argc, char **argv)
{
    static const char *default_paths[] = {
        "/bin/init",
        "/bin/exploish",
        "/bin/auditd",
        "/bin/httpd",
        "/bin/sshd",
        "/bin/rahu",
        "/bin/terminal",
        "/bin/exfiles",
        "/bin/exeditor",
        "/etc/passwd",
        "/var/log/audit.log",
        "/bin/ys",
        "/bin/hello",
    };

    println("=== Exploidus FIM Integrity Check ===");
    int ok = 0, missing = 0;

    if (argc >= 2 && argv && argv[1] && argv[1][0]) {
        uint64_t sz = 0;
        uint64_t h = fnv1a_file(argv[1], &sz);
        if (sz == 0 && open(argv[1], 0) < 0) {
            puts("[MISS] "); println(argv[1]);
            missing++;
        } else {
            puts("[ OK ] "); puts(argv[1]);
            puts(" size="); print_uint(sz);
            puts(" digest="); print_hex64(h);
            putc('\n');
            ok++;
        }
    } else {
        int count = (int)(sizeof(default_paths) / sizeof(default_paths[0]));
        for (int i = 0; i < count; i++) {
            const char *p = default_paths[i];
            int fd = open(p, 0);
            if (fd < 0) {
                puts("[MISS] "); println(p);
                missing++;
                continue;
            }
            close(fd);
            uint64_t sz = 0;
            uint64_t h = fnv1a_file(p, &sz);
            puts("[ OK ] "); puts(p);
            puts(" size="); print_uint(sz);
            puts(" digest="); print_hex64(h);
            putc('\n');
            ok++;
        }
    }

    puts("Summary: verified="); print_uint((uint64_t)ok);
    puts(" missing="); print_uint((uint64_t)missing);
    putc('\n');

    syscall1(SYS_EXIT, 0);
    return 0;
}
