/* Ganzer Client gegen einen nachgestellten Snapserver, mit simuliertem Audiogeraet.
 * Der Server zaehlt die Frames in den Samples durch, daher ist die Abweichung direkt messbar.
 *   sync_test PORT PPM ZITTERN_MS STOERUNG     (Stoerung: 0 keine, 1 Stau 1,2 s, 2 Abbruch) */
#include <winsock2.h>
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../src/ausgabe.h"
#include "../../src/client.h"
#include "../../src/netz.h"
#include "../../src/zeit.h"

#define RATE 44100
#define PUFFER_MS 600
#define DAUER_S 20
static int64_t basis;               /* Serveruhr = zeit_us() - basis */
static int zittern, stoerung, port;
static double ppm;
static struct player pl;
static int64_t server_uhr(void) { return zeit_us() - basis; }

static void s32(uint8_t *p, uint32_t v) { memcpy(p, &v, 4); }
static void schick(int s, int typ, int ref, int64_t empf, const void *d, uint32_t n)
{
    static uint8_t b[8192];
    int64_t t = server_uhr();
    memset(b, 0, 26);
    b[0] = (uint8_t)typ; b[4] = (uint8_t)ref; b[5] = (uint8_t)(ref >> 8);
    s32(b + 6, (uint32_t)(t / 1000000)); s32(b + 10, (uint32_t)(t % 1000000));
    s32(b + 14, (uint32_t)(empf / 1000000)); s32(b + 18, (uint32_t)(empf % 1000000));
    s32(b + 22, n);
    memcpy(b + 26, d, n);
    netz_senden(s, b, 26 + n);
}

static void *server(void *x)
{
    int l = (int)socket(AF_INET, SOCK_STREAM, 0), gestoert = 0;
    struct sockaddr_in a = {0};
    int64_t start = zeit_us();
    (void)x;
    a.sin_family = AF_INET; a.sin_port = htons((u_short)port); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (bind(l, (struct sockaddr *)&a, sizeof a) || listen(l, 1)) { puts("bind"); exit(1); }
    while (!pl.beendet) {
        int s = (int)accept(l, NULL, NULL);
        uint8_t k[26], d[2048];
        int64_t idx = server_uhr() * RATE / 1000000 / 882 * 882;
        const char *j = "{\"bufferMs\": 600, \"latency\": 0, \"muted\": false, \"volume\": 100}";
        uint8_t h[4 + 100] = {0}, c[8 + 3 + 44] = {3, 0, 0, 0, 'p', 'c', 'm', 44};
        if (netz_lesen(s, k, 26, 2000) || netz_lesen(s, d, *(uint32_t *)(k + 22), 2000)) { puts("Hallo fehlt"); exit(1); }
        d[*(uint32_t *)(k + 22)] = 0;
        if (k[0] != 5 || !strstr((char *)d + 4, "\"ID\":\"test\"")) { puts("Hallo falsch"); exit(1); }
        s32(h, (uint32_t)strlen(j)); memcpy(h + 4, j, strlen(j));
        schick(s, 3, 0, 0, h, 4 + (uint32_t)strlen(j));
        memcpy(c + 11, "RIFF\0\0\0\0WAVEfmt \x10\0\0\0\1\0\2\0", 24);
        s32(c + 11 + 24, RATE); s32(c + 11 + 28, RATE * 4); c[11 + 32] = 4; c[11 + 34] = 16;
        memcpy(c + 11 + 36, "data\0\0\0\0", 8);
        schick(s, 1, 0, 0, c, sizeof c);
        for (;;) {
            if (netz_warten(s, 1) > 0) {
                int64_t e; uint8_t z[8]; int64_t lat;
                if (netz_lesen(s, k, 26, 1000) || netz_lesen(s, d, *(uint32_t *)(k + 22), 1000)) break;
                if (zittern) Sleep(rand() % zittern);       /* Hinweg, unsymmetrisch */
                e = server_uhr();
                lat = e - ((int64_t)*(int32_t *)(k + 6) * 1000000 + *(int32_t *)(k + 10));
                s32(z, (uint32_t)(lat / 1000000)); s32(z + 4, (uint32_t)(lat % 1000000));
                if (k[0] == 4) schick(s, 4, *(uint16_t *)(k + 2), e, z, 8);
            }
            while (idx * 1000000 / RATE < server_uhr()) {
                static uint8_t w[12 + 882 * 4];
                int64_t ts = idx * 1000000 / RATE;
                int i;
                s32(w, (uint32_t)(ts / 1000000)); s32(w + 4, (uint32_t)(ts % 1000000)); s32(w + 8, 882 * 4);
                for (i = 0; i < 882; i++) {
                    ((int16_t *)(w + 12))[2 * i] = (int16_t)((idx + i) & 0x3fff);
                    ((int16_t *)(w + 12))[2 * i + 1] = (int16_t)((idx + i) >> 14);
                }
                schick(s, 2, 0, 0, w, sizeof w);
                idx += 882;
            }
            if (stoerung && !gestoert && zeit_us() - start > 8000000) {
                gestoert = 1;
                if (stoerung == 1) Sleep(1200); else break;
            }
        }
        netz_schliessen(s);
    }
    return NULL;
}

