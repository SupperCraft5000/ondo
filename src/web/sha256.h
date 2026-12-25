#ifndef SHA256_H
#define SHA256_H
#include <stddef.h>
#include <stdint.h>
struct sha256 { uint32_t h[8]; uint64_t n; uint8_t b[64]; };
void sha256_neu(struct sha256 *s);
void sha256_dazu(struct sha256 *s, const void *d, size_t n);
void sha256_ende(struct sha256 *s, uint8_t aus[32]);
/* PBKDF2-HMAC-SHA256, ein Block (32 Byte) */
void pbkdf2(const char *passwort, const uint8_t *salz, size_t n, unsigned runden, uint8_t aus[32]);
#endif
