/* Client fuer Sendspin (Music Assistant). https://github.com/Sendspin/spec */
#ifndef SENDSPIN_H
#define SENDSPIN_H
#include "../player.h"
#include "../steuerung.h"
#include "schluessel.h"
struct sendspin_optionen {
    const char *server;             /* "ADRESSE", "ADRESSE:PORT" oder "" = im Heimnetz suchen */
    const char *name, *mac, *pfad;  /* pfad: Datei mit den Schluesseln */
    struct schluessel *k;
};
extern volatile int sendspin_wartet;        /* verbunden, aber in Music Assistant noch nicht freigegeben */
/* Haelt die Verbindung, bis player->beendet gesetzt ist. Titel und Befehle laufen ueber steuerung. */
void sendspin_laufen(const struct sendspin_optionen *o, struct player *p, struct steuerung *st);
#endif
