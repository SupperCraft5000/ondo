#include "flac.h"
#include <stdlib.h>
#include <string.h>

struct bits {
    const uint8_t *p, *ende;
    uint32_t cache;             /* linksbuendig, unbenutzte Bits sind 0 */
    int n;                      /* gueltige Bits im Cache */
    int fehler;
};

static inline void nachladen(struct bits *b)
{
    while (b->n <= 24 && b->p < b->ende) {
        b->cache |= (uint32_t)*b->p++ << (24 - b->n);
        b->n += 8;
    }
}

static inline uint32_t lies(struct bits *b, int k)     /* 0..32 */
{
    uint32_t v;
    if (k > 24) { v = lies(b, k - 16) << 16; return v | lies(b, 16); }
    if (!k) return 0;
    if (b->n < k) {
        nachladen(b);
        if (b->n < k) { b->fehler = 1; return 0; }
    }
    v = b->cache >> (32 - k);
    b->cache <<= k;
    b->n -= k;
    return v;
}

static inline int32_t lies_vz(struct bits *b, int k)
{
    uint32_t v;
    if (!k) return 0;
    v = lies(b, k);
    return (int32_t)(v << (32 - k)) >> (32 - k);
}

static inline uint32_t unaer(struct bits *b)
{
    uint32_t q = 0;
    int z;
    while (!b->cache) {
        q += b->n;
        b->n = 0;
        nachladen(b);
        if (!b->n) { b->fehler = 1; return 0; }
    }
    z = __builtin_clz(b->cache);
    b->cache <<= z;
    b->cache <<= 1;
    b->n -= z + 1;
    return q + z;
}

static uint8_t crc8(const uint8_t *d, size_t n)
{
    uint8_t c = 0;
    while (n--) {
        int i;
        c ^= *d++;
        for (i = 0; i < 8; i++) c = (uint8_t)(c << 1 ^ (c & 0x80 ? 7 : 0));
    }
    return c;
}

static uint16_t crc16(const uint8_t *d, size_t n)
{
    static uint16_t tab[256];
    uint16_t c = 0;
    if (!tab[1]) {
        int i, k;
        for (i = 255; i >= 0; i--) {        /* tab[1] zuletzt: dient als Fertig-Marke */
            uint16_t v = (uint16_t)(i << 8);
            for (k = 0; k < 8; k++) v = (uint16_t)(v << 1 ^ (v & 0x8000 ? 0x8005 : 0));
            tab[i] = v;
        }
    }
    while (n--) c = (uint16_t)(c << 8 ^ tab[(c >> 8) ^ *d++]);
    return c;
}

int flac_kopf(struct flac *f, const uint8_t *d, size_t n)
{
    memset(f, 0, sizeof *f);
    if (n < 42 || memcmp(d, "fLaC", 4) || (d[4] & 0x7f)) return -1;
    d += 8;
    f->max_block = d[2] << 8 | d[3];
    f->rate = (unsigned)d[10] << 12 | d[11] << 4 | d[12] >> 4;
    f->kanaele = (d[12] >> 1 & 7) + 1;
    f->bits = ((d[12] & 1) << 4 | d[13] >> 4) + 1;
    if (f->kanaele > 2 || f->bits < 8 || f->bits > 24 || !f->rate || f->max_block < 16) return -1;
    f->kanal[0] = malloc(f->max_block * sizeof(int32_t));
    f->kanal[1] = malloc(f->max_block * sizeof(int32_t));
    if (!f->kanal[0] || !f->kanal[1]) { flac_frei(f); return -1; }
    return 0;
}

void flac_frei(struct flac *f)
{
    free(f->kanal[0]);
    free(f->kanal[1]);
    f->kanal[0] = f->kanal[1] = NULL;
}

struct vorhersage { int art; unsigned ordnung; int schub; int32_t koeff[32]; };     /* art: 0 fest, 1 LPC, 2 LPC mit 64 Bit */

/* Mit fester Ordnung rollt der Compiler die innere Schleife aus */
static inline __attribute__((always_inline)) void lpc(const struct vorhersage *v, int32_t *x, unsigned i, unsigned ende, unsigned o)
{
    const int32_t *koeff = v->koeff;
    int schub = v->schub;
    unsigned j;
    for (; i < ende; i++) {
        const int32_t *w = x + i - 1;
        uint32_t s = 0;
        for (j = 0; j < o; j++) s += (uint32_t)koeff[j] * (uint32_t)w[-(int)j];
        x[i] = (int32_t)((uint32_t)x[i] + (uint32_t)((int32_t)s >> schub));
    }
}

