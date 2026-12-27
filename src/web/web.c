#include "web.h"
#include "../zufall.h"
#include "sha256.h"
#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../update.h"
#include "../zonen.h"

#define RUNDEN 15000

/* von build.ps1 aus seite.html erzeugt; jeder Browser kann gzip */
static const char seite[] = {
#embed "../../build/seite.html.gz"
};

struct text { char *p; size_t n, max; };

static void dazu(struct text *t, const char *f, ...)
{
    va_list v;
    int k;
    if (t->n >= t->max) return;
    va_start(v, f);
    k = vsnprintf(t->p + t->n, t->max - t->n, f, v);
    va_end(v);
    t->n = k < 0 || (size_t)k >= t->max - t->n ? t->max : t->n + (size_t)k;
}

static void dazu_text(struct text *t, const char *name, const char *s)
{
    dazu(t, ",\"%s\":\"", name);
    for (; *s; s++) {
        if ((unsigned char)*s < 32) dazu(t, " ");
        else dazu(t, *s == '"' || *s == '\\' ? "\\%c" : "%c", *s);
    }
    dazu(t, "\"");
}

static size_t antwort(char *aus, size_t max, const char *status, const char *kopf, const char *art, const char *d, size_t n)
{
    int k = snprintf(aus, max,
        "HTTP/1.1 %s\r\nContent-Type: %s; charset=utf-8\r\nContent-Length: %u\r\nConnection: close\r\n"
        "Cache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\nReferrer-Policy: no-referrer\r\n"
        "Content-Security-Policy: default-src 'none'; style-src 'unsafe-inline'; script-src 'unsafe-inline'; "
        "connect-src 'self' https://api.github.com; img-src data:; base-uri 'none'; form-action 'none'; frame-ancestors 'none'\r\n%s\r\n",
        status, art, (unsigned)n, kopf);
    if (k < 0 || (size_t)k + n > max) return 0;
    memcpy(aus + k, d, n);
    return (size_t)k + n;
}

static size_t json(char *aus, size_t max, const char *status, const char *kopf, const char *d)
{
    return antwort(aus, max, status, kopf, "application/json", d, strlen(d));
}
#define FEHLER(status, text) json(aus, max, status, "", "{\"fehler\":\"" text "\"}")

/* Wert einer Kopfzeile, NULL wenn sie fehlt oder doppelt vorkommt */
static char *kopfzeile(const char *a, const char *name, char *b, size_t n)
{
    size_t l = strlen(name);
    const char *z = strstr(a, "\r\n"), *treffer = NULL;
    for (; z && strncmp(z, "\r\n\r\n", 4); z = strstr(z + 2, "\r\n")) {
        size_t i;
        for (i = 0; i < l && tolower((unsigned char)z[2 + i]) == tolower((unsigned char)name[i]); i++) ;
        if (i < l || z[2 + l] != ':') continue;
        if (treffer) return NULL;
        treffer = z + 3 + l;
    }
    if (!treffer) return NULL;
    treffer += strspn(treffer, " \t");
    l = strcspn(treffer, "\r\n");
    if (l >= n) return NULL;
    memcpy(b, treffer, l);
    b[l] = 0;
    return b;
}

int web_vollstaendig(const char *a, size_t n)
{
    const char *k = strstr(a, "\r\n\r\n");
    char b[16];
    long l;
    if (strlen(a) != n) return -1;                          /* Nullbyte */
    if (!k) return n >= WEB_ANFRAGE - 1 ? -1 : 0;
    if (kopfzeile(a, "Transfer-Encoding", b, sizeof b)) return -1;
    l = kopfzeile(a, "Content-Length", b, sizeof b) ? atol(b) : 0;
    if (l < 0 || (size_t)(k + 4 - a) + (size_t)l >= WEB_ANFRAGE) return -1;
    return n >= (size_t)(k + 4 - a) + (size_t)l;
}

/* Nur Adressen und Namen aus dem Heimnetz: sonst koennte eine fremde Webseite ihren eigenen Namen
   auf das Radio zeigen lassen und es ueber den Browser bedienen (DNS-Rebinding). */
