#include <stdio.h>
#include <stdint.h>
#include <assert.h>

typedef struct {
    int32_t fd;
    int16_t events;
    int16_t revents;
} host_pollfd_t;

#define S_IFMT_T  0170000
#define S_IFDIR_T 0040000
#define S_IFREG_T 0100000

int main(void)
{
    assert(sizeof(host_pollfd_t) == 8);
    host_pollfd_t pfd = { .fd = 0, .events = 0x0001, .revents = 0 };
    assert(pfd.fd == 0 && pfd.events == 1);

    uint32_t dir_mode = S_IFDIR_T | 0755;
    uint32_t reg_mode = S_IFREG_T | 0644;
    assert((dir_mode & S_IFMT_T) == S_IFDIR_T);
    assert((reg_mode & S_IFMT_T) == S_IFREG_T);

    printf("PASS: test_posix_abi (pollfd 8B + stat mode macros)\n");
    return 0;
}
