/* Albumbild vom Server. Threadsicher ueber cover.m. */
#ifndef COVER_H
#define COVER_H
#include <pthread.h>
#include <stddef.h>
#include <stdint.h>
#define COVER 140                   /* Breite und Hoehe in Punkten, so wird es bei Sendspin bestellt */
#define COVER_QUELLE 256            /* groessere Bilder werden abgelehnt */
struct cover {
    pthread_mutex_t m;
    unsigned nr;                    /* aendert sich mit jedem Bild; 0 = keins */
    uint16_t p[COVER * COVER];      /* RGB565 */
};
extern struct cover cover;
/* Dekodiert ein PNG und zeigt es ab jetzt; n = 0 oder unlesbar: kein Bild. -1 = unlesbar */
int cover_setzen(const uint8_t *png, size_t n);
/* Zeigt ein fertiges Bild, NULL = keins */
void cover_zeigen(const uint16_t *bild);
/* PNG ohne Interlace, hoechstens 8 Bit je Kanal, bis COVER_QUELLE Punkte je Seite; wird auf COVER x COVER
   eingepasst, Raender schwarz. 0 = ok */
int png_lesen(const uint8_t *d, size_t n, uint16_t *aus);
#endif
