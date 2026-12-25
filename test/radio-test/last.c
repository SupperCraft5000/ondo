/* Echte CPU-Last: kurze gleiche Rechenstuecke; was ueber die kuerzeste Dauer hinausgeht, haben andere verbraucht.
   Noetig, weil der Zaehler des alten Kernels nur zu festen Takten hinsieht und dabei weit danebenliegen kann. */
#include <stdint.h>
#include <stdio.h>
#include <time.h>
static int64_t us(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000000LL + t.tv_nsec / 1000; }
int main(void)
{
    int runde;
    for (runde = 0; runde < 3; runde++) {
        static unsigned h[2000];
        int64_t a = us(), t = a, n = 0, summe = 0;
        unsigned i, k = 0;
        volatile unsigned x = 0;
        for (i = 0; i < 2000; i++) h[i] = 0;
        while (t - a < 5000000) {
            int64_t v = t;
            for (i = 0; i < 20000; i++) x += i;
            t = us(); n++; summe += t - v;
            h[t - v < 1999 ? t - v : 1999]++;
        }
        /* 5-%-Quantil statt Minimum: unempfindlich gegen einzelne Messfehler */
        for (i = 0; i < 2000 && (k += h[i]) < n / 20; i++) ;
        printf("Last %.1f %% (Stueck %u us)\n", 100.0 - 100.0 * n * i / summe, i);
    }
    return 0;
}
