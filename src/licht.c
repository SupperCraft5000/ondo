#include "licht.h"
#include <stdio.h>

int radio_bauart(void)
{
    static int nummer = -1;
    char z[128];
    unsigned r = 99;
    FILE *f;
    if (nummer >= 0) return nummer;
    if ((f = fopen("/proc/cpuinfo", "r"))) {
        while (fgets(z, sizeof z, f)) if (sscanf(z, "Revision : %x", &r) == 1) break;
        fclose(f);
    }
    return nummer = (int)r;
}

/* Zweierlogarithmus in Sechzehnteln */
static int log16(unsigned v)
{
    int n = 0;
    unsigned x = v;
    while (x > 1) { x >>= 1; n++; }
    return n * 16 + (int)((v - (1u << n)) * 16 / (1u << n));
}

int licht_umgebung(int wert, int bauart)
{
    /* Gemessen (Bauart 5): Taschenlampe 1, Zimmerlicht 50, dunkel 100000 */
    const int hell = log16(200), dunkel = log16(50000);
    int l;
    if (wert < 0) return 100;
    if (wert > 100000) wert = 100000;
    if (bauart >= 7) wert *= 18;            /* anderer Sensor: laut Logitech dunkel ab 5000 statt 90000, hier nicht nachgemessen */
    if (wert < 1) wert = 1;
    l = log16((unsigned)wert);
    return l <= hell ? 100 : l >= dunkel ? 0 : (dunkel - l) * 100 / (dunkel - hell);
}

int licht_ziel(int stufe, int umgebung)
{
    static const unsigned char wert[] = {0, 34, 48, 64, 82, 102, 126, 152, 182, 216, 255};
    int voll = wert[stufe], min;
    if (stufe < 2) return voll;
    min = wert[1] + (voll - wert[1]) / 6;
    return min + (voll - min) * umgebung / 100;
}

void licht_messwert(struct licht *l, int umgebung)
{
    if (l->mittel < 0) l->mittel = umgebung * 16;
    else {
        int d = umgebung * 16 - l->mittel;
        l->mittel += d / 4 ? d / 4 : d;
    }
}

int licht_takt(struct licht *l, int stufe, int automatik)
{
    int ziel = licht_ziel(stufe, automatik && l->mittel >= 0 ? l->mittel / 16 : 100), d = ziel - l->ist;
    if (l->ist < 0 || stufe != l->stufe) { l->stufe = stufe; l->laeuft = 0; return l->ist = ziel; }      /* Aufwecken, Standby, neu eingestellt: sofort */
    if (!l->laeuft && d < 5 && d > -5) return l->ist;                /* kleine Schwankungen */
    l->laeuft = d != 0;
    return l->ist += d > 4 ? 4 : d < -4 ? -4 : d;
}
