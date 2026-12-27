#include "../libc/syscall.h"
#include "../libc/termios.h"
#include "../libc/unistd.h"

#define KOBI_MAX_BYTES 16384

static void k_print(const char *s) { puts(s); }

static void k_save(const char *path, const char *buf, int len)
{
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC);
    if (fd < 0) {
        k_print("\r\n[kobi] error: cannot open file for writing\r\n");
        return;
    }
    if (len > 0) (void)write(fd, buf, (uint64_t)len);
    close(fd);
    k_print("\r\n[kobi] saved.\r\n");
}

int main(int argc, char **argv)
{
    const char *path = (argc >= 2 && argv && argv[1] && argv[1][0]) ? argv[1] : "/tmp/note.txt";
    static char buf[KOBI_MAX_BYTES];
    int len = 0;

    int fd = open(path, O_RDONLY);
    if (fd >= 0) {
        int64_t n = read(fd, buf, KOBI_MAX_BYTES - 1);
        if (n > 0) len = (int)n;
        close(fd);
    }
    buf[len] = 0;

    struct termios orig, raw;
    int have_tty = (tcgetattr(STDIN_FILENO, &orig) == 0);
    if (have_tty) {
        raw = orig;
        cfmakeraw(&raw);
        (void)tcsetattr(STDIN_FILENO, TCSANOW, &raw);
    }

    k_print("\x1b[2J\x1b[H");
    k_print("=== Kobi Editor (^S save, ^Q quit) : ");
    k_print(path);
    k_print(" ===\r\n");
    if (len > 0) (void)write(STDOUT_FILENO, buf, (uint64_t)len);

    char ch = 0;
    while (read(STDIN_FILENO, &ch, 1) > 0) {
        if (ch == 17) { /* Ctrl-Q */
            break;
        } else if (ch == 19) { /* Ctrl-S */
            k_save(path, buf, len);
        } else if (ch == 127 || ch == 8) { /* Backspace */
            if (len > 0) {
                len--;
                buf[len] = 0;
                k_print("\b \b");
            }
        } else if (ch == '\r' || ch == '\n') {
            if (len + 1 < KOBI_MAX_BYTES) {
                buf[len++] = '\n';
                buf[len] = 0;
                k_print("\r\n");
            }
        } else if ((unsigned char)ch >= 32 && len + 1 < KOBI_MAX_BYTES) {
            buf[len++] = ch;
            buf[len] = 0;
            putc(ch);
        }
    }

    if (have_tty) (void)tcsetattr(STDIN_FILENO, TCSANOW, &orig);
    k_print("\r\n");
    syscall1(SYS_EXIT, 0);
    return 0;
}
