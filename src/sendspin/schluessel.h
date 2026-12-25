/* Kennung des Radios, Kopplungsschluessel und gekoppelte Server; dauerhaft in einer nur fuer root lesbaren Datei */
#ifndef SCHLUESSEL_H
#define SCHLUESSEL_H
#include <stddef.h>
#include <stdint.h>
#define SCHLUESSEL_PFAD "/etc/snapradio.key"
#define SERVER_MAX 5
#define B64_32 44                   /* 32 Bytes als base64url mit Ende */
#define TOKEN_LAENGE 108
struct schluessel {
    uint8_t geheim[32], oeffentlich[32], kopplung[32];
    struct { uint8_t server[32], psk[32]; int da; } server[SERVER_MAX];     /* zuletzt gekoppelter vorn */
};
extern const uint8_t sentinel_psk[32];
/* Liest die Datei oder legt sie mit neuen Schluesseln an; 0 = ok */
int schluessel_laden(struct schluessel *k, const char *pfad);
/* Merkt sich einen gekoppelten Server; psk == NULL vergisst ihn. 0 = gesichert */
int schluessel_server(struct schluessel *k, const char *pfad, const uint8_t server[32], const uint8_t *psk);
/* Text, mit dem man das Radio in Music Assistant koppelt */
void schluessel_token(const struct schluessel *k, char aus[TOKEN_LAENGE]);
void psk_kennung(const uint8_t psk[32], uint8_t aus[32]);
/* base64url ohne Fuellzeichen; aus braucht (4 n + 2) / 3 + 1 Zeichen */
void b64_schreiben(const uint8_t *d, size_t n, char *aus);
/* Rueckgabe: Laenge, <0 = ungueltig oder zu lang */
int b64_lesen(const char *t, uint8_t *aus, size_t max);
#endif
