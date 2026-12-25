#ifndef SCHRIFT_H
#define SCHRIFT_H
#include <stdint.h>
struct zeichen { uint16_t code; int8_t x; uint8_t y, b, h, vor; uint32_t pos; };
struct schrift {
    uint8_t auf, hoehe;                 /* Oberlaenge bis Grundlinie, Zeilenhoehe */
    uint16_t anzahl;
    const struct zeichen *zeichen;      /* nach code sortiert */
    const uint8_t *punkte;              /* 4 Bit Deckung je Punkt, Zeilen auf Bytes gerundet */
};
extern const struct schrift schrift_klein, schrift_menue, schrift_titel, schrift_uhr;
#endif