static int host_ok(const char *h)
{
    static const char *const ende[] = {".local", ".lan", ".home", ".internal", ".home.arpa", ".fritz.box"};
    char b[128];
    size_t l = strcspn(h, ":"), i;
    if (!l || l >= sizeof b) return 0;
    for (i = 0; i < l; i++) {
        b[i] = (char)tolower((unsigned char)h[i]);
        if (!isalnum((unsigned char)b[i]) && b[i] != '.' && b[i] != '-') return 0;
    }
    b[l] = 0;
    if (strspn(b, "0123456789.") == l || !strchr(b, '.')) return 1;
    for (i = 0; i < sizeof ende / sizeof *ende; i++) {
        size_t k = strlen(ende[i]);
        if (l > k && !strcmp(b + l - k, ende[i])) return 1;
    }
    return 0;
}

static int hex(int c) { return c >= '0' && c <= '9' ? c - '0' : (c | 32) >= 'a' && (c | 32) <= 'f' ? (c | 32) - 'a' + 10 : -1; }

/* a=b&c=d nach "a=b\nc=d\n"; Steuerzeichen sind nicht erlaubt */
static int zeilen(const char *f, char *z, size_t n)
{
    size_t i = 0;
    for (; *f; f++) {
        int c = (unsigned char)*f;
        if (i + 2 >= n) return -1;
        if (c == '&') { z[i++] = '\n'; continue; }
        if (c == '+') c = ' ';
        if (c == '%') {
            int a = hex(f[1]), b = a < 0 ? -1 : hex(f[2]);
            if (b < 0) return -1;
            c = a << 4 | b;
            f += 2;
        }
        if (c < 32 || c == 127) return -1;
        z[i++] = (char)c;
    }
    if (i) z[i++] = '\n';
    z[i] = 0;
    return 0;
}

static void als_hex(const uint8_t *b, size_t n, char *z)
{
    size_t i;
    for (i = 0; i < n; i++) sprintf(z + 2 * i, "%02x", b[i]);
}

/* "salz:pruefwert" */
static void pw_bilden(const char *pw, const char *salz, char *z)
{
    uint8_t h[32];
    pbkdf2(pw, (const uint8_t *)salz, 32, RUNDEN, h);
    memcpy(z, salz, 32);
    z[32] = ':';
    als_hex(h, 32, z + 33);
}

static int gleich(const char *a, const char *b, size_t n)
{
    unsigned char d = 0;
    while (n--) d |= (unsigned char)(*a++ ^ *b++);
    return !d;
}

static int angemeldet(const struct web *w, const char *a)
{
    char b[512], *p;
    int i;
    if (!kopfzeile(a, "Cookie", b, sizeof b) || !(p = strstr(b, "sitzung=")) || strlen(p + 8) < 32) return 0;
    for (i = 0; i < 4; i++) if (w->sitzung[i][0] && gleich(w->sitzung[i], p + 8, 32)) return 1;
    return 0;
}

static int sitzung_neu(struct web *w, char *kopf, size_t n)
{
    uint8_t z[16];
    char *s = w->sitzung[w->naechste];
    if (zufall(z, sizeof z)) return -1;
    w->naechste = (w->naechste + 1) % 4;
    als_hex(z, sizeof z, s);
    snprintf(kopf, n, "Set-Cookie: sitzung=%s; HttpOnly; SameSite=Strict; Path=/\r\n", s);
    return 0;
}

/* Freier Arbeitsspeicher in KB. Zwischenspeicher fuer Dateien gibt der Kernel bei Bedarf her. */
static int speicher_frei(void)
{
    char z[96];
    int summe = 0, kb;
    FILE *f = fopen("/proc/meminfo", "r");
    if (!f) return 0;
    while (fgets(z, sizeof z, f))
        if (sscanf(z, "MemFree: %d", &kb) == 1 || sscanf(z, "Buffers: %d", &kb) == 1 || sscanf(z, "Cached: %d", &kb) == 1) summe += kb;
    fclose(f);
    return summe;
}

