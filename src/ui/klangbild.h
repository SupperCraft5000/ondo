/* Klangbalken: Lautstaerke je Tonlage aus dem laufenden Ton */
#ifndef KLANGBILD_H
#define KLANGBILD_H
#include <stdint.h>
#define BALKEN 24
#define PROBE 512                   /* so viele Werte braucht eine Auswertung */
/* s: Ton mit etwa 12 kHz; h: je Balken 0..100, tiefe Toene zuerst */
void klangbild(const int16_t s[PROBE], uint8_t h[BALKEN]);
#endif
