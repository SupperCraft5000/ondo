/* Einstellungsseite. web_antworten kennt keine Sockets und ist am PC testbar. */
#ifndef WEB_H
#define WEB_H
#include "../einstellungen.h"
#include "../empfang.h"
#include "../station.h"
#include "../statistik.h"
#include "../ui/oberflaeche.h"
#include <pthread.h>
#include <stddef.h>

struct web {
    pthread_mutex_t m;              /* schuetzt e, modell und stat */
    struct einstellungen e;
    struct modell modell;
    struct statistik stat;
    /* Fuehrt Zeilen "name=wert\n" aus, alle oder keine; 0 = ok */
    int (*tun)(void *arg, const char *zeilen);
    void *arg;
    struct station *station;
    struct empfang *update;         /* NULL, wenn nicht fest installiert */
    volatile int neue_fassung;      /* 1 = eingespielt, Programm soll sich beenden; 2 = auch neue Firmware, Radio neu starten */
    char firmware[32];              /* laufende Firmware, z. B. "9.0.1 r17084" */
    char kopplung[112];             /* Text zum Koppeln mit Music Assistant; gibt Zugriff auf die Wiedergabe */
    volatile int *ende;
    /* nur vom Webserver benutzt */
    char sitzung[4][33];
    int naechste, fehlversuche;
    int64_t gesperrt_bis;
};

#define WEB_ANFRAGE 4096
#define WEB_ANTWORT 24576
/* 0 = Anfrage noch unvollstaendig, > 0 = vollstaendig, < 0 = zu gross oder kaputt. a ist nullterminiert. */
int web_vollstaendig(const char *a, size_t n);
/* Fuer POST /api/update, sobald der Kopf vollstaendig ist (a darf dahinter Binaerdaten haben): Laenge des Pakets,
   0 = andere Anfrage, -1 = abgelehnt mit Antwort in aus. *kopf ist die Laenge des Kopfes. */
long web_update_beginn(struct web *w, const char *a, size_t *kopf, char *aus, size_t max, size_t *antwort);
/* Nachdem alles an w->update ging */
size_t web_update_fertig(struct web *w, char *aus, size_t max);
/* Laenge der Antwort. a wird veraendert. */
size_t web_antworten(struct web *w, char *a, char *aus, size_t max, int64_t jetzt_us);
void *web_thread(void *web);
#endif
