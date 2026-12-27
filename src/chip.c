#include "chip.h"
#include "web/sha256.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef _WIN32
/* nur fuer den Test am PC */
#define rename(a, b) (remove(b), (rename)(a, b))
#define fsync(d) 0
#define sync() ((void)0)
#endif

static const unsigned char firmware[] = {
#embed "fremd/atheros/athwlan.bin.z77"
};
static const unsigned char daten[] = {
#embed "fremd/atheros/data.patch.z77.bin"
};
/* ar6000.ko 2.2.1.83 der Community-Firmware; nur damit ist die Firmware erprobt */
static const uint8_t treiber[32] = {
    0xca, 0x92, 0xe5, 0xb2, 0x11, 0x9e, 0xe5, 0x80, 0xdf, 0xc9, 0x1c, 0x73, 0x49, 0xe7, 0x74, 0x14,
    0x7b, 0xda, 0xcc, 0x43, 0x0d, 0x7a, 0x0f, 0xe5, 0x69, 0xa3, 0x47, 0xa7, 0xeb, 0x0d, 0x17, 0x90};

/* Stellen im Ladeskript, der Reihe nach. Ohne die Datei athwlan.bin.z77 laedt es weiter die alte Firmware. */
static const char *const stellen[][2] = {
    {"            LOADADDR=0x502400\n",
     "            LOADADDR=0x502400; DSADDR=0x52d8bc; DSFILE=data.patch.hw2_0.bin\n"},
    {"        if [ -r $wlanapp.z77 ]\n",
     "        # Ondo: firmware 2.2.1.91, only if its file is there\n"
     "        if [ -r $WORKAREA/athwlan.bin.z77 ] && [ \"$TARGET_VERSION\" = \"$AR6002_VERSION_REV2\" ]; then\n"
     "            LOADADDR=0x502070; DSADDR=0x52d6c8; DSFILE=data.patch.z77.bin\n"
     "            $IMAGEPATH/bmiloader -i $NETIF --begin --address=0x9140f0\n"
     "        fi\n"
     "        if [ -r $wlanapp.z77 ]\n"},
    {"\n            $IMAGEPATH/bmiloader -i $NETIF --write --address=0x52d8bc --file=$WORKAREA/data.patch.hw2_0.bin\n",
     "\n            $IMAGEPATH/bmiloader -i $NETIF --write --address=$DSADDR --file=$WORKAREA/$DSFILE\n"},
    {"--address=0x500418 --param=0x52d8bc\n", "--address=0x500418 --param=$DSADDR\n"},
};
#define STELLEN (sizeof stellen / sizeof *stellen)
#define SKRIPT_MAX 32768

/* Ganze Datei; NULL = fehlt, leer oder zu gross. Mit Nullbyte am Ende */
static char *holen(const char *pfad, size_t max, size_t *n)
{
    FILE *f = fopen(pfad, "rb");
    char *b = f ? malloc(max + 2) : NULL;
    *n = b ? fread(b, 1, max + 1, f) : 0;
    if (b && (ferror(f) || !*n || *n > max)) { free(b); b = NULL; }
    if (f) fclose(f);
    if (b) b[*n] = 0;
    return b;
}

static int gleich(const char *pfad, const void *d, size_t n)
{
    size_t k;
    char *b = holen(pfad, n, &k);
    int r = b && k == n && !memcmp(b, d, n);
    free(b);
    return r;
}

/* Erst vollstaendig daneben, dann umbenennen: ein Stromausfall hinterlaesst nie eine halbe Datei */
static int ablegen(const char *pfad, const void *d, size_t n, int rechte)
{
    char neu[256];
    FILE *f;
    int schlecht;
    snprintf(neu, sizeof neu, "%s.neu", pfad);
    if (!(f = fopen(neu, "wb"))) return -1;
    schlecht = fwrite(d, 1, n, f) != n || fflush(f) || fsync(fileno(f));
    if (fclose(f) || schlecht || chmod(neu, rechte) || rename(neu, pfad)) { unlink(neu); return -1; }
    sync();
    return 0;
}

static int treiber_passt(const char *pfad)
{
    struct sha256 s;
    uint8_t h[32];
    size_t n;
    char *b = holen(pfad, 1 << 20, &n);
    if (!b) return 0;
    sha256_neu(&s);
    sha256_dazu(&s, b, n);
    sha256_ende(&s, h);
    free(b);
    return !memcmp(h, treiber, sizeof h);
}

/* 1 = b geaendert, 0 = war schon so, -1 = unbekanntes Skript. In b muss Platz fuer die Zusaetze sein */
static int anpassen(char *b)
{
    size_t i;
    if (strstr(b, stellen[1][1]) && strstr(b, stellen[0][1]) && strstr(b, stellen[2][1]) && strstr(b, stellen[3][1])) return 0;
    for (i = 0; i < STELLEN; i++) {
        char *p = strstr(b, stellen[i][0]);
        if (!p || strstr(p + 1, stellen[i][0])) return -1;       /* jede Stelle genau einmal */
    }
    for (i = 0; i < STELLEN; i++) {
        char *p = strstr(b, stellen[i][0]);
        size_t alt = strlen(stellen[i][0]), neu = strlen(stellen[i][1]);
        memmove(p + neu, p + alt, strlen(p + alt) + 1);
        memcpy(p, stellen[i][1], neu);
    }
    return 1;
}

int chip_firmware(const char *ordner, const char *aus)
{
    char skript[200], fw[200], ds[200], ko[200], *b;
    size_t n;
    int r = 0, s;
    snprintf(skript, sizeof skript, "%s/loadAR6000l.sh", ordner);
    snprintf(fw, sizeof fw, "%s/athwlan.bin.z77", ordner);
    snprintf(ds, sizeof ds, "%s/data.patch.z77.bin", ordner);
    snprintf(ko, sizeof ko, "%s/ar6000.ko", ordner);
    if (!access(aus, F_OK)) {
        if (access(fw, F_OK)) return 0;
        if (unlink(fw)) return -1;
        sync();
        return 1;
    }
    if (!treiber_passt(ko)) return -1;
    if (!(b = holen(skript, SKRIPT_MAX - 2048, &n))) return -1;
    {
        char *g = realloc(b, SKRIPT_MAX);
        if (!g) { free(b); return -1; }
        b = g;
    }
    s = anpassen(b);
    /* Reihenfolge: Das alte Skript wuerde athwlan.bin.z77 an die falsche Adresse laden. Deshalb kommt es zuerst dran,
       und die Firmware liegt erst da, wenn alles andere stimmt. */
    if (s > 0) {
        if (!access(fw, F_OK)) unlink(fw);
        s = ablegen(skript, b, strlen(b), 0755) ? -1 : 1;
    }
    free(b);
    if (s < 0) return -1;
    r = s;
    if (!gleich(ds, daten, sizeof daten)) {
        if (ablegen(ds, daten, sizeof daten, 0644)) return -1;
        r = 1;
    }
    if (!gleich(fw, firmware, sizeof firmware)) {
        if (ablegen(fw, firmware, sizeof firmware, 0644)) return -1;
        r = 1;
    }
    return r;
}
