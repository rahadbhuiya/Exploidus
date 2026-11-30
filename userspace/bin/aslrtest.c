#include <stdio.h>

int main(void)
{
    const char *parts[] = {
        "aslrtest: ", "this", " ", "binary", " ", "is", " ", "PIE", " ",
        "(ET_DYN)", ".", " ", "If", " ", "you", " ", "see", " ", "this",
        " ", "sentence", " ", "printed", " ", "correctly", ",", " ",
        "relocations", " ", "worked.", "\n", (const char *)0
    };

    for (int i = 0; parts[i]; i++) {
        printf("%s", parts[i]);
    }

    printf("aslrtest: PASS\n");
    return 0;
}