static size_t stand(struct web *w, char *aus, size_t max, int64_t jetzt)
{
    int i;
    char b[12288];
    struct text t = {b, 0, sizeof b};
    struct einstellungen e;
    struct modell m;
    struct statistik s;
    pthread_mutex_lock(&w->m);
    e = w->e;
    m = w->modell;
    s = w->stat;
    pthread_mutex_unlock(&w->m);
    dazu(&t, "{\"passwort\":%d,\"laut\":%d,\"stumm\":%d,\"laut_max\":%d,\"kh_max\":%d,\"bass\":%d,\"hoehen\":%d,"
         "\"helligkeit\":%d,\"helligkeit_auto\":%d,\"standby\":%d,\"sprache\":%d,\"ansicht\":%d,\"update\":%d,\"kopfhoerer\":%d,\"verbunden\":%d,\"spielt\":%d,\"steuerbar\":%d,\"quelle\":%d,\"wartet\":%d,\"version_pruefen\":%d,\"ma_zugang\":%d",
         *e.passwort != 0, m.laut, m.stumm, e.laut_max, e.kh_max, e.bass, e.hoehen, e.helligkeit, e.helligkeit_auto, e.standby, e.sprache, e.ansicht, w->update != NULL,
         m.kopfhoerer, m.verbunden, m.spielt, m.steuerbar, e.quelle, m.wartet, e.version_pruefen, *e.ma_schluessel != 0);     /* der Schluessel selbst geht nie hinaus */
    dazu(&t, ",\"akku\":%d,\"akku_prozent\":%d,\"akku_schwach\":%d,\"akku_update\":%d", m.akku.art, m.akku.prozent, akku_schwach(&m.akku, AKKU_WARNUNG), !akku_schwach(&m.akku, AKKU_UPDATE));
    dazu_text(&t, "name", e.name);
    dazu_text(&t, "server", e.server);
    dazu_text(&t, "sendspin", e.sendspin);
    dazu_text(&t, "zeitzone", e.zeitzone);
    if (m.stunde >= 0) dazu(&t, ",\"uhr\":\"%02d:%02d\"", m.stunde, m.minute);
    for (i = 0; i < TASTEN; i++) {
        char n[16];
        sprintf(n, "taste%d", i + 1); dazu_text(&t, n, e.taste[i]);
        strcat(n, "_name"); dazu_text(&t, n, e.taste_name[i]);
    }
    dazu_text(&t, "titel", m.titel);
    dazu_text(&t, "interpret", m.interpret);
    dazu_text(&t, "netz", m.netz);
    dazu_text(&t, "adresse", m.adresse);
    dazu_text(&t, "version", m.version);
    dazu_text(&t, "firmware", w->firmware);
    dazu_text(&t, "wlan_ssid", m.wlan_ssid);
    dazu_text(&t, "wlan_stand", m.wlan_stand);
    dazu(&t, ",\"wlan_sucht\":%d,\"netze\":[", m.wlan_sucht);
    for (i = 0; i < m.netze_anzahl && i < WLAN_MAX; i++) {
        dazu(&t, "%s{\"staerke\":%d,\"art\":%d", i ? "," : "", m.netze[i].staerke, m.netze[i].art);
        dazu_text(&t, "ssid", m.netze[i].ssid);
        dazu(&t, "}");
    }
    dazu(&t, "],\"laeuft_s\":%d,\"speicher\":%d,\"puffer\":%d,\"puffer_max\":%d,\"aussetzer\":%u,\"abweichung\":%d,\"rssi\":%d,\"rate\":%u,\"verlauf\":[",
         s.start_us ? (int)((jetzt - s.start_us) / 1000000) : 0, speicher_frei(), s.puffer_ms, s.puffer_max_ms, s.aussetzer, s.abweichung_us, s.rssi, s.rate);
    /* aelteste Minute zuerst: Signal, Aussetzer, kleinster Puffer */
    for (i = 0; i < s.anzahl; i++) {
        int k = (s.naechste + STAT_MINUTEN - s.anzahl + i) % STAT_MINUTEN;
        dazu(&t, "%s[%d,%u,%d]", i ? "," : "", s.verlauf[k].rssi, s.verlauf[k].aussetzer, s.verlauf[k].puffer_ms);
    }
    dazu(&t, "]}");
    if (t.n >= t.max) return FEHLER("500 Internal Server Error", "Response too long");
    return json(aus, max, "200 OK", "", b);
}

/* Sender aus Music Assistant, wie sie der Auftrag "sender_laden" geholt hat */
static size_t sender(struct web *w, char *aus, size_t max)
{
    static char b[WEB_ANTWORT - 1024];
    struct text t = {b, 0, sizeof b};
    int i;
    pthread_mutex_lock(&w->station->m);
    dazu(&t, "{\"laeuft\":%d", w->station->laeuft);
    dazu_text(&t, "fehler", w->station->fehler ? w->station->fehler : "");
    dazu(&t, ",\"liste\":[");
    for (i = 0; i < w->station->anzahl && t.n + 2 * (URI_LAENGE + SENDER_NAME) + 64 < t.max; i++) {
        dazu(&t, "%s{\"playlist\":%d", i ? "," : "", w->station->liste[i].playlist);
        dazu_text(&t, "uri", w->station->liste[i].uri);
        dazu_text(&t, "name", w->station->liste[i].name);
        dazu(&t, "}");
    }
    pthread_mutex_unlock(&w->station->m);
    dazu(&t, "]}");
    return json(aus, max, "200 OK", "", b);
}

