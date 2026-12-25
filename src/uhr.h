/* Uhrzeit per SNTP. Die Systemuhr des Radios bleibt unveraendert. */
#ifndef UHR_H
#define UHR_H
#include <time.h>
struct uhr { const char *server; volatile int *ende; volatile time_t versatz; };    /* Weltzeit = monotone Sekunden + versatz */
void *uhr_thread(void *uhr);
/* 0 = Uhrzeit noch unbekannt */
int uhr_lokal(const struct uhr *u, struct tm *t);
#endif
