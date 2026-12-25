#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#endif
#include "mdns.h"
#include "netz.h"
#include "zeit.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>

/* Liest einen Namen ab o; Rueckgabe: Stelle dahinter, 0 = kaputt */
static size_t name(const uint8_t *b, size_t n, size_t o, char *aus, size_t max)
{
    size_t ende = 0, k = 0;
    int spruenge = 0;
    for (;;) {
        unsigned l;
        if (o >= n) return 0;
        l = b[o];
        if (l >= 192) {
            if (o + 1 >= n || ++spruenge > 20) return 0;
            if (!ende) ende = o + 2;
            o = (l & 63) << 8 | b[o + 1];
            continue;
        }
        o++;
        if (!l) break;
        if (l > 63 || o + l > n || k + l + 2 > max) return 0;
        if (k) aus[k++] = '.';
        memcpy(aus + k, b + o, l);
        k += l;
        o += l;
    }
    aus[k] = 0;
    return ende ? ende : o;
}

static int gleich(const char *a, const char *b)
{
    for (; *a && tolower((unsigned char)*a) == tolower((unsigned char)*b); a++, b++) ;
    return !*a && !*b;
}

static int gehoert_zu(const char *instanz, const char *dienst)
{
    size_t a = strlen(instanz), b = strlen(dienst);
    return a > b && instanz[a - b - 1] == '.' && gleich(instanz + a - b, dienst);
}

int mdns_auswerten(const uint8_t *b, size_t n, const char *dienst, struct dienst *d)
{
    char t[256];
    size_t o = 12;
    unsigned fragen, saetze;
    int da = 0;
    if (n < 12 || !(b[2] & 0x80)) return -1;
    d->pfad[0] = 0;
    fragen = b[4] << 8 | b[5];
    saetze = (b[6] << 8 | b[7]) + (b[8] << 8 | b[9]) + (b[10] << 8 | b[11]);
    while (fragen--) if (!(o = name(b, n, o, t, sizeof t)) || (o += 4) > n) return -1;
    while (saetze--) {
        unsigned typ, l;
        if (!(o = name(b, n, o, t, sizeof t)) || o + 10 > n) break;
        typ = b[o] << 8 | b[o + 1];
        l = b[o + 8] << 8 | b[o + 9];
        o += 10;
        if (o + l > n) break;
        if (gehoert_zu(t, dienst)) {
            if (typ == 33 && l > 6 && (b[o + 4] || b[o + 5])) { sprintf(d->port, "%u", b[o + 4] << 8 | b[o + 5]); da = 1; }
            if (typ == 16) {
                size_t i = o;
                while (i < o + l) {
                    unsigned k = b[i++];
                    if (i + k > o + l) break;
                    if (k > 5 && k - 5 < sizeof d->pfad && !memcmp(b + i, "path=/", 6)) {
                        size_t j;
                        memcpy(d->pfad, b + i + 5, k - 5);
                        d->pfad[k - 5] = 0;
                        for (j = 0; d->pfad[j]; j++) if (d->pfad[j] <= 32 || d->pfad[j] > 126 || strchr("?#\"\\", d->pfad[j])) { d->pfad[0] = 0; break; }
                    }
                    i += k;
                }
            }
        }
        o += l;
    }
    return da ? 0 : -1;
}

int mdns_suchen(const char *dienst, struct dienst *d, int ms)
{
    uint8_t f[128] = {0}, b[4096];
    struct sockaddr_in ziel;
    const char *p = dienst;
    size_t n = 12;
    int64_t ende = zeit_us() + ms * 1000LL, frage = 0;
    int s = (int)socket(AF_INET, SOCK_DGRAM, 0), r = -1;
    if (s < 0) return -1;
    f[5] = 1;
    while (*p) {
        size_t l = strcspn(p, ".");
        f[n++] = (uint8_t)l;
        memcpy(f + n, p, l);
        n += l;
        p += l + (p[l] == '.');
    }
    n++;
    f[n + 1] = 12; f[n + 2] = 0x80; f[n + 3] = 1;       /* PTR, Antwort nur an uns */
    n += 4;
    memset(&ziel, 0, sizeof ziel);
    ziel.sin_family = AF_INET;
    ziel.sin_port = htons(5353);
    ziel.sin_addr.s_addr = htonl(0xe00000fb);           /* 224.0.0.251 */
    while (r && zeit_us() < ende) {
        struct sockaddr_in von;
        socklen_t l = sizeof von;
        int k;
        if (zeit_us() >= frage) {
            sendto(s, (char *)f, n, 0, (struct sockaddr *)&ziel, sizeof ziel);
            frage = zeit_us() + 1000000;
        }
        if (netz_warten(s, 200) <= 0) continue;
        k = (int)recvfrom(s, (char *)b, sizeof b, 0, (struct sockaddr *)&von, &l);
        if (k <= 0 || mdns_auswerten(b, (size_t)k, dienst, d)) continue;
        /* Absender statt der beworbenen Adressen: Server melden auch interne, die von hier nicht erreichbar sind */
        snprintf(d->host, sizeof d->host, "%s", inet_ntoa(von.sin_addr));
        r = 0;
    }
    netz_schliessen(s);
    return r;
}
