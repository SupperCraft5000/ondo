/* Laeuft am PC: Schluessel fuer Updates und signierte Pakete.
 *   paket daten SCHLUESSEL VERSION            schreibt Version und oeffentlichen Schluessel als C-Datei auf die Ausgabe
 *   paket bauen SCHLUESSEL VERSION PROGRAMM PAKET
 *   paket gesamt SCHLUESSEL VERSION PROGRAMM PAKET KERNEL GRUNDSYSTEM FIRMWAREVERSION   (Dateien) */
#include "update.h"
#include "fremd/monocypher/monocypher.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void w32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }

static size_t lesen(const char *name, uint8_t *d, size_t max)
{
    FILE *f = fopen(name, "rb");
    size_t n = f ? fread(d, 1, max, f) : 0;
    if (f) fclose(f);
    if (!n || n == max) { fprintf(stderr, "%s is missing or too large\n", name); exit(2); }
    return n;
}

static int gesamt(char **v, const uint8_t geheim[64], const uint8_t offen[32])
{
    static const int quelle[] = {4, 6, 7}, laenge[] = {84, 240, 244};
    uint8_t *d = calloc(1, GESAMT_MAX);
    struct gesamt g;
    const char *fehler;
    size_t n = GESAMT_KOPF, k;
    FILE *f;
    int i;
    memcpy(d, PAKET_MARKE, 16);
    w32(d + 80, PAKET_GESAMT);
    strcpy((char *)d + 88, v[3]);
    lesen(v[8], d + 112, 128);
    for (i = 0; i < 3; i++) {
        k = lesen(v[quelle[i]], d + n, GESAMT_MAX - n);
        w32(d + laenge[i], (uint32_t)k);
        crypto_blake2b(d + 248 + 32 * i, 32, d + n, k);
        n += k;
    }
    crypto_eddsa_sign(d + 16, geheim, d + 80, GESAMT_KOPF - 80);
    if ((fehler = gesamt_kopf(d, offen, &g))) { fprintf(stderr, "%s\n", fehler); return 1; }
    if (!(f = fopen(v[5], "wb")) || fwrite(d, 1, n, f) != n || fclose(f)) { fprintf(stderr, "Package not written\n"); return 1; }
    printf("%s: Ondo %s mit Firmware %.*s, %u Bytes\n", v[5], g.version, (int)strcspn(g.firmware, "\r\n"), g.firmware, (unsigned)n);
    return 0;
}

int main(int c, char **v)
{
    uint8_t keim[33], geheim[64], offen[32], *d;
    char version[24];
    const char *fehler;
    FILE *f;
    size_t n;
    int i;
    if (c < 4 || strlen(v[3]) > 23 || !(f = fopen(v[2], "rb"))) { fprintf(stderr, "Wrong usage or key missing\n"); return 2; }
    n = fread(keim, 1, sizeof keim, f);
    fclose(f);
    if (n != 32) { fprintf(stderr, "The update key is damaged\n"); return 2; }
    crypto_eddsa_key_pair(geheim, offen, keim);
    if (!strcmp(v[1], "daten")) {
        printf("/* erzeugt von build.ps1 */\n#define VERSION \"%s\"\nstatic const unsigned char update_schluessel[32] = {", v[3]);
        for (i = 0; i < 32; i++) printf("%d,", offen[i]);
        printf("};\n");
        return 0;
    }
    if (!strcmp(v[1], "gesamt") && c == 9) return gesamt(v, geheim, offen);
    if (strcmp(v[1], "bauen") || c < 6 || !(f = fopen(v[4], "rb"))) { fprintf(stderr, "Program is missing\n"); return 2; }
    d = calloc(1, PAKET_MAX);
    n = fread(d + PAKET_KOPF, 1, PAKET_MAX - PAKET_KOPF, f);
    fclose(f);
    if (n >= PAKET_MAX - PAKET_KOPF) { fprintf(stderr, "Program too large\n"); return 2; }
    memcpy(d, PAKET_MARKE, 16);
    w32(d + 80, PAKET_PROGRAMM);
    w32(d + 84, (uint32_t)n);
    strcpy((char *)d + 88, v[3]);
    n += PAKET_KOPF;
    crypto_eddsa_sign(d + 16, geheim, d + 80, n - 80);
    if ((fehler = paket_pruefen(d, n, offen, version))) { fprintf(stderr, "%s\n", fehler); return 1; }
    if (!(f = fopen(v[5], "wb")) || fwrite(d, 1, n, f) != n || fclose(f)) { fprintf(stderr, "Package not written\n"); return 1; }
    printf("%s: Fassung %s, %u Bytes\n", v[5], version, (unsigned)n);
    return 0;
}
