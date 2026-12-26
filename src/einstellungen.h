/* Dauerhafte Einstellungen: Textdatei mit einer Zeile "name=wert" je Eintrag */
#ifndef EINSTELLUNGEN_H
#define EINSTELLUNGEN_H
#define EINSTELLUNGEN_PFAD "/etc/snapradio.conf"
#define PASSWORT_LAENGE 98          /* 32 Zeichen Salz, ":", 64 Zeichen Pruefwert, Ende */
struct einstellungen {
    char server[64], name[64];
    char sendspin[64];              /* Music Assistant: Adresse oder Adresse:Port, leer = suchen */
    int quelle;                     /* 0 = Snapcast, 1 = Sendspin */
    int laut;                       /* nur fuer Sendspin: bei Snapcast gibt der Server sie vor */
    char passwort[PASSWORT_LAENGE];     /* fuer die Webseite, nur als Pruefwert; leer = keins */
    int laut_max, kh_max;           /* Obergrenzen in Prozent: Lautsprecher, Kopfhoerer */
    int bass, hoehen;               /* dB */
    int helligkeit, standby;
    int sprache;                    /* der Anzeige: 0 = Englisch, 1 = Deutsch */
    int ansicht;                    /* der Wiedergabe: 0 = Cover, 1 = Ring, 2 = Klangbalken */
};
/* Setzt Vorgaben und ueberschreibt sie mit gueltigen Werten der Datei; 0 = Datei gelesen */
int einst_laden(struct einstellungen *e, const char *pfad);
/* Ersetzt die Datei in einem Schritt, damit bei Stromausfall die alte oder die neue vollstaendig da ist */
int einst_sichern(const struct einstellungen *e, const char *pfad);
/* Setzt einen Wert; -1 = unbekannt oder nicht erlaubt */
int einst_setzen(struct einstellungen *e, const char *name, const char *wert);
int einst_gleich(const struct einstellungen *a, const struct einstellungen *b);
/* Taugt der Text als Name oder Server? */
int einst_text_ok(const char *s);
#endif
