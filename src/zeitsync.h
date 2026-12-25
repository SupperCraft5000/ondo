/* Abstand zwischen Serveruhr und lokaler Uhr. Nicht threadsicher. */
#ifndef ZEITSYNC_H
#define ZEITSYNC_H
#include <stdint.h>
#define ZS_FENSTER 50     /* bei 2,5 Anfragen je Sekunde 20 s; laenger wuerde die Uhrendrift stoeren */
#define ZS_BESTE 5
struct zeitsync {
    int64_t diff[ZS_FENSTER], rtt[ZS_FENSTER];
    int anzahl, pos;
};
void zeitsync_neu(struct zeitsync *z);
/* hin: Laufzeit Client->Server, rueck: Server->Client, je einschliesslich Uhrenabstand (us) */
void zeitsync_messung(struct zeitsync *z, int64_t hin, int64_t rueck);
/* Serverzeit = lokale Zeit + Ergebnis */
int64_t zeitsync_diff(const struct zeitsync *z);
#endif
