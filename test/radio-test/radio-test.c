/*
 * Machbarkeitstest fuer das Squeezebox Radio.
 *   radio-test             Systemdaten, Mixer, PCM oeffnen (kein Ton)
 *   radio-test --messen N  je N Sekunden Stille mit 44,1 und 48 kHz, misst Takt und CPU
 *   radio-test --ton       3 s sehr leiser 440-Hz-Ton
 *
 * Ausgabe immer ueber das ALSA-Geraet "default": dort sitzt die Frequenzweiche
 * (babydsp). Nie "dac" oder "hw" benutzen, das umgeht sie.
 * libasound wird per dlopen vom Geraet geladen. Kernel ist 2.6.26: keine
 * neueren Systemaufrufe verwenden.
 */
#include <errno.h>
#include <gnu/libc-version.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/utsname.h>
#include <time.h>
#include "../../src/alsa.h"
#include "messung.h"

#define LATENZ_US 100000

static double jetzt(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec + t.tv_nsec / 1e9;
}

static double cpu_zeit(void)
{
    struct rusage r;
    getrusage(RUSAGE_SELF, &r);
    return r.ru_utime.tv_sec + r.ru_stime.tv_sec
         + (r.ru_utime.tv_usec + r.ru_stime.tv_usec) / 1e6;
}

static void datei(const char *pfad, int zeilen)
{
    char b[256];
    FILE *f = fopen(pfad, "r");
    printf("--- %s\n", pfad);
    if (!f) { printf("(%s)\n", strerror(errno)); return; }
    while (zeilen-- > 0 && fgets(b, sizeof b, f)) fputs(b, stdout);
    fclose(f);
}

static void *pcm_oeffnen(unsigned rate, uframes *puffer, uframes *periode)
{
    void *pcm = NULL;
    int r = snd_pcm_open(&pcm, ALSA_GERAET, PLAYBACK, 0);
    if (r < 0) { printf("PCM oeffnen: %s\n", snd_strerror(r)); return NULL; }
    r = snd_pcm_set_params(pcm, S16_LE, RW_INTERLEAVED, 2, rate, 1, LATENZ_US);
    if (r >= 0) r = snd_pcm_get_params(pcm, puffer, periode);
    if (r < 0) {
        printf("PCM einstellen (%u Hz): %s\n", rate, snd_strerror(r));
        snd_pcm_close(pcm);
        return NULL;
    }
    printf("PCM %u Hz: Puffer %lu, Periode %lu Frames\n", rate, *puffer, *periode);
    return pcm;
}

static int messen(unsigned rate, int sekunden)
{
    uframes puffer, periode;
    void *pcm = pcm_oeffnen(rate, &puffer, &periode);
    size_t max, n = 0;
    struct punkt *p;
    struct ergebnis e;
    short *stille;
    double t0, c0, t1, c1, frames = 0;
    int xruns = 0, r = -1;

    if (!pcm) return -1;
    max = (size_t)sekunden * rate / periode + 16;
    p = malloc(max * sizeof *p);
    stille = calloc(periode * 2, sizeof *stille);
    if (!p || !stille) goto ende;
    t0 = jetzt();
    c0 = cpu_zeit();
    while (jetzt() - t0 < sekunden) {
        sframes delay, w = snd_pcm_writei(pcm, stille, periode);
        double t;
        if (w < 0) {
            xruns++;
            if (snd_pcm_recover(pcm, (int)w, 1) < 0) {
                printf("Abbruch: %s\n", snd_strerror((int)w));
                goto ende;
            }
            n = 0; frames = 0;      /* Takt nach Aussetzer neu messen */
            continue;
        }
        frames += w;
        t = jetzt();
        if (t - t0 > 1 && n < max && snd_pcm_delay(pcm, &delay) == 0) {
            p[n].t = t - t0;
            p[n].frames = frames - delay;
            n++;
        }
    }
    {
        /* Messbedingungen: Weiche aktiv? Welche Rate laeuft wirklich auf der Hardware? */
        struct mixer m;
        c1 = cpu_zeit() - c0;
        t1 = jetzt() - t0;
        if (mixer_lesen(&m, 0) == 0) printf("  Endpoint %s, Crossover %d\n", m.endpoint, m.crossover);
        datei("/proc/asound/card0/pcm0p/sub0/hw_params", 10);
    }
    printf("  CPU %.1f %%, Aussetzer %d, Messpunkte %lu\n",
           c1 / t1 * 100, xruns, (unsigned long)n);
    if (auswerten(p, n, &e) == 0) {
        printf("  Takt %.2f Hz (%+.0f ppm), Abweichung mittel %.0f us, max %.0f us\n",
               e.rate, (e.rate / rate - 1) * 1e6, e.mittel_us, e.max_us);
        r = 0;
    } else {
        printf("  Takt nicht auswertbar\n");
    }
ende:
    free(p);
    free(stille);
    snd_pcm_close(pcm);
    return r;
}

