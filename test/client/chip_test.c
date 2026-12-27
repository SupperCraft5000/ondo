/* Neue Chip-Firmware: nur bei bekanntem Treiber und Skript, vollstaendig, wiederholbar, mit Rueckweg.
   Aufruf: chip_test ORDNER, darin eine Kopie von /lib/atheros aus der Community-Firmware */
#include "../../src/chip.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static int fehler;
#define PRUEFE(x) do { if (!(x)) { printf("FEHLER Zeile %d: %s\n", __LINE__, #x); fehler = 1; } } while (0)
static char o[200], skript[256], fw[256], ds[256], ko[256], aus[256];
static char *lesen(const char *p, size_t *n)
{
    FILE *f = fopen(p, "rb");
    char *b = calloc(1, 1 << 20);
    *n = f ? fread(b, 1, (1 << 20) - 1, f) : 0;
    if (f) fclose(f);
    return b;
}
static void schreiben(const char *p, const char *d, size_t n) { FILE *f = fopen(p, "wb"); fwrite(d, 1, n, f); fclose(f); }
static int da(const char *p) { return !access(p, F_OK); }
int main(int argc, char **argv)
{
    char *alt, *neu, *t, *x;
    size_t na, nn, nt, nx;
    if (argc < 2) return 2;
    snprintf(o, sizeof o, "%s", argv[1]);
    snprintf(skript, sizeof skript, "%s/loadAR6000l.sh", o);
    snprintf(fw, sizeof fw, "%s/athwlan.bin.z77", o);
    snprintf(ds, sizeof ds, "%s/data.patch.z77.bin", o);
    snprintf(ko, sizeof ko, "%s/ar6000.ko", o);
    snprintf(aus, sizeof aus, "%s/aus", o);
    alt = lesen(skript, &na);
    t = lesen(ko, &nt);

    t[100] ^= 1; schreiben(ko, t, nt);                          /* anderer Treiber: nichts anfassen */
    PRUEFE(chip_firmware(o, aus) == -1); PRUEFE(!da(fw) && !da(ds));
    t[100] ^= 1; schreiben(ko, t, nt);
    schreiben(skript, "#!/bin/sh\n", 10);                       /* anderes Skript: ebenso */
    PRUEFE(chip_firmware(o, aus) == -1); PRUEFE(!da(fw) && !da(ds));
    schreiben(skript, alt, na);

    PRUEFE(chip_firmware(o, aus) == 1);
    neu = lesen(skript, &nn);
    PRUEFE(nn == na + 347); PRUEFE(strstr(neu, "--begin --address=0x9140f0") && !strstr(neu, "--param=0x52d8bc"));
    PRUEFE(da(fw) && da(ds));
    PRUEFE(chip_firmware(o, aus) == 0);                         /* zweites Mal: nichts zu tun */
    schreiben(fw, "kaputt", 6);
    PRUEFE(chip_firmware(o, aus) == 1); PRUEFE(chip_firmware(o, aus) == 0);

    schreiben(aus, "", 0);                                      /* Rueckweg */
    PRUEFE(chip_firmware(o, aus) == 1); PRUEFE(!da(fw)); PRUEFE(chip_firmware(o, aus) == 0);
    unlink(aus);
    PRUEFE(chip_firmware(o, aus) == 1); PRUEFE(da(fw));
    x = lesen(skript, &nx);
    PRUEFE(nx == nn && !memcmp(x, neu, nn));
    if (!fehler) printf("chip_test: OK\n");
    return fehler;
}
