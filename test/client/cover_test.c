/* PNG-Dekoder gegen ffmpeg: cover_test [NAME...] liest NAME.png und NAME.raw (RGBA, 140 x 140; heisst es *_passt*, darf es wenig abweichen). Danach beschaedigte Dateien. */
#include "../../src/cover.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static uint8_t *laden(const char *name, const char *endung, long *n)
{
    char p[200];
    uint8_t *d;
    FILE *f;
    snprintf(p, sizeof p, "%s.%s", name, endung);
    if (!(f = fopen(p, "rb"))) return NULL;
    fseek(f, 0, SEEK_END); *n = ftell(f); rewind(f);
    d = malloc((size_t)*n);
    if (fread(d, 1, (size_t)*n, f) != (size_t)*n) *n = 0;
    fclose(f);
    return d;
}
int main(int c, char **v)
{
    static uint16_t b[COVER * COVER];
    int k, i, fehler = 0;
    for (k = 1; k < c; k++) {
        long n = 0, m = 0;
        uint8_t *d = laden(v[k], "png", &n), *r = laden(v[k], "raw", &m), *x;
        int falsch = 0, passt = strstr(v[k], "_passt") != NULL;
        long weit = 0;
        if (!d || !r || m != COVER * COVER * 4 || png_lesen(d, (size_t)n, b)) { printf("FEHLER %s\n", v[k]); fehler = 1; continue; }
        for (i = 0; i < COVER * COVER; i++) {
            uint8_t *q = r + 4 * i;
            unsigned a = q[3];
            if (passt) {
                weit += abs((b[i] >> 11) * 8 + 4 - q[0]) + abs((b[i] >> 5 & 63) * 4 + 2 - q[1]) + abs((b[i] & 31) * 8 + 4 - q[2]);
                continue;
            }
            falsch += b[i] != (uint16_t)((q[0] * a / 255) >> 3 << 11 | (q[1] * a / 255) >> 2 << 5 | (q[2] * a / 255) >> 3);
        }
        if (weit / (COVER * COVER * 3) > 4) { printf("FEHLER %s: im Mittel %ld daneben\n", v[k], weit / (COVER * COVER * 3)); fehler = 1; }
        if (falsch) { printf("FEHLER %s: %d Punkte falsch\n", v[k], falsch); fehler = 1; }
        for (i = 0; i < n; i += 1 + i / 50) png_lesen(d, (size_t)i, b);         /* abgeschnitten */
        srand(1);
        x = malloc((size_t)n);
        for (i = 0; i < 1500; i++) {                                            /* beschaedigt: darf nicht abstuerzen */
            int j;
            memcpy(x, d, (size_t)n);
            for (j = 0; j < 1 + i % 4; j++) x[(rand() << 15 | rand()) % (i % 2 ? n : 200)] = (uint8_t)rand();
            png_lesen(x, (size_t)n, b);
        }
        free(x); free(d); free(r);
    }
    if (png_lesen((const uint8_t *)"abc", 3, b) != -1 || cover_setzen(NULL, 0) || cover.nr) fehler = 1;
    printf(fehler ? "FEHLER\n" : "OK Cover, %d Formate\n", c - 1);
    return fehler;
}
