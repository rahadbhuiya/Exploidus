#include "termios.h"
#include "syscall.h"

int tcgetattr(int fd, struct termios *termios_p)
{
    if (!termios_p) return -1;
    return ioctl(fd, TCGETS, termios_p);
}

int tcsetattr(int fd, int optional_actions, const struct termios *termios_p)
{
    (void)optional_actions;
    if (!termios_p) return -1;
    return ioctl(fd, TCSETS, (void *)termios_p);
}

void cfmakeraw(struct termios *termios_p)
{
    if (!termios_p) return;
    termios_p->c_iflag &= ~(IGNBRK | BRKINT | ICRNL | IXON);
    termios_p->c_oflag &= ~OPOST;
    termios_p->c_lflag &= ~(ECHO | ICANON | IEXTEN | ISIG);
    termios_p->c_cflag |= CS8;
    termios_p->c_cc[VMIN]  = 1;
    termios_p->c_cc[VTIME] = 0;
}
