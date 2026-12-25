#include "noise.h"
#include "../fremd/monocypher/monocypher.h"
#include "../web/sha256.h"
#include <string.h>

static void hmac(const uint8_t k[32], const uint8_t *d, size_t n, uint8_t zusatz, int mit, uint8_t aus[32])
{
    struct sha256 s;
    uint8_t b[64], i[32];
    int j;
    memset(b, 0x36, 64);
    for (j = 0; j < 32; j++) b[j] ^= k[j];
    sha256_neu(&s); sha256_dazu(&s, b, 64); sha256_dazu(&s, d, n);
    if (mit) sha256_dazu(&s, &zusatz, 1);
    sha256_ende(&s, i);
    for (j = 0; j < 64; j++) b[j] ^= 0x36 ^ 0x5c;
    sha256_neu(&s); sha256_dazu(&s, b, 64); sha256_dazu(&s, i, 32);
    sha256_ende(&s, aus);
    crypto_wipe(b, sizeof b);
    crypto_wipe(i, sizeof i);
}

/* HKDF mit zwei oder (c != NULL) drei Ergebnissen */
static void hkdf(const uint8_t ck[32], const uint8_t *d, size_t n, uint8_t a[32], uint8_t b[32], uint8_t *c)
{
    uint8_t t[32], v[32];
    hmac(ck, d, n, 0, 0, t);
    hmac(t, NULL, 0, 1, 1, v); memcpy(a, v, 32);
    hmac(t, v, 32, 2, 1, v); memcpy(b, v, 32);
    if (c) hmac(t, v, 32, 3, 1, c);
    crypto_wipe(t, 32);
    crypto_wipe(v, 32);
}

static void mix_hash(struct noise *z, const void *d, size_t n)
{
    struct sha256 s;
    sha256_neu(&s); sha256_dazu(&s, z->h, 32); sha256_dazu(&s, d, n); sha256_ende(&s, z->h);
}

static void mix_key(struct noise *z, const uint8_t d[32]) { hkdf(z->ck, d, 32, z->ck, z->k, NULL); z->n = 0; }

static void mix_dh(struct noise *z, const uint8_t geheim[32], const uint8_t fremd[32])
{
    uint8_t g[32];
    crypto_x25519(g, geheim, fremd);
    mix_key(z, g);
    crypto_wipe(g, 32);
}

static void mix_psk(struct noise *z, const uint8_t psk[32])
{
    uint8_t t[32];
    hkdf(z->ck, psk, 32, z->ck, t, z->k);
    z->n = 0;
    mix_hash(z, t, 32);
    crypto_wipe(t, 32);
}

/* Fuer jede Nachricht neu ansetzen: Monocypher wechselt sonst nach jeder den Schluessel */
static void aead(crypto_aead_ctx *c, const uint8_t k[32], uint64_t n)
{
    uint8_t nonce[12] = {0};
    int i;
    for (i = 0; i < 8; i++) nonce[4 + i] = (uint8_t)(n >> 8 * i);
    crypto_aead_init_ietf(c, k, nonce);
}

static void schliessen(struct noise *z, const void *d, size_t n, uint8_t *aus)
{
    crypto_aead_ctx c;
    aead(&c, z->k, z->n++);
    crypto_aead_write(&c, aus, aus + n, z->h, 32, d, n);
    crypto_wipe(&c, sizeof c);
    mix_hash(z, aus, n + NOISE_MAC);
}

static int oeffnen(struct noise *z, const uint8_t *d, size_t n, uint8_t *aus)
{
    crypto_aead_ctx c;
    int r;
    if (n < NOISE_MAC) return -1;
    aead(&c, z->k, z->n++);
    r = crypto_aead_read(&c, aus, d + n - NOISE_MAC, z->h, 32, d, n - NOISE_MAC);
    crypto_wipe(&c, sizeof c);
    if (r) return -1;
    mix_hash(z, d, n);
    return (int)(n - NOISE_MAC);
}

