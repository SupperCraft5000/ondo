/* Auswertung der Taktmessung, ohne Plattform-Abhaengigkeiten (auch am PC testbar). */
#ifndef MESSUNG_H
#define MESSUNG_H
#include <stddef.h>

struct punkt { double t; double frames; };          /* Sekunden, gespielte Frames */
struct ergebnis { double rate; double max_us; double mittel_us; };

/* Ausgleichsgerade frames = a + rate * t; Abweichungen in Mikrosekunden. */
static int auswerten(const struct punkt *p, size_t n, struct ergebnis *e)
{
    double mt = 0, mf = 0, stt = 0, stf = 0, sum = 0, max = 0;
    size_t i;

    if (n < 3) return -1;
    for (i = 0; i < n; i++) { mt += p[i].t; mf += p[i].frames; }
    mt /= n; mf /= n;
    for (i = 0; i < n; i++) {
        double d = p[i].t - mt;
        stt += d * d;
        stf += d * (p[i].frames - mf);
    }
    if (stt <= 0 || stf <= 0) return -1;
    e->rate = stf / stt;
    for (i = 0; i < n; i++) {
        double r = (p[i].frames - mf - e->rate * (p[i].t - mt)) / e->rate * 1e6;
        if (r < 0) r = -r;
        sum += r;
        if (r > max) max = r;
    }
    e->max_us = max;
    e->mittel_us = sum / n;
    return 0;
}
#endif
