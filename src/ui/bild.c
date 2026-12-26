#include "bild.h"
#include <stddef.h>

static uint16_t mischen(uint16_t u, uint16_t o, unsigned a)     /* a: 0..15 */
{
    /* Gruen und Rot/Blau getrennt, je mit Platz fuer 5 Bit Nachkomma */
    uint32_t x = (u | (uint32_t)u << 16) & 0x07e0f81f, y = (o | (uint32_t)o << 16) & 0x07e0f81f;
    a = (a * 32 + 8) / 15;
    x = ((x * (32 - a) + y * a) >> 5) & 0x07e0f81f;
    return (uint16_t)(x | x >> 16);
}

static void punkt(struct bild *b, int x, int y, uint16_t f, unsigned a)
{
    if (x < 0 || y < 0 || x >= BILD_B || y >= BILD_H_ || !a) return;
    b->p[y][x] = a >= 15 ? f : mischen(b->p[y][x], f, a);
}

void bild_flaeche(struct bild *b, int x, int y, int w, int h, uint16_t f)
{
    int i, j;
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (w > BILD_B - x) w = BILD_B - x;
    if (h > BILD_H_ - y) h = BILD_H_ - y;
    for (j = 0; j < h; j++) for (i = 0; i < w; i++) b->p[y + j][x + i] = f;
}

void bild_rund(struct bild *b, int x, int y, int w, int h, int r, uint16_t f)
{
    int i, j;
    if (r * 2 > h) r = h / 2;
    if (r * 2 > w) r = w / 2;
    bild_flaeche(b, x, y + r, w, h - 2 * r, f);
    bild_flaeche(b, x + r, y, w - 2 * r, r, f);
    bild_flaeche(b, x + r, y + h - r, w - 2 * r, r, f);
    for (j = 0; j < r; j++) for (i = 0; i < r; i++) {
        int k, a = 0;                   /* 16 Unterpunkte zaehlen */
        for (k = 0; k < 16; k++) {
            int dx = 8 * (r - i) - 2 * (k & 3) - 1, dy = 8 * (r - j) - 2 * (k >> 2) - 1;
            a += dx * dx + dy * dy <= 64 * r * r;
        }
        if (a > 15) a = 15;
        punkt(b, x + i, y + j, f, (unsigned)a);
        punkt(b, x + w - 1 - i, y + j, f, (unsigned)a);
        punkt(b, x + i, y + h - 1 - j, f, (unsigned)a);
        punkt(b, x + w - 1 - i, y + h - 1 - j, f, (unsigned)a);
    }
}

/* Gezeichnet auf einem Raster mit r = 48. Die Welle besteht aus zwei Parabeln, der Strich aus dicht gesetzten Kreisen. */
void bild_logo(struct bild *b, int mx, int my, int r, uint16_t ring, uint16_t welle)
{
    int aussen = r * 8 * 52 / 48, innen = r * 8 * 44 / 48, strich = r * 8 * 9 / 96, rand = r + r / 10 + 1, i, j, k, q;
    int wx[61], wy[61];
    for (q = 0; q < 61; q++) {
        int x = q - 30, a = x < 0 ? -x : x, y = 2 * a * (30 - a);      /* y in 1/25 */
        wx[q] = x * r * 8 / 48;
        wy[q] = (x < 0 ? -y : y) * r * 8 / (48 * 25);
    }
    for (j = -rand; j < rand; j++) for (i = -rand; i < rand; i++) {
        int im_ring = 0, in_welle = 0;
        for (k = 0; k < 16; k++) {                                      /* 16 Unterpunkte, Einheit 1/8 Punkt */
            int x = 8 * i + 2 * (k & 3) + 1, y = 8 * j + 2 * (k >> 2) + 1, d = x * x + y * y;
            if (d <= aussen * aussen && d >= innen * innen) { im_ring++; continue; }
            if (y > r * 5 || y < -r * 5 || d > innen * innen) continue;
            for (q = 0; q < 61; q++) {
                int dx = x - wx[q], dy = y - wy[q];
                if (dx > strich || dx < -strich) continue;
                if (dx * dx + dy * dy <= strich * strich) { in_welle++; break; }
            }
        }
        punkt(b, mx + i, my + j, ring, (unsigned)im_ring);
        punkt(b, mx + i, my + j, welle, (unsigned)in_welle);
    }
}

void bild_verlauf(struct bild *b, uint16_t oben, uint16_t unten)
{
    static const uint8_t raster[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};    /* gegen sichtbare Stufen */
    int x, y;
    for (y = 0; y < BILD_H_; y++) {
        int g = BILD_H_ - 1 - y, n = BILD_H_ - 1;
        int r = ((oben >> 11) * g + (unten >> 11) * y) * 16 / n, gr = ((oben >> 5 & 63) * g + (unten >> 5 & 63) * y) * 16 / n,
            bl = ((oben & 31) * g + (unten & 31) * y) * 16 / n;
        uint16_t f[4];
        for (x = 0; x < 4; x++) {
            int d = raster[y & 3][x];
            f[x] = (uint16_t)((r + d) >> 4 << 11 | (gr + d) >> 4 << 5 | (bl + d) >> 4);
        }
        for (x = 0; x < BILD_B; x++) b->p[y][x] = f[x & 3];
    }
}

