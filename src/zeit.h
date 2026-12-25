#ifndef ZEIT_H
#define ZEIT_H
#include <stdint.h>
#include <time.h>
/* Monotone Zeit in Mikrosekunden */
static inline int64_t zeit_us(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (int64_t)t.tv_sec * 1000000 + t.tv_nsec / 1000;
}
#endif
