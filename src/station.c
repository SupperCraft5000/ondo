#include "station.h"
#include "json.h"
#include "mdns.h"
#include "netz.h"
#include "zeit.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <winsock2.h>
#else
#include <sys/socket.h>
#endif

#define PORT "8095"
#define ANTWORT_MAX (2u << 20)
#define FRIST_US 20000000LL         /* einen Sender zu starten kann dauern */

static const char NICHT_DA[] = "Music Assistant not reachable", KEIN_ZUGANG[] = "Access key is not valid",
                  KEIN_PLAYER[] = "Radio not found in Music Assistant", GEHT_NICHT[] = "Music Assistant refused";

/* Ohne Trennzeichen und Gross/Klein: MAC-Adressen kommen in beiden Schreibweisen vor. Text endet bei "bis". */
static int enthaelt(const char *t, const char *bis, const char *suche)
{
    char s[64];
    size_t n = 0;
    for (; *suche && n + 1 < sizeof s; suche++) if (*suche != ':') s[n++] = (char)tolower((unsigned char)*suche);
    if (n < 12) return 0;
    for (; t < bis; t++) {
        const char *p = t;
        size_t i = 0;
        while (p < bis && i < n) {
            if (*p == ':') { p++; continue; }
            if (tolower((unsigned char)*p) != s[i]) break;
            p++; i++;
        }
        if (i == n) return 1;
    }
    return 0;
}

static const char *wert_ende(const char *w)
{
    int tiefe = 0, text = 0;
    for (; *w; w++) {
        if (text) { if (*w == '\\' && w[1]) w++; else if (*w == '"') { text = 0; if (!tiefe) return w + 1; } }
        else if (*w == '"') text = 1;
        else if (*w == '{' || *w == '[') tiefe++;
        else if (*w == '}' || *w == ']') { if (--tiefe <= 0) return tiefe ? w : w + 1; }
        else if (*w == ',' && !tiefe) return w;
    }
    return w;
}

int station_player(const char *j, const char *kennung, const char *mac, const char *name, char *id, size_t n)
{
    /* Nur dort suchen, wo der Player selbst beschrieben ist: in group_members stehen auch fremde Kennungen */
    static const char *const felder[] = {"player_id", "output_protocols", "device_info"};
    const char *p, *suche[2];
    unsigned i, k;
    suche[0] = kennung;
    suche[1] = mac;
    for (k = 0; k < 3; k++)
        for (p = json_erstes(j); p; p = json_naechstes(p)) {
            const char *art = json_feld(p, "type");
            if (json_gleich(art, "group") || json_gleich(art, "protocol")) continue;
            if (k == 2) { if (*name && json_gleich(json_feld(p, "name"), name)) return json_text(json_feld(p, "player_id"), id, n); continue; }
            for (i = 0; i < 3 && *suche[k]; i++) {
                const char *w = json_feld(p, felder[i]);
                if (w && enthaelt(w, wert_ende(w), suche[k])) return json_text(json_feld(p, "player_id"), id, n);
            }
        }
    return 0;
}

int station_liste(const char *j, struct sender *l, int max, int playlist)
{
    const char *p;
    int n = 0;
    for (p = json_erstes(j); p && n < max; p = json_naechstes(p)) {
        struct sender *s = &l[n];
        if (!json_text(json_feld(p, "uri"), s->uri, sizeof s->uri) || !uri_ok(s->uri) || !*s->uri || strlen(s->uri) + 1 == sizeof s->uri) continue;
        if (!json_text(json_feld(p, "name"), s->name, sizeof s->name) || !*s->name) snprintf(s->name, sizeof s->name, "%.60s", s->uri);
        s->playlist = playlist;
        n++;
    }
    return n;
}

/* Antwort ohne Kopf, mit free freizugeben; NULL = keine. HTTP/1.0: der Server schliesst nach der Antwort. */
static char *fragen(int v, const char *host, const char *token, const char *koerper, int *status)
{
    char kopf[1400], *b = NULL, *k;
    size_t n = 0, platz = 0;
    int64_t ende = zeit_us() + FRIST_US;
    int l = snprintf(kopf, sizeof kopf, "POST /api HTTP/1.0\r\nHost: %s\r\nAuthorization: Bearer %s\r\n"
                     "Content-Type: application/json\r\nContent-Length: %u\r\n\r\n", host, token, (unsigned)strlen(koerper));
    if (l >= (int)sizeof kopf || netz_senden(v, kopf, (size_t)l) || netz_senden(v, koerper, strlen(koerper))) return NULL;
    for (;;) {
        int r;
        if (zeit_us() > ende || (r = netz_warten(v, 500)) < 0) { free(b); return NULL; }
        if (!r) continue;
        if (n + 8193 > platz) {
            char *neu = n > ANTWORT_MAX ? NULL : realloc(b, platz = platz * 2 + 16384);
            if (!neu) { free(b); return NULL; }
            b = neu;
        }
        r = (int)recv(v, b + n, 8192, 0);
        if (r < 0) { free(b); return NULL; }
        if (!r) break;
        n += (size_t)r;
    }
    if (!b) return NULL;
    b[n] = 0;
    if (sscanf(b, "HTTP/%*d.%*d %d", status) != 1 || !(k = strstr(b, "\r\n\r\n"))) { free(b); return NULL; }
    memmove(b, k + 4, n - (size_t)(k + 4 - b) + 1);
    return b;
}

