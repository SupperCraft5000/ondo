#include "web.h"
#include "../zeit.h"
#include <errno.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>

#define PLAETZE 8
#define FRIST_US 5000000

/* Browser oeffnen Verbindungen auf Vorrat: deshalb mehrere zugleich annehmen */
static struct platz { int s; size_t n; int64_t seit; int update; size_t rest; char b[WEB_ANFRAGE]; } platz[PLAETZE];

static struct empfang *empfang;

static void frei(struct platz *p) { close(p->s); p->s = -1; if (p->update) empfang_abbruch(empfang); p->update = 0; }

static void antworten(struct platz *p, const char *aus, size_t n)
{
    size_t i = 0;
    ssize_t r;
    while (i < n && (r = send(p->s, aus + i, n - i, MSG_NOSIGNAL)) > 0) i += (size_t)r;
    shutdown(p->s, SHUT_WR);
    frei(p);
}

/* Update-Datei: geht stueckweise weiter, bis zum Ende auch dann, wenn sie nicht passt. Sonst sieht der Browser nur
   eine abgebrochene Verbindung statt der Fehlermeldung. */
static void paket_daten(struct web *w, struct platz *p, const char *d, size_t n, char *aus)
{
    empfang_daten(empfang, (const uint8_t *)d, n);
    p->rest -= n;
    p->seit = zeit_us();
    if (!p->rest) antworten(p, aus, web_update_fertig(w, aus, WEB_ANTWORT));
}

static void paket_weiter(struct web *w, struct platz *p, char *aus)
{
    ssize_t r = recv(p->s, aus, p->rest < WEB_ANTWORT ? p->rest : WEB_ANTWORT, 0);
    if (r <= 0) frei(p);
    else paket_daten(w, p, aus, (size_t)r, aus);
}

static void bedienen(struct web *w, struct platz *p, char *aus)
{
    ssize_t r;
    size_t n = 0, kopf = 0;
    long l;
    int v;
    if (p->update) { paket_weiter(w, p, aus); return; }
    r = recv(p->s, p->b + p->n, sizeof p->b - 1 - p->n, 0);
    if (r <= 0) { frei(p); return; }
    p->n += (size_t)r;
    p->b[p->n] = 0;
    if ((l = web_update_beginn(w, p->b, &kopf, aus, WEB_ANTWORT, &n))) {
        if (l < 0) { antworten(p, aus, n); return; }
        if (p->n - kopf > (size_t)l || empfang_beginn(empfang, (size_t)l)) { frei(p); return; }      /* nur eins zugleich */
        p->update = 1;
        p->rest = (size_t)l;
        if (p->n > kopf) paket_daten(w, p, p->b + kopf, p->n - kopf, aus);
        return;
    }
    if (!(v = web_vollstaendig(p->b, p->n))) return;
    if (v > 0) antworten(p, aus, web_antworten(w, p->b, aus, WEB_ANTWORT, zeit_us()));
    else frei(p);
}

void *web_thread(void *arg)
{
    struct web *w = arg;
    struct sockaddr_in a;
    char *aus = malloc(WEB_ANTWORT);
    int l = socket(AF_INET, SOCK_STREAM, 0), eins = 1, i;

    empfang = w->update;
    for (i = 0; i < PLAETZE; i++) platz[i].s = -1;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_port = htons(80);
    setsockopt(l, SOL_SOCKET, SO_REUSEADDR, &eins, sizeof eins);
    if (!aus || l < 0 || bind(l, (struct sockaddr *)&a, sizeof a) || listen(l, 8)) { perror("web server"); return NULL; }
    while (!*w->ende) {
        struct timeval t = {0, 500000};
        struct platz *leer = NULL;
        int max = l;
        fd_set f;
        FD_ZERO(&f);
        for (i = 0; i < PLAETZE; i++) {
            if (platz[i].s >= 0 && zeit_us() - platz[i].seit > FRIST_US) frei(&platz[i]);
            if (platz[i].s < 0) { leer = &platz[i]; continue; }
            FD_SET(platz[i].s, &f);
            if (platz[i].s > max) max = platz[i].s;
        }
        if (leer) FD_SET(l, &f);
        if (select(max + 1, &f, NULL, NULL, &t) <= 0) continue;
        for (i = 0; i < PLAETZE; i++) if (platz[i].s >= 0 && FD_ISSET(platz[i].s, &f)) bedienen(w, &platz[i], aus);
        if (leer && FD_ISSET(l, &f) && (i = accept(l, NULL, NULL)) >= 0) {
            struct timeval frist = {3, 0};
            setsockopt(i, SOL_SOCKET, SO_SNDTIMEO, &frist, sizeof frist);
            leer->s = i;
            leer->n = 0;
            leer->seit = zeit_us();
        }
    }
    close(l);
    free(aus);
    return NULL;
}
