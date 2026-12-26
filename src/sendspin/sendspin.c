#include "sendspin.h"
#include "noise.h"
#include "ws.h"
#include "zeitfilter.h"
#include "../client.h"
#include "../cover.h"
#include "../decoder.h"
#include "../json.h"
#include "../mdns.h"
#include "../netz.h"
#include "../zeit.h"
#include "../zufall.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define RATE 48000
#define KAPAZITAET 1000000          /* so viele Bytes kodierten Ton darf der Server vorausschicken */
#define VORRAT_US 1000000           /* so viel wird davon dekodiert bereitgehalten: PCM braucht viel Speicher */
#define VOR 14                      /* Platz fuer den WebSocket-Kopf */
#define AUS_MAX 3000
#define SALVE 8                     /* Zeitanfragen je Messung; verlangt sind mindestens 8 */
#define KOPPLUNG_US 120000000
#define COVER_MAX 100000            /* ein PNG dieser Groesse ist auch unkomprimiert kleiner */

enum { R_PLAYER = 1, R_STEUERUNG = 2, R_TITEL = 4, R_COVER = 8 };
static const char *const rollen[] = {"player@v1", "controller@v1", "metadata@v1", "artwork@v1"};
#define ROLLEN 4

volatile int sendspin_wartet;

/* Kodierter Ton und Formatwechsel in der Reihenfolge des Eintreffens */
struct stueck { struct stueck *naechstes; int64_t ts, bis; size_t n; int format; uint8_t d[]; };

struct sitzung {
    const struct sendspin_optionen *o;
    struct player *p;
    struct steuerung *st;
    struct ws ws;
    struct noise_kanal kanal;
    uint8_t h[32], server[32];
    int verschluesselt;
    char kategorie;                 /* l = gekoppelt, p = Kopplungsschluessel, s = ohne Kopplung */
    int begruesst, aktiv, gesperrt; /* gesperrt: neue Schluessel, noch kein server/activate */
    int rollen, wiedergabe, strom, zustand_offen;
    int kopplungen, koppelt;
    uint8_t neuer_psk[32];
    int64_t koppelt_seit;
    struct zeitfilter zf;
    struct { int laeuft, n, ausfaelle; int64_t t1, beginn, naechste, fehler, m[4]; } salve;
    struct stueck *erstes, *letztes;
    size_t bytes;
    struct decoder dec;
    int dekodierfehler;
    int kann_spielen, kann_pause, kann_stopp, kann_vor, kann_zurueck, gruppe_spielt;
    struct { int da, neu; int64_t ts; char titel[128], interpret[128]; } titel;     /* geplanter Wechsel */
    struct { int strom, laeuft, wartet; int64_t ts; size_t n, da; uint8_t *d; } cover;     /* laeuft: Teile fehlen noch; wartet: noch nicht gezeigt */
    uint8_t *teile;                 /* zerlegte grosse Nachricht */
    size_t teile_n;
    int teile_art;                  /* -1 = keine begonnen */
    uint8_t aus[VOR + 1 + AUS_MAX + NOISE_MAC];
};

/* ---- Senden ---- */

static int kanal_senden(struct sitzung *z, size_t n)    /* n Bytes JSON liegen ab aus + VOR + 1 */
{
    z->aus[VOR] = 0;
    noise_zu(&z->kanal.senden, z->aus + VOR, n + 1, z->aus + VOR);
    return ws_senden(&z->ws, WS_BINAER, z->aus + VOR, n + 1 + NOISE_MAC);
}

static int senden(struct sitzung *z, const char *f, ...)
{
    va_list a;
    int n;
    va_start(a, f);
    n = vsnprintf((char *)z->aus + VOR + 1, AUS_MAX, f, a);
    va_end(a);
    if (n < 0 || n >= AUS_MAX) return -1;
    return z->verschluesselt ? kanal_senden(z, (size_t)n) : ws_senden(&z->ws, WS_TEXT, z->aus + VOR + 1, (size_t)n);
}

static int abschied(struct sitzung *z, const char *grund)
{
    fprintf(stderr, "Sendspin: closed (%s)\n", grund);
    senden(z, "{\"type\":\"client/goodbye\",\"payload\":{\"reason\":\"%s\"}}", grund);
    return -1;
}

