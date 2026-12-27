#include "cover.h"
#include <stdlib.h>
#include <string.h>

struct cover cover = {.m = PTHREAD_MUTEX_INITIALIZER};

/* ---- Deflate (RFC 1951). Das Ziel ist gleichzeitig das Fenster. ---- */

struct strom {
    const uint8_t *d;
    size_t n, pos;
    uint32_t bits;
    int da, fehler;
    uint8_t *aus;
    size_t max, len;
};
struct huff { uint16_t anzahl[16], zeichen[288]; };

static unsigned bits(struct strom *s, int n)
{
    unsigned v;
    while (s->da < n) {
        if (s->pos >= s->n) { s->fehler = 1; return 0; }
        s->bits |= (uint32_t)s->d[s->pos++] << s->da;
        s->da += 8;
    }
    v = s->bits & ((1u << n) - 1);
    s->bits >>= n;
    s->da -= n;
    return v;
}

/* 0 = brauchbar; unvollstaendige Codes sind erlaubt, wenn nur ein Zeichen vorkommt */
static int huff_bauen(struct huff *h, const uint8_t *laenge, int n)
{
    uint16_t ort[16];
    int i, rest = 1, belegt = 0;
    memset(h->anzahl, 0, sizeof h->anzahl);
    for (i = 0; i < n; i++) h->anzahl[laenge[i]]++;
    h->anzahl[0] = 0;
    for (ort[1] = 0, i = 1; i < 16; i++) {
        rest = rest * 2 - h->anzahl[i];
        if (rest < 0) return -1;
        belegt += h->anzahl[i];
        if (i < 15) ort[i + 1] = (uint16_t)(ort[i] + h->anzahl[i]);
    }
    for (i = 0; i < n; i++) if (laenge[i]) h->zeichen[ort[laenge[i]]++] = (uint16_t)i;
    return rest && belegt > 1 ? -1 : 0;
}

static int huff_lesen(struct strom *s, const struct huff *h)
{
    int code = 0, erster = 0, index = 0, l;
    for (l = 1; l < 16; l++) {
        int z = h->anzahl[l];
        code |= (int)bits(s, 1);
        if (s->fehler) return -1;
        if (code - z < erster) return h->zeichen[index + code - erster];
        index += z;
        erster = (erster + z) << 1;
        code <<= 1;
    }
    return -1;
}

static int block(struct strom *s, const struct huff *hl, const struct huff *hd)
{
    static const uint16_t lb[] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
    static const uint8_t lx[] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
    static const uint16_t db[] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145,
                                  8193, 12289, 16385, 24577};
    for (;;) {
        int z = huff_lesen(s, hl), a;
        size_t l, weit;
        if (z < 0) return -1;
        if (z == 256) return 0;
        if (z < 256) {
            if (s->len >= s->max) return -1;
            s->aus[s->len++] = (uint8_t)z;
            continue;
        }
        if ((z -= 257) > 28) return -1;
        l = lb[z] + bits(s, lx[z]);
        if ((a = huff_lesen(s, hd)) < 0 || a > 29) return -1;
        weit = db[a] + bits(s, a < 2 ? 0 : a / 2 - 1);
        if (s->fehler || weit > s->len || l > s->max - s->len) return -1;
        for (; l; l--, s->len++) s->aus[s->len] = s->aus[s->len - weit];
    }
}

