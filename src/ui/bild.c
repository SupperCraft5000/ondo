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