static int hallo(struct sitzung *z)
{
    return senden(z, "{\"type\":\"client/hello\",\"payload\":{\"name\":\"%s\",\"device_info\":{\"product_name\":\"Squeezebox Radio\","
        "\"manufacturer\":\"Logitech\",\"software_version\":\"0.1.0\",\"mac_address\":\"%s\"},"
        "\"supported_roles\":[\"player@v1\",\"controller@v1\",\"metadata@v1\",\"artwork@v1\"],"
        "\"player@v1_support\":{\"supported_formats\":["
        "{\"codec\":\"flac\",\"channels\":2,\"sample_rate\":%d,\"bit_depth\":16},"
        "{\"codec\":\"pcm\",\"channels\":2,\"sample_rate\":%d,\"bit_depth\":16}],\"buffer_capacity\":%d},"
        "\"supported_pair_methods\":{\"pairing_psk\":{}},\"unpaired_access\":{\"enabled\":true}}}",
        z->o->name, z->o->mac, RATE, RATE, KAPAZITAET);
}

static int zustand(struct sitzung *z)
{
    char s[500] = "";
    z->zustand_offen = z->p->melden = 0;
    if (z->rollen & R_PLAYER)
        snprintf(s, sizeof s, ",\"player\":{\"volume\":%d,\"muted\":%s,\"output_delay_ms\":0,\"required_lead_time_ms\":1000,"
                 "\"min_buffer_ms\":500,\"supported_commands\":[\"volume\",\"mute\"]}", z->p->laut, z->p->stumm ? "true" : "false");
    if (z->rollen & R_COVER)
        snprintf(s + strlen(s), sizeof s - strlen(s), ",\"artwork\":{\"channels\":[{\"source\":\"album\",\"format\":\"png\",\"width\":%d,\"height\":%d}]}", COVER, COVER);
    return senden(z, "{\"type\":\"client/state\",\"payload\":{\"available\":true%s}}", s);
}

static int befehl(struct sitzung *z, const char *b)
{
    const char *c = NULL;
    if (!strcmp(b, "next")) c = z->kann_vor ? "next" : NULL;
    else if (!strcmp(b, "previous")) c = z->kann_zurueck ? "previous" : NULL;
    else if (!z->gruppe_spielt) c = z->kann_spielen ? "play" : NULL;
    else c = z->kann_pause ? "pause" : z->kann_stopp ? "stop" : NULL;
    if (!c || !(z->rollen & R_STEUERUNG)) return 0;
    return senden(z, "{\"type\":\"client/command\",\"payload\":{\"controller\":{\"command\":\"%s\"}}}", c);
}

/* ---- Schluesselaustausch ---- */

/* Liest Nachricht 1 (base64url) und antwortet. neu: innerhalb einer laufenden Verbindung */
static int handschlag(struct sitzung *z, const char *payload, const void *prolog, size_t pn, int neu)
{
    char t[2048], art[4], kennung[64];
    uint8_t d[1536], klar[1536], id[32], soll[32], f[32], antwort[2 + 32 + NOISE_MAC];
    const uint8_t *psk = NULL;
    struct noise n;
    struct noise_kanal k;
    int l, i;

    if (!json_text(json_feld(payload, "data"), t, sizeof t) || (l = b64_lesen(t, d, sizeof d)) < 0) return -1;
    noise_neu(&n, 1, z->o->k->geheim, z->server, prolog, pn);
    if ((l = noise_lesen1(&n, d, (size_t)l, klar)) < 0) { fprintf(stderr, "Sendspin: invalid key exchange\n"); return -1; }
    klar[l] = 0;
    if (!json_text(json_feld((char *)klar, "psk_category"), art, sizeof art) ||
        !json_text(json_feld((char *)klar, "psk_id"), kennung, sizeof kennung) || b64_lesen(kennung, id, 32) != 32) return -1;
    if (!strcmp(art, "lt")) {
        z->kategorie = 'l';
        for (i = 0; i < SERVER_MAX && !psk; i++) if (z->o->k->server[i].da) {
            psk_kennung(z->o->k->server[i].psk, soll);
            if (memcmp(soll, id, 32)) continue;
            if (memcmp(z->o->k->server[i].server, z->server, 32)) return -1;    /* Schluessel eines anderen Servers */
            psk = z->o->k->server[i].psk;
        }
    } else if (!strcmp(art, "pr")) {
        z->kategorie = 'p';
        psk_kennung(z->o->k->kopplung, soll);
        if (!memcmp(soll, id, 32)) psk = z->o->k->kopplung;
    } else if (!strcmp(art, "sn")) {
        z->kategorie = 's';
        psk_kennung(sentinel_psk, soll);
        if (!memcmp(soll, id, 32)) psk = sentinel_psk;
    } else return -1;
    if (!psk) {
        if (neu) return -1;
        z->kategorie = 's';             /* der Server merkt daran, dass uns sein Schluessel fehlt */
        psk = sentinel_psk;
    }
    if (zufall(f, 32)) return -1;
    noise_schreiben2(&n, f, psk, "{}", 2, antwort, &k);
    memset(f, 0, sizeof f);
    b64_schreiben(antwort, sizeof antwort, t);
    if (senden(z, "{\"type\":\"noise/handshake\",\"payload\":{\"data\":\"%s\"}}", t)) return -1;
    z->kanal = k;
    memcpy(z->h, n.h, 32);
    z->kopplungen = z->koppelt = 0;
    z->verschluesselt = 1;
    return 0;
}

