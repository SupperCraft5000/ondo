/* Ganzer Sendspin-Client gegen einen nachgestellten Server, mit simuliertem Audiogeraet.
 * Der Server zaehlt die Frames in den Samples durch, daher ist die Abweichung direkt messbar.
 *   sendspin_test PORT PPM ZITTERN_MS ABBRUCH [FLAC1 FLAC2]
 *   sendspin_test roh DATEI1 DATEI2        schreibt das Zaehlmuster (s16le) zum Kodieren mit Bloecken zu 1200 Frames */
#include <winsock2.h>
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../src/ausgabe.h"
#include "../../src/client.h"
#include "../../src/cover.h"
#include "../../src/flac.h"
#include "../../src/json.h"
#include "../../src/mdns.h"
#include "../../src/netz.h"
#include "../../src/sendspin/noise.h"
#include "../../src/sendspin/sendspin.h"
#include "../../src/zeit.h"

#define RATE 48000
#define N 1200                      /* 25 ms je Block */
#define KAP 1000000
#define DAUER_S 24
volatile int client_verbunden;
static struct player pl;
static struct steuerung st = {.m = PTHREAD_MUTEX_INITIALIZER};
static struct schluessel sk;
static int64_t basis;               /* Serveruhr = zeit_us() - basis */
static int port, zittern, abbruch, fehler;
static double ppm;
static volatile int sprung_gehoert, vor_sprung_neu;
static volatile int64_t sprung;
static char pfad[64];
#define PRUEFE(x) do { if (!(x)) { printf("FEHLER Zeile %d: %s\n", __LINE__, #x); fehler = 1; } } while (0)
#define ABBRUCH(x) do { if (!(x)) { printf("FEHLER Zeile %d: %s\n", __LINE__, #x); exit(1); } } while (0)
static int64_t server_uhr(void) { return zeit_us() - basis; }

/* Vorab kodiertes Zaehlmuster: [0] ab FLAC_AB, [1] einen halben Block versetzt und als neu markiert */
#define FLAC_AB (1000LL * RATE)
#define FLAC_BLOECKE (45 * RATE / N)
static struct { uint8_t *d; size_t ort[FLAC_BLOECKE + 1]; } fl[2];
static int mit_flac;
static void muster(int16_t *z, int64_t idx, int neu, int n)
{
    int q;
    for (q = 0; q < n; q++) {
        z[2 * q] = (int16_t)((idx + q) & 0x3fff);
        z[2 * q + 1] = (int16_t)((idx + q) >> 14 | neu << 14);
    }
}
static void roh(const char *pfad_, int neu)
{
    static int16_t z[2 * N];
    FILE *f = fopen(pfad_, "wb");
    int i;
    for (i = 0; i < FLAC_BLOECKE; i++) { muster(z, FLAC_AB + (int64_t)i * N + neu * N / 2, neu, N); fwrite(z, 4, N, f); }
    fclose(f);
}
static void flac_lesen(const char *pfad_, int w)
{
    FILE *f = fopen(pfad_, "rb");
    struct flac x;
    long n, o = 4;
    int i, letzter;
    ABBRUCH(f && !fseek(f, 0, SEEK_END));
    n = ftell(f);
    rewind(f);
    fl[w].d = malloc((size_t)n);
    ABBRUCH(fread(fl[w].d, 1, (size_t)n, f) == (size_t)n && !flac_kopf(&x, fl[w].d, (size_t)n));
    fclose(f);
    do { uint8_t *b = fl[w].d + o; letzter = b[0] >> 7; o += 4 + (b[1] << 16 | b[2] << 8 | b[3]); } while (!letzter);
    for (i = 0; i < FLAC_BLOECKE; i++) {
        unsigned s_;
        long l = flac_frame(&x, fl[w].d + o, (size_t)(n - o), &s_);
        ABBRUCH(l > 0 && s_ == N);
        fl[w].ort[i] = (size_t)o;
        o += l;
    }
    fl[w].ort[i] = (size_t)o;
    flac_frei(&x);
}

