/* Kleiner FLAC-Decoder fuer ganze Frames im Speicher, nur Ganzzahlen. Mono/Stereo bis 24 Bit. */
#ifndef FLAC_H
#define FLAC_H
#include <stddef.h>
#include <stdint.h>
struct flac {
    unsigned rate, kanaele, bits, max_block;
    int32_t *kanal[2];
};
/* Kopf ab "fLaC" mit STREAMINFO. 0 = ok */
int flac_kopf(struct flac *f, const uint8_t *d, size_t n);
void flac_frei(struct flac *f);
/* Dekodiert eine Frame nach f->kanal. Rueckgabe: verbrauchte Bytes, <0 bei Fehler. */
long flac_frame(struct flac *f, const uint8_t *d, size_t n, unsigned *samples);
#endif