/* Wartet auf die naechste Klartextnachricht dieses Typs; Ergebnis gilt bis zum naechsten Lesen */
static const char *klartext(struct sitzung *z, const char *typ, int64_t ende)
{
    for (;;) {
        uint8_t *d;
        size_t n;
        int art, r = ws_holen(&z->ws, &art, &d, &n);
        if (r < 0) return NULL;
        if (r) {
            char t[64], g[64];
            if (art != WS_TEXT || n > 16384) return NULL;
            d[n] = 0;
            if (json_text(json_feld((char *)d, "type"), t, sizeof t) && !strcmp(t, typ)) return (char *)d;
            json_text(json_feld(json_feld((char *)d, "payload"), "reason"), g, sizeof g);
            fprintf(stderr, "Sendspin: %s instead of %s %s\n", t, typ, g);
            return NULL;
        }
        if (zeit_us() > ende || z->p->beendet) return NULL;
        r = netz_warten(z->ws.s, 100);
        if (r < 0 || (r > 0 && ws_nachladen(&z->ws))) return NULL;
    }
}

static int anmelden(struct sitzung *z)
{
    static char prolog[256 + 16385];
    char id[B64_32], sid[64];
    const char *j;
    int64_t v, ende = zeit_us() + 10000000;
    int n;
    size_t l;
    b64_schreiben(z->o->k->oeffentlich, 32, id);
    n = snprintf(prolog, 256, "{\"type\":\"client/init\",\"payload\":{\"client_id\":\"%s\",\"version\":1,"
                 "\"suite\":\"25519_ChaChaPoly_SHA256\"}}", id);
    if (senden(z, "%s", prolog) || !(j = klartext(z, "server/init", ende))) return -1;
    if (!json_zahl(json_feld(json_feld(j, "payload"), "version"), &v) || v != 1 ||
        !json_text(json_feld(json_feld(j, "payload"), "server_id"), sid, sizeof sid) || b64_lesen(sid, z->server, 32) != 32) return -1;
    l = strlen(j);
    memcpy(prolog + n, j, l);
    if (!(j = klartext(z, "noise/handshake", ende))) return -1;
    return handschlag(z, json_feld(j, "payload"), prolog, (size_t)n + l, 0);
}

/* ---- Ton ---- */

static void stuecke_weg(struct sitzung *z, int64_t ab)      /* INT64_MIN: alles, auch Formatwechsel */
{
    struct stueck **s = &z->erstes, *x;
    z->letztes = NULL;
    while ((x = *s)) {
        if (ab == INT64_MIN || (!x->format && x->ts >= ab)) { z->bytes -= x->n; *s = x->naechstes; free(x); continue; }
        if (!x->format && x->bis > ab) x->bis = ab;
        z->letztes = x;
        s = &x->naechstes;
    }
    player_leeren(z->p, ab);
}

static int stueck_dazu(struct sitzung *z, int format, int64_t ts, const uint8_t *d, size_t n)
{
    struct stueck *x;
    if (z->bytes + n > 2 * KAPAZITAET || !(x = malloc(sizeof *x + n))) { fprintf(stderr, "Sendspin: too much audio ahead\n"); return -1; }
    x->naechstes = NULL; x->ts = ts; x->bis = INT64_MAX; x->n = n; x->format = format;
    memcpy(x->d, d, n);
    if (z->letztes) z->letztes->naechstes = x; else z->erstes = x;
    z->letztes = x;
    z->bytes += n;
    return 0;
}

