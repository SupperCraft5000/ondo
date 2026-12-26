/* Deutung der Akkuwerte, Warnung und Ausschalten */
#include "../../src/akku.h"
#include <stdio.h>
static int fehler;
#define PRUEFE(x) do { if (!(x)) { printf("FEHLER Zeile %d: %s\n", __LINE__, #x); fehler = 1; } } while (0)
#define S 1000000LL
int main(void)
{
    struct akku a;
    struct akku_wache w = {0, 0};
    akku_deuten(&a, 1, 800, 2000); PRUEFE(a.art == AKKU_KEINER && !akku_schwach(&a, 100));      /* so meldet es ein Radio ohne Akku */
    akku_deuten(&a, -1, 5, 2000); PRUEFE(a.art == AKKU_KEINER);
    akku_deuten(&a, 0, 5, 2000); PRUEFE(a.art == AKKU_KEINER);
    akku_deuten(&a, 2, 1900, 2000); PRUEFE(a.art == AKKU_VOLL && a.prozent == 95);
    akku_deuten(&a, 2, 641, 2000); PRUEFE(a.art == AKKU_NETZ && a.prozent == 32 && !akku_schwach(&a, 50));      /* die ersten Sekunden am Netzteil */
    akku_deuten(&a, 8, 100, 2000); PRUEFE(a.art == AKKU_LAEDT && a.prozent == 5 && !akku_schwach(&a, 20));
    akku_deuten(&a, 24, 1000, 2000); PRUEFE(a.art == AKKU_LAEDT && a.prozent == 50);
    akku_deuten(&a, 3, 2100, 2000); PRUEFE(a.art == AKKU_BETRIEB && a.prozent == 100);
    akku_deuten(&a, 3, 5, 0); PRUEFE(a.prozent == 0);
    akku_deuten(&a, 3, 723, 2000); PRUEFE(a.art == AKKU_BETRIEB && a.prozent == 36 && !a.leer && !akku_schwach(&a, 20));
    PRUEFE(akku_takt(&w, &a, S) == AKKU_NICHTS);
    akku_deuten(&a, 3, 180, 2000); PRUEFE(akku_schwach(&a, 10));
    PRUEFE(akku_takt(&w, &a, 2 * S) == AKKU_HINWEIS && akku_takt(&w, &a, 3 * S) == AKKU_NICHTS && akku_takt(&w, &a, 303 * S) == AKKU_HINWEIS);
    akku_deuten(&a, 3, 0, 2000); PRUEFE(akku_takt(&w, &a, 9000 * S) == AKKU_HINWEIS && akku_takt(&w, &a, 9200 * S) == AKKU_NICHTS);    /* nie nur nach Prozenten aus */
    akku_deuten(&a, 35, 900, 2000); PRUEFE(a.leer && akku_schwach(&a, 10));
    PRUEFE(akku_takt(&w, &a, 10000 * S) == AKKU_NICHTS && akku_takt(&w, &a, 10119 * S) == AKKU_NICHTS);
    akku_deuten(&a, 8, 10, 2000); PRUEFE(akku_takt(&w, &a, 10120 * S) == AKKU_NICHTS);          /* Netzteil rettet */
    akku_deuten(&a, 35, 10, 2000); PRUEFE(akku_takt(&w, &a, 10121 * S) == AKKU_NICHTS && akku_takt(&w, &a, 10240 * S) == AKKU_NICHTS && akku_takt(&w, &a, 10241 * S) == AKKU_AUSSCHALTEN);
    puts(fehler ? "FEHLER" : "OK Akku");
    return fehler;
}
