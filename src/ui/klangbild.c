#include "klangbild.h"

#define STUFEN 9                    /* 2^9 = PROBE */
static int16_t cosinus[PROBE];      /* eine volle Schwingung, Q15 */

static void vorbereiten(void)
{
    double c = 1, s = 0;
    int i;
    for (i = 0; i < PROBE; i++) {
        double n = c * 0.99992470183914454 - s * 0.01227153828571993;      /* Drehung um 2 pi / 512 */
        cosinus[i] = (int16_t)(c * 32767);
        s = s * 0.99992470183914454 + c * 0.01227153828571993;
        c = n;
    }
}

/* log2 in 1/16, zwischen den Zweierpotenzen linear */
static int log16(uint32_t v)
{
    int e = 0;
    if (!v) return 0;
    while (v >> e > 31) e++;
    v >>= e;
    while (v < 16) { v <<= 1; e--; }
    return (e + 4) * 16 + (int)v - 16;
}

void klangbild(const int16_t *s, uint8_t *h)
{
    /* Grenzen in Schritten von etwa 23 Hz, nach dem Gehoer verteilt: 47 Hz bis 5,9 kHz */
    static const uint8_t grenze[BALKEN + 1] = {2, 3, 4, 5, 6, 7, 8, 10, 12, 14, 17, 21, 26, 32, 39, 47, 57, 69, 84, 102, 124, 150, 182, 215, 250};
    static int32_t re[PROBE], im[PROBE];
    int i, j, k, n;
    if (!cosinus[0]) vorbereiten();
    for (i = 0; i < PROBE; i++) {       /* Hann-Fenster, gleich in umgekehrter Bitfolge ablegen */
        for (j = 0, k = 0; k < STUFEN; k++) j |= (i >> k & 1) << (STUFEN - 1 - k);
        re[j] = (s[i] * ((32767 - cosinus[i]) >> 1)) >> 15;
        im[j] = 0;
    }
    for (n = 1; n < PROBE; n *= 2) {    /* jede Stufe halbiert, damit nichts ueberlaeuft */
        for (k = 0; k < n; k++) {
            int w = k * (PROBE / 2 / n);
            int32_t c = cosinus[w], d = -cosinus[(w + PROBE * 3 / 4) % PROBE];
            for (i = k; i < PROBE; i += 2 * n) {
                int32_t a = (re[i + n] * c - im[i + n] * d) >> 15, b = (re[i + n] * d + im[i + n] * c) >> 15;
                re[i + n] = (re[i] - a) >> 1;
                im[i + n] = (im[i] - b) >> 1;
                re[i] = (re[i] + a) >> 1;
                im[i] = (im[i] + b) >> 1;
            }
        }
    }
    for (i = 0; i < BALKEN; i++) {
        uint32_t max = 0;
        int v;
        for (k = grenze[i]; k < grenze[i + 1]; k++) {
            uint32_t p = (uint32_t)(re[k] * re[k]) + (uint32_t)(im[k] * im[k]);
            if (p > max) max = p;
        }
        v = (log16(max) + 3 * i - 144) * 100 / 256;     /* Musik wird nach oben hin leiser: 3 i gleicht das aus */
        h[i] = (uint8_t)(v < 0 ? 0 : v > 100 ? 100 : v);
    }
}
