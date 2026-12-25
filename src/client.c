/* Snapcast-Binaerprotokoll, siehe doc/binary_protocol.md im Snapcast-Projekt */
#include "client.h"
#include "decoder.h"
#include "netz.h"
#include "zeit.h"
#include "zeitsync.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

enum { CODEC = 1, TON = 2, EINSTELLUNGEN = 3, ZEIT = 4, HALLO = 5, INFO = 7, FEHLER = 8 };
#define KOPF 26
#define MAX_NACHRICHT (1u << 20)
#define ZEIT_ANFANG 8               /* so viele Zeitanfragen schnell hintereinander */
#define STUMM_US 10000000           /* ohne jede Nachricht: neu verbinden */

static void setze16(uint8_t *p, unsigned v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void setze32(uint8_t *p, uint32_t v) { setze16(p, v & 0xffff); setze16(p + 2, v >> 16); }
static unsigned hole16(const uint8_t *p) { return p[0] | p[1] << 8; }
static uint32_t hole32(const uint8_t *p) { return hole16(p) | (uint32_t)hole16(p + 2) << 16; }
static int64_t hole_zeit(const uint8_t *p)
{
    return (int64_t)(int32_t)hole32(p) * 1000000 + (int32_t)hole32(p + 4);
}

static int senden(int s, unsigned typ, unsigned id, const void *d, uint32_t n)
{
    uint8_t b[KOPF + 1024];
    int64_t t = zeit_us();
    if (n > sizeof b - KOPF) return -1;
    memset(b, 0, KOPF);
    setze16(b, typ);
    setze16(b + 2, id);
    setze32(b + 6, (uint32_t)(t / 1000000));
    setze32(b + 10, (uint32_t)(t % 1000000));
    setze32(b + 22, n);
    memcpy(b + KOPF, d, n);
    return netz_senden(s, b, KOPF + n);
}

static int hallo(int s, const struct client_optionen *o)
{
    char j[900];
    uint8_t b[4 + sizeof j];
    int n = snprintf(j, sizeof j,
        "{\"Arch\":\"armv5\",\"ClientName\":\"Snapclient\",\"HostName\":\"%s\",\"ID\":\"%s\","
        "\"Instance\":1,\"MAC\":\"%s\",\"OS\":\"Squeezebox Radio\","
        "\"SnapStreamProtocolVersion\":2,\"Version\":\"0.1.0\"}", o->name, o->id, o->id);
    if (n < 0 || n >= (int)sizeof j) return -1;
    setze32(b, (uint32_t)n);
    memcpy(b + 4, j, (size_t)n);
    return senden(s, HALLO, 1, b, (uint32_t)n + 4);
}

static int laut_melden(int s, struct player *p)
{
    char j[64];
    uint8_t b[4 + sizeof j];
    int n;
    p->melden = 0;
    n = snprintf(j, sizeof j, "{\"volume\":%d,\"muted\":%s}", p->laut, p->stumm ? "true" : "false");
    setze32(b, (uint32_t)n);
    memcpy(b + 4, j, (size_t)n);
    return senden(s, INFO, 2, b, (uint32_t)n + 4);
}

/* Wert hinter "name": in einem flachen JSON-Objekt; json ist nullterminiert */
static int json_wert(const char *json, const char *name, int ersatz)
{
    char such[32];
    const char *p;
    snprintf(such, sizeof such, "\"%s\"", name);
    if (!(p = strstr(json, such))) return ersatz;
    p += strlen(such);
    while (*p == ' ' || *p == ':') p++;
    if (!strncmp(p, "true", 4)) return 1;
    if (!strncmp(p, "false", 5)) return 0;
    return *p == '-' || (*p >= '0' && *p <= '9') ? atoi(p) : ersatz;
}

volatile int client_verbunden, client_ruhe;

struct sitzung {
    int s;
    struct player *p;
    struct zeitsync zs;
    struct decoder dec;
    unsigned zeit_id;
    int fehler_gemeldet;
    struct steuerung *st;
    int64_t kopf_us, laut_us;       /* letzter Stromkopf, letzte Lautstaerke ueber diese Verbindung */
    int umzug;
};

/* Nach Stromausfall oder Neustart haelt der Server die alte Verbindung noch fuer lebendig und schickt alles, was unsere
 * Kennung betrifft, nur an die erste mit dieser Kennung (StreamServer::getStreamSession, Snapserver 0.35). Ein anderer
 * Strom kommt dann nie an, Ton auch nicht. Beim neuen Verbinden teilt er ihn richtig zu. 1 = neu verbinden */
static int verwaist(struct sitzung *z, int64_t t)
{
    int64_t strom_us, stand_us;
    int laut, stumm;
    if (!z->st) return 0;
    pthread_mutex_lock(&z->st->m);
    strom_us = z->st->strom_us; stand_us = z->st->stand_us;
    laut = z->st->laut; stumm = z->st->stumm;
    pthread_mutex_unlock(&z->st->m);
    if (strom_us && t - strom_us > 1500000 && z->kopf_us < strom_us - 3000000) {
        fprintf(stderr, "New stream did not arrive, reconnecting\n");
        return z->umzug = 1;
    }
    /* Ebenso die Lautstaerke. Nicht zurueckmelden, sonst wuerde aus einer stummen Gruppe ein stummes Radio. */
    if (stand_us > z->laut_us + 1500000 && !z->p->melden && (laut != z->p->laut || stumm != z->p->stumm)) {
        z->laut_us = t;
        player_vom_server(z->p, laut, stumm);
    }
    return 0;
}

/* d hat Platz fuer ein Nullbyte hinter n. <0 = Verbindung beenden */
static int nachricht(struct sitzung *z, unsigned typ, const uint8_t *kopf, uint8_t *d, uint32_t n, int64_t empfangen)
{
    if (typ == TON) {
        uint32_t len;
        long f;
        if (n < 12 || (len = hole32(d + 8)) > n - 12) return -1;
        if (z->dec.art == D_KEINER) return 0;
        f = decoder_daten(&z->dec, d + 12, len);
        if (f < 0) {
            if (!z->fehler_gemeldet++) fprintf(stderr, "Audio block cannot be decoded\n");
            return 0;
        }
        return player_daten(z->p, hole_zeit(d), z->dec.aus, (unsigned)f);
    }
    if (typ == ZEIT) {
        if (n < 8) return -1;
        zeitsync_messung(&z->zs, hole_zeit(d), empfangen - hole_zeit(kopf + 6));
        if (z->zs.anzahl >= ZS_BESTE) player_uhr(z->p, zeitsync_diff(&z->zs));
        return 0;
    }
    if (typ == EINSTELLUNGEN) {
        uint32_t len;
        int puffer, latenz, laut, stumm;
        if (n < 4 || (len = hole32(d)) > n - 4) return -1;
        d[4 + len] = 0;
        puffer = json_wert((char *)d + 4, "bufferMs", 1000);
        latenz = json_wert((char *)d + 4, "latency", 0);
        laut = json_wert((char *)d + 4, "volume", 100);
        stumm = json_wert((char *)d + 4, "muted", 0);
        fprintf(stderr, "Server: buffer %d ms, latency %d ms, volume %d%s\n",
                puffer, latenz, laut, stumm ? " (muted)" : "");
        player_einstellen(z->p, puffer, latenz, laut, stumm);
        z->laut_us = zeit_us();
        client_verbunden = 1;
        return 0;
    }
    if (typ == CODEC) {
        uint32_t cn, pn;
        if (n < 8 || (cn = hole32(d)) > n - 8 || (pn = hole32(d + 4 + cn)) > n - 8 - cn) return -1;
        z->fehler_gemeldet = 0;
        z->kopf_us = zeit_us();
        if (decoder_kopf(&z->dec, (char *)d + 4, cn, d + 8 + cn, pn)) {
            fprintf(stderr, "Format not supported: %.*s (possible: flac, pcm)\n", (int)cn, d + 4);
            player_format(z->p, 0);
            return 0;
        }
        fprintf(stderr, "Stream: %.*s %u Hz, %u bit, %u channels\n", (int)cn, d + 4,
                z->dec.rate, z->dec.bits, z->dec.kanaele);
        player_format(z->p, z->dec.rate);
        return 0;
    }
    if (typ == FEHLER) {
        fprintf(stderr, "The server refuses the connection\n");
        return -1;
    }
    return 0;
}

static void sitzung(struct sitzung *z)
{
    static const uint8_t leer[8];
    uint8_t *d = NULL;
    size_t platz = 0;
    int64_t naechste = 0, zuletzt = zeit_us();

    z->laut_us = zuletzt;
    while (!z->p->beendet && !client_ruhe) {
        uint8_t k[KOPF];
        int64_t t = zeit_us();
        uint32_t n;
        int r;

        if (t >= naechste) {
            if (senden(z->s, ZEIT, ++z->zeit_id & 0xffff, leer, 8)) break;
            naechste = t + (z->zeit_id < ZEIT_ANFANG ? 50000 : 400000);
        }
        if (z->p->melden) {
            if (laut_melden(z->s, z->p)) break;
            z->laut_us = t;
        }
        if (z->kopf_us && verwaist(z, t)) break;
        if (t - zuletzt > STUMM_US) { fprintf(stderr, "Server does not answer\n"); break; }
        r = (int)((naechste - t) / 1000) + 1;
        r = netz_warten(z->s, r > 100 ? 100 : r);
        if (r < 0) break;
        if (r == 0) continue;
        if (netz_lesen(z->s, k, KOPF, 5000)) break;
        zuletzt = zeit_us();
        n = hole32(k + 22);
        if (n > MAX_NACHRICHT) { fprintf(stderr, "Invalid message\n"); break; }
        if (n + 1 > platz) {
            uint8_t *neu = realloc(d, n + 1);
            if (!neu) break;
            d = neu;
            platz = n + 1;
        }
        if (netz_lesen(z->s, d, n, 5000)) break;
        if (nachricht(z, hole16(k), k, d, n, zuletzt) < 0) break;
    }
    free(d);
}

void client_laufen(const struct client_optionen *o, struct player *p)
{
    int pause = 1;
    while (!p->beendet) {
        struct sitzung z;
        int64_t start = zeit_us();
        int i;
        memset(&z, 0, sizeof z);
        z.p = p;
        z.st = o->st;
        z.s = netz_verbinden(o->host, o->port, 5000);
        if (z.s >= 0) {
            fprintf(stderr, "Connected to %s:%s\n", o->host, o->port);
            zeitsync_neu(&z.zs);
            if (hallo(z.s, o) == 0) sitzung(&z);
            client_verbunden = 0;
            netz_schliessen(z.s);
            decoder_frei(&z.dec);
            player_format(p, 0);
            if (zeit_us() - start > 30000000) pause = 1;
        }
        if (p->beendet) break;
        if (z.umzug) continue;
        while (client_ruhe && !p->beendet) sleep(1);
        fprintf(stderr, "No connection, next try in %d s\n", pause);
        for (i = 0; i < pause && !p->beendet; i++) sleep(1);
        if (pause < 10) pause *= 2;
    }
}