static int ton(void)
{
    enum { RATE = 44100, DAUER = 3 * RATE, RAMPE = RATE / 2, AMP = 327 };  /* -40 dBFS */
    uframes puffer, periode;
    struct mixer m;
    short *b = malloc(DAUER * 2 * sizeof *b);
    void *pcm;
    int i, r = -1;

    if (!b) return -1;
    for (i = 0; i < DAUER; i++) {
        double g = 1;
        if (i < RAMPE) g = (double)i / RAMPE;
        else if (i > DAUER - RAMPE) g = (double)(DAUER - i) / RAMPE;
        b[2 * i] = b[2 * i + 1] = (short)(AMP * g * sin(2 * M_PI * 440 * i / RATE));
    }
    if (!(pcm = pcm_oeffnen(RATE, &puffer, &periode))) { free(b); return -1; }
    /* Erst nach dem Oeffnen pruefen, das Oeffnen kann den Regler veraendern. */
    if (mixer_lesen(&m, 0) < 0) goto ende;
    printf("Endpoint %s, Crossover %d\n", m.endpoint, m.crossover);
    if (!mixer_sicher(&m)) {
        printf("Kein Ton: Frequenzweiche nicht sicher aktiv oder Ausgang aus.\n");
        goto ende;
    }
    for (i = 0; i < DAUER; ) {
        uframes rest = DAUER - i;
        sframes w = snd_pcm_writei(pcm, b + 2 * i, rest < periode ? rest : periode);
        if (w < 0) {
            if (snd_pcm_recover(pcm, (int)w, 1) < 0) goto ende;
            continue;
        }
        i += w;
    }
    snd_pcm_drain(pcm);
    printf("Ton gespielt.\n");
    r = 0;
ende:
    free(b);
    snd_pcm_close(pcm);
    return r;
}

int main(int argc, char **argv)
{
    struct utsname u;
    struct mixer m;
    struct timespec res;
    uframes puffer, periode;
    void *pcm;

    setvbuf(stdout, NULL, _IOLBF, 0);
    uname(&u);
    printf("Kernel %s %s, glibc %s\n", u.release, u.machine, gnu_get_libc_version());
    if (alsa_laden() < 0) return 1;
    printf("ALSA %s\n", snd_asoundlib_version());

    if (argc == 2 && !strcmp(argv[1], "--ton")) return ton() < 0;
    if (argc == 3 && !strcmp(argv[1], "--messen")) {
        int s = atoi(argv[2]), a, b;
        if (s < 3 || s > 600) { printf("Sekunden: 3 bis 600\n"); return 2; }
        a = messen(44100, s);
        b = messen(48000, s);
        return a < 0 || b < 0;
    }
    if (argc != 1) { printf("Aufruf: radio-test [--messen SEKUNDEN | --ton]\n"); return 2; }

    clock_getres(CLOCK_MONOTONIC, &res);
    printf("Zeitaufloesung %ld ns\n", res.tv_sec * 1000000000L + res.tv_nsec);
    datei("/proc/cpuinfo", 20);
    datei("/proc/meminfo", 6);
    datei("/proc/mtd", 20);
    datei("/proc/mounts", 20);
    datei("/etc/squeezeos.version", 3);
    if (!(pcm = pcm_oeffnen(44100, &puffer, &periode))) return 1;
    mixer_lesen(&m, 1);
    snd_pcm_close(pcm);
    return 0;
}
