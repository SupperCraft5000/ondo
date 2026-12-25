#include "steuerung.h"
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

void steuerung_status(struct steuerung *s, const char *json, char *strom, size_t n)
{
    const char *server = json_feld(json_feld(json, "result"), "server"), *g, *c, *x;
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
    while (!*s->ende) {
        int v = netz_verbinden(s->host, "1705", 5000), i;
        if (v >= 0) {
            verbindung(s, v);
            netz_schliessen(v);
            pthread_mutex_lock(&s->m);
            s->titel[0] = s->interpret[0] = 0;
            pthread_mutex_unlock(&s->m);
        }
        for (i = 0; i < 5 && !*s->ende; i++) sleep(1);
    }
    return NULL;
}
