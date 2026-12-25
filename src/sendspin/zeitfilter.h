/* Uhrenabgleich nach Abschnitt 9.1 der Sendspin-Beschreibung (Kalman-Filter fuer Abstand und Gang) */
#ifndef ZEITFILTER_H
#define ZEITFILTER_H
#include <stdint.h>
struct zeitfilter {
    double abstand, gang, p_oo, p_od, p_dd;
    int64_t zuletzt;
    int anzahl, mit_gang;
};
/* t1 gesendet, t2/t3 beim Server, t4 empfangen */
int64_t zf_fehler(int64_t t1, int64_t t2, int64_t t3, int64_t t4);
void zf_messung(struct zeitfilter *z, int64_t t1, int64_t t2, int64_t t3, int64_t t4);
/* Serverzeit minus lokale Zeit zum lokalen Zeitpunkt t */
int64_t zf_diff(const struct zeitfilter *z, int64_t t);
#endif
