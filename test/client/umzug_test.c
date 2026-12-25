/* Server mit toter alter Verbindung: Stromwechsel und Lautstaerke kommen nur ueber die Steuerung an.
 *   umzug_test PORT */
#include <winsock2.h>
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../src/client.h"
#include "../../src/netz.h"
#include "../../src/zeit.h"
static struct player pl;
static struct steuerung st = {.m = PTHREAD_MUTEX_INITIALIZER};
static int port, verbindungen, infos, fehler;
#define PRUEFE(x) do { if (!(x)) { printf("FEHLER Zeile %d: %s\n", __LINE__, #x); fehler = 1; } } while (0)

static void schick(int s, int typ, const void *d, uint32_t n)
{
    uint8_t b[256] = {0};
    b[0] = (uint8_t)typ;
    memcpy(b + 22, &n, 4);
    memcpy(b + 26, d, n);
    netz_senden(s, b, 26 + n);
}
static void kopf(int s)
{
    uint8_t c[8 + 3 + 44] = {3, 0, 0, 0, 'p', 'c', 'm', 44};
    uint32_t r = 48000, b = 192000;
    memcpy(c + 11, "RIFF\0\0\0\0WAVEfmt \x10\0\0\0\1\0\2\0", 24);
    memcpy(c + 35, &r, 4); memcpy(c + 39, &b, 4); c[43] = 4; c[45] = 16;
    memcpy(c + 47, "data\0\0\0\0", 8);
    schick(s, 1, c, sizeof c);
}
static volatile int kopf_schicken;
static void *server(void *x)
{
    int l = (int)socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in a = {0};
    (void)x;
    a.sin_family = AF_INET; a.sin_port = htons((u_short)port); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (bind(l, (struct sockaddr *)&a, sizeof a) || listen(l, 1)) { puts("bind"); exit(1); }
    for (;;) {
        static const char j[] = "\x3c\0\0\0{\"bufferMs\": 600, \"latency\": 0, \"muted\": false, \"volume\": 30}";
        uint8_t e[sizeof j], k[26], d[2048], z[8] = {0};
        uint32_t n = sizeof j - 5;
        int s = (int)accept(l, NULL, NULL);
        verbindungen++;
        memcpy(e, j, sizeof j); memcpy(e, &n, 4);
        schick(s, 3, e, n + 4);
        kopf(s);
        while (!netz_lesen(s, k, 26, 5000) && !netz_lesen(s, d, *(uint32_t *)(k + 22), 1000)) {
            if (k[0] == 4) schick(s, 4, z, 8);
            if (k[0] == 7) infos++;
            if (kopf_schicken) { kopf_schicken = 0; kopf(s); }
        }
        netz_schliessen(s);
    }
    return NULL;
}
static void *client(void *x) { client_laufen(x, &pl); return NULL; }
static void stand(int laut, int stumm, int wechsel)
{
    pthread_mutex_lock(&st.m);
    st.laut = laut; st.stumm = stumm; st.stand_us = zeit_us();
    if (wechsel) st.strom_us = zeit_us();
    pthread_mutex_unlock(&st.m);
}
int main(int n, char **v)
{
    struct client_optionen o = {"127.0.0.1", v[1], "test", "test", &st};
    pthread_t a, b;
    WSADATA w;
    if (n < 2) return 2;
    WSAStartup(0x202, &w);
    port = atoi(v[1]);
    player_neu(&pl);
    pthread_create(&a, NULL, server, NULL);
    pthread_create(&b, NULL, client, &o);
    Sleep(1000); stand(30, 0, 0);
    Sleep(3000); PRUEFE(verbindungen == 1 && pl.laut == 30 && client_verbunden);
    kopf_schicken = 1; Sleep(700); stand(30, 0, 1);         /* gesunder Wechsel: nicht neu verbinden */
    Sleep(2500); PRUEFE(verbindungen == 1);
    stand(55, 0, 0); Sleep(600); PRUEFE(pl.laut == 55 && !infos);   /* Lautstaerke nur ueber die Steuerung */
    player_laut(&pl, 40, 0); Sleep(300); PRUEFE(infos == 1);        /* am Radio gedreht, der Stand ist noch der alte */
    stand(55, 0, 0); Sleep(600); PRUEFE(pl.laut == 40);
    Sleep(1000); stand(40, 1, 0); Sleep(600); PRUEFE(pl.stumm == 1 && infos == 1);
    stand(40, 0, 1); Sleep(1000); PRUEFE(verbindungen == 1);
    Sleep(1500); PRUEFE(verbindungen == 2 && client_verbunden);     /* Wechsel kam nicht an */
    Sleep(2500); PRUEFE(verbindungen == 2);                         /* und keine Schleife */
    client_ruhe = 1; Sleep(1500); PRUEFE(!client_verbunden && verbindungen == 2);
    puts(fehler ? "Neu verbinden -> FEHLER" : "Neu verbinden -> OK");
    return fehler;
}
