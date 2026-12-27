#include "steuerung.h"
#include "cover.h"
#include "json.h"
#include "netz.h"
#include "zeit.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#ifdef _WIN32
#include <winsock2.h>
#else
#include <sys/socket.h>
#endif

#define MAX_ZEILE (2u << 20)
#define MAX_BILD 150000             /* 160 x 160 Punkte sind auch unkomprimiert kleiner */
#define BILD_US 8000000             /* laenger darf ein Abruf nicht dauern */

void steuerung_bild_adresse(const char *art, char *aus, size_t n)
{
    const char *p, *frage, *w;
    size_t l;
    *aus = 0;
    if (strncmp(art, "http://", 7) || !(p = strchr(art + 7, '/')) || p == art + 7) return;
    for (w = art; *w; w++) if ((unsigned char)*w <= ' ' || *w == '#' || *w == 127) return;
    frage = strchr(p, '?');
    if (!(w = strstr(p, "/imageproxy")) || (frage && w > frage) || (w[11] && w[11] != '/' && w[11] != '?')) return;
    l = frage ? (size_t)(frage - art) : strlen(art);
    if (strlen(art) + sizeof "?size=160&fmt=png" > n) return;
    memcpy(aus, art, l);
    l += (size_t)sprintf(aus + l, "?size=160&fmt=png");     /* 160 ist die kleinste erlaubte Groesse ueber COVER */
    for (w = frage; w && *w; ) {                            /* aeltere Fassungen: Pfad und Anbieter stehen in der Frage */
        size_t t = strcspn(++w, "&");
        if (t && strncmp(w, "size=", 5) && strncmp(w, "fmt=", 4)) l += (size_t)sprintf(aus + l, "&%.*s", (int)t, w);
        w += t;
    }
}

/* unter s->m: anderes Bild gewuenscht, das alte sofort weg */
static void bild_wuenschen(struct steuerung *s, const char *adresse)
{
    if (!strcmp(s->bild, adresse)) return;
    snprintf(s->bild, sizeof s->bild, "%s", adresse);
    cover_zeigen(NULL);
}

/* Antwort ohne Kopf in d, Laenge oder -1 */
static int bild_holen(const char *adresse, uint8_t *d, size_t max)
{
    char host[128], port[8] = "80", b[900], *p;
    const char *pfad = strchr(adresse + 7, '/');
    size_t l = (size_t)(pfad - adresse - 7), n = 0;
    int64_t schluss = zeit_us() + BILD_US;
    uint8_t *k;
    int v, r = -1;
    if (l >= sizeof host) return -1;
    memcpy(host, adresse + 7, l);
    host[l] = 0;
    l = (size_t)snprintf(b, sizeof b, "GET %s HTTP/1.0\r\nHost: %s\r\nConnection: close\r\n\r\n", pfad, host);
    if (l >= sizeof b) return -1;
    if ((p = strchr(host, ':'))) { snprintf(port, sizeof port, "%s", p + 1); *p = 0; }
    if ((v = netz_verbinden(host, port, 4000)) < 0) return -1;
    if (netz_senden(v, b, l)) goto ende;
    for (;;) {
        int64_t rest = schluss - zeit_us();
        int m;
        if (n == max || rest <= 0 || netz_warten(v, (int)(rest / 1000) + 1) <= 0) goto ende;
        m = (int)recv(v, (char *)d + n, max - n, 0);
        if (m < 0) goto ende;
        if (!m) break;
        n += (size_t)m;
    }
    if (n < 12 || memcmp(d, "HTTP/1.", 7) || memcmp(d + 8, " 200", 4)) goto ende;
    for (k = d; k + 4 <= d + n; k++)
        if (!memcmp(k, "\r\n\r\n", 4)) {
            n -= (size_t)(k + 4 - d);
            memmove(d, k + 4, n);
            r = (int)n;
            break;
        }
ende:
    netz_schliessen(v);
    return r;
}

void *steuerung_bild_thread(void *arg)
{
    static uint16_t bild[COVER * COVER];
    struct steuerung *s = arg;
    char adresse[sizeof s->bild] = "";
    int offen = 0;                  /* so viele Versuche noch */
    int64_t ab = 0;
    while (!*s->ende) {
        uint8_t *d;
        int n;
        pthread_mutex_lock(&s->m);
        if (strcmp(adresse, s->bild)) { strcpy(adresse, s->bild); offen = *adresse ? 3 : 0; ab = 0; }
        pthread_mutex_unlock(&s->m);
        if (!offen || zeit_us() < ab) { usleep(200000); continue; }
        offen--;
        if (!(d = malloc(MAX_BILD))) { offen = 0; continue; }
        n = bild_holen(adresse, d, MAX_BILD);
        if (n > 0) {
            offen = 0;
            if (png_lesen(d, (size_t)n, bild)) fprintf(stderr, "Snapcast: cover cannot be decoded\n");
            else {
                pthread_mutex_lock(&s->m);
                if (!strcmp(adresse, s->bild)) cover_zeigen(bild);      /* sonst laeuft schon etwas anderes */
                pthread_mutex_unlock(&s->m);
            }
        } else if (!offen) fprintf(stderr, "Snapcast: cover not available\n");
        free(d);
        ab = zeit_us() + 2000000;
    }
    return NULL;
}

