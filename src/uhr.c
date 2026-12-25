#include "uhr.h"
#include "zeit.h"
#include <netdb.h>
#include <string.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>

static time_t abfragen(const char *server)
{
    struct addrinfo w, *a;
    unsigned char p[48] = {0x23};           /* Version 4, Client */
    struct timeval t = {3, 0};
    time_t erg = 0;
    int s;
    memset(&w, 0, sizeof w);
    w.ai_family = AF_INET;
    w.ai_socktype = SOCK_DGRAM;
    if (getaddrinfo(server, "123", &w, &a)) return 0;
    s = socket(a->ai_family, a->ai_socktype, a->ai_protocol);
    if (s >= 0) {
        fd_set f;
        FD_ZERO(&f); FD_SET(s, &f);
        if (!connect(s, a->ai_addr, a->ai_addrlen) && send(s, p, 48, 0) == 48 &&
            select(s + 1, &f, NULL, NULL, &t) > 0 && recv(s, p, 48, 0) == 48 && (p[0] & 7) == 4 && p[1] && p[1] < 16) {
            unsigned sek = (unsigned)p[40] << 24 | p[41] << 16 | p[42] << 8 | p[43];
            erg = (time_t)(sek - 2208988800u) - (time_t)(zeit_us() / 1000000);
        }
        close(s);
    }
    freeaddrinfo(a);
    return erg;
}

void *uhr_thread(void *arg)
{
    struct uhr *u = arg;
    while (!*u->ende) {
        time_t v = abfragen(u->server);
        int i, pause = v ? 3600 : 15;
        if (v) u->versatz = v;
        for (i = 0; i < pause && !*u->ende; i++) sleep(1);
    }
    return NULL;
}

int uhr_lokal(const struct uhr *u, struct tm *t)
{
    time_t j = u->versatz;
    if (!j) return 0;
    j += (time_t)(zeit_us() / 1000000);
    return localtime_r(&j, t) != NULL;      /* Zeitzone aus TZ */
}
