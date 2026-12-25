/* Nimmt eine Update-Datei stueckweise an: nur das Programm oder das Gesamtpaket mit Firmware.
   Die Firmware geht gleich in den Flash, neben das laufende System; in den Arbeitsspeicher passt sie nicht.
   Ohne Bezug zur Hardware, am PC testbar. */
#ifndef EMPFANG_H
#define EMPFANG_H
#include "update.h"

enum { TEIL_KERN, TEIL_WURZEL };

struct flash {
    /* NULL = ok, sonst Fehlertext. Legt den Bereich neben dem laufenden System an. */
    const char *(*anlegen)(void *arg, int teil, uint32_t n);
    int (*schreiben)(void *arg, const uint8_t *d, size_t n);
    int (*schliessen)(void *arg);
    /* liest den Bereich der Reihe nach wieder aus, ab = 0 beginnt von vorn; 0 = ok */
    int (*lesen)(void *arg, int teil, uint32_t ab, uint8_t *d, size_t n);
    /* firmware = Inhalt der neuen /etc/squeezeos.version, NULL wenn nur das Programm kommt */
    const char *(*einspielen)(void *arg, const uint8_t *programm, size_t n, const char *firmware);
    const char *(*umschalten)(void *arg);
    void (*verwerfen)(void *arg);
};

struct empfang {
    const struct flash *flash;
    void *arg;
    const uint8_t *oeffentlich;
    volatile int prozent;           /* 0 = keine neue Firmware, sonst Fortschritt + 1 */
    /* ab hier intern */
    int laeuft, art, teil;
    size_t laenge, n, puffer_soll;
    uint32_t teil_n;
    uint8_t *puffer;
    const char *fehler;
    struct gesamt g;
};

/* Hoechstens eine Datei zugleich. Fehler unterwegs meldet erst empfang_ende. */
int empfang_beginn(struct empfang *e, size_t laenge);
void empfang_daten(struct empfang *e, const uint8_t *d, size_t n);
/* 0 = Programm eingespielt, 1 = auch neue Firmware (Radio neu starten), -1 = *fehler */
int empfang_ende(struct empfang *e, const char **fehler);
void empfang_abbruch(struct empfang *e);
#endif