static size_t zeitzonen(char *aus, size_t max)
{
    char b[1024];
    struct text t = {b, 0, sizeof b};
    int i;
    for (i = 0; i < ZONEN; i++) dazu(&t, "%s\"%s\"", i ? "," : "[", zonen[i].name);
    dazu(&t, "]");
    return json(aus, max, "200 OK", "", b);
}

/* 0 = die Anfrage kommt aus dem Heimnetz und beim POST von unserer eigenen Seite, sonst Laenge der Absage */
static size_t herkunft(const char *a, int post, char *aus, size_t max)
{
    char host[160], b[256], z[16];
    const char *o;
    if (!kopfzeile(a, "Host", host, sizeof host) || !host_ok(host)) return FEHLER("403 Forbidden", "Please use the IP address of the radio");
    if (!post) return 0;
    /* Der eigene Kopf verhindert Anfragen fremder Webseiten: der Browser muesste dafuer erst nachfragen */
    o = kopfzeile(a, "Origin", b, sizeof b);
    if (!kopfzeile(a, "X-Snapradio", z, sizeof z) || (o && (strncmp(o, "http://", 7) || strcmp(o + 7, host))))
        return FEHLER("403 Forbidden", "Request from another website");
    return 0;
}

static int zugang(struct web *w, const char *a, char *pw)
{
    pthread_mutex_lock(&w->m);
    strcpy(pw, w->e.passwort);
    pthread_mutex_unlock(&w->m);
    return !*pw || angemeldet(w, a);
}

long web_update_beginn(struct web *w, const char *a, size_t *kopf, char *aus, size_t max, size_t *antwort)
{
    const char *k = strstr(a, "\r\n\r\n");
    char b[16], pw[PASSWORT_LAENGE];
    struct akku akku;
    long l;
    if (!k || strncmp(a, "POST /api/update ", 17)) return 0;
    *kopf = (size_t)(k + 4 - a);
    if ((*antwort = herkunft(a, 1, aus, max))) return -1;
    pthread_mutex_lock(&w->m);
    akku = w->modell.akku;
    pthread_mutex_unlock(&w->m);
    if (!zugang(w, a, pw)) *antwort = FEHLER("401 Unauthorized", "Please sign in");
    else if (!w->update) *antwort = FEHLER("409 Conflict", "Ondo has to be installed on the radio first");
    else if (w->neue_fassung) *antwort = FEHLER("409 Conflict", "The radio is restarting");
    else if (akku_schwach(&akku, AKKU_UPDATE)) *antwort = FEHLER("409 Conflict", "The battery is low, connect the power supply first");
    else if (kopfzeile(a, "Transfer-Encoding", b, sizeof b) || !kopfzeile(a, "Content-Length", b, sizeof b)
             || strspn(b, "0123456789") != strlen(b) || strlen(b) > 8 || (l = atol(b)) < 1) *antwort = FEHLER("400 Bad Request", "File is missing");
    else if (l > GESAMT_MAX) *antwort = FEHLER("413 Payload Too Large", "The file is too large");
    else return l;
    return -1;
}

size_t web_update_fertig(struct web *w, char *aus, size_t max)
{
    const char *f;
    int r = empfang_ende(w->update, &f);
    char b[200];
    if (r >= 0) { w->neue_fassung = 1 + r; return json(aus, max, "200 OK", "", r ? "{\"firmware\":1}" : "{}"); }
    snprintf(b, sizeof b, "{\"fehler\":\"%s\"}", f);
    return json(aus, max, "400 Bad Request", "", b);
}

