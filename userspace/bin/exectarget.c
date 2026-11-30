
#include <stdio.h>

int main(int argc, char **argv, const char **envp)
{
    printf("exectarget: my pid=%lld\n", (long long)getpid());

    printf("exectarget: argc=%d\n", argc);
    for (int i = 0; i < argc; i++)
        printf("exectarget: argv[%d]=%s\n", i, argv[i]);

    int envc = 0;
    if (envp) { while (envp[envc]) envc++; }
    printf("exectarget: envc=%d\n", envc);
    for (int i = 0; i < envc; i++)
        printf("exectarget: envp[%d]=%s\n", i, envp[i]);

    if (argc >= 2) {
        int hops = 0;
        for (const char *p = argv[1]; *p >= '0' && *p <= '9'; p++)
            hops = hops * 10 + (*p - '0');

        if (hops > 0) {
            char nbuf[16];
            int n = hops - 1, i = 0;
            if (n == 0) { nbuf[i++] = '0'; }
            char tmp[16]; int t = 0;
            while (n > 0) { tmp[t++] = (char)('0' + (n % 10)); n /= 10; }
            while (t > 0) nbuf[i++] = tmp[--t];
            nbuf[i] = 0;

            printf("exectarget: %d hop(s) left, execve() again\n", hops);
            const char *nargv[] = { "/bin/exectarget", nbuf, (const char *)0 };
            int64_t r = execve("/bin/exectarget", nargv, envp);
            printf("exectarget: execve() FAILED, returned %lld\n", (long long)r);
            return 1;
        }
    }

    printf("exectarget: done, exiting normally\n");
    return 42;
}