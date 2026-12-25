/* Was kostet eine Sekunde Musik auf dem Radio, in Prozent CPU? kosten DATEI.flac (48 kHz stereo, 16 Bit). Kein Ton.
 * Der CPU-Zaehler des Kernels ist zu grob: deshalb laeuft jeder Schritt dreimal, und die kuerzeste Zeit zaehlt. */
#include "../../src/decoder.h"
#include "../../src/player.h"
#include "../../src/fremd/monocypher/monocypher.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static double uhr(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }
#define MESSEN(summe, was) do { double m_ = 9, a_; int k_; \
    for (k_ = 0; k_ < 3; k_++) { a_ = uhr(); was; a_ = uhr() - a_; if (a_ < m_) m_ = a_; } summe += m_; } while (0)

static void fuellen(const char *name, int bass, int64_t versatz)
{
    static struct player p[3];
    static int16_t block[4800], aus[960 * 2];
    int64_t t = 0;
    double z = 0;
    int i, j;
    for (i = 0; i < 4800; i++) block[i] = (int16_t)(i * 7919);
    for (i = 0; i < 3; i++) {
        player_neu(&p[i]); player_format(&p[i], 48000); player_klang(&p[i], bass, 0);
        player_einstellen(&p[i], 0, 0, 50, 0); player_uhr(&p[i], 0);
    }
    for (j = 0; j < 150; j++, t += 20000) {
        for (i = 0; i < 3; i++) while (p[i].gepuffert < 4800) player_daten(&p[i], t + (int64_t)p[i].gepuffert * 1000000 / 48000, block, 2400);
        MESSEN(z, player_fuellen(&p[k_], aus, 960, t + versatz));
    }
    printf("%-22s %5.2f %%\n", name, 100 * z / 3);
    for (i = 0; i < 3; i++) player_format(&p[i], 0);
}

int main(int c, char **v)
{
    FILE *f = c > 1 ? fopen(v[1], "rb") : NULL;
    static struct decoder d;
    static struct player p;
    uint8_t *b, k[32] = {1}, z24[24] = {2}, mac[16];
    long n, o = 4, l = 0, len = 0;
    int letzter, i;
    unsigned s_ = 0;
    double t_flac = 0, t_krypto = 0, t_ganz = 0, t_ablegen = 0, sek = 0;
    uint32_t summe = 0;
    if (!f) return 2;
    fseek(f, 0, SEEK_END); n = ftell(f); rewind(f);
    b = malloc((size_t)n);
    if (fread(b, 1, (size_t)n, f) != (size_t)n || decoder_kopf(&d, "flac", 4, b, (size_t)n)) return 2;
    do { uint8_t *q = b + o; letzter = q[0] >> 7; o += 4 + (q[1] << 16 | q[2] << 8 | q[3]); } while (!letzter);
    player_neu(&p); player_format(&p, d.rate);
    for (; o < n; o += len) {
        MESSEN(t_flac, len = flac_frame(&d.flac, b + o, (size_t)(n - o), &s_));
        if (len < 0) return 3;
        MESSEN(t_ganz, l = decoder_daten(&d, b + o, (size_t)len));
        if (l < 0) return 3;
        for (i = 0; i < 2 * l; i++) summe = summe * 31 + (uint16_t)d.aus[i];
        MESSEN(t_ablegen, player_daten(&p, (int64_t)(sek * 1e6), d.aus, (unsigned)l));
        MESSEN(t_krypto, crypto_aead_lock(b + o, mac, k, z24, NULL, 0, b + o, (size_t)len));
        sek += (double)l / d.rate;
    }
    printf("%.1f s, %.0f kBit/s, Pruefsumme %08x\n", sek, n * 8 / sek / 1000, (unsigned)summe);
    printf("Entschluesseln         %5.2f %%\nFLAC                   %5.2f %%\nFLAC mit Umwandeln     %5.2f %%\nAblegen                %5.2f %%\n",
           100 * t_krypto / sek, 100 * t_flac / sek, 100 * t_ganz / sek, 100 * t_ablegen / sek);
    fuellen("Fuellen", 0, 0);
    fuellen("Fuellen, Klangregler", 6, 0);
    fuellen("Fuellen, nachregeln", 0, 400);
    return 0;
}
