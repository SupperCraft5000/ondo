/* Bedient die Oberflaeche wie am Geraet, prueft das Verhalten und speichert die Seiten als PPM. */
#include "../../src/ui/oberflaeche.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static struct oberflaeche u;
static struct bild b;
static int a_letzte = -1, a_wert, fehler;
static int64_t t;
static char wlan_name[33], wlan_pw[64];
static void tun(void *x, enum aktion a, int w)
{
    (void)x; a_letzte = a; a_wert = w;
    if (a == A_WLAN_WAEHLEN) { strcpy(wlan_name, u.ssid); strcpy(wlan_pw, u.text); }
}
static void taste(enum ereignis e) { ui_ereignis(&u, e, t); }
static void warte(int s) { t += s * 1000000LL; ui_takt(&u, t); }
#define PRUEFE(x) do { if (!(x)) { printf("FEHLER Zeile %d: %s\n", __LINE__, #x); fehler = 1; } } while (0)
static void foto(const char *name)
{
    char p[64];
    FILE *f;
    int x, y;
    ui_zeichnen(&u, &b);
    snprintf(p, sizeof p, "build/ui_%s.ppm", name);
    f = fopen(p, "wb");
    fprintf(f, "P6 %d %d 255\n", BILD_B, BILD_H_);
    for (y = 0; y < BILD_H_; y++) for (x = 0; x < BILD_B; x++) {
        unsigned c = b.p[y][x];
        fputc((c >> 11) * 255 / 31, f); fputc((c >> 5 & 63) * 255 / 63, f); fputc((c & 31) * 255 / 31, f);
    }
    fclose(f);
}
static void toene(int hz, int staerke, uint8_t *h)     /* Dreieckswelle bei 12 kHz */
{
    static int16_t s[PROBE];
    int i;
    for (i = 0; i < PROBE; i++) { int p = i * hz * 4 / 12 % 4000; s[i] = (int16_t)((p < 2000 ? p - 1000 : 3000 - p) * staerke / 1000); }
    klangbild(s, h);
}
static int hoechster(const uint8_t *h) { int i, k = 0; for (i = 1; i < BALKEN; i++) if (h[i] > h[k]) k = i; return k; }
int main(void)
{
    static uint16_t bild[COVER * COVER];
    uint8_t h[BALKEN], h2[BALKEN];
    struct modell m;
    int i;
    ui_neu(&u, tun, NULL);
    m = u.m;
    strcpy(m.server, "192.168.1.5"); strcpy(m.version, "0.5.0");
    ui_start(&u, t); foto("0_start");
    PRUEFE(!u.neu); warte(2); PRUEFE(u.start_us && !u.neu); warte(1); PRUEFE(!u.start_us && u.neu);
    ui_start(&u, t); taste(E_LAUTER); PRUEFE(!u.start_us);         /* Bedienung geht vor */
    for (i = 8; i < 130; i += 7) bild_logo(&b, 5 * i % 330, i, i, 0xffff, 1);      /* auch ueber den Rand */
    ui_modell(&u, &m, t); foto("1_suche");
    m.stunde = 19; m.minute = 42; m.wochentag = 5; m.tag = 25; m.monat = 12;
    m.verbunden = m.spielt = 1; m.laut = 34;
    strcpy(m.titel, "Für Elise"); strcpy(m.interpret, "Ludwig van Beethoven");
    strcpy(m.netz, "Cable"); strcpy(m.adresse, "192.168.1.20");
    ui_modell(&u, &m, t); foto("2_spielt");
    taste(E_RECHTS); PRUEFE(a_letzte == A_LAUT && a_wert == 36);
    taste(E_STUMM); PRUEFE(a_letzte == A_STUMM && a_wert == 1); foto("3_stumm");
    taste(E_RECHTS); PRUEFE(!u.m.stumm && u.m.laut == 38);
    for (i = 0; i < 99; i++) taste(E_RECHTS);
    PRUEFE(u.m.laut == 100);
    taste(E_DRUECKEN); foto("4_menue");
    taste(E_DRUECKEN); taste(E_RECHTS); PRUEFE(a_letzte == A_QUELLE && a_wert == 1); foto("5_aendern");
    taste(E_ZURUECK); PRUEFE(u.m.quelle == 0 && a_letzte == A_QUELLE && a_wert == 0);
    taste(E_RECHTS); taste(E_RECHTS); taste(E_DRUECKEN); taste(E_RECHTS); taste(E_DRUECKEN);
    for (i = 0; i < 10; i++) taste(E_LINKS);
    PRUEFE(u.m.laut_max == 50 && u.m.laut == 50); foto("6_ton");
    taste(E_DRUECKEN); taste(E_ZURUECK); taste(E_RECHTS); taste(E_DRUECKEN); foto("7_netz");
    taste(E_ZURUECK); for (i = 0; i < 9; i++) taste(E_RECHTS);
    taste(E_DRUECKEN); foto("8_system");
    warte(21); taste(E_LINKS); PRUEFE(a_letzte == A_LAUT && a_wert == 48);     /* Menue schliesst sich selbst */
    m = u.m; m.spielt = 0; strcpy(m.titel, "A very long title that does not quite fit on the display");
    strcpy(m.interpret, "Дмитрий Шостакович / Café Łódź 日本"); ui_modell(&u, &m, t); foto("9_lang");
    warte(61); foto("a_uhr"); PRUEFE(ui_helligkeit(&u) == 1);
    i = u.m.laut; taste(E_RECHTS); PRUEFE(u.m.laut == i && ui_helligkeit(&u) == 7);     /* weckt nur */
    taste(E_AUSTASTE); PRUEFE(u.m.stumm && ui_helligkeit(&u) == 1);
    m = u.m; m.spielt = 1; ui_modell(&u, &m, t); PRUEFE(ui_helligkeit(&u) == 1);    /* bleibt aus */
    taste(E_AUSTASTE); PRUEFE(!u.m.stumm && ui_helligkeit(&u) == 7);
    taste(E_DRUECKEN); i = u.m.laut; taste(E_LEISER); PRUEFE(u.m.laut == i - 2 && a_letzte == A_LAUT);
    taste(E_HEIM);
    /* Passwort entfernen: nur wenn gesetzt und nur mit Bestaetigung */
    taste(E_HEIM); taste(E_DRUECKEN); for (i = 0; i < 3; i++) taste(E_RECHTS);
    taste(E_DRUECKEN); for (i = 0; i < 4; i++) taste(E_RECHTS);
    a_letzte = -1; taste(E_DRUECKEN); taste(E_DRUECKEN); PRUEFE(a_letzte == -1);
    m = u.m; m.web_passwort = 1; ui_modell(&u, &m, t);
    taste(E_DRUECKEN); foto("d_sicher"); taste(E_ZURUECK); taste(E_DRUECKEN); taste(E_LINKS); PRUEFE(a_letzte == -1 && !u.aendern);
    taste(E_DRUECKEN); warte(21); PRUEFE(a_letzte == -1);
    taste(E_DRUECKEN); for (i = 0; i < 3; i++) taste(E_RECHTS);
    taste(E_DRUECKEN); for (i = 0; i < 4; i++) taste(E_RECHTS); taste(E_DRUECKEN); taste(E_DRUECKEN); PRUEFE(a_letzte == A_PASSWORT_WEG);
    taste(E_HEIM);
    /* WLAN waehlen und Passwort "a1B " + "0000" eingeben */
    taste(E_HEIM); taste(E_DRUECKEN); for (i = 0; i < 3; i++) taste(E_RECHTS);
    taste(E_DRUECKEN); taste(E_RECHTS); taste(E_RECHTS); taste(E_DRUECKEN); PRUEFE(a_letzte == A_WLAN_SUCHEN);
    taste(E_DRUECKEN);                                      /* leere Liste */
    m = u.m; m.netze_anzahl = 7;
    for (i = 0; i < 7; i++) { m.netze[i].staerke = 4 - i / 2; m.netze[i].art = WLAN_PASSWORT; sprintf(m.netze[i].ssid, "Network %d", i); }
    m.netze[1].art = WLAN_OFFEN; m.netze[2].art = WLAN_UNGEEIGNET; strcpy(m.netze[3].ssid, "A rather long network name Öä");
    ui_modell(&u, &m, t); foto("e_netze");
    taste(E_RECHTS); taste(E_RECHTS); a_letzte = -1; taste(E_DRUECKEN); PRUEFE(a_letzte == -1);
    for (i = 0; i < 9; i++) taste(E_RECHTS);
    { struct wlan_netz x = m.netze[0]; m.netze[0] = m.netze[6]; m.netze[6] = x; }
    ui_modell(&u, &m, t);                                   /* Reihenfolge aendert sich, Auswahl bleibt "Network 6" */
    taste(E_DRUECKEN); taste(E_LAUTER); taste(E_DRUECKEN); taste(E_LEISER); taste(E_RECHTS); taste(E_DRUECKEN); foto("f_text");
    for (i = 0; i < 2; i++) taste(E_LAUTER);
    taste(E_RECHTS); taste(E_DRUECKEN); taste(E_DRUECKEN); taste(E_ZURUECK); taste(E_LAUTER); taste(E_DRUECKEN);
    taste(E_LAUTER); taste(E_DRUECKEN); PRUEFE(u.zu_kurz && a_letzte == -1); foto("g_fertig");
    warte(60);                                              /* langes Nachdenken verwirft nichts */
    taste(E_RECHTS); for (i = 0; i < 4; i++) taste(E_DRUECKEN);
    taste(E_LINKS); taste(E_DRUECKEN);
    PRUEFE(a_letzte == A_WLAN_WAEHLEN && !strcmp(wlan_name, "Network 6") && !strcmp(wlan_pw, "a1B 0000") && !u.text[0]);
    taste(E_HEIM);
    /* Kopfhoerer: eigene Grenze, nur sie begrenzt dann die Lautstaerke */
    m = u.m; m.kopfhoerer = 1; m.kh_max = 30; m.laut = 28; m.bass = 3; strcpy(m.name, "Squeezebox-Radio"); ui_modell(&u, &m, t);
    for (i = 0; i < 9; i++) taste(E_LAUTER);
    PRUEFE(u.m.laut == 30); foto("b_kopfhoerer");
    taste(E_DRUECKEN); taste(E_RECHTS); taste(E_RECHTS); taste(E_DRUECKEN); for (i = 0; i < 9; i++) taste(E_RECHTS);
    taste(E_DRUECKEN); for (i = 0; i < 20; i++) taste(E_LINKS);
    PRUEFE(a_letzte == A_HOEHEN && a_wert == -6); foto("c_ton");
    taste(E_HEIM); PRUEFE(u.m.hoehen == 0);
    m = u.m; m.kopfhoerer = 0; ui_modell(&u, &m, t);
    /* Deutsch: am Radio umstellen, dann alle Seiten; Titel bleiben, wie sie sind */
    taste(E_HEIM); taste(E_DRUECKEN); for (i = 0; i < 9; i++) taste(E_RECHTS);
    taste(E_DRUECKEN); taste(E_RECHTS); taste(E_RECHTS); PRUEFE(u.m.helligkeit_auto == 1); foto("de_licht"); taste(E_RECHTS); taste(E_RECHTS); taste(E_DRUECKEN); foto("h_sprache");
    taste(E_RECHTS); PRUEFE(a_letzte == A_SPRACHE && a_wert == 1); taste(E_ZURUECK); PRUEFE(u.m.sprache == SPRACHE_EN);
    taste(E_DRUECKEN); taste(E_RECHTS); taste(E_DRUECKEN); PRUEFE(u.m.sprache == SPRACHE_DE); foto("de_1");
    for (i = 0; i < 9; i++) taste(E_RECHTS);
    taste(E_DRUECKEN); foto("de_2"); a_letzte = -1; taste(E_DRUECKEN); PRUEFE(a_letzte == A_NEUSTART);
    taste(E_ZURUECK); foto("de_3");
    taste(E_LINKS); taste(E_DRUECKEN); foto("de_4");
    taste(E_RECHTS); taste(E_RECHTS); taste(E_DRUECKEN); foto("de_5");
    for (i = 0; i < 9; i++) taste(E_LINKS);
    taste(E_DRUECKEN); foto("de_6"); taste(E_LAUTER); taste(E_LEISER); taste(E_LEISER); foto("de_7");
    taste(E_HEIM); taste(E_DRUECKEN); taste(E_RECHTS); taste(E_RECHTS); taste(E_DRUECKEN); foto("de_8");
    taste(E_HEIM); m = u.m; m.spielt = 0; strcpy(m.titel, "Ready"); ui_modell(&u, &m, t); foto("de_9");
    m.titel[0] = 0; m.kopfhoerer = 1; m.verbunden = 0; ui_modell(&u, &m, t); foto("de_a"); warte(61); foto("de_b");
    m.firmware = 43; ui_modell(&u, &m, t); foto("de_c");
    m.firmware = 0; m.kopfhoerer = 0; m.verbunden = 1; ui_modell(&u, &m, t); taste(E_HEIM);
    /* Stationstasten: aus jeder Seite heraus, wecken auch aus dem Standby; nicht waehrend der Passworteingabe */
    taste(E_AUSTASTE); PRUEFE(u.m.stumm); taste(E_STATION3); PRUEFE(a_letzte == A_STATION && a_wert == 2 && !u.m.stumm && ui_helligkeit(&u) == 7);
    m = u.m; strcpy(m.station, "Morning Radio"); strcpy(m.titel, "Für Elise"); ui_modell(&u, &m, t); foto("s_station");
    m.hinweis = "Radio not found in Music Assistant"; ui_modell(&u, &m, t); foto("s_fehler");
    m.hinweis = NULL; m.station[0] = 0; ui_modell(&u, &m, t);
    taste(E_DRUECKEN); for (i = 0; i < 9; i++) taste(E_RECHTS);
    taste(E_DRUECKEN); for (i = 0; i < 5; i++) taste(E_RECHTS);
    taste(E_DRUECKEN); taste(E_RECHTS); PRUEFE(a_letzte == A_ZEITZONE && a_wert == 1); foto("s_zone"); taste(E_ZURUECK); PRUEFE(u.m.zeitzone == 0);
    for (i = 0; i < 3; i++) taste(E_RECHTS);
    a_letzte = -1; taste(E_DRUECKEN); PRUEFE(a_letzte == -1); foto("s_reset"); taste(E_DRUECKEN); PRUEFE(a_letzte == A_ZURUECKSETZEN);
    taste(E_HEIM);
    /* Klangbalken: Stille bleibt unten, hohe Toene liegen rechts, leise ist kleiner als laut */
    toene(440, 0, h); for (i = 0; i < BALKEN; i++) PRUEFE(!h[i]);
    toene(100, 20000, h); PRUEFE(hoechster(h) == 2 && h[2] > 80);
    toene(1000, 20000, h); toene(1000, 1000, h2); PRUEFE(hoechster(h) == 14 && h[14] > h2[14] + 30 && h2[14] > 20);
    toene(4000, 20000, h); PRUEFE(hoechster(h) >= 20);
    /* Ansichten: mit und ohne Titel, mit und ohne Cover */
    for (i = 0; i < COVER * COVER; i++) { int x = i % COVER, y = i / COVER, d = (x - 95) * (x - 95) + (y - 45) * (y - 45);
        bild[i] = d < 400 ? FARBE(250, 214, 150) : y > 100 ? FARBE(24, 48, 66) : FARBE(28 + y * 3 / 2, 48 + y / 2, 92); }
    u.cover = bild;
    m = u.m; m.sprache = SPRACHE_EN; m.spielt = m.verbunden = 1; m.stumm = 0; m.laut = 34; strcpy(m.titel, "Morning at the Lake"); strcpy(m.interpret, "Sample Orchestra");
    for (i = 0; i < BALKEN; i++) h[i] = (uint8_t)(88 - i * 2 - (i * i * 7 + i * 13) % 37);
    for (m.ansicht = 0; m.ansicht < 3; m.ansicht++) {
        static const char *const n[] = {"p_cover", "p_ring", "p_bars"}, *const o[] = {"p_cover2", "p_ring2", "p_bars2"}, *const l[] = {"p_cover3", "p_ring3", "p_bars3"};
        struct modell x = m;
        x.cover = 1; x.quelle = m.ansicht == ANSICHT_COVER ? QUELLE_SENDSPIN : QUELLE_SNAPCAST; ui_modell(&u, &x, t); taste(E_HEIM);
        PRUEFE(ui_bewegt(&u) == (m.ansicht == ANSICHT_BALKEN));
        ui_balken(&u, h, &b); ui_balken(&u, h, &b); foto(n[m.ansicht]);
        x.cover = 0; x.titel[0] = x.interpret[0] = 0; ui_modell(&u, &x, t); foto(o[m.ansicht]);
        strcpy(x.titel, "Donaudampfschifffahrtsgesellschaftskapitän und eine recht lange Fortsetzung"); strcpy(x.interpret, "Ein Orchester mit einem sehr langen Namen"); x.stumm = 1;
        ui_modell(&u, &x, t); foto(l[m.ansicht]);
    }
    m.ansicht = ANSICHT_BALKEN; m.stumm = 1; ui_modell(&u, &m, t);
    for (i = 0; i < 12 && ui_bewegt(&u); i++) ui_balken(&u, h, &b);
    PRUEFE(i > 1 && i < 12);                                /* laeuft aus und kommt zur Ruhe */
    /* Akku: in jeder Ansicht, im Menue und im Standby; leer verdeckt alles */
    m = u.m; m.sprache = SPRACHE_DE; m.stumm = 0; m.akku.art = AKKU_BETRIEB; m.akku.prozent = 64;
    for (m.ansicht = 0; m.ansicht < 3; m.ansicht++) { static const char *const n[] = {"k_cover", "k_ring", "k_balken"}; ui_modell(&u, &m, t); taste(E_HEIM); foto(n[m.ansicht]); }
    m.ansicht = ANSICHT_BALKEN; m.akku.art = AKKU_LAEDT; m.akku.prozent = 35; ui_modell(&u, &m, t); taste(E_DRUECKEN); foto("k_laedt"); taste(E_HEIM);
    { struct modell x = m; x.titel[0] = 0; x.spielt = 0; x.akku.art = AKKU_VOLL; x.akku.prozent = 100; ui_modell(&u, &x, t); foto("k_uhr"); warte(61); foto("k_standby"); PRUEFE(ui_helligkeit(&u) == 1);
      x.akku.art = AKKU_BETRIEB; x.akku.prozent = 3; x.akku.leer = 1; ui_modell(&u, &x, t); foto("k_leer"); PRUEFE(ui_helligkeit(&u) == u.m.helligkeit); i = u.seite; taste(E_DRUECKEN); PRUEFE(u.seite == i); }
    m.akku.art = AKKU_BETRIEB; m.akku.prozent = 8; m.hinweis = "Battery is low"; ui_modell(&u, &m, t); taste(E_HEIM); foto("k_schwach"); PRUEFE(ui_bewegt(&u));
    m.akku.art = AKKU_KEINER; m.hinweis = NULL; m.sprache = SPRACHE_EN; ui_modell(&u, &m, t);
    /* Zufallsbedienung darf nicht abstuerzen, Werte bleiben im Rahmen */
    srand(1);
    for (i = 0; i < 200000; i++) {
        taste((enum ereignis)(rand() % E_ANZAHL));
        if (i % 97 == 0) warte(rand() % 90);
        if (i % 50 == 0) ui_zeichnen(&u, &b);
        if (ui_bewegt(&u)) ui_balken(&u, h, &b);
        if (u.m.laut < 0 || u.m.laut > u.m.laut_max || u.m.helligkeit < 1 || u.m.helligkeit > 10) { PRUEFE(0); break; }
    }
    puts(fehler ? "FEHLER" : "OK Oberflaeche");
    return fehler;
}
