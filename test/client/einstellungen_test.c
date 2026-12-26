/* Einstellungen: speichern/laden, kaputte Datei. Klang: Frequenzgang und Uebersteuerung. */
#include "../../src/einstellungen.h"
#include "../../src/player.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int fehler;
#define PRUEFE(x) do { if (!(x)) { printf("FEHLER Zeile %d: %s\n", __LINE__, #x); fehler = 1; } } while (0)
#define PFAD "build/einst.txt"
#define N 960
static int spitze;
/* Pegel eines Sinus nach dem Player, eingeschwungen */
static double pegel(double hz, double amp, int laut, int bass, int hoehen, int kopfhoerer)
{
    static int16_t d[2 * 48000], a[2 * N];
    struct player p;
    double s = 0;
    int i, k;
    for (i = 0; i < 48000; i++) d[2 * i] = d[2 * i + 1] = (int16_t)lrint(amp * sin(2 * 3.14159265358979 * hz * i / 48000));
    player_neu(&p);
    player_grenzen(&p, 100, 50);
    player_kopfhoerer(&p, kopfhoerer);
    player_klang(&p, bass, hoehen);
    player_einstellen(&p, 1000, 0, laut, 0);
    player_format(&p, 48000);
    player_uhr(&p, 0);
    player_daten(&p, 0, d, 48000);
    spitze = 0;
    for (k = 0; k < 40; k++) {
        player_fuellen(&p, a, N, 1000000 + k * 20000LL);
        for (i = 0; k >= 20 && i < N; i++) { s += (double)a[2 * i + 1] * a[2 * i + 1]; if (abs(a[2 * i]) > spitze) spitze = abs(a[2 * i]); }
    }
    player_format(&p, 0);
    return sqrt(s / (20 * N));
}
static double db(double hz, int b, int h) { return 20 * log10(pegel(hz, 20000, 50, b, h, 0) / pegel(hz, 20000, 50, 0, 0, 0)); }
int main(void)
{
    struct einstellungen e, f;
    FILE *d;
    double r;
    remove(PFAD);
    PRUEFE(einst_laden(&e, PFAD) < 0 && e.laut_max == 40 && !strcmp(e.name, "Ondo"));
    strcpy(e.server, "192.168.1.1"); strcpy(e.name, "Küche = oben"); e.bass = -6; e.hoehen = 3; e.kh_max = 25; e.standby = 1; e.quelle = 1; e.laut = 33; e.sprache = 1; e.ansicht = 1;
    PRUEFE(!einst_setzen(&e, "sendspin", "192.168.1.2:8927") && !einst_setzen(&e, "sendspin", "") && !einst_setzen(&e, "sendspin", "ma.local"));
    PRUEFE(einst_setzen(&e, "sendspin", "a:b") && einst_setzen(&e, "sendspin", ":1") && einst_setzen(&e, "sendspin", "a:99999") && einst_setzen(&e, "sendspin", "a/b"));
    PRUEFE(!strcmp(e.zeitzone, "Berlin") && e.version_pruefen == 1);
    PRUEFE(!einst_setzen(&e, "zeitzone", "St. John's") && einst_setzen(&e, "zeitzone", "Mond") && !einst_setzen(&e, "version_pruefen", "0"));
    PRUEFE(!einst_setzen(&e, "taste6", "library://radio/5") && !einst_setzen(&e, "taste6_name", "Küche = 1") && einst_setzen(&e, "taste7", "") && einst_setzen(&e, "taste1", "radio"));
    memset(e.ma_schluessel, 'k', SCHLUESSEL_LAENGE - 1);        /* laengste Zeile */
    PRUEFE(!einst_sichern(&e, PFAD) && !einst_laden(&f, PFAD) && einst_gleich(&e, &f) && f.quelle == 1 && f.laut == 33 && f.sprache == 1 && f.ansicht == 1);
    e.bass = 2; PRUEFE(!einst_gleich(&e, &f) && !einst_sichern(&e, PFAD) && !einst_laden(&f, PFAD) && f.bass == 2);
    d = fopen(PFAD, "w"); fputs("laut_max=900\nbass=x\nkh_max=30\nname=a\"b\nunsinn\n=\nhelligkeit=", d); fclose(d);
    einst_laden(&f, PFAD);
    PRUEFE(f.laut_max == 40 && f.bass == 0 && f.kh_max == 30 && f.helligkeit == 7 && f.sprache == 0 && f.ansicht == 2 && !strcmp(f.name, "Ondo"));
    remove(PFAD);
    einst_vorgaben(&f); PRUEFE(!*f.ma_schluessel && !*f.taste[5] && f.laut_max == 40 && !strcmp(f.zeitzone, "Berlin"));

    printf("Bass +6: 50 Hz %.1f, 1 kHz %.1f, 10 kHz %.1f dB\n", db(50, 6, 0), db(1000, 6, 0), db(10000, 6, 0));
    printf("Hoehen -6: 50 Hz %.1f, 1 kHz %.1f, 10 kHz %.1f dB\n", db(50, 0, -6), db(1000, 0, -6), db(10000, 0, -6));
    PRUEFE(db(50, 6, 0) > 5 && db(50, 6, 0) < 6.3 && fabs(db(10000, 6, 0)) < 0.3);
    PRUEFE(db(10000, 0, 6) > 4 && db(10000, 0, 6) < 6.3 && fabs(db(50, 0, 6)) < 0.3);
    PRUEFE(db(50, -6, 0) < -5 && db(10000, 0, -6) < -4);
    PRUEFE(fabs(db(300, 6, 0) + db(300, -6, 0)) < 0.5 && fabs(db(4000, 0, 6) + db(4000, 0, -6)) < 0.5);
    r = pegel(40, 32767, 100, 6, 6, 0);
    PRUEFE(spitze < 32767 && fabs(r * sqrt(2) / spitze - 1) < 0.01);       /* nicht uebersteuert */
    PRUEFE(fabs(pegel(1000, 20000, 100, 0, 0, 1) / pegel(1000, 20000, 50, 0, 0, 0) - 1) < 0.001);    /* Grenze Kopfhoerer */
    puts(fehler ? "FEHLER" : "OK Einstellungen und Klang");
    return fehler;
}