static int entpacken(struct strom *s)
{
    static const uint8_t folge[] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
    struct huff hl, hd;
    uint8_t l[320];
    int letzter;
    do {
        int i, art;
        letzter = (int)bits(s, 1);
        art = (int)bits(s, 2);
        if (s->fehler) return -1;
        if (art == 0) {
            size_t n;
            s->bits = 0;
            s->da = 0;
            if (s->n - s->pos < 4) return -1;
            n = s->d[s->pos] | (size_t)s->d[s->pos + 1] << 8;
            if ((n ^ 0xffff) != (s->d[s->pos + 2] | (size_t)s->d[s->pos + 3] << 8)) return -1;
            s->pos += 4;
            if (n > s->n - s->pos || n > s->max - s->len) return -1;
            memcpy(s->aus + s->len, s->d + s->pos, n);
            s->pos += n;
            s->len += n;
            continue;
        }
        if (art == 1) {
            for (i = 0; i < 288; i++) l[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
            huff_bauen(&hl, l, 288);
            memset(l, 5, 32);           /* 32 statt 30: so ist der Code vollstaendig, 30 und 31 lehnt block ab */
            huff_bauen(&hd, l, 32);
        } else if (art == 2) {
            int nl = (int)bits(s, 5) + 257, nd = (int)bits(s, 5) + 1, nc = (int)bits(s, 4) + 4;
            if (s->fehler || nl > 286 || nd > 30) return -1;
            memset(l, 0, 19);
            for (i = 0; i < nc; i++) l[folge[i]] = (uint8_t)bits(s, 3);
            if (huff_bauen(&hl, l, 19)) return -1;
            for (i = 0; i < nl + nd;) {
                int z = huff_lesen(s, &hl), wie_oft, wert = 0;
                if (z < 0) return -1;
                if (z < 16) { l[i++] = (uint8_t)z; continue; }
                if (z == 16) { if (!i) return -1; wert = l[i - 1]; wie_oft = 3 + (int)bits(s, 2); }
                else wie_oft = z == 17 ? 3 + (int)bits(s, 3) : 11 + (int)bits(s, 7);
                if (s->fehler || i + wie_oft > nl + nd) return -1;
                while (wie_oft--) l[i++] = (uint8_t)wert;
            }
            if (!l[256] || huff_bauen(&hd, l + nl, nd) || huff_bauen(&hl, l, nl)) return -1;
        } else return -1;
        if (block(s, &hl, &hd)) return -1;
    } while (!letzter);
    return 0;
}

/* ---- PNG ---- */

static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }

static uint8_t paeth(int a, int b, int c)
{
    int p = a + b - c, pa = abs(p - a), pb = abs(p - b), pc = abs(p - c);
    return (uint8_t)(pa <= pb && pa <= pc ? a : pb <= pc ? b : c);
}

/* RGB auf COVER x COVER einpassen, jeder Zielpunkt ist der Mittelwert seiner Flaeche */
static void einpassen(const uint8_t *rgb, unsigned b, unsigned h, uint16_t *aus)
{
    unsigned zb = b >= h ? COVER : b * COVER / h, zh = h >= b ? COVER : h * COVER / b, x, y, sx, sy, k;
    if (!zb) zb = 1;
    if (!zh) zh = 1;
    memset(aus, 0, COVER * COVER * sizeof *aus);
    aus += (COVER - zh) / 2 * COVER + (COVER - zb) / 2;
    for (y = 0; y < zh; y++, aus += COVER)
        for (x = 0; x < zb; x++) {
            uint32_t summe[3] = {0, 0, 0};
            unsigned x0 = x * b, x1 = x0 + b, y0 = y * h, y1 = y0 + h;      /* in 1/zb und 1/zh Quellpunkten */
            for (sy = y0 / zh; sy * zh < y1; sy++) {
                unsigned gy = ((sy + 1) * zh < y1 ? (sy + 1) * zh : y1) - (sy * zh > y0 ? sy * zh : y0);
                for (sx = x0 / zb; sx * zb < x1; sx++) {
                    unsigned g = gy * (((sx + 1) * zb < x1 ? (sx + 1) * zb : x1) - (sx * zb > x0 ? sx * zb : x0));
                    for (k = 0; k < 3; k++) summe[k] += g * rgb[(sy * b + sx) * 3 + k];
                }
            }
            for (k = 0; k < 3; k++) summe[k] /= b * h;
            aus[x] = (uint16_t)(summe[0] >> 3 << 11 | summe[1] >> 2 << 5 | summe[2] >> 3);
        }
}