/* Dekodiert das naechste Stueck */
static int dekodieren(struct sitzung *z)
{
    struct stueck *x = z->erstes;
    int r = 0;
    if (!(z->erstes = x->naechstes)) z->letztes = NULL;
    z->bytes -= x->n;
    if (x->format) {
        z->dekodierfehler = 0;
        if (!x->n) decoder_pcm16(&z->dec, RATE, 2);
        else if (decoder_kopf(&z->dec, "flac", 4, x->d, x->n) || z->dec.rate != RATE || z->dec.kanaele != 2 || z->dec.bits != 16) {
            fprintf(stderr, "Sendspin: invalid FLAC header\n");
            r = -1;
        }
        if (!r && z->p->rate != RATE) player_format(z->p, RATE);
    } else {
        long f = z->dec.art == D_KEINER ? 0 : decoder_daten(&z->dec, x->d, x->n);
        if (f < 0 && !z->dekodierfehler++) fprintf(stderr, "Audio block cannot be decoded\n");
        if (x->bis != INT64_MAX && f > (x->bis - x->ts) * RATE / 1000000) f = (long)((x->bis - x->ts) * RATE / 1000000);
        if (f > 0) r = player_daten(z->p, x->ts, z->dec.aus, (unsigned)f);
    }
    free(x);
    return r;
}

static int strom_start(struct sitzung *z, const char *j)
{
    const char *p = json_feld(j, "player");
    char codec[16], kopf[100];
    uint8_t b[64];
    int64_t rate, kanaele, bits;
    int n = 0;
    if (!p || !(z->rollen & R_PLAYER) || !z->wiedergabe) return 0;
    if (!json_text(json_feld(p, "codec"), codec, sizeof codec) || !json_zahl(json_feld(p, "sample_rate"), &rate) ||
        !json_zahl(json_feld(p, "channels"), &kanaele) || !json_zahl(json_feld(p, "bit_depth"), &bits) ||
        rate != RATE || kanaele != 2 || bits != 16 || (strcmp(codec, "flac") && strcmp(codec, "pcm"))) {
        fprintf(stderr, "Sendspin: format was not agreed on\n");
        return -1;
    }
    if (*codec == 'f') {
        char *c;
        if (!json_text(json_feld(p, "codec_header"), kopf, sizeof kopf)) return -1;
        for (c = kopf; *c; c++) { if (*c == '+') *c = '-'; else if (*c == '/') *c = '_'; else if (*c == '=') { *c = 0; break; } }
        if ((n = b64_lesen(kopf, b, sizeof b)) != 42) return -1;
    }
    if (!z->strom) stuecke_weg(z, INT64_MIN);
    z->strom = 1;
    fprintf(stderr, "Stream: %s %d Hz, 16 bit\n", codec, RATE);
    return stueck_dazu(z, 1, 0, b, (size_t)n);
}

static int64_t be64(const uint8_t *p)
{
    uint64_t v = 0;
    int i;
    for (i = 0; i < 8; i++) v = v << 8 | p[i];
    return (int64_t)v;
}

/* ---- Nachrichten ---- */

static void titel_setzen(struct sitzung *z, const char *titel, const char *interpret)
{
    pthread_mutex_lock(&z->st->m);
    snprintf(z->st->titel, sizeof z->st->titel, "%s", titel);
    snprintf(z->st->interpret, sizeof z->st->interpret, "%s", interpret);
    pthread_mutex_unlock(&z->st->m);
    z->titel.da = 0;
}

static void cover_verwerfen(struct sitzung *z)
{
    free(z->cover.d);
    z->cover.d = NULL;
    z->cover.laeuft = z->cover.wartet = 0;
}

static void cover_ende(struct sitzung *z)
{
    cover_verwerfen(z);
    z->cover.strom = 0;
    cover_setzen(NULL, 0);
}

/* Ankuendigung, Teil oder Abbruch, ab dem Byte mit den Merkern */
static int cover_nachricht(struct sitzung *z, const uint8_t *d, size_t n)
{
    if (n < 1 || (d[0] & 0xfc) || d[0] == 3) return -1;
    if (!z->cover.strom) return 0;
    if (d[0] == 1) {
        if (n != 1) return -1;
        cover_verwerfen(z);
        return 0;
    }
    if (d[0] == 2) {
        if (n != 13 || z->cover.laeuft) return -1;
        cover_verwerfen(z);
        z->cover.ts = be64(d + 1);
        z->cover.n = (size_t)d[9] << 24 | (size_t)d[10] << 16 | (size_t)d[11] << 8 | d[12];
        z->cover.da = 0;
        z->cover.wartet = 1;
        z->cover.laeuft = z->cover.n > 0;
        if (z->cover.n && z->cover.n <= COVER_MAX) z->cover.d = malloc(z->cover.n);     /* sonst nur mitzaehlen */
        return 0;
    }
    n--;
    if (!z->cover.laeuft || n > z->cover.n - z->cover.da) return -1;
    if (z->cover.d) memcpy(z->cover.d + z->cover.da, d + 1, n);
    z->cover.da += n;
    z->cover.laeuft = z->cover.da < z->cover.n;
    return 0;
}