static void vorhersagen(const struct vorhersage *v, int32_t *x, unsigned i, unsigned n)
{
    unsigned j, o = v->ordnung;
    if (v->art == 2) {
        for (; i < n; i++) {
            const int32_t *w = x + i - 1;
            int64_t s = 0;
            for (j = 0; j < o; j++) s += (int64_t)v->koeff[j] * w[-(int)j];
            x[i] = (int32_t)((uint32_t)x[i] + (uint32_t)(s >> v->schub));
        }
        return;
    }
    if (v->art == 1) {
        switch (o) {
#define FALL(k) case k: lpc(v, x, i, n, k); break;
        FALL(1) FALL(2) FALL(3) FALL(4) FALL(5) FALL(6) FALL(7) FALL(8)
#undef FALL
        default: lpc(v, x, i, n, o);
        }
        return;
    }
    /* unsigned: Ueberlauf bei defekten Daten bleibt definiert */
#define U(k) ((uint32_t)x[i - k])
    switch (o) {
    case 1: for (; i < n; i++) x[i] = (int32_t)((uint32_t)x[i] + U(1)); break;
    case 2: for (; i < n; i++) x[i] = (int32_t)((uint32_t)x[i] + 2 * U(1) - U(2)); break;
    case 3: for (; i < n; i++) x[i] = (int32_t)((uint32_t)x[i] + 3 * (U(1) - U(2)) + U(3)); break;
    case 4: for (; i < n; i++) x[i] = (int32_t)((uint32_t)x[i] + 4 * (U(1) + U(3)) - 6 * U(2) - U(4)); break;
    }
#undef U
}

/* Restwerte lesen und gleich die Vorhersage dazurechnen, in Stuecken, die im Cache bleiben. Der ARM926 holt beim Schreiben
 * nichts in den Cache, einzelne Worte in den Hauptspeicher sind teuer: deshalb jede Zeile vorher einmal lesen. */
static int rest(struct bits *zustand, int32_t *aus, unsigned block, const struct vorhersage *vor)
{
    struct bits lokal = *zustand, *b = &lokal;      /* bleibt so in Registern */
    unsigned art = lies(b, 2), po, teile, t, i = vor->ordnung, j;
    int breite = art ? 5 : 4;
    uint32_t flucht = art ? 31 : 15;

    if (art > 1) return -1;
    po = lies(b, 4);
    teile = 1u << po;
    if ((block & (teile - 1)) || (block >> po) < vor->ordnung) return -1;
    for (t = 0; t < teile; t++) {
        unsigned ende = (block >> po) * (t + 1);
        uint32_t k = lies(b, breite);
        int w = k == flucht ? (int)lies(b, 5) : 0;
        while (i < ende) {
            unsigned von = i, bis = ende - i > 256 ? i + 256 : ende;
            for (j = i; j < bis; j += 8) (void)*(volatile int32_t *)&aus[j];
            if (k == flucht) {
                for (; i < bis; i++) aus[i] = lies_vz(b, w);
            } else {
                for (; i < bis; i++) {
                    uint32_t v = unaer(b) << k;
                    v |= lies(b, (int)k);
                    aus[i] = (int32_t)(v >> 1) ^ -(int32_t)(v & 1);
                    if (b->fehler) return -1;
                }
            }
            vorhersagen(vor, aus, von, bis);
        }
    }
    *zustand = lokal;
    return b->fehler ? -1 : 0;
}