/* ---- Server ---- */
static int s;
static struct noise_kanal k;
static uint8_t geheim[32], oeff[32], h[32], client[32], lt[32];
static int hat_lt, laut = -1, zustaende, zeiten, pause_befehle, pongs;

static void rahmen(int code, const uint8_t *d, size_t n, int letzter)
{
    uint8_t c[4];
    size_t l = n < 126 ? 2 : 4;
    c[0] = (uint8_t)(code | letzter << 7);
    c[1] = (uint8_t)(n < 126 ? n : 126); c[2] = (uint8_t)(n >> 8); c[3] = (uint8_t)n;
    netz_senden(s, c, l);
    netz_senden(s, d, n);
}
static void zu(int typ, const void *d, size_t n, int zerlegt)       /* verschluesselt senden */
{
    static uint8_t b[70000];
    b[0] = (uint8_t)typ;
    memcpy(b + 1, d, n);
    noise_zu(&k.senden, b, n + 1, b);
    n += 17;
    if (!zerlegt) { rahmen(2, b, n, 1); return; }
    rahmen(2, b, n / 2, 0);
    rahmen(9, (uint8_t *)"hallo", 5, 1);        /* Ping mitten in der Nachricht */
    rahmen(0, b + n / 2, n - n / 2, 1);
}
static void js(const char *j) { zu(0, j, strlen(j), 0); }
/* Liest eine Nachricht; Rueckgabe 0 = Verbindung zu Ende */
static char *lies(int klar)
{
    static uint8_t b[70000];
    for (;;) {
        uint8_t c[4], m[4];
        size_t n, i;
        long l;
        if (netz_lesen(s, c, 2, 3000)) return NULL;
        ABBRUCH(c[1] & 0x80);
        n = c[1] & 127;
        if (n == 126) { if (netz_lesen(s, c + 2, 2, 1000)) return NULL; n = c[2] << 8 | c[3]; }
        if (netz_lesen(s, m, 4, 1000) || netz_lesen(s, b, n, 1000)) return NULL;
        for (i = 0; i < n; i++) b[i] ^= m[i & 3];
        if ((c[0] & 15) == 10) { pongs++; PRUEFE(n == 5 && !memcmp(b, "hallo", 5)); continue; }
        if (klar) { ABBRUCH(c[0] == 0x81); b[n] = 0; return (char *)b; }
        ABBRUCH(c[0] == 0x82 && (l = noise_auf(&k.lesen, b, n)) > 0 && b[0] == 0);
        b[l] = 0;
        return (char *)b + 1;
    }
}
static int ist(const char *j, const char *typ) { return j && json_gleich(json_feld(j, "type"), typ); }

