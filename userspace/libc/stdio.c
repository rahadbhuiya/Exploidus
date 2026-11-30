/*
 * Exploidus minimal stdio.c
 */
#include "stdio.h"
#include "string.h"
#include "stdlib.h"
#include "stdarg.h"
#include "syscall.h"

static FILE _stdin  = { 0, 0, 0, -1 };
static FILE _stdout = { 1, 0, 0, -1 };
static FILE _stderr = { 2, 0, 0, -1 };
FILE *stdin  = &_stdin;
FILE *stdout = &_stdout;
FILE *stderr = &_stderr;

int fputc(int c, FILE *f)
{
    char ch = (char)c;
    write(f->fd, &ch, 1);
    return c;
}

int putchar(int c) { return fputc(c, stdout); }

int fputs(const char *s, FILE *f)
{
    size_t n = strlen(s);
    write(f->fd, s, n);
    return (int)n;
}

int puts(const char *s)
{
    fputs(s, stdout);
    fputc('\n', stdout);
    return 0;
}

int fflush(FILE *f) { (void)f; return 0; }

int vsnprintf(char *buf, size_t sz, const char *fmt, va_list ap)
{
    size_t pos = 0;
#define PUTC(c) do { if (pos + 1 < sz) buf[pos++] = (c); } while(0)

    while (*fmt) {
        if (*fmt != '%') { PUTC(*fmt++); continue; }
        fmt++;
        /* Flags */
        int zero_pad = 0, left_align = 0;
        while (*fmt == '0') { zero_pad = 1; fmt++; }
        while (*fmt == '-') { left_align = 1; fmt++; }
        /* Width */
        int width = 0;
        while (*fmt >= '0' && *fmt <= '9') width = width*10 + (*fmt++ - '0');
        /* Length modifier */
        int is_long = 0, is_ll = 0;
        if (*fmt == 'l') { is_long = 1; fmt++;
            if (*fmt == 'l') { is_ll = 1; fmt++; } }

        char tmp[32];
        const char *s;
        int len;

        switch (*fmt++) {
        case 'd': case 'i': {
            long long v = is_ll ? va_arg(ap, long long) :
                          is_long ? va_arg(ap, long) : va_arg(ap, int);
            int neg = v < 0; if (neg) v = -v;
            int i = 0;
            if (v == 0) tmp[i++] = '0';
            while (v) { tmp[i++] = '0' + (int)(v % 10); v /= 10; }
            if (neg) tmp[i++] = '-';
            len = i;
            if (!left_align) for (int p = len; p < width; p++) PUTC(zero_pad ? '0' : ' ');
            for (int j = len-1; j >= 0; j--) PUTC(tmp[j]);
            if (left_align)  for (int p = len; p < width; p++) PUTC(' ');
            break;
        }
        case 'u': {
            unsigned long long v = is_ll ? va_arg(ap, unsigned long long) :
                                   is_long ? va_arg(ap, unsigned long) :
                                             va_arg(ap, unsigned int);
            int i = 0;
            if (v == 0) tmp[i++] = '0';
            while (v) { tmp[i++] = '0' + (int)(v % 10); v /= 10; }
            len = i;
            if (!left_align) for (int p = len; p < width; p++) PUTC(zero_pad ? '0' : ' ');
            for (int j = len-1; j >= 0; j--) PUTC(tmp[j]);
            if (left_align)  for (int p = len; p < width; p++) PUTC(' ');
            break;
        }
        case 'x': case 'X': {
            unsigned long long v = is_ll ? va_arg(ap, unsigned long long) :
                                   is_long ? va_arg(ap, unsigned long) :
                                             va_arg(ap, unsigned int);
            const char *hex = (*(fmt-1) == 'X') ? "0123456789ABCDEF"
                                                 : "0123456789abcdef";
            int i = 0;
            if (v == 0) tmp[i++] = '0';
            while (v) { tmp[i++] = hex[v & 0xf]; v >>= 4; }
            len = i;
            if (!left_align) for (int p = len; p < width; p++) PUTC(zero_pad ? '0' : ' ');
            for (int j = len-1; j >= 0; j--) PUTC(tmp[j]);
            if (left_align)  for (int p = len; p < width; p++) PUTC(' ');
            break;
        }
        case 'p': {
            uintptr_t v = (uintptr_t)va_arg(ap, void *);
            PUTC('0'); PUTC('x');
            const char *hex = "0123456789abcdef";
            int i = 0;
            if (v == 0) tmp[i++] = '0';
            while (v) { tmp[i++] = hex[v & 0xf]; v >>= 4; }
            for (int j = i-1; j >= 0; j--) PUTC(tmp[j]);
            break;
        }
        case 's': {
            s = va_arg(ap, const char *);
            if (!s) s = "(null)";
            len = (int)strlen(s);
            if (!left_align) for (int p = len; p < width; p++) PUTC(' ');
            while (*s) PUTC(*s++);
            if (left_align)  for (int p = len; p < width; p++) PUTC(' ');
            break;
        }
        case 'c':
            PUTC(va_arg(ap, int));
            break;
        case '%':
            PUTC('%');
            break;
        default:
            PUTC('?');
            break;
        }
    }
    if (pos < sz) buf[pos] = 0;
    return (int)pos;
#undef PUTC
}

int vprintf(const char *fmt, va_list ap)
{
    char buf[1024];
    int n = vsnprintf(buf, sizeof(buf), fmt, ap);
    write(1, buf, (size_t)n);
    return n;
}

