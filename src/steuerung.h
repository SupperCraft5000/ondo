/* Titel und Tasten ueber die JSON-Schnittstelle des Snapservers (Port 1705) */
#ifndef STEUERUNG_H
#define STEUERUNG_H
#include <pthread.h>
#include <stdint.h>
struct steuerung {
    const char *host, *id;
    volatile int *ende;
    pthread_mutex_t m;
    char titel[128], interpret[128];
    char bild[600];                 /* Adresse des Covers, leer = keins */
    int spielt, steuerbar;          /* steuerbar: der Server nimmt Start/Pause und Titelwechsel an */
    /* Was der Server ueber uns denkt, fuer client.c. Zeiten wie zeit_us(), 0 = noch nie. */
    char strom[256];
    int64_t strom_us, stand_us;     /* anderer Strom zugeteilt; letzter Stand */
    int laut, stumm;
    const char *volatile befehl;    /* "playPause", "next", "previous"; wird nach dem Senden geloescht */
};
void *steuerung_thread(void *steuerung);
/* Laedt das Bild zu s->bild, getrennt von den Tasten; startet mit steuerung_thread */
void *steuerung_bild_thread(void *steuerung);
/* Macht aus artUrl die Bestellung eines kleinen PNG bei Music Assistant; leer, wenn die Adresse woandershin zeigt */
void steuerung_bild_adresse(const char *art, char *aus, size_t n);
/* Antwort auf Server.GetStatus auswerten; strom erhaelt die Kennung des eigenen Stroms */
void steuerung_status(struct steuerung *s, const char *json, char *strom, size_t n);
#endif