static void nachricht1(struct noise *z, const char *art, const uint8_t psk[32], const void *prolog, size_t n, char *aus)
{
    static uint8_t f = 7;
    uint8_t e[32], id[32], b[256];
    char i[B64_32], t[512];
    int l;
    memset(e, f++, 32);
    psk_kennung(psk, id);
    b64_schreiben(id, 32, i);
    l = sprintf(t, "{\"psk_id\":\"%s\",\"psk_category\":\"%s\"}", i, art);
    noise_neu(z, 0, geheim, client, prolog, n);
    noise_schreiben1(z, e, t, (size_t)l, b);
    b64_schreiben(b, (size_t)l + 48, t);
    sprintf(aus, "{\"type\":\"noise/handshake\",\"payload\":{\"data\":\"%s\"}}", t);
}
static int nachricht2(struct noise *z, const uint8_t psk[32], const char *j)
{
    uint8_t b[256], klar[256];
    char t[512];
    int l;
    ABBRUCH(ist(j, "noise/handshake") && json_text(json_feld(json_feld(j, "payload"), "data"), t, sizeof t));
    l = b64_lesen(t, b, sizeof b);
    if (l < 0 || noise_lesen2(z, psk, b, (size_t)l, klar, &k) != 2 || memcmp(klar, "{}", 2)) return -1;
    memcpy(h, z->h, 32);
    return 0;
}
static void umschluesseln(const char *art, const uint8_t psk[32])
{
    struct noise z;
    char t[1024];
    char *j;
    nachricht1(&z, art, psk, h, 32, t);
    js(t);
    while ((j = lies(0)) && !ist(j, "noise/handshake")) ;
    ABBRUCH(j && !nachricht2(&z, psk, j));
}
static void verarbeiten(const char *j)
{
    char t[300];
    int64_t v = 0;
    const char *p = json_feld(j, "payload");
    if (ist(j, "client/time")) {
        int64_t e;
        if (zittern) Sleep(rand() % zittern);
        e = server_uhr();
        ABBRUCH(json_zahl(json_feld(p, "client_transmitted"), &v));
        sprintf(t, "{\"type\":\"server/time\",\"payload\":{\"client_transmitted\":%lld,\"server_received\":%lld,\"server_transmitted\":%lld}}",
                (long long)v, (long long)e, (long long)server_uhr());
        js(t);
        zeiten++;
    } else if (ist(j, "client/state")) {
        PRUEFE(*json_feld(p, "available") == 't' && json_zahl(json_feld(json_feld(p, "player"), "volume"), &v));
        PRUEFE(json_feld(json_feld(p, "artwork"), "channels"));
        laut = (int)v;
        zustaende++;
    } else if (ist(j, "client/command")) {
        PRUEFE(json_gleich(json_feld(json_feld(p, "controller"), "command"), "pause"));
        pause_befehle++;
    } else { printf("FEHLER unerwartet: %s\n", j); fehler = 1; }
}
static int bearbeiten(int ms)       /* 0 = weiter, 1 = Verbindung zu Ende */
{
    int64_t ende = zeit_us() + ms * 1000LL;
    do {
        char *j;
        if (netz_warten(s, 1) <= 0) continue;
        if (!(j = lies(0))) return 1;
        if (ist(j, "client/goodbye")) { PRUEFE(pl.beendet); return 1; }
        verarbeiten(j);
    } while (zeit_us() < ende);
    return 0;
}

static void anmeldung(int mal)
{
    static char prolog[1024];
    char b[B64_32], t[1024], *j;
    const char *p;
    struct noise z;
    uint8_t c;
    size_t n = 0;
    int64_t v;
    const uint8_t *psk = mal ? lt : sentinel_psk;
    while (n < sizeof t - 1 && !netz_lesen(s, &c, 1, 2000)) { t[n++] = (char)c; t[n] = 0; if (strstr(t, "\r\n\r\n")) break; }
    ABBRUCH(!strncmp(t, "GET /sendspin HTTP/1.1\r\n", 24) && strstr(t, "Sec-WebSocket-Version: 13") && !strstr(t, "Origin"));
    netz_senden(s, "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n\r\n", 77);
    ABBRUCH((j = lies(1)) && ist(j, "client/init"));
    p = json_feld(j, "payload");
    ABBRUCH(json_text(json_feld(p, "client_id"), t, sizeof t) && b64_lesen(t, client, 32) == 32 && !memcmp(client, sk.oeffentlich, 32));
    strcpy(prolog, j);
    b64_schreiben(oeff, 32, b);
    sprintf(t, "{\"type\":\"server/init\", \"payload\":{\"server_id\":\"%s\",\"version\":1}}", b);
    strcat(prolog, t);
    rahmen(1, (uint8_t *)t, strlen(t), 1);
    nachricht1(&z, mal ? "lt" : "sn", psk, prolog, strlen(prolog), t);
    rahmen(1, (uint8_t *)t, strlen(t), 1);
    ABBRUCH((j = lies(1)) && !nachricht2(&z, psk, j));
    js("{\"type\":\"server/hello\",\"payload\":{\"name\":\"Pr\\u00fcfstand\"}}");
    ABBRUCH((j = lies(0)) && ist(j, "client/hello"));
    p = json_feld(j, "payload");
    PRUEFE(json_gleich(json_feld(p, "name"), "Küche") && json_enthaelt(json_feld(p, "supported_roles"), "metadata@v1"));
    PRUEFE(json_zahl(json_feld(json_feld(p, "player@v1_support"), "buffer_capacity"), &v) && v == KAP);
    PRUEFE(json_feld(json_feld(p, "supported_pair_methods"), "pairing_psk") && *json_feld(json_feld(p, "unpaired_access"), "enabled") == 't');
}

