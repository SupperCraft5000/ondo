#include "schluessel.h"
#include "../fremd/monocypher/monocypher.h"
#include "../web/sha256.h"
#include "../zufall.h"
#include <string.h>
#ifdef _WIN32
#include <io.h>
#define fsync _commit
#else
#include <sys/stat.h>
#include <unistd.h>
#endif

/* SHA-256("sendspin-sentinel-psk-v1"): oeffentlich bekannt, fuer Server ohne Kopplung */
const uint8_t sentinel_psk[32] = {
    0x1b, 0x5e, 0x24, 0xdb, 0xc1, 0xae, 0xd9, 0x5f, 0xc2, 0xa5, 0xa3, 0x38, 0xa9, 0x0c, 0x05, 0xdf,
    0x44, 0xbd, 0x10, 0xf5, 0xec, 0x1f, 0x4c, 0xd6, 0x6c, 0xbf, 0x86, 0x27, 0x27, 0x67, 0xb9, 0xd3};

void psk_kennung(const uint8_t psk[32], uint8_t aus[32])
{
    struct sha256 s;
    sha256_neu(&s); sha256_dazu(&s, "sendspin-psk-id-v1", 18); sha256_dazu(&s, psk, 32); sha256_ende(&s, aus);
}

void b64_schreiben(const uint8_t *d, size_t n, char *aus)
{
    static const char abc[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
    uint32_t v = 0;
    int bits = 0;
    while (n--) {
        v = v << 8 | *d++;
        for (bits += 8; bits >= 6; ) { bits -= 6; *aus++ = abc[v >> bits & 63]; }
    }
    if (bits) *aus++ = abc[v << (6 - bits) & 63];
    *aus = 0;
}

int b64_lesen(const char *t, uint8_t *aus, size_t max)
{
    uint32_t v = 0;
    int bits = 0;
    size_t n = 0;
    for (; *t; t++) {
        int c = *t, w = c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 :
            c == '-' ? 62 : c == '_' ? 63 : -1;
        if (w < 0) return -1;
        v = v << 6 | (uint32_t)w;
        if ((bits += 6) < 8) continue;
        bits -= 8;
        if (n == max) return -1;
        aus[n++] = (uint8_t)(v >> bits);
    }
    return bits >= 6 || (v & ((1u << bits) - 1)) ? -1 : (int)n;
}

void schluessel_token(const struct schluessel *k, char *aus)
{
    static const char abc[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ934567";       /* base32, 2 wird zu 9 */
    uint8_t d[64];
    uint32_t v = 0;
    int bits = 0, i;
    memcpy(d, k->oeffentlich, 32);
    memcpy(d + 32, k->kopplung, 32);
    strcpy(aus, "SP:0");
    aus += 4;
    for (i = 0; i < 64; i++) {
        v = v << 8 | d[i];
        for (bits += 8; bits >= 5; ) { bits -= 5; *aus++ = abc[v >> bits & 31]; }
    }
    *aus++ = abc[v << (5 - bits) & 31];
    *aus = 0;
}

static int sichern(const struct schluessel *k, const char *pfad)
{
    char neu[256], a[B64_32], b[B64_32];
    int i, r;
    FILE *f;
    if (snprintf(neu, sizeof neu, "%s.neu", pfad) >= (int)sizeof neu || !(f = fopen(neu, "w"))) return -1;
#ifndef _WIN32
    fchmod(fileno(f), 0600);
#endif
    b64_schreiben(k->geheim, 32, a);
    b64_schreiben(k->kopplung, 32, b);
    fprintf(f, "radio %s %s\n", a, b);
    for (i = 0; i < SERVER_MAX; i++) if (k->server[i].da) {
        b64_schreiben(k->server[i].server, 32, a);
        b64_schreiben(k->server[i].psk, 32, b);
        fprintf(f, "server %s %s\n", a, b);
    }
    crypto_wipe(a, sizeof a);
    crypto_wipe(b, sizeof b);
    r = fflush(f) || ferror(f) || fsync(fileno(f));
    if (fclose(f)) r = 1;
#ifdef _WIN32
    if (!r) remove(pfad);
#endif
    if (r || rename(neu, pfad)) { remove(neu); return -1; }
    return 0;
}

int schluessel_laden(struct schluessel *k, const char *pfad)
{
    char z[128], art[8], a[B64_32], b[B64_32];
    int n = 0, da = 0;
    FILE *f = fopen(pfad, "r");
    memset(k, 0, sizeof *k);
    while (f && fgets(z, sizeof z, f)) {
        uint8_t x[32], y[32];
        if (sscanf(z, "%7s %43s %43s", art, a, b) != 3 || b64_lesen(a, x, 32) != 32 || b64_lesen(b, y, 32) != 32) continue;
        if (!strcmp(art, "radio")) { memcpy(k->geheim, x, 32); memcpy(k->kopplung, y, 32); da = 1; }
        else if (!strcmp(art, "server") && n < SERVER_MAX) {
            memcpy(k->server[n].server, x, 32); memcpy(k->server[n].psk, y, 32); k->server[n++].da = 1;
        }
    }
    if (f) fclose(f);
    if (!da) {
        if (zufall(k->geheim, 32) || zufall(k->kopplung, 32) || sichern(k, pfad)) return -1;
        fprintf(stderr, "New Sendspin identity created\n");
    }
    crypto_x25519_public_key(k->oeffentlich, k->geheim);
    return 0;
}

int schluessel_server(struct schluessel *k, const char *pfad, const uint8_t server[32], const uint8_t *psk)
{
    int i, j;
    for (i = 0; i < SERVER_MAX; i++)
        if (!k->server[i].da || !memcmp(k->server[i].server, server, 32)) break;
    if (!psk) {
        if (i == SERVER_MAX || !k->server[i].da) return 0;
        for (j = i; j < SERVER_MAX - 1; j++) k->server[j] = k->server[j + 1];
        memset(&k->server[SERVER_MAX - 1], 0, sizeof k->server[0]);
        return sichern(k, pfad);
    }
    if (i == SERVER_MAX) i--;           /* voll: der aelteste faellt heraus */
    for (j = i; j > 0; j--) k->server[j] = k->server[j - 1];
    memcpy(k->server[0].server, server, 32);
    memcpy(k->server[0].psk, psk, 32);
    k->server[0].da = 1;
    return sichern(k, pfad);
}