static void steuerbar(struct sitzung *z, const char *liste)
{
    z->kann_spielen = json_enthaelt(liste, "play");
    z->kann_pause = json_enthaelt(liste, "pause");
    z->kann_stopp = json_enthaelt(liste, "stop");
    z->kann_vor = json_enthaelt(liste, "next");
    z->kann_zurueck = json_enthaelt(liste, "previous");
    pthread_mutex_lock(&z->st->m);
    z->st->steuerbar = z->kann_spielen || z->kann_pause || z->kann_stopp || z->kann_vor || z->kann_zurueck;
    pthread_mutex_unlock(&z->st->m);
}

static void rollen_setzen(struct sitzung *z, int neu)
{
    int weg = z->rollen & ~neu, dazu = neu & ~z->rollen;
    if (weg & R_TITEL) titel_setzen(z, "", "");
    if (weg & R_COVER) cover_ende(z);
    if (weg & R_STEUERUNG) steuerbar(z, NULL);
    if (dazu & R_TITEL) z->titel.neu = 1;
    if (dazu) z->zustand_offen = 1;
    if (neu != z->rollen) fprintf(stderr, "Sendspin: %s\n", neu ? "approved" : "waiting for approval");
    z->rollen = neu;
    client_verbunden = neu != 0;
    sendspin_wartet = !neu;
}

static int aktivieren(struct sitzung *z, const char *j)
{
    const char *akt = json_feld(j, "activities"), *r = json_feld(j, "active_roles"), *x;
    int koppeln = json_enthaelt(akt, "pairing"), neu = r || !z->aktiv ? 0 : z->rollen, i;
    char methode[32], psk[B64_32];

    if (!akt || *akt != '[') return -1;
    for (x = json_erstes(r); x; x = json_naechstes(x)) {
        for (i = 0; i < ROLLEN && !json_gleich(x, rollen[i]); i++) ;
        if (i == ROLLEN) return abschied(z, "unauthorized");
        neu |= 1 << i;
    }
    if (koppeln && z->kategorie == 'l') return abschied(z, "unauthorized");
    if (z->koppelt) { memset(z->neuer_psk, 0, 32); z->koppelt = 0; }
    if (koppeln) {
        z->kopplungen++;
        json_text(json_feld(json_feld(j, "pairing"), "method"), methode, sizeof methode);
        if (z->kategorie != 'p' || strcmp(methode, "pairing_psk")) {
            z->gesperrt = 0;
            return senden(z, "{\"type\":\"pair/abort\",\"payload\":{\"pairing_index\":%d,\"reason\":\"method_not_supported\"}}", z->kopplungen);
        }
    }
    z->gesperrt = 0;
    z->wiedergabe = json_enthaelt(akt, "playback");
    if (z->strom && (!z->wiedergabe || !(neu & R_PLAYER))) { z->strom = 0; stuecke_weg(z, INT64_MIN); }
    if (!z->aktiv && !neu) fprintf(stderr, "Sendspin: waiting for approval\n");
    z->aktiv = 1;
    rollen_setzen(z, neu);
    if (!koppeln) return 0;
    if (zufall(z->neuer_psk, 32)) return -1;
    z->koppelt = 1;
    z->koppelt_seit = zeit_us();
    b64_schreiben(z->neuer_psk, 32, psk);
    return senden(z, "{\"type\":\"client/pair-init\",\"payload\":{\"pairing_index\":%d}}", z->kopplungen) ||
           senden(z, "{\"type\":\"client/pair-finalize\",\"payload\":{\"long_term_psk\":\"%s\"}}", psk) ? -1 : 0;
}

static int zeit_fragen(struct sitzung *z)
{
    z->salve.t1 = zeit_us();
    return senden(z, "{\"type\":\"client/time\",\"payload\":{\"client_transmitted\":%lld}}", (long long)z->salve.t1);
}

