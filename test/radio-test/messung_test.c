/* PC-Test: kuenstlicher Takt mit +50 ppm und +/-100 us Zittern. */
#include <math.h>
#include <stdio.h>
#include "messung.h"
int main(void)
{
    static struct punkt p[1000];
    struct ergebnis e;
    double soll = 44100 * 1.00005;
    int i, ok;
    for (i = 0; i < 1000; i++) {
        p[i].t = 5000 + i * 0.01;
        p[i].frames = soll * (i * 0.01 + ((i & 1) ? 1e-4 : -1e-4));
    }
    ok = auswerten(p, 1000, &e) == 0 && fabs(e.rate - soll) < 0.05
         && fabs(e.max_us - 100) < 2 && fabs(e.mittel_us - 100) < 2
         && auswerten(p, 2, &e) == -1;
    printf("%s rate=%.3f max=%.1f mittel=%.1f\n", ok ? "OK" : "FEHLER", e.rate, e.max_us, e.mittel_us);
    return !ok;
}
