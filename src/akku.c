#include "akku.h"

void akku_deuten(struct akku *a, int zustand, int ladung, int kapazitaet)
{
    int p = kapazitaet > 0 && ladung > 0 ? (int)((int64_t)ladung * 100 / kapazitaet) : 0;
    a->prozent = p > 100 ? 100 : p;
    a->leer = 0;
    /* 1 = keiner, 2 = am Netz, laedt nicht: fertig oder eben erst eingesteckt, 3 = entlaedt, 3 + 32 = entlaedt und gleich leer, 8 = laedt, 8 + 16 = Laden pausiert */
    if (zustand == 2) { a->art = a->prozent >= 95 ? AKKU_VOLL : AKKU_NETZ; }
    else if (zustand == 3 || zustand == 35) { a->art = AKKU_BETRIEB; a->leer = zustand == 35; }
    else if (zustand > 0 && zustand & 8) a->art = AKKU_LAEDT;
    else { a->art = AKKU_KEINER; a->prozent = 0; }
}

int akku_schwach(const struct akku *a, int prozent)
{
    return a->art == AKKU_BETRIEB && (a->leer || a->prozent < prozent);
}

/* Ausgeschaltet wird nur nach der Spannung: Die Prozente sind gezaehlt und nach dem Einsetzen des Akkus erst geschaetzt. */
int akku_takt(struct akku_wache *w, const struct akku *a, int64_t t)
{
    if (!a->leer) w->leer_seit = 0;
    else if (!w->leer_seit) w->leer_seit = t;
    else if (t - w->leer_seit >= AKKU_AUS_US) return AKKU_AUSSCHALTEN;
    if (!akku_schwach(a, AKKU_WARNUNG)) { w->hinweis_t = 0; return AKKU_NICHTS; }
    if (a->leer || t < w->hinweis_t) return AKKU_NICHTS;    /* leer hat eine eigene Seite */
    w->hinweis_t = t + 300000000;
    return AKKU_HINWEIS;
}
