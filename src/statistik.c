#include "statistik.h"
#include <stdio.h>
#include <string.h>

/* Eine Pause des Stroms sieht fuer den Player fast wie ein Aussetzer aus. Gezaehlt wird deshalb nur, wenn die
   Luecke kurz war, der Ton zu spaet kam oder die Verbindung weg war (Regeln wie im Snapclient fuer den ESP32). */
#define KURZ_US 1000000LL
#define SPAET_US 10000000LL
#define GETRENNT_US 60000000LL
#define ZUSAMMEN_US 2000000LL           /* so dicht aufeinander ist es derselbe Aussetzer */
#define MINUTE_US 60000000LL

static void zaehlen(struct statistik *s, const struct messwert *m, int64_t t)
{
    unsigned e = m->luecken + m->spruenge;
    int64_t dauer;
    if (e != s->ereignisse) {
        if (!s->weg_us) { s->weg_us = t; s->zu_spaet = s->getrennt = 0; }
        if (m->spruenge != s->spruenge) s->zu_spaet = 1;
        s->ereignisse = e;
        s->spruenge = m->spruenge;
    }
    if (!s->weg_us) return;
    if (!m->verbunden) s->getrennt = 1;
    if (!m->spielt) return;
    dauer = t - s->weg_us;
    if (dauer < KURZ_US || (s->zu_spaet && dauer < SPAET_US) || (s->getrennt && dauer < GETRENNT_US)) {
        if (!s->gezaehlt_us || s->weg_us - s->gezaehlt_us > ZUSAMMEN_US) s->aussetzer++;
        s->gezaehlt_us = t;
    }
    s->weg_us = 0;
}

void stat_takt(struct statistik *s, const struct messwert *m, int64_t t)
{
    if (!s->laeuft) {
        s->laeuft = 1;
        s->start_us = s->minute_us = t;
        s->ereignisse = m->luecken + m->spruenge;
        s->spruenge = m->spruenge;
        s->min_ms = -1;
    }
    zaehlen(s, m, t);
    s->puffer_ms = m->spielt ? m->puffer_ms : 0;
    s->puffer_max_ms = m->puffer_max_ms;
    s->abweichung_us = m->spielt ? m->abweichung_us : 0;
    s->rssi = m->rssi;
    s->rate = m->rate;
    if (m->spielt && (s->min_ms < 0 || m->puffer_ms < s->min_ms)) s->min_ms = m->puffer_ms;
    if (t - s->minute_us >= MINUTE_US) {
        unsigned n = s->aussetzer - s->gesehen;
        s->verlauf[s->naechste].rssi = (int8_t)(m->rssi < -127 ? -127 : m->rssi);
        s->verlauf[s->naechste].aussetzer = (uint8_t)(n > 255 ? 255 : n);
        s->verlauf[s->naechste].puffer_ms = (int16_t)(s->min_ms > 32767 ? 32767 : s->min_ms);
        s->naechste = (s->naechste + 1) % STAT_MINUTEN;
        if (s->anzahl < STAT_MINUTEN) s->anzahl++;
        s->gesehen = s->aussetzer;
        s->min_ms = -1;
        s->minute_us = t;
    }
}

int stat_rssi(const char *text, const char *karte)
{
    const char *z = text;
    size_t l = strlen(karte);
    int guete, pegel;
    while (z) {
        z += strspn(z, " \n");
        if (!strncmp(z, karte, l) && z[l] == ':') {
            if (sscanf(z + l + 1, "%*x %d%*[. ] %d", &guete, &pegel) != 2) return 0;
            if (pegel > 0) pegel -= 256;            /* der Treiber liefert ein Byte */
            /* Ohne Verbindung meldet er die Guete 255 und den Rauschwert */
            return guete == 255 || pegel >= 0 || pegel < -120 ? 0 : pegel;
        }
        z = strchr(z, '\n');
    }
    return 0;
}
