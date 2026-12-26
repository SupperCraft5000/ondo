#include "player.h"
#include <stdlib.h>
#include <string.h>

#define SPRUNG_US 20000     /* ab hier neu ansetzen statt nachregeln */
#define TOLERANZ_US 150     /* ab hier nachregeln ... */
#define ZIEL_US 30          /* ... bis hierher */
#define AUSREISSER_US 500   /* die Positionsangabe des Geraets springt gelegentlich um Millisekunden */
#define RESERVE_US 2000000  /* so viel mehr als noetig wird hoechstens gepuffert */

void player_neu(struct player *p)
{
    memset(p, 0, sizeof *p);
    pthread_mutex_init(&p->m, NULL);
    pthread_cond_init(&p->neu, NULL);
    p->puffer_us = 1000000;
    p->laut_max = p->kh_max = 100;
}

static void kopf_weg(struct player *p)
{
    struct block *b = p->kopf;
    p->gepuffert -= b->frames - b->pos;
    p->kopf = b->naechster;
    if (!p->kopf) p->ende = NULL;
    free(b);
}

void player_format(struct player *p, unsigned rate)
{
    pthread_mutex_lock(&p->m);
    while (p->kopf) kopf_weg(p);
    p->rate = rate;
    p->synchron = 0;
    pthread_cond_broadcast(&p->neu);
    pthread_mutex_unlock(&p->m);
}

void player_leeren(struct player *p, int64_t ab)
{
    struct block *b, *vor = NULL;
    pthread_mutex_lock(&p->m);
    for (b = p->kopf; b && p->rate; vor = b, b = b->naechster) {
        int64_t f = ab == INT64_MIN ? 0 : (ab - b->ts) * p->rate / 1000000;
        if (f >= (int64_t)b->frames) continue;
        if (f > (int64_t)b->pos) {          /* vorderen Teil behalten */
            p->gepuffert -= b->frames - (unsigned)f;
            b->frames = (unsigned)f;
            vor = b;
            b = b->naechster;
        }
        if (vor) vor->naechster = NULL; else p->kopf = NULL;
        p->ende = vor;
        while (b) {
            struct block *n = b->naechster;
            p->gepuffert -= b->frames - b->pos;
            free(b);
            b = n;
        }
        break;
    }
    if (!p->kopf) p->synchron = 0;
    pthread_mutex_unlock(&p->m);
}

int64_t player_vorrat_us(struct player *p)
{
    int64_t v;
    pthread_mutex_lock(&p->m);
    v = p->rate ? (int64_t)(p->gepuffert * 1000000 / p->rate) : 0;
    pthread_mutex_unlock(&p->m);
    return v;
}

/* 10^(dB/20) - 1 in Q12 fuer -6..6 dB */
static const int16_t anhebung[] = {-2043, -1793, -1512, -1196, -842, -445, 0, 500, 1061, 1690, 2396, 3188, 4077};

int player_grenze(const struct player *p) { return p->kopfhoerer ? p->kh_max : p->laut_max; }

static void gain(struct player *p, int prozent, int stumm)
{
    int64_t v;
    int max = player_grenze(p), plus = p->bass > p->hoehen ? p->bass : p->hoehen;
    int32_t luft = plus > 0 ? 65536 * 4096LL / (4096 + anhebung[plus + 6]) : 65536;
    p->laut = prozent < 0 ? 0 : prozent > 100 ? 100 : prozent;
    p->stumm = stumm;
    v = p->laut > max ? max : p->laut;
    p->gain_soll = stumm ? 0 : (int32_t)(v * v * v * 65536 / 1000000);   /* gehoerrichtig: v^3 */
    if (p->gain_soll > luft) p->gain_soll = luft;       /* Platz fuer die Anhebung, sonst uebersteuert es */
}

/* wie player_laut, aber ohne Meldung an den Server */
void player_vom_server(struct player *p, int prozent, int stumm)
{
    pthread_mutex_lock(&p->m);
    gain(p, prozent, stumm);
    pthread_mutex_unlock(&p->m);
}
void player_laut(struct player *p, int prozent, int stumm)
{
    pthread_mutex_lock(&p->m);
    gain(p, prozent, stumm);
    p->melden = 1;
    pthread_mutex_unlock(&p->m);
}

void player_grenzen(struct player *p, int laut_max, int kh_max)
{
    pthread_mutex_lock(&p->m);
    p->laut_max = laut_max;
    p->kh_max = kh_max;
    gain(p, p->laut, p->stumm);
    pthread_mutex_unlock(&p->m);
}

void player_kopfhoerer(struct player *p, int eingesteckt)
{
    pthread_mutex_lock(&p->m);
    p->kopfhoerer = eingesteckt;
    gain(p, p->laut, p->stumm);
    pthread_mutex_unlock(&p->m);
}

void player_klang(struct player *p, int bass, int hoehen)
{
    pthread_mutex_lock(&p->m);
    p->bass = bass < -6 ? -6 : bass > 6 ? 6 : bass;
    p->hoehen = hoehen < -6 ? -6 : hoehen > 6 ? 6 : hoehen;
    gain(p, p->laut, p->stumm);
    pthread_mutex_unlock(&p->m);
}