int vfprintf(FILE *f, const char *fmt, va_list ap)
{
    char buf[1024];
    int n = vsnprintf(buf, sizeof(buf), fmt, ap);
    write(f->fd, buf, (size_t)n);
    return n;
}

int printf(const char *fmt, ...)
{
    va_list ap; va_start(ap, fmt);
    int n = vprintf(fmt, ap);
    va_end(ap);
    return n;
}

int fprintf(FILE *f, const char *fmt, ...)
{
    va_list ap; va_start(ap, fmt);
    int n = vfprintf(f, fmt, ap);
    va_end(ap);
    return n;
}

int sprintf(char *buf, const char *fmt, ...)
{
    va_list ap; va_start(ap, fmt);
    int n = vsnprintf(buf, (size_t)-1, fmt, ap);
    va_end(ap);
    return n;
}

int snprintf(char *buf, size_t n, const char *fmt, ...)
{
    va_list ap; va_start(ap, fmt);
    int r = vsnprintf(buf, n, fmt, ap);
    va_end(ap);
    return r;
}

FILE *fopen(const char *path, const char *mode)
{
    int flags;
    if (mode[0] == 'r')      flags = O_RDONLY;
    else if (mode[0] == 'w') flags = O_WRONLY | O_CREAT | O_TRUNC;
    else if (mode[0] == 'a') flags = O_WRONLY | O_CREAT | O_APPEND;
    else                     flags = O_RDONLY;

    /* "r+"/"w+"/"a+" all mean read+write */
    if (mode[1] == '+') {
        flags &= ~(O_WRONLY);
        flags |= O_RDWR;
    }

    int fd = open(path, (uint32_t)flags);
    if (fd < 0) return (FILE *)0;
    FILE *f = malloc(sizeof(FILE));
    if (!f) { close(fd); return (FILE *)0; }
    f->fd = fd; f->error = 0; f->eof = 0; f->pushback = -1;
    return f;
}

int fclose(FILE *f)
{
    if (!f) return -1;
    int r = close(f->fd);
    free(f);
    return r;
}

FILE *freopen(const char *path, const char *mode, FILE *f)
{
    if (!f) return (FILE *)0;
    close(f->fd); /* ignore close() errors, matching typical freopen behavior */

    int flags = 0;
    if (mode[0] == 'r') flags = 0;
    else if (mode[0] == 'w') flags = 1;
    else if (mode[0] == 'a') flags = 2;

    int fd = open(path, flags);
    if (fd < 0) { f->error = 1; return (FILE *)0; }

    f->fd = fd; f->error = 0; f->eof = 0; f->pushback = -1;
    return f;
}

static int g_tmp_counter = 0;

char *tmpnam(char *s)
{
    static char buf[L_tmpnam];
    char *p = s ? s : buf;
    snprintf(p, L_tmpnam, "/tmp_%d.tmp", g_tmp_counter++);
    return p;
}

FILE *tmpfile(void)
{
    char name[L_tmpnam];
    tmpnam(name);
    return fopen(name, "w");
}

int system(const char *cmd)
{
    if (!cmd) return 0; /* "is a command processor available?" -> no */
    return -1;
}

int fgetc(FILE *f)
{
    if (f->pushback != -1) {
        int c = f->pushback;
        f->pushback = -1;
        return c;
    }
    char c;
    int64_t r = read(f->fd, &c, 1);
    if (r <= 0) { f->eof = 1; return EOF; }
    return (unsigned char)c;
}

int ungetc(int c, FILE *f)
{
    if (c == EOF) return EOF;
    if (f->pushback != -1) return EOF; /* only one char of pushback supported */
    f->pushback = (unsigned char)c;
    f->eof = 0;
    return (unsigned char)c;
}

void clearerr(FILE *f)
{
    f->error = 0;
    f->eof = 0;
}

int setvbuf(FILE *f, char *buf, int mode, size_t size)
{
    (void)f; (void)buf; (void)size;
    if (mode != _IONBF && mode != _IOFBF && mode != _IOLBF) return -1;
    return 0;
}

int remove(const char *path)
{
    return unlink(path);
}

int rename(const char *from, const char *to)
{
    return __sys_rename(from, to);
}

size_t fread(void *buf, size_t sz, size_t n, FILE *f)
{
    size_t total = sz * n;
    if (!total) return 0;
    int64_t r = read(f->fd, buf, total);
    if (r < 0) { f->error = 1; return 0; }
    if (r == 0) { f->eof = 1; return 0; }
    return (size_t)r / sz;
}

size_t fwrite(const void *buf, size_t sz, size_t n, FILE *f)
{
    size_t total = sz * n;
    if (!total) return 0;
    int64_t r = write(f->fd, buf, total);
    if (r < 0) { f->error = 1; return 0; }
    return (size_t)r / sz;
}

int fseek(FILE *f, long offset, int whence)
{
    return (int)lseek(f->fd, (int64_t)offset, whence);
}

long ftell(FILE *f)
{
    return (long)lseek(f->fd, 0, SEEK_CUR);
}

int feof(FILE *f)   { return f->eof; }
int ferror(FILE *f) { return f->error; }

char *fgets(char *buf, int n, FILE *f)
{
    int i = 0;
    while (i < n - 1) {
        char c;
        int64_t r = read(f->fd, &c, 1);
        if (r <= 0) { if (i == 0) return (char *)0; break; }
        buf[i++] = c;
        if (c == '\n') break;
    }
    buf[i] = 0;
    return buf;
}

int getchar(void)
{
    char c;
    int64_t r = read(0, &c, 1);
    return r <= 0 ? EOF : (unsigned char)c;
}