struct ziel { char host[64], port[8]; };

/* Reihenfolge: eingestellte Adresse, dann im Heimnetz suchen, zuletzt der Snapserver (Music Assistant bringt einen mit) */
static int verbinden(const struct einstellungen *e, struct ziel *z)
{
    struct dienst d;
    int v = -1;
    strcpy(z->port, PORT);
    if (*z->host) return netz_verbinden(z->host, z->port, 4000);
    if (*e->sendspin) {
        snprintf(z->host, sizeof z->host, "%.*s", (int)strcspn(e->sendspin, ":"), e->sendspin);
        return netz_verbinden(z->host, z->port, 4000);
    }
    if (!mdns_suchen("_mass._tcp.local", &d, 3000)) {
        strcpy(z->host, d.host);
        if ((v = netz_verbinden(z->host, z->port, 4000)) >= 0) return v;
    }
    if (*e->server) {
        strcpy(z->host, e->server);
        v = netz_verbinden(z->host, z->port, 4000);
    }
    return v;
}

static const char *anfrage(const struct einstellungen *e, struct ziel *z, const char *koerper, char **antwort)
{
    int v = verbinden(e, z), status = 0;
    char *a;
    *antwort = NULL;
    if (v < 0) { z->host[0] = 0; return NICHT_DA; }
    a = fragen(v, z->host, e->ma_schluessel, koerper, &status);
    netz_schliessen(v);
    if (!a) return NICHT_DA;
    if (status != 200) {
        fprintf(stderr, "Music Assistant: %d %.200s\n", status, a);
        free(a);
        return status == 401 || status == 403 ? KEIN_ZUGANG : GEHT_NICHT;
    }
    *antwort = a;
    return NULL;
}

static const char *spielen(struct station *s, const struct einstellungen *e, const char *uri)
{
    struct ziel z = {"", ""};
    char *a, id[128], b[512];
    const char *f;
    int da;
    if (!*e->ma_schluessel) return "Access key is missing";
    if ((f = anfrage(e, &z, "{\"message_id\":\"1\",\"command\":\"players/all\",\"args\":{}}", &a))) return f;
    da = station_player(a, s->kennung, s->mac, e->name, id, sizeof id);
    free(a);
    if (!da || strpbrk(id, "\"\\")) return KEIN_PLAYER;
    snprintf(b, sizeof b, "{\"message_id\":\"2\",\"command\":\"player_queues/play_media\",\"args\":"
             "{\"queue_id\":\"%s\",\"media\":\"%s\",\"option\":\"replace\"}}", id, uri);
    f = anfrage(e, &z, b, &a);
    free(a);
    return f;
}

static const char *laden(const struct einstellungen *e, struct sender *l, int *n)
{
    static const char *const art[] = {"radios", "playlists"};
    struct ziel z = {"", ""};
    int i;
    *n = 0;
    if (!*e->ma_schluessel) return "Access key is missing";
    for (i = 0; i < 2; i++) {
        char b[256], *a;
        const char *f;
        snprintf(b, sizeof b, "{\"message_id\":\"%d\",\"command\":\"music/%s/library_items\",\"args\":"
                 "{\"limit\":%d,\"order_by\":\"name\",\"summary\":true}}", i, art[i], SENDER_MAX / 2);
        if ((f = anfrage(e, &z, b, &a))) return f;
        *n += station_liste(a, l + *n, SENDER_MAX / 2, i);
        free(a);
    }
    return NULL;
}

void *station_thread(void *arg)
{
    struct station *s = arg;
    static struct sender l[SENDER_MAX];
    static struct einstellungen e;
    pthread_mutex_lock(&s->m);
    while (!*s->ende) {
        char uri[URI_LAENGE];
        const char *f;
        int n = 0, spiel = s->spielen;
        if (!spiel && !s->laden) { pthread_cond_wait(&s->c, &s->m); continue; }
        e = s->e;
        strcpy(uri, s->uri);
        if (spiel) s->spielen = 0; else s->laden = 0;
        pthread_mutex_unlock(&s->m);
        f = spiel ? spielen(s, &e, uri) : laden(&e, l, &n);
        if (f) fprintf(stderr, "Stations: %s\n", f);
        pthread_mutex_lock(&s->m);
        if (spiel) {
            if (f && !s->spielen) { s->spiel_fehler = f; s->spiel_nr++; }
        } else {
            memcpy(s->liste, l, sizeof l);
            s->anzahl = f ? 0 : n;
            s->fehler = f;
            s->laeuft = s->laden;
        }
    }
    pthread_mutex_unlock(&s->m);
    return NULL;
}

void station_spielen(struct station *s, const struct einstellungen *e, const char *uri)
{
    pthread_mutex_lock(&s->m);
    s->e = *e;
    snprintf(s->uri, sizeof s->uri, "%s", uri);
    s->spielen = 1;
    pthread_cond_signal(&s->c);
    pthread_mutex_unlock(&s->m);
}

void station_laden(struct station *s, const struct einstellungen *e)
{
    pthread_mutex_lock(&s->m);
    s->e = *e;
    s->laden = s->laeuft = 1;
    pthread_cond_signal(&s->c);
    pthread_mutex_unlock(&s->m);
}
