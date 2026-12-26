#include "update.h"
#include "fremd/monocypher/monocypher.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static uint32_t le32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

const char *paket_pruefen(const uint8_t *d, size_t n, const uint8_t oeffentlich[32], char *version)
{
    size_t i;
    if (n < PAKET_KOPF || memcmp(d, PAKET_MARKE, 16)) return "This is not an update file";
    if (crypto_eddsa_check(d + 16, oeffentlich, d + 80, n - 80)) return "The file is damaged or not signed for this radio";
    if (le32(d + 80) != PAKET_PROGRAMM) return "The version on the radio does not know this kind of update yet";
    if (le32(d + 84) != n - PAKET_KOPF || n < PAKET_KOPF + 4 || memcmp(d + PAKET_KOPF, "\177ELF", 4) || !memchr(d + 88, 0, 24))
        return "The update file is malformed";
    for (i = 88; d[i]; i++) if (d[i] < 33 || d[i] > 126 || d[i] == '"' || d[i] == '\\') return "The update file is malformed";
    memcpy(version, d + 88, 24);
    return NULL;
}

const char *gesamt_kopf(const uint8_t *d, const uint8_t oeffentlich[32], struct gesamt *g)
{
    size_t i;
    if (memcmp(d, PAKET_MARKE, 16) || le32(d + 80) != PAKET_GESAMT) return "This is not an update file";
    if (crypto_eddsa_check(d + 16, oeffentlich, d + 80, GESAMT_KOPF - 80)) return "The file is damaged or not signed for this radio";
    g->programm = le32(d + 84);
    memcpy(g->version, d + 88, 24);
    memcpy(g->firmware, d + 112, 128);
    g->kern = le32(d + 240);
    g->wurzel = le32(d + 244);
    memcpy(g->hash, d + 248, 96);
    if (g->programm < 1000 || g->programm > PAKET_MAX - GESAMT_KOPF || g->kern < 1000 || g->kern > 4 << 20 || g->wurzel < 1000 || g->wurzel > 24 << 20
        || !memchr(g->version, 0, 24) || !memchr(g->firmware, 0, 128) || !*g->firmware) return "The update file is malformed";
    for (i = 0; g->version[i]; i++) if (g->version[i] < 33 || g->version[i] > 126 || g->version[i] == '"' || g->version[i] == '\\') return "The update file is malformed";
    return NULL;
}

#ifndef _WIN32
static int schreiben(const char *name, const uint8_t *d, size_t n)
{
    FILE *f = fopen(name, "wb");
    int r = -1;
    if (!f) return -1;
    if (fwrite(d, 1, n, f) == n && !fflush(f) && !fsync(fileno(f))) r = 0;
    if (fclose(f)) r = -1;
    if (!r) r = chmod(name, 0755);
    if (r) unlink(name);
    return r;
}

static int kopieren(const char *von, const char *nach)
{
    FILE *f = fopen(von, "rb");
    uint8_t *b = f ? malloc(PAKET_MAX) : NULL;
    size_t n = b ? fread(b, 1, PAKET_MAX, f) : 0;
    int r = n > 4 && n < PAKET_MAX && !ferror(f) ? schreiben(nach, b, n) : -1;
    free(b);
    if (f) fclose(f);
    return r;
}

const char *update_einspielen(const char *ordner, const uint8_t *programm, size_t n)
{
    char ziel[96], neu[112], alt[112], alt_neu[120], frisch[112], versuche[112];
    snprintf(ziel, sizeof ziel, "%s/snapradio", ordner);
    snprintf(neu, sizeof neu, "%s.neu", ziel);
    snprintf(alt, sizeof alt, "%s.alt", ziel);
    snprintf(alt_neu, sizeof alt_neu, "%s.neu", alt);
    snprintf(frisch, sizeof frisch, "%s/frisch", ordner);
    snprintf(versuche, sizeof versuche, "%s/versuche", ordner);
    if (n < 4 || memcmp(programm, "\177ELF", 4)) return "The update file is malformed";
    if (schreiben(neu, programm, n)) return "No space left on the radio";
    /* Hat sich die laufende Fassung selbst noch nicht bewaehrt, bleibt die davor als Rueckfall */
    if (access(frisch, F_OK) || access(alt, F_OK)) {
        if (kopieren(ziel, alt_neu) || rename(alt_neu, alt)) { unlink(neu); return "The current version could not be backed up"; }
    }
    if (schreiben(frisch, (const uint8_t *)"1\n", 2)) { unlink(neu); return "No space left on the radio"; }
    sync();
    unlink(versuche);
    if (rename(neu, ziel)) { unlink(neu); unlink(frisch); return "The new version could not be put in place"; }
    /* start.sh kann die Marke eben noch fuer die alte Fassung geloescht haben */
    if (access(frisch, F_OK)) schreiben(frisch, (const uint8_t *)"1\n", 2);
    sync();
    return NULL;
}

void start_gewollt(void)
{
    char b[112];
    if (!update_ordner()) return;
    snprintf(b, sizeof b, "%s/versuche", update_ordner());
    unlink(b);
}

const char *update_ordner(void)
{
    static char o[80];
    char b[96], *p;
    ssize_t n;
    if (*o) return o;
    n = readlink("/proc/self/exe", o, sizeof o - 1);
    if (n > 0) {
        o[n] = 0;
        if ((p = strrchr(o, '/')) && p != o) {
            *p = 0;
            snprintf(b, sizeof b, "%s/start.sh", o);
            if (!access(b, R_OK)) return o;
        }
    }
    *o = 0;
    return NULL;
}
#endif