static void koppeln(void)
{
    char t[128], *j;
    umschluesseln("pr", sk.kopplung);
    js("{\"type\":\"server/activate\",\"payload\":{\"activities\":[\"pairing\"],\"active_roles\":[],\"pairing\":{\"method\":\"pairing_psk\"}}}");
    while ((j = lies(0)) && ist(j, "client/time")) verarbeiten(j);
    ABBRUCH(ist(j, "client/pair-init"));
    while ((j = lies(0)) && ist(j, "client/time")) verarbeiten(j);
    ABBRUCH(ist(j, "client/pair-finalize") && json_text(json_feld(json_feld(j, "payload"), "long_term_psk"), t, sizeof t) && b64_lesen(t, lt, 32) == 32);
    js("{\"type\":\"server/pair-finalize\",\"payload\":{}}");
    umschluesseln("lt", lt);
    hat_lt = 1;
}
#define FREIGABE "{\"type\":\"server/activate\",\"payload\":{\"activities\":[\"playback\"],\"active_roles\":[\"player@v1\",\"controller@v1\",\"metadata@v1\",\"artwork@v1\"]}}"

/* Cover in einer Farbe als unkomprimiertes PNG, Pruefsummen leer */
static size_t png_bauen(uint8_t *z, uint8_t grau)
{
    static const uint8_t kopf[] = {137, 80, 78, 71, 13, 10, 26, 10, 0, 0, 0, 13, 73, 72, 68, 82, 0, 0, 0, COVER, 0, 0, 0, COVER, 8, 0, 0, 0, 0, 0, 0, 0, 0};
    size_t n = (COVER + 1) * COVER, l = n + 7, o = sizeof kopf;
    int y;
    memcpy(z, kopf, o);
    z[o++] = 0; z[o++] = 0; z[o++] = (uint8_t)(l >> 8); z[o++] = (uint8_t)l;
    memcpy(z + o, "IDAT\x78\x01\x01", 7); o += 7;
    z[o++] = (uint8_t)n; z[o++] = (uint8_t)(n >> 8); z[o++] = (uint8_t)~n; z[o++] = (uint8_t)(~n >> 8);
    for (y = 0; y < COVER; y++) { z[o++] = 0; memset(z + o, grau, COVER); o += COVER; }
    memset(z + o, 0, 4); o += 4;
    memcpy(z + o, "\0\0\0\0IEND\0\0\0\0", 12);
    return o + 12;
}
/* Ankuendigung und Teile; bis < 1: nur so viel Prozent davon */
static void cover_schicken(uint8_t grau, int64_t ts, int prozent)
{
    static uint8_t b[30000], a[13], t[8001];
    size_t n = grau ? png_bauen(b, grau) : 0, o, l;
    int i;
    a[0] = 2;
    for (i = 0; i < 8; i++) a[1 + i] = (uint8_t)(ts >> (56 - 8 * i));
    a[9] = 0; a[10] = (uint8_t)(n >> 16); a[11] = (uint8_t)(n >> 8); a[12] = (uint8_t)n;
    zu(8, a, 13, 0);
    for (o = 0; o < n * (size_t)prozent / 100; o += l) { l = n - o > 8000 ? 8000 : n - o; t[0] = 0; memcpy(t + 1, b + o, l); zu(8, t, l + 1, 0); }
}