static int teilframe(struct bits *b, int32_t *x, unsigned n, int bits)
{
    struct vorhersage v;
    unsigned typ, i, o;
    int leer = 0;

    v.art = v.schub = 0;
    if (lies(b, 1)) return -1;
    typ = lies(b, 6);
    if (lies(b, 1)) leer = (int)unaer(b) + 1;
    bits -= leer;
    if (bits < 1 || b->fehler) return -1;

    if (typ == 0) {
        int32_t w = lies_vz(b, bits);
        for (i = 0; i < n; i++) x[i] = w;
    } else if (typ == 1) {
        for (i = 0; i < n; i++) x[i] = lies_vz(b, bits);
    } else if (typ >= 8 && typ <= 12) {
        o = typ - 8;
        if (o > n) return -1;
        for (i = 0; i < o; i++) x[i] = lies_vz(b, bits);
        v.ordnung = o;
        if (rest(b, x, n, &v)) return -1;
    } else if (typ >= 32) {
        int praez, log2o = 0;
        v.ordnung = o = typ - 31;
        if (o > n) return -1;
        for (i = 0; i < o; i++) x[i] = lies_vz(b, bits);
        praez = (int)lies(b, 4) + 1;
        v.schub = lies_vz(b, 5);
        if (praez == 16 || v.schub < 0) return -1;
        for (i = 0; i < o; i++) v.koeff[i] = lies_vz(b, praez);
        while ((1u << log2o) < o) log2o++;
        v.art = bits + praez + log2o <= 32 ? 1 : 2;
        if (rest(b, x, n, &v)) return -1;
    } else {
        return -1;
    }
    if (leer) for (i = 0; i < n; i++) x[i] = (int32_t)((uint32_t)x[i] << leer);
    return b->fehler ? -1 : 0;
}

long flac_frame(struct flac *f, const uint8_t *d, size_t n, unsigned *samples)
{
    static const uint8_t tiefe[8] = {0, 8, 12, 0, 16, 20, 24, 0};
    struct bits b = {d, d + n, 0, 0, 0};
    unsigned bc, rc, kc, tc, block, i;
    size_t kopf, laenge;
    int bps, k;

    if (lies(&b, 15) != 0x7ffc) return -1;
    lies(&b, 1);
    bc = lies(&b, 4);
    rc = lies(&b, 4);
    kc = lies(&b, 4);
    tc = lies(&b, 3);
    if (lies(&b, 1)) return -1;
    /* Frame-/Samplenummer, UTF-8-artig */
    i = lies(&b, 8);
    if (i & 0x80) {
        unsigned maske = 0x40;
        if (!(i & maske)) return -1;
        for (; maske && (i & maske); maske >>= 1)
            if (lies(&b, 2) != 2) return -1; else lies(&b, 6);
    }
    if (bc == 0) return -1;
    else if (bc == 1) block = 192;
    else if (bc <= 5) block = 576u << (bc - 2);
    else if (bc == 6) block = lies(&b, 8) + 1;
    else if (bc == 7) block = lies(&b, 16) + 1;
    else block = 256u << (bc - 8);
    if (rc == 12) lies(&b, 8);
    else if (rc == 13 || rc == 14) lies(&b, 16);
    else if (rc == 15) return -1;
    if (b.fehler) return -1;
    kopf = (size_t)(b.p - d) - (size_t)b.n / 8;
    if (kopf >= n || crc8(d, kopf) != d[kopf]) return -2;
    lies(&b, 8);

    bps = tc ? tiefe[tc] : (int)f->bits;
    if (!bps || bps != (int)f->bits || block > f->max_block) return -1;
    if (kc > 10 || (kc >= 8 ? 2 : kc + 1) != f->kanaele) return -1;
    for (k = 0; k < (int)f->kanaele; k++) {
        int seite = (kc == 8 && k == 1) || (kc == 9 && k == 0) || (kc == 10 && k == 1);
        if (teilframe(&b, f->kanal[k], block, bps + seite)) return -1;
    }
    lies(&b, b.n & 7);
    laenge = (size_t)(b.p - d) - (size_t)b.n / 8;
    if (laenge + 2 > n || crc16(d, laenge) != (d[laenge] << 8 | d[laenge + 1])) return -2;

    if (kc >= 8) {
        int32_t *l = f->kanal[0], *r = f->kanal[1];
        for (i = 0; i < block; i++) {
            int32_t a = l[i], s = r[i];
            if (kc == 8) r[i] = a - s;
            else if (kc == 9) l[i] = a + s;
            else {
                int32_t m = (int32_t)((uint32_t)a << 1) | (s & 1);
                l[i] = (m + s) >> 1;
                r[i] = (m - s) >> 1;
            }
        }
    }
    *samples = block;
    return (long)laenge + 2;
}
