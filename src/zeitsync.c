#include "zeitsync.h"
#include <string.h>

void zeitsync_neu(struct zeitsync *z) { memset(z, 0, sizeof *z); }

void zeitsync_messung(struct zeitsync *z, int64_t hin, int64_t rueck)
{
    z->diff[z->pos] = (hin - rueck) / 2;
    z->rtt[z->pos] = hin + rueck;
    z->pos = (z->pos + 1) % ZS_FENSTER;
    if (z->anzahl < ZS_FENSTER) z->anzahl++;
}

/* Mittel der Messungen mit der kuerzesten Laufzeit: WLAN-Staus verfaelschen sonst das Ergebnis. */
int64_t zeitsync_diff(const struct zeitsync *z)
{
    char benutzt[ZS_FENSTER] = {0};
    int64_t basis = z->diff[0], summe = 0;
    int k, i, n = z->anzahl < ZS_BESTE ? z->anzahl : ZS_BESTE;

    if (!n) return 0;
    for (k = 0; k < n; k++) {
        int best = -1;
        for (i = 0; i < z->anzahl; i++)
            if (!benutzt[i] && (best < 0 || z->rtt[i] < z->rtt[best])) best = i;
        benutzt[best] = 1;
        summe += z->diff[best] - basis;
    }
    return basis + summe / n;
}