static int zeit_antwort(struct sitzung *z, const char *j)
{
    int64_t t1, t2, t3, t4 = z->ws.empfangen, f;
    if (!json_zahl(json_feld(j, "client_transmitted"), &t1) || !json_zahl(json_feld(j, "server_received"), &t2) ||
        !json_zahl(json_feld(j, "server_transmitted"), &t3)) return -1;
    if (!z->salve.laeuft || t1 != z->salve.t1) return 0;
    f = zf_fehler(t1, t2, t3, t4);
    if (f > 0 && (!z->salve.fehler || f < z->salve.fehler)) {
        z->salve.fehler = f;
        z->salve.m[0] = t1; z->salve.m[1] = t2; z->salve.m[2] = t3; z->salve.m[3] = t4;
    }
    if (++z->salve.n < SALVE) return z->gesperrt ? 0 : zeit_fragen(z);
    if (z->salve.fehler) zf_messung(&z->zf, z->salve.m[0], z->salve.m[1], z->salve.m[2], z->salve.m[3]);
    z->salve.laeuft = z->salve.ausfaelle = 0;
    z->salve.naechste = z->salve.beginn + (z->zf.anzahl < 3 ? 0 : z->zf.anzahl < 12 ? 1000000 : 5000000);
    return 0;
}

static int titel_neu(struct sitzung *z, const char *j)
{
    int64_t t = zeit_us();
    if (!json_zahl(json_feld(j, "timestamp"), &z->titel.ts)) return -1;
    json_text(json_feld(j, "title"), z->titel.titel, sizeof z->titel.titel);
    json_text(json_feld(j, "artist"), z->titel.interpret, sizeof z->titel.interpret);
    z->titel.da = 1;
    if (z->titel.neu || z->titel.ts <= t + zf_diff(&z->zf, t)) titel_setzen(z, z->titel.titel, z->titel.interpret);
    z->titel.neu = 0;
    return 0;
}

static int json_nachricht(struct sitzung *z, const char *d)
{
    const char *j = json_feld(d, "payload"), *x;
    char typ[48];
    int64_t v;
    if (!j || *j != '{' || !json_text(json_feld(d, "type"), typ, sizeof typ)) return -1;
    if (!strcmp(typ, "server/time")) return zeit_antwort(z, j);
    if (!strcmp(typ, "noise/handshake")) {
        uint8_t h[32];
        memcpy(h, z->h, 32);
        z->salve.laeuft = 0;            /* offene Zeitanfragen beantwortet der Server jetzt nicht mehr */
        z->salve.naechste = zeit_us();
        z->gesperrt = 1;
        return handschlag(z, j, h, 32, 1);
    }
    if (!strcmp(typ, "server/hello")) {
        char name[65];
        if (z->begruesst++) return -1;
        json_text(json_feld(j, "name"), name, sizeof name);
        fprintf(stderr, "Sendspin: connected to %s%s\n", name, z->kategorie == 'l' ? " (paired)" : "");
        return hallo(z);
    }
    if (!strcmp(typ, "server/activate")) return z->begruesst ? aktivieren(z, j) : -1;
    if (!strcmp(typ, "stream/start")) {
        if ((z->rollen & R_COVER) && json_feld(j, "artwork")) z->cover.strom = 1;
        return strom_start(z, j);
    }
    if (!strcmp(typ, "stream/clear") || !strcmp(typ, "stream/end")) {
        x = json_feld(j, "roles");
        if (typ[7] == 'e' && z->cover.strom && (!x || json_enthaelt(x, "artwork"))) cover_ende(z);
        if (!z->strom || (x && !json_enthaelt(x, "player"))) return 0;
        if (typ[7] == 'e') { z->strom = 0; fprintf(stderr, "Stream: end\n"); stuecke_weg(z, INT64_MIN); return 0; }
        if (json_zahl(json_feld(j, "from_timestamp"), &v)) { stuecke_weg(z, v); return 0; }
        /* Alles verwerfen, aber das zuletzt gemeldete Format behalten */
        while (z->erstes && z->erstes->format) if (dekodieren(z)) return -1;
        {
            struct stueck *s, *format = NULL;
            for (s = z->erstes; s; s = s->naechstes) if (s->format) format = s;
            if (format) {
                struct stueck *neu = malloc(sizeof *neu + format->n);
                if (!neu) return -1;
                memcpy(neu, format, sizeof *neu + format->n);
                stuecke_weg(z, INT64_MIN);
                neu->naechstes = NULL;
                z->erstes = z->letztes = neu;
                z->bytes = neu->n;
            } else stuecke_weg(z, INT64_MIN);
        }
        return 0;
    }
    if (!strcmp(typ, "server/state")) {
        if ((z->rollen & R_STEUERUNG) && (x = json_feld(j, "controller"))) steuerbar(z, json_feld(x, "supported_commands"));
        if ((z->rollen & R_TITEL) && (x = json_feld(j, "metadata"))) return titel_neu(z, x);
        return 0;
    }
    if (!strcmp(typ, "group/update")) {
        z->gruppe_spielt = json_gleich(json_feld(j, "playback_state"), "playing");
        pthread_mutex_lock(&z->st->m);
        z->st->spielt = z->gruppe_spielt;
        pthread_mutex_unlock(&z->st->m);
        return 0;
    }
    if (!strcmp(typ, "server/command") && (z->rollen & R_PLAYER) && (x = json_feld(j, "player"))) {
        const char *m = json_feld(x, "mute");
        if (json_gleich(json_feld(x, "command"), "volume") && json_zahl(json_feld(x, "volume"), &v)) player_laut(z->p, (int)(v < 0 ? 0 : v > 100 ? 100 : v), z->p->stumm);
        else if (json_gleich(json_feld(x, "command"), "mute") && m) player_laut(z->p, z->p->laut, *m == 't');
        return 0;
    }
    if (!strcmp(typ, "server/pair-finalize") && z->koppelt) {
        int r = schluessel_server(z->o->k, z->o->pfad, z->server, z->neuer_psk);
        memset(z->neuer_psk, 0, 32);
        z->koppelt = 0;
        fprintf(stderr, r ? "Sendspin: pairing not saved\n" : "Sendspin: paired\n");
        return r;
    }
    if (!strcmp(typ, "pair/abort")) { memset(z->neuer_psk, 0, 32); z->koppelt = 0; return 0; }
    if (!strcmp(typ, "server/unpair") && z->kategorie == 'l') {
        schluessel_server(z->o->k, z->o->pfad, z->server, NULL);
        return abschied(z, "unpaired");
    }
    return 0;                           /* Unbekanntes ist laut Beschreibung zu uebergehen */
}