size_t web_antworten(struct web *w, char *a, char *aus, size_t max, int64_t t)
{
    char *koerper = strstr(a, "\r\n\r\n") + 4, b[256], z[WEB_ANFRAGE], pw[PASSWORT_LAENGE], *pfad, *ende, kopf[128];
    int post = !strncmp(a, "POST ", 5), frei;
    size_t absage;

    if (!post && strncmp(a, "GET ", 4)) return FEHLER("405 Method Not Allowed", "Not allowed");
    if ((absage = herkunft(a, post, aus, max))) return absage;
    frei = zugang(w, a, pw);

    pfad = a + (post ? 5 : 4);
    ende = pfad + strcspn(pfad, " ?\r\n");
    b[0] = 0;
    if ((size_t)(ende - pfad) < sizeof b) { memcpy(b, pfad, (size_t)(ende - pfad)); b[ende - pfad] = 0; }

    if (!post) {
        if (!strcmp(b, "/")) return antwort(aus, max, "200 OK", "Content-Encoding: gzip\r\n", "text/html", seite, sizeof seite);
        if (!strcmp(b, "/api/kopplung")) {
            if (!frei) return FEHLER("401 Unauthorized", "Please sign in");
            snprintf(b, sizeof b, "{\"text\":\"%s\"}", w->kopplung);
            return json(aus, max, "200 OK", "", b);
        }
        if (!strcmp(b, "/api/zeitzonen")) return zeitzonen(aus, max);
        if (!strcmp(b, "/api/sender")) return !frei ? FEHLER("401 Unauthorized", "Please sign in") : sender(w, aus, max);
        if (strcmp(b, "/api/stand")) return FEHLER("404 Not Found", "Not found");
        return frei ? stand(w, aus, max, t) : FEHLER("401 Unauthorized", "Please sign in");
    }
    if (zeilen(koerper, z, sizeof z)) return FEHLER("400 Bad Request", "Input not readable");

    if (!strcmp(b, "/api/anmelden")) {
        char neu[PASSWORT_LAENGE];
        if (!*pw) return json(aus, max, "200 OK", "", "{}");
        if (t < w->gesperrt_bis) return FEHLER("429 Too Many Requests", "Wait a moment, then try again");
        if (strncmp(z, "passwort=", 9)) return FEHLER("400 Bad Request", "Password is missing");
        z[strcspn(z, "\n")] = 0;
        pw_bilden(z + 9, pw, neu);
        if (!gleich(neu, pw, PASSWORT_LAENGE - 1)) {
            w->fehlversuche++;
            w->gesperrt_bis = t + (w->fehlversuche < 4 ? 1 : 10) * 1000000LL;
            return FEHLER("403 Forbidden", "Wrong password");
        }
        w->fehlversuche = 0;
        if (sitzung_neu(w, kopf, sizeof kopf)) return FEHLER("500 Internal Server Error", "No random numbers");
        return json(aus, max, "200 OK", kopf, "{}");
    }
    if (!frei) return FEHLER("401 Unauthorized", "Please sign in");

    if (!strcmp(b, "/api/passwort")) {          /* leer = entfernen */
        char neu[16 + PASSWORT_LAENGE] = "passwort=", salz[33];
        uint8_t s[16];
        size_t l;
        if (strncmp(z, "neu=", 4)) return FEHLER("400 Bad Request", "Password is missing");
        z[strcspn(z, "\n")] = 0;
        l = strlen(z + 4);
        if (l && (l < 6 || l > 100)) return FEHLER("400 Bad Request", "The password must have 6 to 100 characters");
        kopf[0] = 0;
        if (l) {
            if (zufall(s, sizeof s)) return FEHLER("500 Internal Server Error", "No random numbers");
            als_hex(s, sizeof s, salz);
            pw_bilden(z + 4, salz, neu + 9);
        }
        strcat(neu, "\n");
        if (w->tun(w->arg, neu)) return FEHLER("500 Internal Server Error", "Not saved");
        memset(w->sitzung, 0, sizeof w->sitzung);           /* alle anderen abmelden */
        if (l && sitzung_neu(w, kopf, sizeof kopf)) return FEHLER("500 Internal Server Error", "No random numbers");
        return json(aus, max, "200 OK", kopf, "{}");
    }
    if (!strcmp(b, "/api/setzen")) {
        const char *p;
        for (p = z; p; p = strchr(p, '\n'), p = p ? p + 1 : NULL)
            if (!strncmp(p, "passwort=", 9)) return FEHLER("400 Bad Request", "Value not allowed");
        if (!*z || w->tun(w->arg, z)) return FEHLER("400 Bad Request", "Value not allowed");
        return json(aus, max, "200 OK", "", "{}");
    }
    return FEHLER("404 Not Found", "Not found");
}
