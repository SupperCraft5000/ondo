/* Puffer fuer dekodierten Ton (16 Bit, Stereo) und synchrone Wiedergabe. Threadsicher. */
#ifndef PLAYER_H
#define PLAYER_H
#include <pthread.h>
#include <stdint.h>

struct block {
    struct block *naechster;
    int64_t ts;             /* Serverzeit der ersten Frame (us) */
    unsigned frames, pos;
    int16_t pcm[];
};

struct player {
    pthread_mutex_t m;
    pthread_cond_t neu;
    struct block *kopf, *ende;
    unsigned rate;
    uint64_t gepuffert;             /* Frames */
    int64_t puffer_us;              /* bufferMs - latency vom Server */
    int64_t diff_us;                /* Serverzeit - lokale Zeit */
    int zeit_ok, synchron, regelt, weit;   /* regelt: -1/0/+1, weit: Perioden mit grossem Fehler */
    volatile int beendet;
    int64_t fehler_us;              /* geglaettete Abweichung, positiv = zu spaet */
    int laut, stumm;                /* wie vom Server oder am Geraet eingestellt */
    volatile int melden;            /* am Geraet geaendert, dem Server mitteilen */
    int laut_max, kh_max;           /* Obergrenzen in Prozent fuer Lautsprecher und Kopfhoerer, gelten ueber dem Server */
    volatile int kopfhoerer;        /* eingesteckt */
    int bass, hoehen;               /* -6..6 dB */
    int32_t tief[2], hoch[2];       /* Filterzustand, Q14 */
    int32_t gain_soll, gain_ist;    /* Q16 */
    unsigned korrekturen, spruenge, luecken;
    int16_t probe[2048];            /* fuer die Klangbalken: Ton vor der Lautstaerke, mono, ein Viertel der Rate, im Kreis */
    unsigned probe_n;               /* naechste Stelle, laeuft weiter */
};

void player_neu(struct player *p);
void player_format(struct player *p, unsigned rate);        /* 0 = kein Strom; leert den Puffer */
void player_einstellen(struct player *p, int puffer_ms, int latenz_ms, int prozent, int stumm);
/* Aenderung am Geraet: sofort anwenden und dem Server melden */
void player_laut(struct player *p, int prozent, int stumm);
void player_vom_server(struct player *p, int prozent, int stumm);      /* ohne Rueckmeldung an den Server */
void player_grenzen(struct player *p, int laut_max, int kh_max);
void player_kopfhoerer(struct player *p, int eingesteckt);
void player_klang(struct player *p, int bass, int hoehen);
int player_grenze(const struct player *p);          /* gerade geltende Obergrenze */
/* Tonausgabe wurde neu geoeffnet: neu ansetzen und weich einblenden */
void player_neustart(struct player *p);
/* Verwirft alles ab Serverzeit ab (us); INT64_MIN = alles. Das Audiogeraet bleibt offen. */
void player_leeren(struct player *p, int64_t ab);
/* Die n Werte aus der Hoerprobe, die gerade hoerbar sind (n <= 1024) */
void player_probe(struct player *p, int16_t *aus, unsigned n);
int64_t player_vorrat_us(struct player *p);
void player_uhr(struct player *p, int64_t diff_us);
int player_daten(struct player *p, int64_t ts, const int16_t *stereo, unsigned frames);
/* Fuellt n Frames, deren erste zur lokalen Zeit t_us hoerbar wird. */
void player_fuellen(struct player *p, int16_t *aus, unsigned n, int64_t t_us);
#endif