/* d[n] ist beschreibbar */
static int inhalt(struct sitzung *z, int art, uint8_t *d, size_t n)
{
    if (art == 0) {
        d[n] = 0;
        return json_nachricht(z, (char *)d);
    }
    if (art == 4 && (z->rollen & R_PLAYER)) {
        if (n < 12) return -1;
        return z->strom ? stueck_dazu(z, 0, be64(d), d + 12, n - 12) : 0;
    }
    if (art == 8 && (z->rollen & R_COVER)) return cover_nachricht(z, d, n);
    return 0;
}

static int nachricht(struct sitzung *z, int art, uint8_t *d, size_t n)
{
    long l;
    size_t k;
    if (art != WS_BINAER || (l = noise_auf(&z->kanal.lesen, d, n)) < 1) { fprintf(stderr, "Sendspin: invalid message\n"); return -1; }
    if (d[0] != 1) return z->teile_art >= 0 ? -1 : inhalt(z, d[0], d + 1, (size_t)l - 1);
    /* Teil einer grossen Nachricht: Bit 1 erster, Bit 0 letzter */
    if (l < 2 || (d[1] & 0xfc) || !(d[1] & 2) != (z->teile_art >= 0)) return -1;
    k = 2;
    if (d[1] & 2) {
        if (l < 3 || d[2] == 1) return -1;
        z->teile_art = d[2];
        z->teile_n = 0;
        k = 3;
    }
    if (z->teile_n + (size_t)l - k > 262144) return -1;
    {
        uint8_t *neu = realloc(z->teile, z->teile_n + (size_t)l - k + 1);
        if (!neu) return -1;
        z->teile = neu;
    }
    memcpy(z->teile + z->teile_n, d + k, (size_t)l - k);
    z->teile_n += (size_t)l - k;
    if (d[1] & 1) {
        int a = z->teile_art;
        z->teile_art = -1;
        return inhalt(z, a, z->teile, z->teile_n);
    }
    return 0;
}

static int faelliges(struct sitzung *z, int64_t t)
{
    const char *b;
    if (z->zf.anzahl) player_uhr(z->p, zf_diff(&z->zf, t));
    if (z->titel.da && z->titel.ts <= t + zf_diff(&z->zf, t)) titel_setzen(z, z->titel.titel, z->titel.interpret);
    if (z->cover.wartet && !z->cover.laeuft && !z->salve.laeuft && z->cover.ts <= t + zf_diff(&z->zf, t)) {
        if (cover_setzen(z->cover.d, z->cover.d ? z->cover.n : 0)) fprintf(stderr, "Sendspin: cover cannot be decoded\n");
        cover_verwerfen(z);
    }
    if (z->gesperrt || !z->aktiv) return 0;
    if (z->salve.laeuft && t - z->salve.t1 > 2000000) {
        z->salve.laeuft = 0;
        z->salve.naechste = t + 500000;
        if (++z->salve.ausfaelle > 3) { fprintf(stderr, "Server does not answer\n"); return -1; }
    }
    if (!z->salve.laeuft && t >= z->salve.naechste) {
        z->salve.laeuft = 1;
        z->salve.n = 0;
        z->salve.fehler = 0;
        z->salve.beginn = t;
        if (zeit_fragen(z)) return -1;
    }
    if (z->rollen && z->zf.anzahl && (z->zustand_offen || z->p->melden) && zustand(z)) return -1;
    if ((b = z->st->befehl)) {
        z->st->befehl = NULL;
        if (befehl(z, b)) return -1;
    }
    if (z->koppelt && t - z->koppelt_seit > KOPPLUNG_US) {
        z->koppelt = 0;
        return senden(z, "{\"type\":\"pair/abort\",\"payload\":{\"pairing_index\":%d,\"reason\":\"attempt_timeout\"}}", z->kopplungen);
    }
    return 0;
}

