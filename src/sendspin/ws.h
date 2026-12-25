/* WebSocket-Client (RFC 6455) auf einem verbundenen Socket, liest ohne zu blockieren */
#ifndef WS_H
#define WS_H
#include <stddef.h>
#include <stdint.h>
#define WS_MAX 65535                /* groesste Nachricht: mehr erlaubt Noise nicht */
#define WS_PLATZ (WS_MAX + 8192)
enum { WS_TEXT = 1, WS_BINAER = 2 };
struct ws {
    int s;
    int64_t empfangen;              /* Zeitpunkt des letzten Lesens vom Socket */
    size_t anfang, ende;            /* ungelesener Teil von b */
    int art;                        /* begonnene, noch unvollstaendige Nachricht */
    size_t gesammelt;
    uint8_t b[WS_PLATZ], teile[WS_MAX + 1];
};
/* 0 = ok */
int ws_oeffnen(struct ws *w, int s, const char *host, const char *port, const char *pfad);
/* n <= WS_MAX; d wird dabei veraendert (maskiert). d braucht davor 14 Bytes Platz! */
int ws_senden(struct ws *w, int art, uint8_t *d, size_t n);
/* 1 = Nachricht (gilt bis zum naechsten Aufruf, dahinter ist ein Byte frei), 0 = noch keine, <0 = Verbindung zu Ende */
int ws_holen(struct ws *w, int *art, uint8_t **d, size_t *n);
/* Liest, was da ist. Nur aufrufen, wenn netz_warten Daten meldet. 0 = ok */
int ws_nachladen(struct ws *w);
#endif