/* Geraet mit eigenem Quarz (ppm) und 80 ms Puffer */
void *ausgabe_thread(void *arg)
{
    struct player *p = arg;
    enum { N = 882, PUF = 3528 };
    static int16_t d[N * 2];
    double r = RATE * (1 + ppm / 1e6), t0 = (double)zeit_us();
    int64_t geschrieben = PUF, start = zeit_us();
    double max = 0, summe = 0;
    int messungen = 0, still_spaet = 0;
    /* Bei 40 ms Zittern in nur einer Richtung laesst sich die Serveruhr nicht genauer bestimmen: gemessen 3,4 bis 5,4 ms */
    double grenze = zittern >= 40 ? 8000 : 5000;
    while (!p->beendet) {
        double jetzt = (double)zeit_us(), delay = geschrieben - (jetzt - t0) * r / 1e6;
        int64_t hoerbar;
        if (delay > PUF - N) { Sleep(1); continue; }
        if (delay < 0) { geschrieben = (int64_t)((jetzt - t0) * r / 1e6) + PUF; continue; }
        hoerbar = (int64_t)(jetzt + delay * 1e6 / r);
        /* wie auf dem Radio gemessen: einzelne Positionsangaben liegen um Millisekunden daneben */
        player_fuellen(p, d, N, hoerbar + (rand() % 50 ? 0 : rand() % 18000 - 9000));
        geschrieben += N;
        if (zeit_us() - start > (stoerung ? 13 : 4) * 1000000LL) {     /* nach Einschwingen */
            int64_t idx = ((int64_t)d[1] << 14) | d[0];
            double e = (double)(hoerbar - basis - PUFFER_MS * 1000) - idx * 1e6 / RATE;
            if (!p->synchron) { still_spaet++; continue; }
            if (d[0] < 2 || d[0] > 0x3ffd) continue;        /* Ueberlauf des Zaehlers */
            if (e < 0) e = -e;
            if (e > max) max = e;
            summe += e;
            messungen++;
        }
    }
    printf("ppm %+.0f Zittern %d Stoerung %d: Abweichung mittel %.0f us, max %.0f us, Korrekturen %u, Spruenge %u, Luecken %u, still %d -> %s\n",
           ppm, zittern, stoerung, summe / (messungen ? messungen : 1), max, p->korrekturen, p->spruenge,
           p->luecken, still_spaet, messungen > 100 && max < grenze && summe / messungen < 3000 && !still_spaet ? "OK" : "FEHLER");
    return NULL;
}

static void *uhr(void *x) { (void)x; Sleep(DAUER_S * 1000); pl.beendet = 1; return NULL; }

int main(int c, char **v)
{
    struct client_optionen o = {"127.0.0.1", v[1], "test", "test", NULL};
    pthread_t a, b, u;
    WSADATA w;
    (void)c;
    WSAStartup(0x202, &w);
    timeBeginPeriod(1);
    port = atoi(v[1]); ppm = atof(v[2]); zittern = atoi(v[3]); stoerung = atoi(v[4]);
    basis = zeit_us() - 1000000000;
    player_neu(&pl);
    pthread_create(&b, NULL, server, NULL);
    pthread_create(&a, NULL, ausgabe_thread, &pl);
    pthread_create(&u, NULL, uhr, NULL);
    client_laufen(&o, &pl);
    pthread_join(a, NULL);
    return 0;
}