static void sitzung(struct sitzung *z)
{
    int64_t takt = 0, beginn = zeit_us();
    while (!z->p->beendet) {
        uint8_t *d;
        size_t n;
        int art, r, voll;
        int64_t t = zeit_us(), vorrat;

        if (t >= takt || z->p->melden || z->st->befehl || z->zustand_offen) {
            if (faelliges(z, t)) return;
            takt = t + 50000;
        }
        if (!z->aktiv && t - beginn > 30000000) { fprintf(stderr, "Server does not answer\n"); return; }
        r = ws_holen(&z->ws, &art, &d, &n);
        if (r < 0) return;
        if (r) { if (nachricht(z, art, d, n)) return; continue; }
        /* Waehrend einer Zeitmessung nur dekodieren, wenn es noetig ist: es verzoegert die Messung */
        vorrat = z->erstes ? player_vorrat_us(z->p) : 0;
        voll = !z->erstes || vorrat > (z->salve.laeuft ? VORRAT_US / 2 : VORRAT_US);
        r = netz_warten(z->ws.s, voll ? 20 : 0);
        if (r < 0) return;
        if (r) { if (ws_nachladen(&z->ws)) { fprintf(stderr, "Sendspin: server disconnected\n"); return; } }
        if (!voll && (!r || vorrat < VORRAT_US / 4) && dekodieren(z)) return;
    }
    abschied(z, "shutdown");
}

static int ziel_finden(const struct sendspin_optionen *o, char *host, char *port, char *pfad)
{
    struct dienst d;
    const char *c = strrchr(o->server, ':');
    if (*o->server) {
        size_t l = c ? (size_t)(c - o->server) : strlen(o->server);
        snprintf(host, 64, "%.*s", (int)l, o->server);
        snprintf(port, 8, "%s", c ? c + 1 : "8927");
        strcpy(pfad, "/sendspin");
        return 0;
    }
    if (mdns_suchen("_sendspin-server._tcp.local", &d, 4000)) { fprintf(stderr, "No Music Assistant found on the network\n"); return -1; }
    strcpy(host, d.host);
    strcpy(port, d.port);
    strcpy(pfad, *d.pfad ? d.pfad : "/sendspin");
    return 0;
}

void sendspin_laufen(const struct sendspin_optionen *o, struct player *p, struct steuerung *st)
{
    static struct sitzung z;            /* gross wegen der Empfangspuffer */
    int pause = 1, i;
    while (!p->beendet) {
        char host[64], port[8], pfad[64];
        int64_t start = zeit_us();
        int s = -1;
        memset(&z, 0, sizeof z);
        z.o = o; z.p = p; z.st = st; z.teile_art = -1;
        if (!ziel_finden(o, host, port, pfad) && (s = netz_verbinden(host, port, 5000)) >= 0) {
            fprintf(stderr, "Sendspin: %s:%s\n", host, port);
            if (ws_oeffnen(&z.ws, s, host, port, pfad)) fprintf(stderr, "Sendspin: no WebSocket\n");
            else if (anmelden(&z)) fprintf(stderr, "Sendspin: handshake failed\n");
            else sitzung(&z);
            netz_schliessen(s);
            stuecke_weg(&z, INT64_MIN);
            titel_setzen(&z, "", "");
            steuerbar(&z, NULL);
            cover_ende(&z);
            decoder_frei(&z.dec);
            free(z.teile);
            client_verbunden = sendspin_wartet = 0;
            if (zeit_us() - start > 30000000) pause = 1;
        }
        memset(&z.kanal, 0, sizeof z.kanal);
        if (p->beendet) break;
        fprintf(stderr, "No connection, next try in %d s\n", pause);
        for (i = 0; i < pause && !p->beendet; i++) sleep(1);
        if (pause < 10) pause *= 2;
    }
}
