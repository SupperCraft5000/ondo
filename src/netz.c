#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#define LAEUFT() (WSAGetLastError() == WSAEWOULDBLOCK)
#define UNTERBROCHEN 0
#define MSG_NOSIGNAL 0
static void blockierend(int s, int ja) { u_long v = !ja; ioctlsocket(s, FIONBIO, &v); }
void netz_schliessen(int s) { closesocket(s); }
#else
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
#define LAEUFT() (errno == EINPROGRESS)
#define UNTERBROCHEN (errno == EINTR)
static void blockierend(int s, int ja)
{
    int f = fcntl(s, F_GETFL);
    fcntl(s, F_SETFL, ja ? f & ~O_NONBLOCK : f | O_NONBLOCK);
}
void netz_schliessen(int s) { close(s); }
#endif
#include "netz.h"
#include <string.h>

static int auswahl(int s, int schreiben, int ms)
{
    fd_set f, e;
    struct timeval t = {ms / 1000, ms % 1000 * 1000};
    FD_ZERO(&f); FD_SET(s, &f);
    FD_ZERO(&e); FD_SET(s, &e);
    return select(s + 1, schreiben ? NULL : &f, schreiben ? &f : NULL, &e, &t);
}

int netz_verbinden(const char *host, const char *port, int ms)
{
    struct addrinfo wunsch, *liste, *a;
    int s = -1, eins = 1;
    if (!*host) return -1;          /* noch kein Server eingestellt */
    memset(&wunsch, 0, sizeof wunsch);
    wunsch.ai_family = AF_INET;
    wunsch.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(host, port, &wunsch, &liste)) return -1;
    for (a = liste; a; a = a->ai_next) {
        int fehler = 0;
        socklen_t l = sizeof fehler;
        s = (int)socket(a->ai_family, a->ai_socktype, a->ai_protocol);
        if (s < 0) continue;
        blockierend(s, 0);
        if (connect(s, a->ai_addr, a->ai_addrlen) == 0 ||
            (LAEUFT() && auswahl(s, 1, ms) > 0 &&
             getsockopt(s, SOL_SOCKET, SO_ERROR, (char *)&fehler, &l) == 0 && fehler == 0)) {
            struct timeval t = {5, 0};
            blockierend(s, 1);
            setsockopt(s, IPPROTO_TCP, TCP_NODELAY, (char *)&eins, sizeof eins);
#ifndef _WIN32
            setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &t, sizeof t);
#else
            (void)t;
#endif
            break;
        }
        netz_schliessen(s);
        s = -1;
    }
    freeaddrinfo(liste);
    return s;
}

int netz_senden(int s, const void *d, size_t n)
{
    const char *p = d;
    while (n) {
        int w = (int)send(s, p, n, MSG_NOSIGNAL);
        if (w <= 0) return -1;
        p += w;
        n -= (size_t)w;
    }
    return 0;
}

int netz_warten(int s, int ms)
{
    int r = auswahl(s, 0, ms);
    return r < 0 && UNTERBROCHEN ? 0 : r;
}

int netz_lesen(int s, void *d, size_t n, int ms)
{
    char *p = d;
    while (n) {
        int r;
        if (netz_warten(s, ms) <= 0) return -1;
        r = (int)recv(s, p, n, 0);
        if (r <= 0) return -1;
        p += r;
        n -= (size_t)r;
    }
    return 0;
}
