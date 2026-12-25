/* Fremder Pruefwert: cacophony.txt aus dem Projekt mcginty/snow, Noise_KKpsk2_25519_ChaChaPoly_SHA256 */
#include "../../src/sendspin/noise.h"
#include <stdio.h>
#include <string.h>
static int fehler;
#define PRUEFE(x) do { if (!(x)) { printf("FEHLER Zeile %d: %s\n", __LINE__, #x); fehler = 1; } } while (0)
static size_t hex(const char *t, uint8_t *b)
{
    size_t i; unsigned v;
    for (i = 0; t[2 * i]; i++) { sscanf(t + 2 * i, "%2x", &v); b[i] = (uint8_t)v; }
    return i;
}
static const char *const nachricht[][2] = {
    {"4c756477696720766f6e204d69736573", "ca35def5ae56cec33dc2036731ab14896bc4c75dbb07a61f879f8e3afa4c7944babf6443250c604872e33233c3b9a29df5c6d334ae2d53f1bd7f0b265a716b37"},
    {"4d757272617920526f746862617264", "95ebc60d2b1fa672c1f46a8aa265ef51bfe38e7ccb39ec5be34069f14480884366a1f5f0d79fe93ae476bd1897a7a8ae92764898aa5d49e07b5849f35865ba"},
    {"462e20412e20486179656b", "2eb2686b8814a7c0178fe18bfeeafe3e07312d69486d45e6572546"},
    {"4361726c204d656e676572", "eea5791a890cd573a5c2e2345a8f98b0d1f0727acd24584fcddde5"},
    {"4a65616e2d426170746973746520536179", "ab2e1a411abaaa3df9cb497dffe4cfb70af6c71f0815b3c33b35e22329dee72f3e"},
    {"457567656e2042f6686d20766f6e2042617765726b", "ed22a0392c6afbfd6a6adea92b1faf13c4df24072f7060a20b1500609621c6957ac86d82f9"},
};
int main(void)
{
    uint8_t is[32], ie[32], rs[32], re[32], ip[32], rp[32], psk[32], h[32], p[64], c[128], a[128];
    struct noise i, r;
    struct noise_kanal ki, kr;
    size_t np, nc, k;
    hex("e61ef9919cde45dd5f82166404bd08e38bceb5dfdfded0a34c8df7ed542214d1", is);
    hex("893e28b9dc6ca8d611ab664754b8ceb7bac5117349a4439a6b0569da977c464a", ie);
    hex("31e0303fd6418d2f8c0e78b91f22e8caed0fbe48656dcf4767e4834f701b8f62", rp);
    hex("4a3acbfdb163dec651dfa3194dece676d437029c62a408b4c5ea9114246e4893", rs);
    hex("bbdb4cdbd309f1a1f2e1456967fe288cadd6f712d65dc7b7793d5e63da6b375b", re);
    hex("6bc3822a2aa7f4e6981d6538692b3cdf3e6df9eea6ed269eb41d93c22757b75a", ip);
    hex("54686973206973206d7920417573747269616e20706572737065637469766521", psk);
    hex("7f3c5fdcdd3767e2835473a2683971490339f5bbeee82c3690bc606e14db70ed", h);
    noise_neu(&i, 0, is, rp, "John Galt", 9);
    noise_neu(&r, 1, rs, ip, "John Galt", 9);
    np = hex(nachricht[0][0], p); nc = hex(nachricht[0][1], c);
    noise_schreiben1(&i, ie, p, np, a);
    PRUEFE(!memcmp(a, c, nc));
    PRUEFE(noise_lesen1(&r, c, nc, a) == (int)np && !memcmp(a, p, np));
    np = hex(nachricht[1][0], p); nc = hex(nachricht[1][1], c);
    noise_schreiben2(&r, re, psk, p, np, a, &kr);
    PRUEFE(!memcmp(a, c, nc));
    PRUEFE(noise_lesen2(&i, psk, c, nc, a, &ki) == (int)np && !memcmp(a, p, np));
    PRUEFE(!memcmp(i.h, h, 32) && !memcmp(r.h, h, 32));
    for (k = 2; k < 6; k++) {
        struct noise_kanal *von = k & 1 ? &kr : &ki, *nach = k & 1 ? &ki : &kr;
        np = hex(nachricht[k][0], p); nc = hex(nachricht[k][1], c);
        noise_zu(&von->senden, p, np, a);
        PRUEFE(np + 16 == nc && !memcmp(a, c, nc));
        PRUEFE(noise_auf(&nach->lesen, a, nc) == (long)np && !memcmp(a, p, np));
    }
    noise_zu(&ki.senden, p, np, a);
    a[3] ^= 1;
    PRUEFE(noise_auf(&kr.lesen, a, np + 16) < 0);       /* verfaelscht */
    PRUEFE(noise_auf(&kr.lesen, a, 5) < 0);
    puts(fehler ? "FEHLER" : "OK Verschluesselung");
    return fehler;
}