static void teilen(struct noise *z, struct noise_richtung *vom_ersten, struct noise_richtung *vom_zweiten)
{
    hkdf(z->ck, NULL, 0, vom_ersten->k, vom_zweiten->k, NULL);
    vom_ersten->n = vom_zweiten->n = 0;
    crypto_wipe(z->ck, 32); crypto_wipe(z->k, 32); crypto_wipe(z->e, 32); crypto_wipe(z->s, 32);
}

void noise_neu(struct noise *z, int antwortend, const uint8_t eigen[32], const uint8_t fremd[32], const void *prolog, size_t n)
{
    static const char name[] = "Noise_KKpsk2_25519_ChaChaPoly_SHA256";
    struct sha256 s;
    uint8_t oeff[32];
    memset(z, 0, sizeof *z);
    sha256_neu(&s); sha256_dazu(&s, name, sizeof name - 1); sha256_ende(&s, z->h);
    memcpy(z->ck, z->h, 32);
    memcpy(z->s, eigen, 32);
    memcpy(z->rs, fremd, 32);
    mix_hash(z, prolog, n);
    crypto_x25519_public_key(oeff, eigen);
    mix_hash(z, antwortend ? fremd : oeff, 32);
    mix_hash(z, antwortend ? oeff : fremd, 32);
}

int noise_lesen1(struct noise *z, const uint8_t *d, size_t n, uint8_t *aus)
{
    if (n < 32 + NOISE_MAC) return -1;
    memcpy(z->re, d, 32);
    mix_hash(z, z->re, 32);
    mix_key(z, z->re);
    mix_dh(z, z->s, z->re);         /* es */
    mix_dh(z, z->s, z->rs);         /* ss */
    return oeffnen(z, d + 32, n - 32, aus);
}

void noise_schreiben2(struct noise *z, const uint8_t f[32], const uint8_t psk[32], const void *inhalt, size_t n,
                      uint8_t *aus, struct noise_kanal *k)
{
    crypto_x25519_public_key(aus, f);
    mix_hash(z, aus, 32);
    mix_key(z, aus);
    mix_dh(z, f, z->re);            /* ee */
    mix_dh(z, f, z->rs);            /* se */
    mix_psk(z, psk);
    schliessen(z, inhalt, n, aus + 32);
    teilen(z, &k->lesen, &k->senden);
}

void noise_zu(struct noise_richtung *r, const uint8_t *d, size_t n, uint8_t *aus)
{
    crypto_aead_ctx c;
    aead(&c, r->k, r->n++);
    crypto_aead_write(&c, aus, aus + n, NULL, 0, d, n);
}

long noise_auf(struct noise_richtung *r, uint8_t *d, size_t n)
{
    crypto_aead_ctx c;
    if (n < NOISE_MAC) return -1;
    aead(&c, r->k, r->n++);
    if (crypto_aead_read(&c, d, d + n - NOISE_MAC, NULL, 0, d, n - NOISE_MAC)) return -1;
    return (long)(n - NOISE_MAC);
}

#ifdef NOISE_TEST
void noise_schreiben1(struct noise *z, const uint8_t f[32], const void *inhalt, size_t n, uint8_t *aus)
{
    memcpy(z->e, f, 32);
    crypto_x25519_public_key(aus, f);
    mix_hash(z, aus, 32);
    mix_key(z, aus);
    mix_dh(z, f, z->rs);
    mix_dh(z, z->s, z->rs);
    schliessen(z, inhalt, n, aus + 32);
}

int noise_lesen2(struct noise *z, const uint8_t psk[32], const uint8_t *d, size_t n, uint8_t *aus, struct noise_kanal *k)
{
    int r;
    if (n < 32 + NOISE_MAC) return -1;
    memcpy(z->re, d, 32);
    mix_hash(z, z->re, 32);
    mix_key(z, z->re);
    mix_dh(z, z->e, z->re);
    mix_dh(z, z->s, z->re);
    mix_psk(z, psk);
    if ((r = oeffnen(z, d + 32, n - 32, aus)) < 0) return r;
    teilen(z, &k->senden, &k->lesen);
    return r;
}
#endif