int png_lesen(const uint8_t *d, size_t n, uint16_t *aus)
{
    static const uint8_t marke[] = {137, 'P', 'N', 'G', 13, 10, 26, 10}, kanaele[] = {1, 0, 3, 1, 2, 0, 4};
    uint8_t *z = malloc(n + 1), *roh = NULL, *rgb = NULL;       /* z: alle IDAT-Teile hintereinander */
    const uint8_t *palette = NULL;
    size_t o = 8, zn = 0, zeile = 0, schritt = 1, i;
    unsigned farben = 0, tiefe = 0, art = 0, breite = 0, hoehe = 0, x, y;
    struct strom s;
    int r = -1;
    if (!z || n < 8 || memcmp(d, marke, 8)) goto ende;
    while (n - o >= 12) {
        size_t l = be32(d + o);
        const uint8_t *t = d + o + 4, *p = d + o + 8;
        if (l > n - o - 12) goto ende;
        if (!memcmp(t, "IHDR", 4)) {
            if (l != 13 || zeile || p[10] || p[11] || p[12]) goto ende;
            breite = be32(p);
            hoehe = be32(p + 4);
            if (!breite || !hoehe || breite > COVER_QUELLE || hoehe > COVER_QUELLE) goto ende;
            tiefe = p[8];
            art = p[9];
            if (art > 6 || !kanaele[art] || (tiefe != 8 && !((art == 0 || art == 3) && (tiefe == 1 || tiefe == 2 || tiefe == 4)))) goto ende;
            zeile = (breite * kanaele[art] * tiefe + 7) / 8;
            schritt = tiefe == 8 ? kanaele[art] : 1;
        } else if (!memcmp(t, "PLTE", 4)) {
            palette = p;
            farben = (unsigned)(l / 3);
        } else if (!memcmp(t, "IDAT", 4)) {
            memcpy(z + zn, p, l);
            zn += l;
        } else if (!memcmp(t, "IEND", 4)) break;
        o += 12 + l;
    }
    if (!zeile || zn < 2 || (art == 3 && !palette)) goto ende;
    memset(&s, 0, sizeof s);
    s.max = (zeile + 1) * hoehe;
    if (!(roh = malloc(s.max)) || !(rgb = malloc((size_t)breite * hoehe * 3))) goto ende;
    s.d = z + 2;                        /* zlib-Kopf */
    s.n = zn - 2;
    s.aus = roh;
    if (entpacken(&s) || s.len != s.max) goto ende;
    for (y = 0; y < hoehe; y++) {
        uint8_t *q = roh + (size_t)y * (zeile + 1), *vor = y ? q - zeile : NULL, filter = *q++;
        if (filter > 4) goto ende;
        for (i = 0; i < zeile; i++) {
            int a = i >= schritt ? q[i - schritt] : 0, b = vor ? vor[i] : 0, c = vor && i >= schritt ? vor[i - schritt] : 0;
            q[i] = (uint8_t)(q[i] + (filter == 1 ? a : filter == 2 ? b : filter == 3 ? (a + b) / 2 : filter == 4 ? paeth(a, b, c) : 0));
        }
        for (x = 0; x < breite; x++) {
            const uint8_t *p = q + (size_t)x * schritt;
            uint8_t *f = rgb + ((size_t)y * breite + x) * 3;
            unsigned rot, gruen, blau;
            if (art == 0 || art == 3) {
                unsigned v = tiefe == 8 ? q[x] : (q[x * tiefe / 8] >> (8 - tiefe - x * tiefe % 8)) & ((1u << tiefe) - 1);
                if (art == 3) {
                    if (v >= farben) goto ende;
                    rot = palette[3 * v]; gruen = palette[3 * v + 1]; blau = palette[3 * v + 2];
                } else rot = gruen = blau = v * 255 / ((1u << tiefe) - 1);
            } else {
                unsigned deckung = art == 4 ? p[1] : art == 6 ? p[3] : 255;
                rot = p[0]; gruen = art == 4 ? p[0] : p[1]; blau = art == 4 ? p[0] : p[2];
                if (deckung != 255) { rot = rot * deckung / 255; gruen = gruen * deckung / 255; blau = blau * deckung / 255; }
            }
            f[0] = (uint8_t)rot; f[1] = (uint8_t)gruen; f[2] = (uint8_t)blau;
        }
    }
    einpassen(rgb, breite, hoehe, aus);
    r = 0;
ende:
    free(rgb);
    free(roh);
    free(z);
    return r;
}

void cover_zeigen(const uint16_t *bild)
{
    static unsigned zaehler;
    pthread_mutex_lock(&cover.m);
    if (bild) {
        memcpy(cover.p, bild, sizeof cover.p);
        if (!++zaehler) zaehler = 1;
        cover.nr = zaehler;
    } else cover.nr = 0;
    pthread_mutex_unlock(&cover.m);
}

int cover_setzen(const uint8_t *png, size_t n)
{
    static uint16_t neu[COVER * COVER];     /* nur der Netz-Thread ruft das auf */
    int r = n ? png_lesen(png, n, neu) : 0;
    cover_zeigen(n && !r ? neu : NULL);
    return r;
}
