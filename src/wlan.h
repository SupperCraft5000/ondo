/* WLAN ueber wpa_supplicant. LAN und WLAN haben dieselbe MAC-Adresse und duerfen nie zugleich aktiv sein:
   das WLAN laeuft nur, wenn ein Netz gespeichert ist und kein Kabel steckt. */
#ifndef WLAN_H
#define WLAN_H
#include <pthread.h>
#include <stddef.h>
#include <stdint.h>

#define WLAN_MAX 16
enum { WLAN_OFFEN, WLAN_PASSWORT, WLAN_UNGEEIGNET };
struct wlan_netz { char ssid[33]; int staerke, art; };      /* staerke 1..4 */

struct wlan {
    pthread_mutex_t m;
    volatile int *ende;
    int (*spielt)(void);            /* laeuft gerade Musik? */
    char dhcp_name[16];             /* so meldet sich das Radio beim Router: ondo- und das Ende der MAC-Adresse */
    /* Ergebnis */
    struct wlan_netz netze[WLAN_MAX];
    int anzahl, sucht;
    char ssid[33];                  /* gespeichertes Netz, leer = keins */
    const char *stand;
    /* Auftraege */
    int suchen, waehlen;            /* waehlen: 1 = neu_ssid speichern, 2 = Netz vergessen */
    char neu_ssid[33], schluessel[64];
};
void *wlan_thread(void *wlan);
void wlan_suchen(struct wlan *w);
/* -1 = Name oder Passwort ungueltig. Leeres Passwort = offenes Netz */
int wlan_waehlen(struct wlan *w, const char *ssid, const char *schluessel);
void wlan_vergessen(struct wlan *w);

/* wlan_lesen.c: Antworten von wpa_supplicant auswerten */
int wlan_liste(const char *scan, struct wlan_netz *n, int max);
/* "name=wert"-Zeile aus STATUS */
int wlan_feld(const char *status, const char *name, char *b, size_t n);
/* Erstes gespeichertes Netz aus LIST_NETWORKS, mit nur >= 0 genau dieses: Nummer oder -1 */
int wlan_gespeichert(const char *liste, int nur, char ssid[33], int *gesperrt);
/* "ondo-abcd01" aus "00:04:20:ab:cd:01"; 0 = keine MAC-Adresse */
int dhcp_name(const char *mac, char b[16]);
/* /etc/network/interfaces mit "hostname name" fuer eth0. 1 = b enthaelt die neue Datei, 0 = nichts zu tun */
int netz_datei(const char *alt, const char *name, char *b, size_t n);
/* 0 = Inhalt von wpa_supplicant.conf ist zerstoert, z. B. voller Nullbytes */
int wlan_datei_ok(const char *inhalt, size_t n);
int wlan_eingabe_ok(const char *ssid, const char *schluessel);
/* Router von eth1 aus /proc/net/route, so wie er dort steht (Netzreihenfolge im Speicher); 0 = keiner */
uint32_t wlan_router(const char *route);
/* Hat der Nachbar ip laut /proc/net/arp auf eth1 geantwortet? */
int wlan_nachbar(const char *arp, uint32_t ip);
/* Waechter: der Treiber wird manchmal taub und meldet trotzdem "verbunden". gut = das Netz antwortet gerade */
enum { WLAN_NICHTS, WLAN_NEU_ANMELDEN, WLAN_TREIBER_NEU };
struct wlan_waechter { int64_t seit; int stufe; };      /* seit: zuletzt gut oder zuletzt eingegriffen; 0 = von vorn */
int wlan_wachen(struct wlan_waechter *w, int gut, int64_t t);
/* Zu lange Antworten fremder Netze kuerzt der Treiber und meldet es im Kernelprotokoll. Nach zu vielen davon empfaengt der
   Chip nichts mehr, bis der Treiber neu geladen ist. Deshalb mitzaehlen und rechtzeitig neu laden. Mit {0} beginnen */
#define VERLUST_PAUSE 8             /* ohne Verbindung oder in einer Musikpause neu laden, nur noch passiv suchen */
#define VERLUST_ENDE 12             /* auch waehrend der Musik, wenn es noch mehr werden */
struct wlan_verlust {
    int n;                          /* gekuerzte Antworten seit dem Laden des Treibers */
    char marke[24];                 /* Zeitstempel der letzten gelesenen Protokollzeile */
    int beim_verbinden, folge;      /* Stand nach dem Verbinden; wie oft schon hintereinander neu geladen */
    int64_t musik, netz, geladen;   /* zuletzt: Musik, Verbindung, deshalb neu geladen */
};
void wlan_kernel(struct wlan_verlust *v, const char *protokoll);
/* 1 = jetzt den Treiber neu laden */
int wlan_verbraucht(struct wlan_verlust *v, int verbunden, int spielt, int64_t t);
/* Wie soll seit dauer_us ohne Verbindung gesucht werden? 1 = aktiv, 0 = passiv (kostet keine Antworten, findet aber nicht
   jedes Netz). erst_aktiv: dieses Netz wurde zuletzt nur aktiv gefunden */
int wlan_suchart(int64_t dauer_us, int erst_aktiv);
/* Anmeldesperre von wpa_supplicant: 1 = jetzt aufheben. Bei falschem Passwort immer seltener */
struct wlan_sperre { int64_t seit; int folge; };
int wlan_entsperren(struct wlan_sperre *s, int gesperrt, int verbunden, int64_t t);
#endif
