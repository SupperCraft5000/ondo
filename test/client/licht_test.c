/* Automatische Helligkeit: Messwerte, Grenzen, sanfter Uebergang */
#include "../../src/licht.h"
#include <stdio.h>
static int fehler;
#define PRUEFE(x) do { if (!(x)) { printf("FEHLER Zeile %d: %s\n", __LINE__, #x); fehler = 1; } } while (0)
int main(void)
{
    struct licht l = {-1, -1, -1, 0};
    int i, alt = 100, v, s;
    PRUEFE(licht_umgebung(0, 5) == 100 && licht_umgebung(50, 5) == 100 && licht_umgebung(-1, 5) == 100);
    PRUEFE(licht_umgebung(262, 5) > 90 && licht_umgebung(100000, 5) == 0 && licht_umgebung(2147483647, 5) == 0);
    PRUEFE(licht_umgebung(5000, 7) == 0 && licht_umgebung(5000, 5) > 30 && licht_umgebung(2147483647, 8) == 0);
    for (i = 0; i <= 100000; i++) { v = licht_umgebung(i, 5); PRUEFE(v >= 0 && v <= alt); alt = v; }     /* dunkler wird nie heller */
    PRUEFE(licht_ziel(0, 0) == 0 && licht_ziel(1, 0) == 34 && licht_ziel(10, 100) == 255 && licht_ziel(7, 100) == 152);
    for (s = 2; s <= 10; s++) PRUEFE(licht_ziel(s, 0) >= 34 && licht_ziel(s, 0) < licht_ziel(s, 100) && licht_ziel(s, 0) >= licht_ziel(s - 1, 0));
    PRUEFE(licht_takt(&l, 7, 1) == 152);                       /* noch nichts gemessen: volle Helligkeit */
    licht_messwert(&l, 100); PRUEFE(licht_takt(&l, 7, 1) == 152);
    licht_messwert(&l, 90); PRUEFE(licht_takt(&l, 7, 1) == 152);    /* kleine Schwankung */
    for (i = 0; i < 30; i++) {                                    /* Licht aus */
        licht_messwert(&l, 0);
        for (s = 0; s < 10; s++) { alt = l.ist; v = licht_takt(&l, 7, 1); PRUEFE(v <= alt && alt - v <= 4); }
        if (i == 0) PRUEFE(v > 100);
    }
    PRUEFE(l.ist - licht_ziel(7, 0) < 5);
    PRUEFE(licht_takt(&l, 1, 1) == 34 && licht_takt(&l, 7, 1) == licht_ziel(7, 0) && licht_takt(&l, 0, 1) == 0);
    licht_takt(&l, 7, 1);
    for (i = 0; i < 100; i++) v = licht_takt(&l, 7, 0);
    PRUEFE(v == 152);                                             /* abgeschaltet: wieder wie eingestellt */
    puts(fehler ? "FEHLER" : "OK Licht");
    return fehler;
}
