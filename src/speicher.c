/* Zig bindet eigene Fassungen von memcpy und Co. ein. Auf dem ARM926 sind sie bis zu 18-mal langsamer als die der glibc
 * auf dem Radio (gemessen, 18 KB: 3,8 gegen 0,2 ms). Diese hier reichen an die glibc weiter. Nur fuer das Radio bauen. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <stddef.h>
#define EIGEN __attribute__((visibility("hidden"), no_builtin))

static void *(*kopieren)(void *, const void *, size_t);
static void *(*schieben)(void *, const void *, size_t);
static void *(*setzen)(void *, int, size_t);

/* vor allem anderen; bis dahin gelten die einfachen Schleifen */
__attribute__((constructor(101))) static void suchen(void)
{
    *(void **)&kopieren = dlsym(RTLD_NEXT, "memcpy");
    *(void **)&schieben = dlsym(RTLD_NEXT, "memmove");
    *(void **)&setzen = dlsym(RTLD_NEXT, "memset");
}

EIGEN void *memmove(void *z, const void *q, size_t n)
{
    volatile unsigned char *a = z;
    const unsigned char *b = q;
    if (schieben) return schieben(z, q, n);
    if ((size_t)(a - b) >= n) while (n--) *a++ = *b++;
    else while (n--) a[n] = b[n];
    return z;
}

EIGEN void *memcpy(void *restrict z, const void *restrict q, size_t n)
{
    return kopieren ? kopieren(z, q, n) : memmove(z, q, n);
}

EIGEN void *memset(void *z, int w, size_t n)
{
    volatile unsigned char *a = z;
    if (setzen) return setzen(z, w, n);
    while (n--) *a++ = (unsigned char)w;
    return z;
}
