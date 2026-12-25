#include "ausgabe.h"
#include "alsa.h"
#include "player.h"
#include "zeit.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define LATENZ_US 80000
#define LEERLAUF_S 5        /* danach das Geraet schliessen, die Weiche kostet auch bei Stille CPU */

static int schreiben(void *pcm, const int16_t *d, uframes n)
{
    while (n) {
        sframes w = snd_pcm_writei(pcm, d, n);
        if (w < 0) return (int)w;
        d += 2 * w;
        n -= (uframes)w;
    }
    return 0;
}

/* Puffer mit Stille fuellen, damit das Geraet laeuft und snd_pcm_delay gilt. */
static int anlaufen(void *pcm, int16_t *d, uframes puffer, uframes periode)
{
    uframes i;
    int r = 0;
    memset(d, 0, periode * 4);
    for (i = 0; i < puffer && r == 0; i += periode) r = schreiben(pcm, d, periode);
    return r;
}

/* Alle 10 s eine Zeile zum Zustand. Ohne CPU-Last: der Zaehler des Kernels ist dafuer zu grob (test/radio-test/last.c). */
static void bericht(struct player *p, int64_t t, int64_t *naechster)
{
    if (t < *naechster) return;
    if (*naechster)
        fprintf(stderr, "%s, deviation %d us, buffer %d ms, corrections %u, jumps %u, gaps %u\n",
                p->synchron ? "playing" : "silent", (int)p->fehler_us,
                (int)(p->gepuffert * 1000 / p->rate), p->korrekturen, p->spruenge, p->luecken);
    *naechster = t + 10000000;
}

static void spielen(struct player *p, unsigned rate)
{
    uframes puffer, periode;
    int16_t *d = NULL;
    void *pcm = NULL;
    struct mixer m;
    int64_t zuletzt = zeit_us(), naechster = 0;
    int r, kh = kopfhoerer_da(), zaehler = 0;

    /* Vor dem Oeffnen, wie im Original. Danach noch einmal: die Weiche koennte beim Oeffnen zurueckgesetzt werden. */
    if (kh < 0 || weiche_anlegen() < 0 || ausgang_setzen(kh) < 0) { fprintf(stderr, "Output cannot be set\n"); sleep(2); return; }
    player_kopfhoerer(p, kh);
    r = snd_pcm_open(&pcm, ALSA_GERAET, PLAYBACK, 0);
    if (r < 0) { fprintf(stderr, "Audio device: %s\n", snd_strerror(r)); sleep(2); return; }
    r = snd_pcm_set_params(pcm, S16_LE, RW_INTERLEAVED, 2, rate, 1, LATENZ_US);
    if (r >= 0) r = snd_pcm_get_params(pcm, &puffer, &periode);
    if (r < 0) { fprintf(stderr, "Audio %u Hz: %s\n", rate, snd_strerror(r)); goto warten; }
    if (ausgang_setzen(kh) < 0 || mixer_lesen(&m, 0) < 0 || !mixer_sicher(&m)) {
        fprintf(stderr, "No sound: output %s, crossover %d\n", m.endpoint, m.crossover);
        goto warten;
    }
    if (!(d = malloc(periode * 4))) goto warten;
    fprintf(stderr, "Audio %u Hz, buffer %lu, period %lu, %s\n", rate, puffer, periode, kh ? "headphones" : "speaker");
    player_neustart(p);
    r = anlaufen(pcm, d, puffer, periode);

    while (!p->beendet && p->rate == rate) {
        sframes delay;
        int64_t t;
        /* Beim Umstecken das Geraet schliessen: der Rest im Puffer ist fuer den anderen Ausgang gefiltert. */
        if (++zaehler % 5 == 0) {
            int neu = kopfhoerer_da();
            if (neu >= 0 && neu != kh) break;
        }
        if (r == 0) r = snd_pcm_delay(pcm, &delay);
        if (r < 0) {
            fprintf(stderr, "Audio underrun: %s\n", snd_strerror(r));
            if (snd_pcm_recover(pcm, r, 1) < 0) goto warten;
            r = anlaufen(pcm, d, puffer, periode);
            continue;
        }
        t = zeit_us();
        player_fuellen(p, d, (unsigned)periode, t + (int64_t)delay * 1000000 / rate);
        if (p->synchron) zuletzt = t;
        else if (t - zuletzt > LEERLAUF_S * 1000000LL) break;
        r = schreiben(pcm, d, periode);
        if (p->rate == rate) bericht(p, t, &naechster);
    }
    free(d);
    snd_pcm_close(pcm);
    return;
warten:
    free(d);
    snd_pcm_close(pcm);
    sleep(2);
}

void *ausgabe_thread(void *arg)
{
    struct player *p = arg;
    struct sched_param prio = {.sched_priority = 40};
    pthread_setschedparam(pthread_self(), SCHED_FIFO, &prio);    /* Ton geht vor Anzeige */
    if (alsa_laden() < 0) exit(1);
    for (;;) {
        unsigned rate;
        pthread_mutex_lock(&p->m);
        while (!p->beendet && !(p->rate && p->kopf)) {
            struct timespec w;
            int kh;
            clock_gettime(CLOCK_REALTIME, &w);
            w.tv_sec++;
            if (pthread_cond_timedwait(&p->neu, &p->m, &w) != ETIMEDOUT) continue;
            pthread_mutex_unlock(&p->m);
            if ((kh = kopfhoerer_da()) >= 0 && kh != p->kopfhoerer) player_kopfhoerer(p, kh);    /* fuer die Anzeige */
            pthread_mutex_lock(&p->m);
        }
        rate = p->rate;
        pthread_mutex_unlock(&p->m);
        if (p->beendet) { weiche_ein(); return NULL; }     /* sicherer Zustand fuer das naechste Programm */
        spielen(p, rate);
    }
}
