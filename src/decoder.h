#ifndef DECODER_H
#define DECODER_H
#include "flac.h"
struct decoder {
    enum { D_KEINER, D_PCM, D_FLAC } art;
    unsigned rate, bits, kanaele;
    struct flac flac;
    int16_t *aus;               /* Stereo, 16 Bit */
    size_t platz;               /* Frames */
};
void decoder_frei(struct decoder *d);
/* codec ist nicht nullterminiert. 0 = ok */
int decoder_kopf(struct decoder *d, const char *codec, size_t cn, const uint8_t *p, size_t n);
/* PCM ohne Kopf, 16 Bit */
void decoder_pcm16(struct decoder *d, unsigned rate, unsigned kanaele);
/* Rueckgabe: Frames in d->aus, <0 bei Fehler */
long decoder_daten(struct decoder *d, const uint8_t *p, size_t n);
#endif
