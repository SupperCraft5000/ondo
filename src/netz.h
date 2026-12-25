/* Sockets fuer das Radio (Kernel 2.6.26) und fuer Tests unter Windows. */
#ifndef NETZ_H
#define NETZ_H
#include <stddef.h>
/* <0 bei Fehler */
int netz_verbinden(const char *host, const char *port, int timeout_ms);
int netz_senden(int s, const void *d, size_t n);
/* 1 = Daten da, 0 = Zeit abgelaufen, <0 Fehler */
int netz_warten(int s, int timeout_ms);
/* liest genau n Bytes; 0 = ok */
int netz_lesen(int s, void *d, size_t n, int timeout_ms);
void netz_schliessen(int s);
#endif
