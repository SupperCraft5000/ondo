/* Dauerhafte Einstellungen: Textdatei mit einer Zeile "name=wert" je Eintrag */
#ifndef EINSTELLUNGEN_H
#define EINSTELLUNGEN_H
#define EINSTELLUNGEN_PFAD "/etc/snapradio.conf"
#define TEXT_LAENGE 64
#define TASTEN 6                    /* Stationstasten */
#define URI_LAENGE 128
#define SENDER_NAME 64
#define SCHLUESSEL_LAENGE 1024
#define PASSWORT_LAENGE 98          /* 32 Zeichen Salz, ":", 64 Zeichen Pruefwert, Ende */
struct einstellungen {
    char server[TEXT_LAENGE], name[TEXT_LAENGE];
    char sendspin[64];              /* Music Assistant: Adresse oder Adresse:Port, leer = suchen */
    int quelle;                     /* 0 = Snapcast, 1 = Sendspin */
    int laut;                       /* nur fuer Sendspin: bei Snapcast gibt der Server sie vor */
    char passwort[PASSWORT_LAENGE];     /* fuer die Webseite, nur als Pruefwert; leer = keins */
    char ma_schluessel[SCHLUESSEL_LAENGE];      /* Zugang zu Music Assistant fuer die Stationstasten; geheim */
    char taste[TASTEN][URI_LAENGE], taste_name[TASTEN][SENDER_NAME];    /* leer = nicht belegt */
    char zeitzone[TEXT_LAENGE];     /* Name aus zonen.c */
    int laut_max, kh_max;           /* Obergrenzen in Prozent: Lautsprecher, Kopfhoerer */
    int bass, hoehen;               /* dB */
    int helligkeit, standby;
    int helligkeit_auto;            /* im Dunkeln dunkler */
    int sprache;                    /* der Anzeige: 0 = Englisch, 1 = Deutsch */
    int ansicht;                    /* der Wiedergabe: 0 = Cover, 1 = Ring, 2 = Klangbalken */
    int version_pruefen;            /* Webseite fragt bei GitHub nach einer neuen Fassung */
};
/* Setzt Vorgaben und ueberschreibt sie mit gueltigen Werten der Datei; 0 = Datei gelesen */
void einst_vorgaben(struct einstellungen *e);
int einst_laden(struct einstellungen *e, const char *pfad);
/* Ersetzt die Datei in einem Schritt, damit bei Stromausfall die alte oder die neue vollstaendig da ist */
int einst_sichern(const struct einstellungen *e, const char *pfad);
/* Setzt einen Wert; -1 = unbekannt oder nicht erlaubt */
int einst_setzen(struct einstellungen *e, const char *name, const char *wert);
int einst_gleich(const struct einstellungen *a, const struct einstellungen *b);
/* Taugt der Text als Name oder Server? */
int einst_text_ok(const char *s);
/* Adresse eines Senders, wie Music Assistant sie vergibt; darf leer sein */
int uri_ok(const char *s);
#endif
