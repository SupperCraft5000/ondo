/* WLAN ueber wpa_supplicant. LAN und WLAN haben dieselbe MAC-Adresse und duerfen nie zugleich aktiv sein:
   das WLAN laeuft nur, wenn ein Netz gespeichert ist und kein Kabel steckt. */
#ifndef WLAN_H
#define WLAN_H
#include <pthread.h>
#include <stddef.h>

#define WLAN_MAX 16
enum { WLAN_OFFEN, WLAN_PASSWORT, WLAN_UNGEEIGNET };
struct wlan_netz { char ssid[33]; int staerke, art; };      /* staerke 1..4 */

struct wlan {
    pthread_mutex_t m;
    volatile int *ende;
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
#endif
