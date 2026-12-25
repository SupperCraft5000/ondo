#include "decoder.h"
#include <stdlib.h>
#include <string.h>

static unsigned le16(const uint8_t *p) { return p[0] | p[1] << 8; }
static uint32_t le32(const uint8_t *p) { return le16(p) | (uint32_t)le16(p + 2) << 16; }

void decoder_frei(struct decoder *d)
{
    if (d->art == D_FLAC) flac_frei(&d->flac);
    free(d->aus);
    memset(d, 0, sizeof *d);
}

static int wav_kopf(struct decoder *d, const uint8_t *p, size_t n)
{
    size_t i = 12;
    if (n < 12 || memcmp(p, "RIFF", 4) || memcmp(p + 8, "WAVE", 4)) return -1;
    while (i + 8 <= n) {
        uint32_t len = le32(p + i + 4);
        if (!memcmp(p + i, "fmt ", 4)) {
            if (len < 16 || n - i - 8 < 16) return -1;
            d->kanaele = le16(p + i + 10);
            d->rate = le32(p + i + 12);
            d->bits = le16(p + i + 22);
            return 0;
        }
        if (len > n - i - 8) return -1;
        i += 8 + len;
    }
    return -1;
}

int decoder_kopf(struct decoder *d, const char *codec, size_t cn, const uint8_t *p, size_t n)
{
    decoder_frei(d);
    if (cn == 3 && !memcmp(codec, "pcm", 3)) {
        if (wav_kopf(d, p, n)) return -1;
        if ((d->bits != 16 && d->bits != 24 && d->bits != 32) || d->kanaele < 1 || d->kanaele > 2)
            return -1;
        d->art = D_PCM;
    } else if (cn == 4 && !memcmp(codec, "flac", 4)) {
        if (flac_kopf(&d->flac, p, n)) return -1;
        d->rate = d->flac.rate;
        d->bits = d->flac.bits;
        d->kanaele = d->flac.kanaele;
        d->art = D_FLAC;
    } else {
        return -1;
    }
    if (d->rate < 8000 || d->rate > 192000) { decoder_frei(d); return -1; }
    return 0;
}

void decoder_pcm16(struct decoder *d, unsigned rate, unsigned kanaele)
{
    decoder_frei(d);
    d->art = D_PCM;
    d->rate = rate;
    d->bits = 16;
    d->kanaele = kanaele;
}

static int platz(struct decoder *d, size_t frames)
{
    int16_t *neu;
    if (frames <= d->platz) return 0;
    if (!(neu = realloc(d->aus, frames * 4))) return -1;
    d->aus = neu;
    d->platz = frames;
    return 0;
}

static long pcm_daten(struct decoder *d, const uint8_t *p, size_t n)
{
    unsigned byte = d->bits == 16 ? 2 : 4;      /* Snapcast legt 24 Bit in 32-Bit-Worte */
    int schub = d->bits == 32 ? 16 : 8;
    size_t frames = n / (byte * d->kanaele), i;
    if (platz(d, frames)) return -1;
    if (byte == 2 && d->kanaele == 2) {
        memcpy(d->aus, p, frames * 4);          /* Zielgeraet ist little endian */
        return (long)frames;
    }
    for (i = 0; i < frames; i++) {
        unsigned k;
        int16_t v[2];
        for (k = 0; k < d->kanaele; k++, p += byte)
            v[k] = byte == 2 ? (int16_t)le16(p) : (int16_t)((int32_t)le32(p) >> schub);
        d->aus[2 * i] = v[0];
        d->aus[2 * i + 1] = d->kanaele == 2 ? v[1] : v[0];
    }
    return (long)frames;
}

static long flac_daten(struct decoder *d, const uint8_t *p, size_t n)
{
    size_t frames = 0;
    while (n) {
        unsigned s = 0, i;
        const int32_t *l = d->flac.kanal[0], *r = d->flac.kanal[d->kanaele - 1];
        int16_t *z;
        long v = flac_frame(&d->flac, p, n, &s);
        if (v < 0 || platz(d, frames + s)) return -1;
        z = d->aus + 2 * frames;
        if (d->bits >= 16) {
            int schub = (int)d->bits - 16;
            uint32_t puffer[128];       /* im Cache sammeln, am Stueck schreiben */
            unsigned j, k;
            for (i = 0; i < s; i += k) {
                k = s - i < 128 ? s - i : 128;
                for (j = 0; j < k; j++) puffer[j] = (uint16_t)(l[i + j] >> schub) | (uint32_t)(r[i + j] >> schub) << 16;
                memcpy(z + 2 * i, puffer, k * 4);
            }
        } else {
            int f = 1 << (16 - d->bits);
            for (i = 0; i < s; i++) { z[2 * i] = (int16_t)(l[i] * f); z[2 * i + 1] = (int16_t)(r[i] * f); }
        }
        frames += s;
        p += v;
        n -= (size_t)v;
    }
    return (long)frames;
}

long decoder_daten(struct decoder *d, const uint8_t *p, size_t n)
{
    return d->art == D_PCM ? pcm_daten(d, p, n) : d->art == D_FLAC ? flac_daten(d, p, n) : -1;
}
