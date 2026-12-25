/* Sucht einen Dienst im Heimnetz, z. B. "_sendspin-server._tcp.local" */
#ifndef MDNS_H
#define MDNS_H
#include <stddef.h>
#include <stdint.h>
struct dienst { char host[16], port[6], pfad[64]; };
/* Wartet hoechstens ms; 0 = gefunden */
int mdns_suchen(const char *dienst, struct dienst *d, int ms);
int mdns_auswerten(const uint8_t *b, size_t n, const char *dienst, struct dienst *d);
#endif
