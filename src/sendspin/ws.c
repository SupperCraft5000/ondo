#include "ws.h"
#include "../netz.h"
#include "../zeit.h"
#include "../zufall.h"
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <winsock2.h>
#else
#include <sys/socket.h>
#endif

#define VOR 14

int ws_oeffnen(struct ws *w, int s, const char *host, const char *port, const char *pfad)
{
    static const char abc[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    char a[512], schluessel[25];
    uint8_t z[16];
    int n, i;
    memset(w, 0, offsetof(struct ws, b));
    w->s = s;
    if (zufall(z, sizeof z)) return -1;
    for (i = 0; i < 21; i++) {
        int bit = i * 6, v = z[bit / 8] << 8 | (bit / 8 < 15 ? z[bit / 8 + 1] : 0);
        schluessel[i] = abc[v >> (10 - bit % 8) & 63];
    }
    schluessel[21] = abc[(z[15] & 3) << 4];
    strcpy(schluessel + 22, "==");
    n = snprintf(a, sizeof a, "GET %s HTTP/1.1\r\nHost: %s:%s\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                 "Sec-WebSocket-Key: %s\r\nSec-WebSocket-Version: 13\r\n\r\n", pfad, host, port, schluessel);
    if (n >= (int)sizeof a || netz_senden(s, a, (size_t)n)) return -1;
    /* Byteweise bis zur Leerzeile, damit nichts von der ersten Nachricht verloren geht */
    for (n = 0; n < 8192; ) {
        if (netz_lesen(s, a + (n < 32 ? n : 32 + (n - 32) % 4), 1, 5000)) return -1;
        n++;
        if (n >= 36) {
            int k = (n - 1 - 32) % 4;       /* Ring der letzten vier Zeichen */
            if (a[32 + k] == '\n' && a[32 + (k + 3) % 4] == '\r' && a[32 + (k + 2) % 4] == '\n' && a[32 + (k + 1) % 4] == '\r')
                /* Die Antwort auf den Schluessel pruefen wir nicht: wer da antwortet, klaert die Verschluesselung */
                return strncmp(a, "HTTP/1.1 101", 12) ? -1 : 0;
        }
    }
    return -1;
}

static int rahmen(struct ws *w, int code, uint8_t *d, size_t n)
{
    uint8_t *k, m[4];
    size_t i;
    if (zufall(m, 4)) return -1;
    if (n < 126) { k = d - 6; k[1] = (uint8_t)(0x80 | n); }
    else { k = d - 8; k[1] = 0x80 | 126; k[2] = (uint8_t)(n >> 8); k[3] = (uint8_t)n; }
    k[0] = (uint8_t)(0x80 | code);
    memcpy(d - 4, m, 4);
    for (i = 0; i < n; i++) d[i] ^= m[i & 3];
    return netz_senden(w->s, k, (size_t)(d - k) + n);
}

int ws_senden(struct ws *w, int art, uint8_t *d, size_t n) { return n > WS_MAX ? -1 : rahmen(w, art, d, n); }

int ws_nachladen(struct ws *w)
{
    int r;
    if (w->anfang) {
        memmove(w->b, w->b + w->anfang, w->ende - w->anfang);
        w->ende -= w->anfang;
        w->anfang = 0;
    }
    r = (int)recv(w->s, (char *)w->b + w->ende, WS_PLATZ - w->ende, 0);
    if (r <= 0) return -1;
    w->empfangen = zeit_us();
    w->ende += (size_t)r;
    return 0;
}

int ws_holen(struct ws *w, int *art, uint8_t **d, size_t *n)
{
    for (;;) {
        uint8_t *p = w->b + w->anfang;
        size_t da = w->ende - w->anfang, k = 2, l;
        int code, letzter;
        if (da < 2) return 0;
        code = p[0] & 15;
        letzter = p[0] >> 7;
        l = p[1] & 127;
        if ((p[0] & 0x70) || (p[1] & 0x80) || l == 127) {
            /* 64-Bit-Laengen braucht hier niemand: Nachrichten sind hoechstens 65535 Bytes lang */
            fprintf(stderr, "WebSocket: invalid frame\n");
            return -1;
        }
        if (l == 126) {
            if (da < 4) return 0;
            l = (size_t)p[2] << 8 | p[3];
            k = 4;
        }
        if (da < k + l) return 0;
        p += k;
        w->anfang += k + l;
        if (code >= 8) {
            uint8_t a[VOR + 125];
            if (!letzter || l > 125 || code > 10) return -1;
            if (code == 8) return -1;
            memcpy(a + VOR, p, l);
            if (code == 9 && rahmen(w, 10, a + VOR, l)) return -1;
            continue;
        }
        if (code > 2 || (code != 0) == (w->art != 0)) return -1;
        if (code && letzter) { *art = code; *d = w->teile; *n = l; memcpy(w->teile, p, l); return 1; }
        if (code) { w->art = code; w->gesammelt = 0; }
        if (w->gesammelt + l > WS_MAX) return -1;
        memcpy(w->teile + w->gesammelt, p, l);
        w->gesammelt += l;
        if (!letzter) continue;
        *art = w->art; *d = w->teile; *n = w->gesammelt;
        w->art = 0;
        return 1;
    }
}