static void strom_start(void)
{
    char t[400], kopf[80] = "";
    if (mit_flac) {                 /* gewoehnliches Base64; 42 Bytes brauchen keine Fuellzeichen */
        char b[64], *c;
        b64_schreiben(fl[0].d, 42, b);
        for (c = b; *c; c++) *c = *c == '-' ? '+' : *c == '_' ? '/' : *c;
        sprintf(kopf, ",\"codec_header\":\"%s\"", b);
    }
    sprintf(t, "{\"type\":\"stream/start\",\"payload\":{\"server_transmitted\":%lld,\"player\":{\"codec\":\"%s\",\"sample_rate\":48000,"
            "\"channels\":2,\"bit_depth\":16%s}}}", (long long)server_uhr(), mit_flac ? "flac" : "pcm", kopf);
    js(t);
}
/* Laenge der Nutzdaten ab w + 12; jeder zweite FLAC-Block bringt zwei Frames mit */
static size_t ton(uint8_t *w, int64_t *idx, int neu)
{
    int64_t ts = *idx * 1000000 / RATE;
    int q, b, k;
    size_t n;
    for (q = 0; q < 8; q++) w[q] = (uint8_t)(ts >> (56 - 8 * q));
    memset(w + 8, 0, 4);
    if (!mit_flac) { muster((int16_t *)(w + 12), *idx, neu, N); *idx += N; return N * 4; }
    b = (int)((*idx - FLAC_AB - neu * N / 2) / N);
    k = 1 + (b & 1);
    ABBRUCH(b >= 0 && b + k <= FLAC_BLOECKE);
    n = fl[neu].ort[b + k] - fl[neu].ort[b];
    ABBRUCH(n <= N * 4);
    memcpy(w + 12, fl[neu].d + fl[neu].ort[b], n);
    *idx += k * N;
    return n;
}

