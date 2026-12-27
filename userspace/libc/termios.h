#pragma once
#include "stdint.h"

typedef uint32_t tcflag_t;
typedef uint8_t  cc_t;

#define NCCS 32

/* c_iflag bits */
#define IGNBRK 0x0001U
#define BRKINT 0x0002U
#define ICRNL  0x0100U
#define IXON   0x0400U

/* c_oflag bits */
#define OPOST  0x0001U

/* c_cflag bits */
#define CS8    0x0030U

/* c_lflag bits */
#define ISIG   0x0001U
#define ICANON 0x0002U
#define ECHO   0x0008U
#define IEXTEN 0x8000U

/* c_cc indices */
#define VMIN   6
#define VTIME  5

/* tcsetattr actions */
#define TCSANOW   0
#define TCSADRAIN 1
#define TCSAFLUSH 2

/* ioctl requests */
#define TCGETS     0x5401U
#define TCSETS     0x5402U
#define TIOCGWINSZ 0x5413U

struct termios {
    tcflag_t c_iflag;
    tcflag_t c_oflag;
    tcflag_t c_cflag;
    tcflag_t c_lflag;
    cc_t     c_cc[NCCS];
};

struct winsize {
    uint16_t ws_row;
    uint16_t ws_col;
    uint16_t ws_xpixel;
    uint16_t ws_ypixel;
};

int  tcgetattr(int fd, struct termios *termios_p);
int  tcsetattr(int fd, int optional_actions, const struct termios *termios_p);
void cfmakeraw(struct termios *termios_p);
