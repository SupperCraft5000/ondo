/* Was als Aussetzer zaehlt, Verlauf ueber mehr als eine Stunde, Signal aus /proc/net/wireless */
#include "../../src/statistik.h"
#include <stdio.h>
#include <string.h>
static int fehler;
#define PRUEFE(x) do { if (!(x)) { printf("FEHLER Zeile %d: %s\n", __LINE__, #x); fehler = 1; } } while (0)
static struct statistik s;
static struct messwert m;
static int64_t t;
static void lauf(int ms) { int64_t ende = t + ms * 1000LL; while (t < ende) { t += 200000; stat_takt(&s, &m, t); } }
/* Wiedergabe setzt so lange aus */
static void luecke(int ms, int spaet, int getrennt)
{
    m.spielt = 0; m.luecken++; if (getrennt) m.verbunden = 0;
    lauf(ms / 2 / 200 * 200); if (spaet) m.spruenge++;
    lauf(ms - ms / 2 / 200 * 200); m.spielt = m.verbunden = 1; lauf(5000);
}
int main(void)
{
    static const char kopf[] = "Inter-| sta-|   Quality        |   Discarded packets               | Missed | WE\n"
                               " face | tus | link level noise |  nwid  crypt   frag  retry   misc | beacon | 22\n";
    char z[512];
    int i;
    m.luecken = 7; m.verbunden = 1; m.spruenge = 2; t = 5000000;
    lauf(1000); PRUEFE(s.aussetzer == 0);                       /* Stand von vorher zaehlt nicht */
    m.spielt = 1; m.puffer_ms = 900; m.puffer_max_ms = 1000; m.rate = 48000; lauf(3000);
    luecke(600, 0, 0); PRUEFE(s.aussetzer == 1);                /* kurz */
    luecke(4000, 0, 0); PRUEFE(s.aussetzer == 1);               /* Pause */
    luecke(4000, 1, 0); PRUEFE(s.aussetzer == 2);               /* Ton kam zu spaet */
    luecke(30000, 1, 0); PRUEFE(s.aussetzer == 2);
    luecke(20000, 0, 1); PRUEFE(s.aussetzer == 3);              /* Verbindung weg */
    luecke(90000, 0, 1); PRUEFE(s.aussetzer == 3);              /* Server lange aus */
    m.spruenge++; lauf(200); PRUEFE(s.aussetzer == 4);          /* zwischen zwei Abfragen schon wieder da */
    m.spruenge++; lauf(200); m.luecken++; lauf(200); PRUEFE(s.aussetzer == 4);     /* gehoert noch dazu */
    lauf(5000); m.luecken++; lauf(200); PRUEFE(s.aussetzer == 5);
    /* Verlauf: kleinster Puffer je Minute, aelteste zuerst weg */
    lauf(60000); m.puffer_ms = 300; lauf(200); m.puffer_ms = 900; m.rssi = -61; lauf(60000);
    i = (s.naechste + STAT_MINUTEN - 1) % STAT_MINUTEN;
    PRUEFE(s.verlauf[i].puffer_ms == 300 && s.verlauf[i].rssi == -61 && s.verlauf[i].aussetzer == 0);
    m.spielt = 0; lauf(121000); i = (s.naechste + STAT_MINUTEN - 1) % STAT_MINUTEN;
    PRUEFE(s.verlauf[i].puffer_ms == -1 && s.puffer_ms == 0);
    PRUEFE(s.anzahl > 5 && s.anzahl < 12);
    { unsigned n = 0; for (i = 0; i < s.anzahl; i++) n += s.verlauf[i].aussetzer; PRUEFE(n == 5); }
    lauf(70 * 60000); PRUEFE(s.anzahl == STAT_MINUTEN && s.naechste < STAT_MINUTEN);
    /* so liefert es das Radio ohne WLAN-Verbindung */
    snprintf(z, sizeof z, "%s  eth1: 0001  255   160   160        0      0      0      0      0        0\n", kopf);
    PRUEFE(stat_rssi(z, "eth1") == 0);
    snprintf(z, sizeof z, "%s  eth1: 0001   40   195   161        0\n", kopf); PRUEFE(stat_rssi(z, "eth1") == -61 && !stat_rssi(z, "eth0"));
    snprintf(z, sizeof z, "%s  eth1: 0000   54.  -56.  -95.       0\n", kopf); PRUEFE(stat_rssi(z, "eth1") == -56);
    PRUEFE(!stat_rssi("", "eth1") && !stat_rssi(kopf, "eth1") && !stat_rssi("eth1:", "eth1"));
    puts(fehler ? "FEHLER" : "OK Statistik");
    return fehler;
}
