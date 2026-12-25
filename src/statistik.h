/* Aussetzer, Puffer und WLAN-Signal der letzten Stunde fuer die Webseite. Liegt nur im RAM. */
#ifndef STATISTIK_H
#define STATISTIK_H
#include <stdint.h>
#define STAT_MINUTEN 60

struct statistik {
    unsigned aussetzer;
    int64_t start_us;
    int puffer_ms, puffer_max_ms;       /* jetzt; max = Vorgabe des Servers, 0 = unbekannt */
    int abweichung_us, rssi;            /* rssi in dBm, 0 = kein WLAN */
    unsigned rate;                      /* Hz, 0 = kein Strom */
    struct { int8_t rssi; uint8_t aussetzer; int16_t puffer_ms; } verlauf[STAT_MINUTEN];    /* puffer_ms: kleinster Wert, -1 = keine Wiedergabe */
    int naechste, anzahl;
    /* intern */
    unsigned ereignisse, spruenge, gesehen;
    int64_t weg_us, gezaehlt_us, minute_us;
    int zu_spaet, getrennt, laeuft, min_ms;
};

struct messwert {
    int spielt, verbunden;
    unsigned luecken, spruenge, rate;   /* Zaehler des Players */
    int puffer_ms, puffer_max_ms, abweichung_us, rssi;
};

/* Mehrmals pro Sekunde aufrufen */
void stat_takt(struct statistik *s, const struct messwert *m, int64_t t);
/* Signal aus /proc/net/wireless in dBm, 0 = nicht verbunden */
int stat_rssi(const char *text, const char *karte);
#endif