void steuerung_status(struct steuerung *s, const char *json, char *strom, size_t n)
{
    const char *server = json_feld(json_feld(json, "result"), "server"), *g, *c, *x;
    char art[sizeof s->bild] = "", bild[sizeof s->bild] = "";
    int laut = -1, stumm = 0;
    if (!server) return;
    *strom = 0;
    for (g = json_erstes(json_feld(server, "groups")); g && !*strom; g = json_naechstes(g))
        for (c = json_erstes(json_feld(g, "clients")); c; c = json_naechstes(c))
            if (json_gleich(json_feld(c, "id"), s->id)) {
                const char *v = json_feld(json_feld(c, "config"), "volume"), *p = json_feld(v, "percent"), *a = json_feld(v, "muted"), *b = json_feld(g, "muted");
                json_text(json_feld(g, "stream_id"), strom, n);
                if (p) laut = atoi(p);
                stumm = (a && *a == 't') || (b && *b == 't');
                break;
            }
    pthread_mutex_lock(&s->m);
    s->titel[0] = s->interpret[0] = 0;
    s->spielt = s->steuerbar = 0;
    if (*strom) {
        if (*s->strom && strcmp(s->strom, strom)) s->strom_us = zeit_us();
        snprintf(s->strom, sizeof s->strom, "%s", strom);
        if (laut >= 0 && laut <= 100) { s->laut = laut; s->stumm = stumm; s->stand_us = zeit_us(); }
    }
    for (x = json_erstes(json_feld(server, "streams")); x && *strom; x = json_naechstes(x)) {
        const char *m, *a;
        if (!json_gleich(json_feld(x, "id"), strom)) continue;
        m = json_feld(json_feld(x, "properties"), "metadata");
        s->spielt = json_gleich(json_feld(x, "status"), "playing");
        a = json_feld(json_feld(x, "properties"), "canControl");
        s->steuerbar = a && *a == 't';
        json_text(json_feld(m, "title"), s->titel, sizeof s->titel);
        if (json_text(json_feld(m, "artUrl"), art, sizeof art)) steuerung_bild_adresse(art, bild, sizeof bild);
        a = json_feld(m, "artist");
        if (a && *a == '[') {
            for (a = json_erstes(a); a; a = json_naechstes(a)) {
                size_t l = strlen(s->interpret);
                if (l && l + 3 < sizeof s->interpret) { strcpy(s->interpret + l, ", "); l += 2; }
                json_text(a, s->interpret + l, sizeof s->interpret - l);
            }
        } else json_text(a, s->interpret, sizeof s->interpret);
        break;
    }
    bild_wuenschen(s, bild);
    pthread_mutex_unlock(&s->m);
}

static int abfragen(int v)
{
    static const char f[] = "{\"id\":1,\"jsonrpc\":\"2.0\",\"method\":\"Server.GetStatus\"}\r\n";
    return netz_senden(v, f, sizeof f - 1);
}

static int befehl_senden(int v, const char *strom, const char *befehl)
{
    char b[512];
    int n;
    if (!*strom || strpbrk(strom, "\"\\")) return 0;
    n = snprintf(b, sizeof b, "{\"id\":2,\"jsonrpc\":\"2.0\",\"method\":\"Stream.Control\",\"params\":"
                 "{\"id\":\"%s\",\"command\":\"%s\"}}\r\n", strom, befehl);
    return n < (int)sizeof b ? netz_senden(v, b, (size_t)n) : 0;
}

static void verbindung(struct steuerung *s, int v)
{
    char *z = NULL, strom[256] = "";
    size_t n = 0, platz = 0;
    int faellig = 0;
    int64_t zuletzt = zeit_us();

    if (abfragen(v)) return;
    while (!*s->ende) {
        const char *b = s->befehl;
        char *nl;
        int r;
        if (b) {
            s->befehl = NULL;
            if (befehl_senden(v, strom, b)) break;
        }
        /* Aenderungen sammeln, sonst fragt jede Drehung am Regler alles neu ab */
        if (zeit_us() - zuletzt > (faellig ? 500000 : 30000000)) {
            if (abfragen(v)) break;
            zuletzt = zeit_us();
            faellig = 0;
        }
        r = netz_warten(v, 200);
        if (r < 0) break;
        if (!r) continue;
        if (n + 4097 > platz) {
            char *neu;
            if (n > MAX_ZEILE || !(neu = realloc(z, platz = platz * 2 + 8192))) break;
            z = neu;
        }
        r = (int)recv(v, z + n, 4096, 0);
        if (r <= 0) break;
        n += (size_t)r;
        z[n] = 0;
        while ((nl = memchr(z, '\n', n))) {
            size_t l = (size_t)(nl - z) + 1;
            *nl = 0;
            if (json_feld(z, "method")) faellig = 1;
            else steuerung_status(s, z, strom, sizeof strom);
            memmove(z, z + l, n - l + 1);
            n -= l;
        }
    }
    free(z);
}

void *steuerung_thread(void *arg)
{
    struct steuerung *s = arg;
    pthread_t t;
    if (!pthread_create(&t, NULL, steuerung_bild_thread, s)) pthread_detach(t);
    while (!*s->ende) {
        int v = netz_verbinden(s->host, "1705", 5000), i;
        if (v >= 0) {
            verbindung(s, v);
            netz_schliessen(v);
            pthread_mutex_lock(&s->m);
            s->titel[0] = s->interpret[0] = 0;
            bild_wuenschen(s, "");
            pthread_mutex_unlock(&s->m);
        }
        for (i = 0; i < 5 && !*s->ende; i++) sleep(1);
    }
    return NULL;
}