static void *server(void *x)
{
    int l = (int)socket(AF_INET, SOCK_STREAM, 0), mal;
    struct sockaddr_in a = {0};
    int64_t start = zeit_us();
    (void)x;
    a.sin_family = AF_INET; a.sin_port = htons((u_short)port); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    ABBRUCH(!bind(l, (struct sockaddr *)&a, sizeof a) && !listen(l, 1));
    for (mal = 0; !pl.beendet; mal++) {
        static uint8_t w[12 + N * 4];
        char t[600];
        int64_t idx, ts0;
        int schritt = 0, eins = 1, neu = 0, i;
        s = (int)accept(l, NULL, NULL);
        setsockopt(s, IPPROTO_TCP, TCP_NODELAY, (char *)&eins, sizeof eins);
        zustaende = 0;
        anmeldung(mal);
        if (!mal) {
            js("{\"type\":\"server/activate\",\"payload\":{\"activities\":[],\"active_roles\":[]}}");
            js("{\"type\":\"group/update\",\"payload\":{\"playback_state\":\"stopped\",\"group_id\":\"x\",\"group_name\":\"\"}}");
            PRUEFE(!bearbeiten(700) && sendspin_wartet && !client_verbunden && !zustaende && zeiten >= 16);
            koppeln();
        }
        js(FREIGABE);
        PRUEFE(!bearbeiten(400) && !sendspin_wartet && client_verbunden && zustaende == 1 && laut == 100);
        js("{\"type\":\"group/update\",\"payload\":{\"playback_state\":\"playing\",\"group_id\":\"x\",\"group_name\":\"\"}}");
        js("{\"type\":\"server/state\",\"payload\":{\"controller\":{\"supported_commands\":[\"play\",\"pause\",\"next\"],\"volume\":3,\"muted\":false}}}");
        strom_start();
        ts0 = (server_uhr() + 1000000) / 25000;
        idx = ts0 * N;
        for (;;) {
            if (bearbeiten(2)) break;
            for (i = 0; i < 40 && mit_flac && idx - server_uhr() * RATE / 1000000 < 8 * RATE; i++) zu(4, w, 12 + ton(w, &idx, neu), 0);
            for (i = 0; i < 40 && !mit_flac && (idx - server_uhr() * RATE / 1000000) * 4 + (idx - server_uhr() * RATE / 1000000) / N * 13 < KAP - 20000; i++) zu(4, w, 12 + ton(w, &idx, neu), 0);
            if (mal) continue;
            if (schritt == 0 && zeit_us() - start > 4000000) {
                /* geplanter Titelwechsel; die Nachricht kommt in Teilen */
                schritt++;
                js("{\"type\":\"stream/start\",\"payload\":{\"artwork\":{\"channels\":[{\"source\":\"album\",\"format\":\"png\",\"width\":140,\"height\":140}]}}}");
                cover_schicken(255, 1, 100);
                js("{\"type\":\"server/state\",\"payload\":{\"metadata\":{\"timestamp\":1,\"title\":\"Eins\",\"artist\":\"A\"}}}");
                {
                    char g[600], teil[600];
                    int n = sprintf(g, "{\"type\":\"server/state\",\"payload\":{\"metadata\":{\"timestamp\":%lld,\"title\":\"Zwei\"}}}", (long long)server_uhr() + 1500000);
                    teil[0] = 2; teil[1] = 0;               /* erster Teil, Art 0 */
                    memcpy(teil + 2, g, 20);
                    zu(1, teil, 22, 0);
                    teil[0] = 1;                            /* letzter Teil, dazu noch WebSocket-Teile */
                    memcpy(teil + 1, g + 20, (size_t)n - 20);
                    zu(1, teil, (size_t)n - 19, 1);
                }
            } else if (schritt == 1 && zeit_us() - start > 5000000) {
                schritt++;
                PRUEFE(!strcmp(st.titel, "Eins") && !strcmp(st.interpret, "A") && st.steuerbar && st.spielt);
                PRUEFE(cover.nr == 1 && cover.p[0] == 0xffff && cover.p[COVER * COVER - 1] == 0xffff);
                cover_schicken(128, 1, 50);             /* angefangen und abgebrochen: das alte bleibt */
                zu(8, "\1", 1, 0);
                cover_schicken(8, server_uhr() + 1000000, 100);     /* geplant */
                PRUEFE(!bearbeiten(200) && cover.nr == 1);
                st.befehl = "playPause";
                js("{\"type\":\"server/command\",\"payload\":{\"player\":{\"command\":\"volume\",\"volume\":100}}}");
            } else if (schritt == 2 && zeit_us() - start > 7000000) {
                schritt++;
                PRUEFE(!strcmp(st.titel, "Zwei") && !*st.interpret && pause_befehle == 1 && zustaende == 2 && pongs == 1);
                PRUEFE(cover.nr == 2 && cover.p[0] == 0x0841);
                cover_schicken(0, 1, 0);
                PRUEFE(!bearbeiten(200) && !cover.nr);
                cover_schicken(255, 1, 100);
                PRUEFE(player_vorrat_us(&pl) < 1300000);        /* der Rest wartet kodiert */
                /* alles ab in 700 ms ersetzen, mitten in einem Block */
                sprung = server_uhr() + 700000;
                idx = sprung * RATE / 1000000 / N * N + N / 2;
                sprung = idx * 1000000 / RATE;
                sprintf(t, "{\"type\":\"stream/clear\",\"payload\":{\"server_transmitted\":%lld,\"from_timestamp\":%lld,\"roles\":[\"player\"]}}", (long long)server_uhr(), (long long)sprung);
                js(t);
                neu = 1;
            } else if (schritt == 3 && zeit_us() - start > 9000000) {
                schritt++;
                umschluesseln("lt", lt);        /* mitten in der Wiedergabe */
                js("{\"type\":\"server/activate\",\"payload\":{\"activities\":[\"playback\"]}}");
                PRUEFE(cover.nr == 3);
                js("{\"type\":\"stream/end\",\"payload\":{\"roles\":[\"artwork\"]}}");      /* der Ton laeuft weiter */
                PRUEFE(!bearbeiten(200) && !cover.nr);
            } else if (schritt == 4 && !abbruch && zeit_us() - start > 13000000) {
                /* Sprung ohne Zeitangabe; davor ein Formatwechsel, der noch in der Warteschlange steckt */
                schritt++;
                strom_start();
                zu(4, w, 12 + ton(w, &idx, neu), 0);
                js("{\"type\":\"stream/clear\",\"payload\":{\"server_transmitted\":1}}");
                idx = (server_uhr() + 800000) * RATE / 1000000 / N * N + N / 2;
            } else if (schritt == 4 && abbruch && zeit_us() - start > 11000000) break;
        }
        netz_schliessen(s);
    }
    return NULL;
}

