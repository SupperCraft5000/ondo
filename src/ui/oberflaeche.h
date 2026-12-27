/* Bedienlogik und Seiten, ohne Bezug zur Hardware. */
#ifndef OBERFLAECHE_H
#define OBERFLAECHE_H
#include "bild.h"
#include "klangbild.h"
#include "../akku.h"
#include "../cover.h"
#include "../wlan.h"
#include <stdint.h>

enum { QUELLE_SNAPCAST, QUELLE_SENDSPIN };
enum { STANDBY_UHR, STANDBY_AUS };
enum { SPRACHE_EN, SPRACHE_DE };
enum { ANSICHT_COVER, ANSICHT_RING, ANSICHT_BALKEN };

/* Was angezeigt wird. Der Aufrufer haelt es aktuell. */
struct modell {
    int stunde, minute, wochentag, tag, monat;      /* wochentag 0 = Sonntag, monat 1..12; stunde < 0: unbekannt */
    int verbunden, spielt, steuerbar;
    char titel[128], interpret[128], server[64], netz[40], adresse[40], version[24], name[64];
    int laut, laut_max, kh_max, stumm;
    int kopfhoerer;                 /* eingesteckt */
    int bass, hoehen;               /* -6..6 dB */
    int quelle;
    int wartet;                     /* Sendspin: Freigabe in Music Assistant fehlt noch */
    struct wlan_netz netze[WLAN_MAX];
    int netze_anzahl, wlan_sucht;
    char wlan_ssid[33], wlan_stand[24];
    int web_passwort;               /* gesetzt */
    int standby, helligkeit, helligkeit_auto;   /* helligkeit 1..10 */
    int sprache, ansicht, zeitzone;             /* zeitzone: Nummer aus zonen.c */
    char station[64];               /* Name des gerade gewaehlten Senders, leer = nichts melden */
    const char *hinweis;            /* stattdessen eine feste Meldung, NULL = keine */
    unsigned cover;                 /* Nummer des Albumbilds, 0 = keins */
    struct akku akku;
    int firmware;                   /* 0 = nichts, sonst Fortschritt des Firmware-Updates in Prozent + 1 */
};

/* Rechts/Links: Navigationsknopf. Lauter/Leiser: eigener Lautstaerkeknopf, wirkt auf jeder Seite. */
enum ereignis { E_RECHTS, E_LINKS, E_DRUECKEN, E_ZURUECK, E_STUMM, E_LAUTER, E_LEISER, E_HEIM, E_AUSTASTE,
                E_STATION1, E_STATION2, E_STATION3, E_STATION4, E_STATION5, E_STATION6, E_ANZAHL };
enum aktion { A_LAUT, A_STUMM, A_QUELLE, A_LAUT_MAX, A_STANDBY, A_HELLIGKEIT, A_HELLIGKEIT_AUTO, A_KH_MAX, A_BASS, A_HOEHEN, A_SPRACHE, A_ANSICHT, A_NEUSTART, A_PASSWORT_WEG,
              A_ZEITZONE, A_ZURUECKSETZEN, A_STATION,       /* Station: Wert 0..5 */
              A_WLAN_SUCHEN, A_WLAN_WAEHLEN };      /* waehlen: Name und Passwort stehen in ssid und text */

struct oberflaeche {
    struct modell m;
    int seite, wahl[8], aendern, alt;
    char ssid[33], text[64];        /* WLAN-Passwort in Eingabe */
    int zeichen, zu_kurz;           /* Stelle im Zeichenrad */
    int64_t letzte_us;              /* letzte Bedienung oder Wiedergabe */
    int64_t start_us;               /* bis dahin Startbild mit Logo, 0 = vorbei */
    int neu;                        /* muss neu gezeichnet werden */
    void (*aktion)(void *arg, enum aktion a, int wert);
    void *arg;
    const uint16_t *cover;          /* COVER x COVER Punkte, gehoert zu m.cover */
    uint8_t balken[BALKEN];         /* gezeigte Hoehen, 0..100 */
};

void ui_neu(struct oberflaeche *u, void (*aktion)(void *, enum aktion, int), void *arg);
/* Startbild zeigen; endet von selbst oder bei der ersten Bedienung */
void ui_start(struct oberflaeche *u, int64_t jetzt_us);
void ui_modell(struct oberflaeche *u, const struct modell *m, int64_t jetzt_us);
void ui_ereignis(struct oberflaeche *u, enum ereignis e, int64_t jetzt_us);
/* Zurueck zum Ruhebild nach laengerer Pause; regelmaessig aufrufen */
void ui_takt(struct oberflaeche *u, int64_t jetzt_us);
void ui_zeichnen(struct oberflaeche *u, struct bild *b);
/* Klangbalken: 1 = werden gerade gezeigt und bewegen sich; dann etwa 12-mal je Sekunde ui_balken aufrufen */
int ui_bewegt(const struct oberflaeche *u);
/* Neue Hoehen uebernehmen und nur die Zeilen BALKEN_Y bis BALKEN_Y + BALKEN_H neu zeichnen */
#define BALKEN_Y 110
#define BALKEN_H 82
void ui_balken(struct oberflaeche *u, const uint8_t *soll, struct bild *b);
/* gewuenschte Displayhelligkeit 0..10 */
int ui_helligkeit(const struct oberflaeche *u);
#endif
