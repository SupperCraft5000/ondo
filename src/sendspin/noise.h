/* Noise_KKpsk2_25519_ChaChaPoly_SHA256, Seite des Antwortenden. https://noiseprotocol.org/noise.html */
#ifndef NOISE_H
#define NOISE_H
#include <stddef.h>
#include <stdint.h>
#define NOISE_MAC 16
struct noise {
    uint8_t ck[32], h[32], k[32];
    uint64_t n;
    uint8_t s[32], rs[32], e[32], re[32];       /* geheim eigen, oeffentlich fremd, geheim fluechtig, fremd fluechtig */
};
struct noise_richtung { uint8_t k[32]; uint64_t n; };
struct noise_kanal { struct noise_richtung senden, lesen; };

/* antwortend: 1 = wir sind die zweite Seite (Client), 0 = beginnende Seite (nur im Test) */
void noise_neu(struct noise *z, int antwortend, const uint8_t eigen[32], const uint8_t fremd[32], const void *prolog, size_t n);
/* Liest die erste Nachricht; Rueckgabe: Laenge des Inhalts in aus (hoechstens n - 48), <0 = ungueltig */
int noise_lesen1(struct noise *z, const uint8_t *d, size_t n, uint8_t *aus);
/* Schreibt die zweite Nachricht (n + 48 Bytes) und leitet die Schluessel fuer den Kanal ab. z->h bleibt gueltig. */
void noise_schreiben2(struct noise *z, const uint8_t fluechtig[32], const uint8_t psk[32], const void *inhalt, size_t n,
                      uint8_t *aus, struct noise_kanal *k);
/* aus braucht n + 16 Bytes und darf gleich d sein */
void noise_zu(struct noise_richtung *r, const uint8_t *d, size_t n, uint8_t *aus);
/* entschluesselt an Ort und Stelle; Rueckgabe: Laenge des Klartexts, <0 = ungueltig */
long noise_auf(struct noise_richtung *r, uint8_t *d, size_t n);
#ifdef NOISE_TEST
void noise_schreiben1(struct noise *z, const uint8_t fluechtig[32], const void *inhalt, size_t n, uint8_t *aus);
int noise_lesen2(struct noise *z, const uint8_t psk[32], const uint8_t *d, size_t n, uint8_t *aus, struct noise_kanal *k);
#endif
#endif