/* Geraet mit eigenem Quarz (ppm) und 80 ms Puffer */
void *ausgabe_thread(void *arg)
{
    struct player *p = arg;
    enum { M = 960, PUF = 3840 };
    static int16_t d[M * 2];
    double r = RATE * (1 + ppm / 1e6), t0 = (double)zeit_us(), max = 0, summe = 0;
    int64_t geschrieben = PUF, start = zeit_us();
    int messungen = 0, still = 0;
    while (!p->beendet) {
        double jetzt = (double)zeit_us(), delay = geschrieben - (jetzt - t0) * r / 1e6;
        int64_t hoerbar, idx, seit = zeit_us() - start;
        double e;
        int stoer = abbruch && seit > 10500000 && seit < 17000000;
        if (!abbruch && seit > 12500000 && seit < 16500000) stoer = 1;
        if (delay > PUF - M) { Sleep(1); continue; }
        if (delay < 0) { geschrieben = (int64_t)((jetzt - t0) * r / 1e6) + PUF; continue; }
        hoerbar = (int64_t)(jetzt + delay * 1e6 / r);
        player_fuellen(p, d, M, hoerbar);
        geschrieben += M;
        if (seit < 5000000 || stoer) continue;
        if (!p->synchron) { still++; continue; }
        idx = ((int64_t)(d[1] & 0x3fff) << 14) | d[0];
        if (d[0] < 2 || d[0] > 0x3ffd) continue;            /* Ueberlauf des Zaehlers */
        if (seit < 9500000 && sprung) {
            int neu = d[1] >> 14 & 1;
            if (neu) sprung_gehoert = 1;
            if (neu && idx * 1000000 / RATE < sprung - 1000) vor_sprung_neu = 1;
            if (!neu && idx * 1000000 / RATE > sprung + 1000) vor_sprung_neu = 1;
        }
        e = (double)(hoerbar - basis) - idx * 1e6 / RATE;
        if (e < 0) e = -e;
        if (e > max) max = e;
        summe += e;
        messungen++;
    }
    PRUEFE(sprung_gehoert && !vor_sprung_neu && hat_lt);
    printf("Sendspin %s ppm %+.0f Zittern %d Abbruch %d: Abweichung mittel %.0f us, max %.0f us, Korrekturen %u, Spruenge %u, Luecken %u, still %d -> %s\n",
           mit_flac ? "FLAC" : "PCM", ppm, zittern, abbruch, summe / (messungen ? messungen : 1), max, p->korrekturen, p->spruenge, p->luecken, still,
           !fehler && p->luecken <= 1 && messungen > 100 && max < 5000 && !still ? "OK" : "FEHLER");
    return NULL;
}
static void *uhr(void *x) { (void)x; Sleep(DAUER_S * 1000); pl.beendet = 1; return NULL; }

