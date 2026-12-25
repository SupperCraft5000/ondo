#ifndef CLIENT_H
#define CLIENT_H
#include "player.h"
#include "steuerung.h"

/* Verbindungszustand fuer die Anzeige */
extern volatile int client_verbunden;

struct client_optionen { const char *host, *port, *name, *id; struct steuerung *st; };     /* st darf NULL sein */

/* 1 = Verbindung sauber beenden und nicht neu aufbauen (vor dem Neustart des Radios) */
extern volatile int client_ruhe;
/* Verbindet sich und haelt die Verbindung, bis player->beendet gesetzt ist. */
void client_laufen(const struct client_optionen *o, struct player *p);
#endif
