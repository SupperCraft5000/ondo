/* Stationstasten: laesst Music Assistant ueber dessen Schnittstelle (Port 8095) einen Sender auf diesem Radio spielen.
   Dafuer braucht es einen Zugangsschluessel, den der Nutzer in Music Assistant anlegt. */
#ifndef STATION_H
#define STATION_H
#include "einstellungen.h"
#include <pthread.h>
#include <stddef.h>

#define SENDER_MAX 100              /* je Haelfte Radiosender und Playlists */
struct sender { char uri[URI_LAENGE], name[SENDER_NAME]; int playlist; };

struct station {
    pthread_mutex_t m;
    pthread_cond_t c;
    volatile int *ende;
    char kennung[48], mac[24];      /* Kennung bei Sendspin und MAC-Adresse: daran erkennt Music Assistant das Radio */
    /* Auftraege: der neueste gilt */
    int spielen, laden;
    struct einstellungen e;
    char uri[URI_LAENGE];
    /* Ergebnis */
    int laeuft;                     /* 1 = Liste wird geladen */
    const char *fehler;             /* der letzten Liste, NULL = keiner */
    const char *spiel_fehler; unsigned spiel_nr;    /* zaehlt bei jedem Fehler einer Taste weiter */
    struct sender liste[SENDER_MAX];
    int anzahl;
};
void *station_thread(void *station);
void station_spielen(struct station *s, const struct einstellungen *e, const char *uri);
void station_laden(struct station *s, const struct einstellungen *e);

/* Fuer Tests: den eigenen Player aus der Antwort auf players/all heraussuchen; 1 = gefunden */
int station_player(const char *json, const char *kennung, const char *mac, const char *name, char *id, size_t n);
int station_liste(const char *json, struct sender *l, int max, int playlist);
#endif