/* Winkel im Uhrzeigersinn ab oben in 1/16 Grad, -2880..2880; Fehler unter 0,3 Grad */
static int winkel(int x, int y)
{
    int ax = x < 0 ? -x : x, ay = y < 0 ? -y : y, k = ax < ay ? ax : ay, g = ax < ay ? ay : ax, z, w;
    if (!g) return 0;
    z = k * 1024 / g;
    w = (720 * z + z * (1024 - z) / 1024 * 251) / 1024;
    if (ax > ay) w = 1440 - w;
    if (y > 0) w = 2880 - w;
    return x < 0 ? -w : w;
}

void bild_bogen(struct bild *b, int mx, int my, int r, int dicke, int prozent, uint16_t voll, uint16_t leer)
{
    int i, j, k, aussen = 64 * r * r, innen = 64 * (r - dicke) * (r - dicke), ende = -2240 + 4480 * prozent / 100;
    for (j = -r; j < r; j++) for (i = -r; i < r; i++) {
        int d = 4 * ((2 * i + 1) * (2 * i + 1) + (2 * j + 1) * (2 * j + 1)) * 4, a = 0, w, n;
        if (d > aussen + 200 * r || d < innen - 200 * r) continue;
        for (k = 0; k < 16; k++) {
            int x = 8 * i + 2 * (k & 3) + 1, y = 8 * j + 2 * (k >> 2) + 1;
            d = x * x + y * y;
            a += d <= aussen && d >= innen;
        }
        w = winkel(2 * i + 1, 2 * j + 1);
        n = (2240 - (w < 0 ? -w : w)) * r / 57 + 8;     /* Rest bis zum Ende des Bogens in 1/16 Punkt, geglaettet */
        if (n <= 0 || !a) continue;
        punkt(b, mx + i, my + j, leer, (unsigned)(a * (n > 16 ? 16 : n) / 16));
        n = (ende - w) * r / 57 + 8;
        if (prozent > 0 && n > 0) punkt(b, mx + i, my + j, voll, (unsigned)(a * (n > 16 ? 16 : n) / 16));
    }
}

void bild_kopie(struct bild *b, int x, int y, int n, const uint16_t *p)
{
    int i, j;
    for (j = 0; j < n; j++) for (i = 0; i < n; i++)
        if (x + i >= 0 && x + i < BILD_B && y + j >= 0 && y + j < BILD_H_) b->p[y + j][x + i] = p[j * n + i];
}

static unsigned utf8(const char **t)
{
    const unsigned char *p = (const unsigned char *)*t;
    unsigned c = *p++;
    int n = c >= 0xf0 ? 3 : c >= 0xe0 ? 2 : c >= 0xc0 ? 1 : 0;
    if (n) c &= 0x3fu >> n;
    while (n-- && (*p & 0xc0) == 0x80) c = c << 6 | (*p++ & 0x3f);
    *t = (const char *)p;
    return c;
}

static const struct zeichen *suche(const struct schrift *s, unsigned c)
{
    int a = 0, e = s->anzahl - 1;
    while (a <= e) {
        int m = (a + e) / 2;
        if (s->zeichen[m].code == c) return &s->zeichen[m];
        if (s->zeichen[m].code < c) a = m + 1; else e = m - 1;
    }
    return NULL;
}

static const struct zeichen *finde(const struct schrift *s, unsigned c)
{
    const struct zeichen *z = suche(s, c);
    if (!z) z = suche(s, '?');
    return z ? z : &s->zeichen[0];
}

int text_breite(const struct schrift *s, const char *t)
{
    int w = 0;
    while (*t) w += finde(s, utf8(&t))->vor;
    return w;
}

void bild_text(struct bild *b, const struct schrift *s, int x, int y, int max, uint16_t f, const char *t)
{
    const struct zeichen *punkte = suche(s, 0x2026);
    int kuerzen = max > 0 && text_breite(s, t) > max, rest = max - (punkte ? punkte->vor : 0);
    while (*t) {
        const struct zeichen *z = finde(s, utf8(&t));
        const uint8_t *q;
        int i, j, schluss = 0;
        if (kuerzen && z->vor > rest) {
            if (!punkte) return;
            z = punkte;
            schluss = 1;
        }
        rest -= z->vor;
        q = s->punkte + z->pos;
        for (j = 0; j < z->h; j++, q += (z->b + 1) / 2)
            for (i = 0; i < z->b; i++)
                punkt(b, x + z->x + i, y + z->y + j, f, i & 1 ? q[i / 2] & 15 : q[i / 2] >> 4);
        x += z->vor;
        if (schluss) return;
    }
}
