/* flac_test DATEI.flac AUS.raw: dekodiert eine Datei nach 16 Bit Stereo.
   Danach: abgeschnittene und verfaelschte Daten duerfen nicht abstuerzen. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../src/decoder.h"
int main(int c, char **v)
{
    struct decoder d = {0};
    FILE *f = fopen(v[1], "rb"), *o = c > 2 ? fopen(v[2], "wb") : NULL;
    long n, r;
    size_t i;
    int k;
    uint8_t *b, *t;
    fseek(f, 0, SEEK_END); n = ftell(f); rewind(f);
    b = malloc(n); if (fread(b, 1, n, f) != (size_t)n) return 1;
    if (decoder_kopf(&d, "flac", 4, b, n)) { puts("Kopf ungueltig"); return 1; }
    for (i = 4;;) {                 /* Metadaten ueberspringen */
        int letzter = b[i] & 0x80;
        i += 4 + (b[i + 1] << 16 | b[i + 2] << 8 | b[i + 3]);
        if (letzter) break;
    }
    r = decoder_daten(&d, b + i, n - i);
    if (r < 0) { puts("Dekodierfehler"); return 1; }
    if (o) { fwrite(d.aus, 4, r, o); fclose(o); }
    n -= i; if (n > 20000) n = 20000;
    srand(1);
    for (k = 0; k < 20000; k++) {
        long m = 1 + rand() % n, j;
        t = malloc(m); memcpy(t, b + i, m);     /* exakte Groesse: Lesefehler fallen auf */
        for (j = 0; j < k % 4; j++) t[rand() % m] ^= 1 << rand() % 8;
        decoder_daten(&d, t, m);
        free(t);
    }
    printf("ok %ld Frames, %u Hz, %u Bit\n", r, d.rate, d.bits);
    return 0;
}
