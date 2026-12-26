/* Display, Tasten und Drehknoepfe des Radios */
#ifndef GERAET_H
#define GERAET_H
#include "../einstellungen.h"
#include "../player.h"
#include "../station.h"
#include "../steuerung.h"
#include "../uhr.h"
#include "../web/web.h"
struct geraet { struct player *player; struct steuerung *steuerung; struct uhr *uhr; const char *server;
    struct web *web;
    const char *version;
    struct wlan *wlan;
    struct station *station;
    int neu_starten;                /* Programm mit neuen Einstellungen neu starten */
    struct einstellungen *e; const char *pfad; int gesichert; };    /* gesichert: e steht schon so in der Datei */
void *geraet_thread(void *geraet);
/* Fuer struct web: Zeilen "name=wert\n" ausfuehren und auf das Ergebnis warten */
int geraet_auftrag(void *geraet, const char *zeilen);
#endif
