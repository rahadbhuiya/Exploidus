#include <stdio.h>
#include <stdlib.h>

static void check(const char *label, int ok)
{
    printf("[%s] %s\n", ok ? " OK " : "FAIL", label);
}

int main(void)
{
    const char *path = "/tmp_chmodtest.txt";

    printf("chmodtest: starting\n");

    FILE *f = fopen(path, "w");
    check("create + open for write", f != NULL);
    if (!f) { printf("chmodtest: can't continue without the file, aborting\n"); return 1; }
    fprintf(f, "hello\n");
    fclose(f);

    int cr = chmod(path, 0444);
    check("chmod(0444) succeeded", cr == 0);

    FILE *fw = fopen(path, "w");
    check("write blocked on read-only file", fw == NULL);
    if (fw) fclose(fw); /* shouldn't happen, but clean up if it does */

    FILE *fr = fopen(path, "r");
    check("read still allowed on read-only file", fr != NULL);
    if (fr) {
        char buf[32];
        char *got = fgets(buf, sizeof(buf), fr);
        check("read content matches what was written", got && buf[0] == 'h');
        fclose(fr);
    }

    int cr2 = chmod(path, 0644);
    check("chmod(0644) succeeded", cr2 == 0);

    FILE *fw2 = fopen(path, "w");
    check("write allowed again after chmod(0644)", fw2 != NULL);
    if (fw2) { fprintf(fw2, "updated\n"); fclose(fw2); }

    printf("chmodtest: done\n");
    return 0;
}