static void kleinteile(void)
{
    struct schluessel a, b;
    char t[TOKEN_LAENGE + 1];
    uint8_t x[32];
    struct dienst d;
    int i;
    static const uint8_t m[] = "\0\0\x84\0\0\0\0\1\0\0\0\2" "\x10_sendspin-server\4_tcp\5local\0" "\0\x0c\0\1\0\0\0\x78\0\4\1A\xc0\x0c"
        "\xc0\x33\0\x21\x80\1\0\0\0\x78\0\x08\0\0\0\0\x22\xdf\xc0\x33" "\xc0\x33\0\x10\x80\1\0\0\0\x78\0\x10\3a=b\x0bpath=/probe";
    for (i = 0; i < 32; i++) { a.oeffentlich[i] = (uint8_t)i; a.kopplung[i] = (uint8_t)(0xe0 + i); }
    schluessel_token(&a, t);            /* Vergleichswert aus der Beschreibung */
    PRUEFE(!strcmp(t, "SP:0AAAQEAYEAUDAOCAJBIFQYDIOB4IBCEQTCQKRMFYYDENBWHA5DYP6BYPC4PSOLZXH5DU6V97M5XXO74HR6LZ7J5PW674PT6X37T6757Y"));
    psk_kennung(sentinel_psk, x);
    b64_schreiben(x, 32, t);
    PRUEFE(!strcmp(t, "GFsV9tLaSQm9HcFWpKsgYQOr7wFTvNUtkmFwuVz3zoo"));
    remove(pfad);
    PRUEFE(!schluessel_laden(&a, pfad) && !schluessel_laden(&b, pfad) && !memcmp(&a, &b, sizeof a));
    for (i = 0; i < 7; i++) { memset(x, i + 1, 32); PRUEFE(!schluessel_server(&a, pfad, x, x)); }
    PRUEFE(!schluessel_laden(&b, pfad) && !memcmp(&a, &b, sizeof a) && b.server[0].server[0] == 7 && b.server[4].server[0] == 3);
    memset(x, 5, 32);
    PRUEFE(!schluessel_server(&b, pfad, x, NULL) && b.server[2].server[0] == 4 && !b.server[4].da);
    PRUEFE(b64_lesen("ab", x, 32) == -1 && b64_lesen("a*", x, 32) == -1 && b64_lesen("AA", x, 32) == 1);
    PRUEFE(!mdns_auswerten(m, sizeof m - 1, "_sendspin-server._tcp.local", &d) && !strcmp(d.port, "8927") && !strcmp(d.pfad, "/probe"));
    for (i = 0; i < (int)sizeof m - 1; i++) mdns_auswerten(m, (size_t)i, "_sendspin-server._tcp.local", &d);
    remove(pfad);
}

int main(int c, char **v)
{
    char ziel[32];
    struct sendspin_optionen o = {ziel, "Küche", "00:04:20:00:00:01", pfad, &sk};
    pthread_t a, b, u;
    WSADATA w;
    if (c > 3 && !strcmp(v[1], "roh")) { roh(v[2], 0); roh(v[3], 1); return 0; }
    if (c > 6) { flac_lesen(v[5], 0); flac_lesen(v[6], 1); mit_flac = 1; }
    WSAStartup(0x202, &w);
    timeBeginPeriod(1);
    setvbuf(stdout, NULL, _IONBF, 0);
    port = atoi(v[1]); ppm = atof(v[2]); zittern = atoi(v[3]); abbruch = atoi(v[4]);
    sprintf(ziel, "127.0.0.1:%d", port);
    sprintf(pfad, "build/schluessel%d.txt", port);
    kleinteile();
    ABBRUCH(!schluessel_laden(&sk, pfad));
    memset(geheim, 42, 32);
    { extern void crypto_x25519_public_key(uint8_t *, const uint8_t *); crypto_x25519_public_key(oeff, geheim); }
    basis = zeit_us() - 1000000000;
    player_neu(&pl);
    player_einstellen(&pl, 0, 0, 100, 0);
    pthread_create(&b, NULL, server, NULL);
    pthread_create(&a, NULL, ausgabe_thread, &pl);
    pthread_create(&u, NULL, uhr, NULL);
    sendspin_laufen(&o, &pl, &st);
    pthread_join(a, NULL);
    remove(pfad);
    return fehler;
}
