/* Zeichenflaeche 320 x 240, RGB565 */
#ifndef BILD_H
#define BILD_H
#include "schrift.h"
#define BILD_B 320
#define BILD_H_ 240
#define FARBE(r, g, b) ((uint16_t)(((r) >> 3) << 11 | ((g) >> 2) << 5 | (b) >> 3))
struct bild { uint16_t p[BILD_H_][BILD_B]; };
void bild_flaeche(struct bild *b, int x, int y, int w, int h, uint16_t farbe);
/* wie flaeche, mit abgerundeten, geglaetteten Ecken */
void bild_rund(struct bild *b, int x, int y, int w, int h, int r, uint16_t farbe);
/* Logo: Ring mit Welle um den Mittelpunkt, r = Radius des Rings (Strichmitte) */
void bild_logo(struct bild *b, int mx, int my, int r, uint16_t ring, uint16_t welle);
/* Ganze Flaeche, von oben nach unten ueberblendet */
void bild_verlauf(struct bild *b, uint16_t oben, uint16_t unten);
/* Ring von links unten im Uhrzeigersinn nach rechts unten (280 Grad), davon prozent in der ersten Farbe */
void bild_bogen(struct bild *b, int mx, int my, int r, int dicke, int prozent, uint16_t voll, uint16_t leer);
/* Fertiges Bild aus n x n Punkten */
void bild_kopie(struct bild *b, int x, int y, int n, const uint16_t *p);
int text_breite(const struct schrift *s, const char *utf8);
/* y = Oberkante der Zeile. Zu langer Text endet mit Auslassungspunkten (max <= 0: unbegrenzt). */
void bild_text(struct bild *b, const struct schrift *s, int x, int y, int max, uint16_t farbe, const char *utf8);
#endif
