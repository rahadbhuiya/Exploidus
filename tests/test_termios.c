#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <assert.h>

typedef struct {
    uint32_t c_iflag;
    uint32_t c_oflag;
    uint32_t c_cflag;
    uint32_t c_lflag;
    uint8_t  c_cc[32];
} host_termios_t;

typedef struct {
    uint16_t ws_row;
    uint16_t ws_col;
    uint16_t ws_xpixel;
    uint16_t ws_ypixel;
} host_winsize_t;

#define EX_ICANON 0x0002U
#define EX_ECHO   0x0008U

int main(void)
{
    assert(sizeof(host_termios_t) == 48);
    assert(sizeof(host_winsize_t) == 8);

    host_termios_t t;
    memset(&t, 0, sizeof(t));
    t.c_lflag = EX_ICANON | EX_ECHO;
    assert((t.c_lflag & EX_ICANON) != 0);

    t.c_lflag &= ~(EX_ICANON | EX_ECHO);
    assert((t.c_lflag & EX_ICANON) == 0);

    printf("PASS: test_termios ABI layout (48B termios, 8B winsize)\n");
    return 0;
}