void player_neustart(struct player *p)
{
    pthread_mutex_lock(&p->m);
    p->synchron = 0;
    pthread_mutex_unlock(&p->m);
}

void player_einstellen(struct player *p, int puffer_ms, int latenz_ms, int prozent, int stumm)
{
    pthread_mutex_lock(&p->m);
    p->puffer_us = ((int64_t)puffer_ms - latenz_ms) * 1000;
    gain(p, prozent, stumm);
    pthread_mutex_unlock(&p->m);
}

void player_uhr(struct player *p, int64_t diff_us)
{
    pthread_mutex_lock(&p->m);
    p->diff_us = diff_us;
    p->zeit_ok = 1;
    pthread_mutex_unlock(&p->m);
}

int player_daten(struct player *p, int64_t ts, const int16_t *stereo, unsigned frames)
{
    struct block *b;
    if (!frames) return 0;
    if (!(b = malloc(sizeof *b + frames * 4))) return -1;
    b->naechster = NULL;
    b->ts = ts;
    b->frames = frames;
    b->pos = 0;
    memcpy(b->pcm, stereo, frames * 4);
    pthread_mutex_lock(&p->m);
    if (p->ende) p->ende->naechster = b; else p->kopf = b;
    p->ende = b;
    p->gepuffert += frames;
    while (p->kopf != p->ende && p->rate &&
           (int64_t)(p->gepuffert * 1000000 / p->rate) > p->puffer_us + RESERVE_US)
        kopf_weg(p);
    pthread_cond_broadcast(&p->neu);
    pthread_mutex_unlock(&p->m);
    return 0;
}

/* Kopiert bis zu n Frames (aus darf NULL sein: verwerfen). */
static unsigned entnehmen(struct player *p, int16_t *aus, unsigned n)
{
    unsigned getan = 0;
    while (getan < n && p->kopf) {
        struct block *b = p->kopf;
        unsigned k = b->frames - b->pos;
        if (k > n - getan) k = n - getan;
        if (aus) memcpy(aus + 2 * getan, b->pcm + 2 * b->pos, k * 4);
        b->pos += k;
        p->gepuffert -= k;
        getan += k;
        if (b->pos == b->frames) kopf_weg(p);
    }
    return getan;
}

/* Eine Frame weglassen (+1) oder zusaetzlich einfuegen (-1), ueber die ganze Periode verblendet. */
static unsigned korrigiert(struct player *p, int16_t *aus, unsigned n, int richtung)
{
    int16_t vor[2], x[2];
    uint32_t w = 0, schritt = 65536 / (n - 1);
    unsigned i;
    if (richtung > 0) {
        if (entnehmen(p, vor, 1) < 1) return 0;
        for (i = 0; i < n; i++, w += schritt) {
            if (entnehmen(p, x, 1) < 1) return i;
            aus[2 * i] = (int16_t)(vor[0] + (((x[0] - vor[0]) * (int32_t)(w >> 2)) >> 14));
            aus[2 * i + 1] = (int16_t)(vor[1] + (((x[1] - vor[1]) * (int32_t)(w >> 2)) >> 14));
            vor[0] = x[0]; vor[1] = x[1];
        }
    } else {
        if (entnehmen(p, vor, 1) < 1) return 0;
        aus[0] = vor[0]; aus[1] = vor[1];
        for (i = 1, w = schritt; i < n; i++, w += schritt) {
            if (i < n - 1) { if (entnehmen(p, x, 1) < 1) return i; }
            else { x[0] = vor[0]; x[1] = vor[1]; }
            aus[2 * i] = (int16_t)(x[0] + (((vor[0] - x[0]) * (int32_t)(w >> 2)) >> 14));
            aus[2 * i + 1] = (int16_t)(x[1] + (((vor[1] - x[1]) * (int32_t)(w >> 2)) >> 14));
            vor[0] = x[0]; vor[1] = x[1];
        }
    }
    return n;
}

static void lautstaerke(struct player *p, int16_t *aus, unsigned n)
{
    int32_t g = p->gain_ist, d = (p->gain_soll - g) / (int32_t)n;
    unsigned i;
    if (g == 65536 && p->gain_soll == 65536) return;
    for (i = 0; i < n; i++, g += d) {
        int32_t q = g >> 2;         /* Q14, damit das Produkt in 32 Bit passt */
        aus[2 * i] = (int16_t)((aus[2 * i] * q) >> 14);
        aus[2 * i + 1] = (int16_t)((aus[2 * i + 1] * q) >> 14);
    }
    p->gain_ist = p->gain_soll;
}

