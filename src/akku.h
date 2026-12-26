/* Akku des Radios (Zubehoer). Der Stromsparbaustein msp430 misst ihn, hier wird nur gedeutet. */
#ifndef AKKU_H
#define AKKU_H
#include <stdint.h>
enum { AKKU_KEINER, AKKU_BETRIEB, AKKU_LAEDT, AKKU_VOLL, AKKU_NETZ };       /* ab LAEDT am Netzteil; NETZ: laedt gerade nicht, ist aber nicht voll */
#define AKKU_WARNUNG 10             /* Prozent */
#define AKKU_UPDATE 20              /* darunter kein Update ohne Netzteil */
#define AKKU_AUS_US 120000000LL     /* so lange nach "leer" schaltet sich das Radio aus */
struct akku { int art, prozent, leer; };    /* leer: der Baustein meldet, dass die Spannung gleich nicht mehr reicht */
/* zustand, ladung und kapazitaet wie aus charger_state, battery_charge und battery_capacity */
void akku_deuten(struct akku *a, int zustand, int ladung, int kapazitaet);
int akku_schwach(const struct akku *a, int prozent);
struct akku_wache { int64_t leer_seit, hinweis_t; };
enum { AKKU_NICHTS, AKKU_HINWEIS, AKKU_AUSSCHALTEN };
/* Regelmaessig aufrufen, t > 0 */
int akku_takt(struct akku_wache *w, const struct akku *a, int64_t t);
#endif
