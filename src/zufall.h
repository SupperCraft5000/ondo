#ifndef ZUFALL_H
#define ZUFALL_H
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
/* Zufall fuer Schluessel und Sitzungen; 0 = ok */
static inline int zufall(uint8_t *b, size_t n)
{
#ifdef _WIN32
    size_t i;                       /* nur fuer den Test am PC */
    for (i = 0; i < n; i++) b[i] = (uint8_t)(rand() >> 4);
    return 0;
#else
    FILE *f = fopen("/dev/urandom", "r");
    size_t k = f ? fread(b, 1, n, f) : 0;
    if (f) fclose(f);
    return k == n ? 0 : -1;
#endif
}
#endif
