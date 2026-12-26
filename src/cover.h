/* Albumbild vom Server. Threadsicher ueber cover.m. */
#ifndef COVER_H
#define COVER_H
#include <pthread.h>
#include <stddef.h>
#include <stdint.h>
#define COVER 140                   /* Breite und Hoehe in Punkten, so wird es beim Server bestellt */
struct cover {
    pthread_mutex_t m;
    unsigned nr;                    /* aendert sich mit jedem Bild; 0 = keins */
    uint16_t p[COVER * COVER];      /* RGB565 */
};
extern struct cover cover;
/* Dekodiert ein PNG und zeigt es ab jetzt; n = 0 oder unlesbar: kein Bild. -1 = unlesbar */
int cover_setzen(const uint8_t *png, size_t n);
/* PNG ohne Interlace mit genau COVER x COVER Punkten, hoechstens 8 Bit je Kanal. 0 = ok */
int png_lesen(const uint8_t *d, size_t n, uint16_t *aus);
#endif