/* Bass (200 Hz) und Hoehen (4 kHz) als Kuhschwanzfilter erster Ordnung */
static void klang(struct player *p, int16_t *aus, unsigned n)
{
    int32_t gb = anhebung[p->bass + 6], gh = anhebung[p->hoehen + 6];
    /* 2 pi f; beim Absenken verschoben, damit -x dB genau das Gegenstueck zu +x dB ist */
    int32_t wb = gb < 0 ? 1257 * 4096 / (4096 + gb) : 1257, wh = gh < 0 ? 25133 * (4096 + gh) / 4096 : 25133;
    int32_t ab = (int32_t)(32768LL * wb / (p->rate + wb)), ah = (int32_t)(32768LL * wh / (p->rate + wh));
    unsigned i, k;
    if (!gb && !gh) {
        memset(p->tief, 0, sizeof p->tief);
        memset(p->hoch, 0, sizeof p->hoch);
        return;
    }
    for (k = 0; k < 2; k++) {
        int32_t t = p->tief[k], h = p->hoch[k];
        for (i = k; i < 2 * n; i += 2) {
            int32_t x = aus[i] * 16384;
            int64_t y;
            t += (int32_t)(((int64_t)(x - t) * ab) >> 15);
            h += (int32_t)(((int64_t)(x - h) * ah) >> 15);
            y = (int64_t)x * 4096 + (1 << 25);
            if (gb) y += (int64_t)gb * t;
            if (gh) y += (int64_t)gh * (x - h);
            y >>= 26;
            aus[i] = (int16_t)(y > 32767 ? 32767 : y < -32768 ? -32768 : y);
        }
        p->tief[k] = t;
        p->hoch[k] = h;
    }
}

void player_probe(struct player *p, int16_t *aus, unsigned n)
{
    unsigned i, von;
    pthread_mutex_lock(&p->m);
    von = p->probe_n - 960 - n / 2;     /* was hier ankommt, ist erst etwa 80 ms spaeter zu hoeren */
    for (i = 0; i < n; i++) aus[i] = p->probe[(von + i) % 2048];
    pthread_mutex_unlock(&p->m);
}

void player_fuellen(struct player *p, int16_t *aus, unsigned n, int64_t t_us)
{
    unsigned stille = 0, getan;
    int richtung = 0;
    int64_t e;

    pthread_mutex_lock(&p->m);
    if (!p->kopf || !p->zeit_ok || !p->rate) {
        if (p->synchron) p->luecken++;
        p->synchron = 0;
        memset(aus, 0, n * 4);
        pthread_mutex_unlock(&p->m);
        return;
    }
    e = t_us + p->diff_us
        - (p->kopf->ts + (int64_t)p->kopf->pos * 1000000 / p->rate + p->puffer_us);

    p->weit = e > SPRUNG_US || e < -SPRUNG_US ? p->weit + 1 : 0;
    if (!p->synchron || p->weit >= 3) {
        if (p->synchron) p->spruenge++;
        p->synchron = 0;
        p->gain_ist = 0;            /* weich einblenden */
        if (e >= 0) {
            /* zu spaet: ganze Bloecke und den Rest verwerfen */
            while (p->kopf) {
                struct block *b = p->kopf;
                int64_t f = (t_us + p->diff_us - b->ts - p->puffer_us) * p->rate / 1000000;
                if (f < (int64_t)b->frames) {
                    if (f > (int64_t)b->pos) entnehmen(p, NULL, (unsigned)f - b->pos);
                    break;
                }
                kopf_weg(p);
            }
        } else {
            int64_t f = -e * p->rate / 1000000;
            stille = f < n ? (unsigned)f : n;
        }
        if (stille < n && p->kopf) p->synchron = 1;
        p->fehler_us = 0;
        p->regelt = p->weit = 0;
    } else {
        int64_t d = e - p->fehler_us;
        d = d > AUSREISSER_US ? AUSREISSER_US : d < -AUSREISSER_US ? -AUSREISSER_US : d;
        p->fehler_us += d / 16;
        if (p->fehler_us > TOLERANZ_US) p->regelt = 1;
        else if (p->fehler_us < -TOLERANZ_US) p->regelt = -1;
        else if (p->regelt * p->fehler_us < ZIEL_US) p->regelt = 0;
        richtung = p->regelt;
    }

    memset(aus, 0, stille * 4);
    if (richtung && n > 2) {
        getan = korrigiert(p, aus, n, richtung);
        p->fehler_us -= richtung * (int64_t)(1000000 / p->rate);
        p->korrekturen++;
    } else {
        getan = stille + entnehmen(p, aus + 2 * stille, n - stille);
    }
    if (getan < n) {
        memset(aus + 2 * getan, 0, (n - getan) * 4);
        if (p->synchron) p->luecken++;
        p->synchron = 0;
    }
    {
        unsigned i;
        for (i = 0; i + 3 < n; i += 4)
            p->probe[p->probe_n++ % 2048] = (int16_t)((aus[2 * i] + aus[2 * i + 1] + aus[2 * i + 4] + aus[2 * i + 5]) >> 2);
    }
    if (stille < n) lautstaerke(p, aus + 2 * stille, n - stille);
    klang(p, aus, n);
    pthread_mutex_unlock(&p->m);
}
