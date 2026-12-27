#include "oberflaeche.h"
#include "../zonen.h"
#include <stdio.h>
#include <string.h>

#define GRUND FARBE(16, 18, 20)
#define HELL FARBE(242, 242, 242)
#define GRAU FARBE(163, 168, 173)
#define LINIE FARBE(51, 56, 61)
#define AKZENT FARBE(93, 202, 165)
#define AUF_AKZENT FARBE(4, 52, 44)
#define WARNUNG FARBE(240, 110, 85)

#define MENUE_US 20000000LL         /* Menue ohne Bedienung: zurueck */
#define EINGABE_US 120000000LL      /* bei WLAN-Auswahl und Passworteingabe laenger warten */
#define START_US 2500000LL          /* Startbild */
#define ZEILEN 5
#define RUHE_US 60000000LL          /* ohne Wiedergabe und Bedienung: Standby */

enum { S_WIEDERGABE, S_STANDBY, S_MENUE, S_TON, S_NETZ, S_SYSTEM, S_WLAN, S_TEXT };
enum art { UNTER, WAHL, ZAHL, INFO, TUN };
struct eintrag { const char *text; enum art art; int ziel; };   /* ziel: Seite oder Aktion */
struct menue { const char *titel; int anzahl; struct eintrag e[10]; };

static const struct menue menues[] = {
    [S_MENUE] = {"Menu", 5, {
        {"Play via", WAHL, A_QUELLE}, {"Server", INFO, 0}, {"Sound", UNTER, S_TON},
        {"Network", UNTER, S_NETZ}, {"System", UNTER, S_SYSTEM}}},
    [S_TON] = {"Sound", 5, {
        {"Mute", WAHL, A_STUMM}, {"Maximum volume", ZAHL, A_LAUT_MAX},
        {"Headphones maximum", ZAHL, A_KH_MAX}, {"Bass", ZAHL, A_BASS}, {"Treble", ZAHL, A_HOEHEN}}},
    [S_NETZ] = {"Network", 5, {
        {"Connection", INFO, 1}, {"Address", INFO, 2}, {"Choose Wi-Fi", UNTER, S_WLAN}, {"Wi-Fi status", INFO, 5}, {"Clear web password", TUN, A_PASSWORT_WEG}}},
    [S_SYSTEM] = {"System", 10, {
        {"Brightness", ZAHL, A_HELLIGKEIT}, {"Dim in the dark", WAHL, A_HELLIGKEIT_AUTO}, {"Player view", WAHL, A_ANSICHT}, {"In standby", WAHL, A_STANDBY}, {"Language / Sprache", WAHL, A_SPRACHE},
        {"Time zone", WAHL, A_ZEITZONE},
        {"Name", INFO, 4}, {"Version", INFO, 3}, {"Reset settings", TUN, A_ZURUECKSETZEN}, {"Restart", TUN, A_NEUSTART}}},
};

/* Texte der Anzeige: Im Programm stehen sie englisch, hier die deutsche Fassung. Was fehlt, ist in beiden Sprachen gleich.
   Titel, Namen und Adressen kommen von aussen und laufen nie hier durch. */
static const char *const deutsch[][2] = {
    {"Menu", "Menü"},
    {"Play via", "Wiedergabe über"},
    {"Sound", "Klang"},
    {"Network", "Netzwerk"},
    {"Mute", "Stumm"},
    {"Maximum volume", "Lautstärke maximal"},
    {"Headphones maximum", "Kopfhörer maximal"},
    {"Treble", "Höhen"},
    {"Connection", "Verbindung"},
    {"Address", "Adresse"},
    {"Choose Wi-Fi", "WLAN wählen"},
    {"Wi-Fi status", "WLAN-Zustand"},
    {"Clear web password", "Web-Passwort löschen"},
    {"Brightness", "Helligkeit"},
    {"Dim in the dark", "Im Dunkeln dimmen"},
    {"Player view", "Player-Ansicht"},
    {"Sound bars", "Klangbalken"},
    {"In standby", "Im Standby"},
    {"Time zone", "Zeitzone"},
    {"Reset settings", "Zurücksetzen"},
    {"Restart", "Neustart"},
    {"No station on this key", "Taste nicht belegt"},
    {"Access key is missing", "Zugangsschlüssel fehlt"},
    {"Access key is not valid", "Zugangsschlüssel ungültig"},
    {"Music Assistant not reachable", "Music Assistant nicht da"},
    {"Radio not found in Music Assistant", "Radio dort nicht gefunden"},
    {"Music Assistant refused", "Music Assistant lehnt ab"},
    {"Not approved yet", "Noch nicht erlaubt"},
    {"Finding server", "Suche Server"},
    {"Playing", "Wiedergabe"},
    {"Ready", "Bereit"},
    {"Allow it in Music Assistant", "In Music Assistant erlauben"},
    {"Muted", "Stumm"},
    {"Headphones", "Kopfhörer"},
    {"Volume", "Lautstärke"},
    {"On", "Ein"},
    {"Off", "Aus"},
    {"Clock", "Uhr"},
    {"None", "Keins"},
    {"Disconnected", "Getrennt"},
    {"Sure?", "Sicher?"},
    {"Cable", "Kabel"},
    {"Wi-Fi", "WLAN"},
    {"Not saved", "Nicht gespeichert"},
    {"Check password", "Passwort prüfen"},
    {"Connecting", "Verbindet"},
    {"Not found", "Nicht gefunden"},
    {"New one failed", "Neues ging nicht"},
    {"Connected", "Verbunden"},
    {"Getting address", "Holt Adresse"},
    {"Wi-Fi, searching", "WLAN, Suche läuft"},
    {"Searching networks", "Suche Netze"},
    {"No networks found", "Keine Netze gefunden"},
    {"Open", "Offen"},
    {"Unsupported", "Geht nicht"},
    {"Password for %s", "Passwort für %s"},
    {"Done", "Fertig"},
    {"Space", "Leer"},
    {"At least 8 characters", "Mindestens 8 Zeichen"},
    {"Press: accept character", "Drücken: Zeichen übernehmen"},
    {"Volume knob: 0-9, a-z, A-Z, Done", "Lautstärkeknopf: 0-9, a-z, A-Z, Fertig"},
    {"New firmware", "Neue Firmware"},
    {"Do not switch off", "Nicht ausschalten"},
    {"Battery is low", "Akku ist bald leer"},
    {"Battery empty", "Akku leer"},
    {"Connect the power supply", "Bitte Netzteil anschließen"},
    {"The radio switches off soon", "Das Radio schaltet sich bald aus"},
};

static const char *wort(const struct modell *m, const char *t)
{
    size_t i;
    if (m->sprache == SPRACHE_DE) for (i = 0; i < sizeof deutsch / sizeof *deutsch; i++) if (!strcmp(t, deutsch[i][0])) return deutsch[i][1];
    return t;
}

/* Zeichenrad: "Fertig", dann alle Zeichen, die ein WLAN-Passwort haben darf */
static const char zeichen[] = "\1" "0123456789" "abcdefghijklmnopqrstuvwxyz" "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
                              " !\"#$%&'()*+,-./:;<=>?@[\\]^_`{|}~";
#define ZEICHEN ((int)sizeof zeichen - 1)
static const int gruppen[] = {0, 1, 11, 37, 63};

static int grenze(const struct modell *m) { return m->kopfhoerer ? m->kh_max : m->laut_max; }

static int *feld(struct modell *m, int a, int *min, int *max, int *schritt)
{
    *min = 0; *max = 1; *schritt = 1;
    switch (a) {
    case A_LAUT: *max = grenze(m); *schritt = 2; return &m->laut;
    case A_STUMM: return &m->stumm;
    case A_QUELLE: return &m->quelle;
    case A_LAUT_MAX: *min = 10; *max = 100; *schritt = 5; return &m->laut_max;
    case A_KH_MAX: *min = 10; *max = 100; *schritt = 5; return &m->kh_max;
    case A_BASS: *min = -6; *max = 6; return &m->bass;
    case A_HOEHEN: *min = -6; *max = 6; return &m->hoehen;
    case A_STANDBY: return &m->standby;
    case A_SPRACHE: return &m->sprache;
    case A_ZEITZONE: *max = ZONEN - 1; return &m->zeitzone;
    case A_ANSICHT: *max = ANSICHT_BALKEN; return &m->ansicht;
    case A_HELLIGKEIT_AUTO: return &m->helligkeit_auto;
    case A_HELLIGKEIT: *min = 1; *max = 10; return &m->helligkeit;
    }
    return NULL;
}

static void drehen(struct oberflaeche *u, int a, int richtung)
{
    int min, max, s, *w = feld(&u->m, a, &min, &max, &s), v = *w + richtung * s;
    v = v < min ? min : v > max ? max : v;
    if (v == *w) return;
    *w = v;
    u->aktion(u->arg, a, v);
    if (a == (u->m.kopfhoerer ? A_KH_MAX : A_LAUT_MAX) && u->m.laut > v) { u->m.laut = v; u->aktion(u->arg, A_LAUT, v); }
}

void ui_neu(struct oberflaeche *u, void (*aktion)(void *, enum aktion, int), void *arg)
{
    memset(u, 0, sizeof *u);
    u->aktion = aktion;
    u->arg = arg;
    u->m.laut_max = u->m.kh_max = 100;
    u->m.helligkeit = 7;
    u->m.helligkeit_auto = 1;
    u->m.stunde = -1;
    u->neu = 1;
}

void ui_start(struct oberflaeche *u, int64_t t)
{
    u->start_us = t + START_US;
    u->neu = 1;
}

static void lauter(struct oberflaeche *u, int r)
{
    if (u->m.stumm && r > 0) drehen(u, A_STUMM, -1);
    drehen(u, A_LAUT, r);
}

static void seite(struct oberflaeche *u, int s)
{
    u->seite = s;
    u->aendern = 0;
    u->neu = 1;
}

static void abbrechen(struct oberflaeche *u)
{
    int min, max, s, a = menues[u->seite].e[u->wahl[u->seite]].ziel, *w = feld(&u->m, a, &min, &max, &s);
    if (w && *w != u->alt) { *w = u->alt; u->aktion(u->arg, a, u->alt); }
    u->aendern = 0;
    u->neu = 1;
}

static void waehlen(struct oberflaeche *u)
{
    u->aktion(u->arg, A_WLAN_WAEHLEN, 1);
    memset(u->text, 0, sizeof u->text);
    seite(u, S_NETZ);
}

static void netzliste(struct oberflaeche *u, int r, enum ereignis e)
{
    int *w = &u->wahl[S_WLAN];
    const struct wlan_netz *n = &u->m.netze[*w];
    if (r) {
        *w += r;
        if (*w >= u->m.netze_anzahl) *w = u->m.netze_anzahl - 1;
        if (*w < 0) *w = 0;
    } else if (e == E_ZURUECK) seite(u, S_NETZ);
    else if (e == E_DRUECKEN && *w < u->m.netze_anzahl && n->art != WLAN_UNGEEIGNET) {
        strcpy(u->ssid, n->ssid);
        memset(u->text, 0, sizeof u->text);
        u->zeichen = 1;
        u->zu_kurz = 0;
        if (n->art == WLAN_OFFEN) waehlen(u);
        else seite(u, S_TEXT);
    }
}

static void texteingabe(struct oberflaeche *u, enum ereignis e)
{
    size_t l = strlen(u->text);
    int g;
    u->zu_kurz = 0;
    switch (e) {
    case E_RECHTS: u->zeichen = (u->zeichen + 1) % ZEICHEN; break;
    case E_LINKS: u->zeichen = (u->zeichen + ZEICHEN - 1) % ZEICHEN; break;
    case E_LAUTER:                  /* naechste Gruppe */
        for (g = 0; g < 5 && gruppen[g] <= u->zeichen; g++) ;
        u->zeichen = gruppen[g % 5];
        break;
    case E_LEISER:
        for (g = 4; g > 0 && gruppen[g] >= u->zeichen; g--) ;
        u->zeichen = u->zeichen ? gruppen[g] : gruppen[4];
        break;
    case E_ZURUECK:
        if (l) u->text[l - 1] = 0; else seite(u, S_WLAN);
        break;
    case E_DRUECKEN:
        if (u->zeichen) { if (l < 63) u->text[l] = zeichen[u->zeichen]; }
        else if (l < 8) u->zu_kurz = 1;
        else waehlen(u);
        break;
    default: break;
    }
}

void ui_modell(struct oberflaeche *u, const struct modell *m, int64_t t)
{
    if (!memcmp(&u->m, m, sizeof *m)) return;
    if (m->spielt) {
        u->letzte_us = u->seite == S_STANDBY || u->seite == S_WIEDERGABE ? t : u->letzte_us;
        if (u->seite == S_STANDBY && !u->m.spielt && !m->stumm) u->seite = S_WIEDERGABE;
    }
    if (u->seite == S_WLAN && u->wahl[S_WLAN] < u->m.netze_anzahl) {
        /* die Liste sortiert sich beim Suchen um: beim gewaehlten Netz bleiben */
        int i;
        for (i = 0; i < m->netze_anzahl && strcmp(m->netze[i].ssid, u->m.netze[u->wahl[S_WLAN]].ssid); i++) ;
        u->wahl[S_WLAN] = i < m->netze_anzahl ? i : 0;
    }
    u->m = *m;
    u->neu = 1;
}

void ui_takt(struct oberflaeche *u, int64_t t)
{
    int64_t pause = t - u->letzte_us;
    if (u->start_us && t >= u->start_us) { u->start_us = 0; u->neu = 1; }
    if (u->seite >= S_MENUE && pause > (u->seite >= S_WLAN ? EINGABE_US : MENUE_US)) {
        memset(u->text, 0, sizeof u->text);
        if (u->aendern) abbrechen(u);
        u->letzte_us = t;
        seite(u, S_WIEDERGABE);
    } else if (u->seite == S_WIEDERGABE && !u->m.spielt && pause > RUHE_US) {
        seite(u, S_STANDBY);
    }
}

void ui_ereignis(struct oberflaeche *u, enum ereignis e, int64_t t)
{
    int r = e == E_RECHTS ? 1 : e == E_LINKS ? -1 : 0;
    if (u->m.firmware) return;          /* solange der Flash beschrieben wird */
    if (u->m.akku.leer && e != E_LAUTER && e != E_LEISER && e != E_STUMM) return;       /* der Hinweis verdeckt die Seite */
    u->letzte_us = t;
    u->start_us = 0;
    u->neu = 1;
    if (e == E_STUMM) {
        if (u->aendern) abbrechen(u);
        drehen(u, A_STUMM, u->m.stumm ? -1 : 1);
        return;
    }
    if (e == E_AUSTASTE) {
        int an = u->seite == S_STANDBY;
        if (u->aendern) abbrechen(u);
        drehen(u, A_STUMM, an ? -1 : 1);
        seite(u, an ? S_WIEDERGABE : S_STANDBY);
        return;
    }
    if (u->seite == S_TEXT && e != E_HEIM) { texteingabe(u, e); return; }
    if (e >= E_STATION1 && e <= E_STATION6) {
        if (u->aendern) abbrechen(u);
        if (u->m.stumm) drehen(u, A_STUMM, -1);
        seite(u, S_WIEDERGABE);
        u->aktion(u->arg, A_STATION, (int)e - E_STATION1);
        return;
    }
    if (e == E_LAUTER || e == E_LEISER) {
        if (u->aendern) abbrechen(u);
        lauter(u, e == E_LAUTER ? 1 : -1);
        if (u->seite == S_STANDBY) seite(u, S_WIEDERGABE);
        return;
    }
    if (e == E_HEIM && u->seite != S_STANDBY) {
        memset(u->text, 0, sizeof u->text);
        if (u->aendern) abbrechen(u);
        seite(u, S_WIEDERGABE);
        return;
    }
    if (u->seite == S_STANDBY) { seite(u, S_WIEDERGABE); return; }    /* erste Bedienung weckt nur */
    if (u->seite == S_WLAN) { netzliste(u, r, e); return; }
    if (u->seite == S_WIEDERGABE) {
        if (r) {
            lauter(u, r);
        } else if (e == E_DRUECKEN) {
            u->wahl[S_MENUE] = 0;
            seite(u, S_MENUE);
        } else if (!u->m.spielt) {
            seite(u, S_STANDBY);
        }
        return;
    }
    {
        const struct menue *m = &menues[u->seite];
        int *w = &u->wahl[u->seite];
        const struct eintrag *x = &m->e[*w];
        if (u->aendern) {
            if (x->art == TUN) {            /* zweites Druecken bestaetigt, alles andere bricht ab */
                u->aendern = 0;
                if (e == E_DRUECKEN) u->aktion(u->arg, x->ziel, 1);
            } else if (r) drehen(u, x->ziel, r);
            else if (e == E_ZURUECK) abbrechen(u);
            else u->aendern = 0;
        } else if (r) {
            *w += r;
            if (*w < 0) *w = 0;
            if (*w >= m->anzahl) *w = m->anzahl - 1;
        } else if (e == E_ZURUECK) {
            seite(u, u->seite == S_MENUE ? S_WIEDERGABE : S_MENUE);
        } else if (x->art == UNTER) {
            u->wahl[x->ziel] = 0;
            seite(u, x->ziel);
            if (x->ziel == S_WLAN) u->aktion(u->arg, A_WLAN_SUCHEN, 1);
        } else if (x->art == TUN) {
            u->aendern = x->ziel != A_PASSWORT_WEG || u->m.web_passwort;
        } else if (x->art != INFO) {
            int min, max, s, *v = feld(&u->m, x->ziel, &min, &max, &s);
            if (min < max) { u->alt = *v; u->aendern = 1; }
        }
    }
}

int ui_helligkeit(const struct oberflaeche *u)
{
    if (u->seite != S_STANDBY || u->m.firmware || u->m.akku.leer) return u->m.helligkeit;
    return u->m.standby == STANDBY_AUS ? 0 : 1;
}

static void rechts(struct bild *b, const struct schrift *s, int x, int y, int max, uint16_t f, const char *t)
{
    int w = text_breite(s, t);
    bild_text(b, s, x - (w > max ? max : w), y, max, f, t);
}

static void mitte(struct bild *b, const struct schrift *s, int y, uint16_t f, const char *t)
{
    bild_text(b, s, (BILD_B - text_breite(s, t)) / 2, y, 0, f, t);
}

static void uhrzeit(const struct modell *m, char *z, size_t n)
{
    if (m->stunde < 0) snprintf(z, n, "--:--");
    else snprintf(z, n, "%02d:%02d", m->stunde, m->minute);
}

/* Akku mit rechter Kante x, davor die Prozente; Rueckgabe: linke Kante. Ohne Akku nichts. */
static int zeichne_akku(struct bild *b, const struct modell *m, int x, int y, int zahl)
{
    static const signed char blitz[][2] = {{12, 3}, {11, 3}, {10, 3}, {9, 6}, {11, 3}, {10, 3}, {9, 3}};
    const struct akku *a = &m->akku;
    int i, voll = (a->prozent * 18 + 50) / 100;
    char z[16];
    if (a->art == AKKU_KEINER) return x;
    x -= 26;
    bild_rund(b, x, y, 24, 13, 3, GRAU);
    bild_flaeche(b, x + 24, y + 4, 2, 5, GRAU);
    bild_flaeche(b, x + 2, y + 2, 20, 9, GRUND);
    bild_flaeche(b, x + 3, y + 3, voll < 3 ? 3 : voll, 7, akku_schwach(a, AKKU_WARNUNG) ? WARNUNG : a->art == AKKU_BETRIEB ? HELL : AKZENT);
    if (a->art == AKKU_LAEDT) for (i = 0; i < 7; i++) {
        bild_flaeche(b, x + blitz[i][0] - 1, y + 3 + i, blitz[i][1] + 2, 1, GRUND);
        bild_flaeche(b, x + blitz[i][0], y + 3 + i, blitz[i][1], 1, HELL);
    }
    if (!zahl || a->art == AKKU_VOLL) return x;
    snprintf(z, sizeof z, "%d %%", a->prozent);
    x -= 6 + text_breite(&schrift_klein, z);
    bild_text(b, &schrift_klein, x, y - 3, 0, GRAU, z);
    return x;
}

static void kopfzeile(struct bild *b, const struct modell *m, const char *links)
{
    char z[24];
    int x;
    uhrzeit(m, z, sizeof z);
    x = zeichne_akku(b, m, BILD_B - 18 - text_breite(&schrift_klein, z) - 12, 15, 1);
    bild_text(b, &schrift_klein, 18, 12, x - 28 < 200 ? x - 28 : 200, GRAU, links);
    rechts(b, &schrift_klein, BILD_B - 18, 12, 80, GRAU, z);
}

/* Zeilen, die t bei Breite w braucht; 99 = ein Wort ist zu breit */
static int zeilen(const struct schrift *s, int w, const char *t)
{
    char z[128];
    int n = 1, x = 0, luecke = text_breite(s, " ");
    while (*t) {
        size_t l = strcspn(t, " ");
        int breite;
        snprintf(z, sizeof z, "%.*s", (int)l, t);
        if ((breite = text_breite(s, z)) > w) return 99;
        if (x && x + luecke + breite > w) { n++; x = 0; }
        x += (x ? luecke : 0) + breite;
        t += l;
        while (*t == ' ') t++;
    }
    return n;
}

/* Schreibt t in hoechstens n Zeilen (b == NULL: nur messen); Rueckgabe: benutzte Hoehe */
static int absatz(struct bild *b, const struct schrift *s, int x, int y, int w, int n, uint16_t f, const char *t)
{
    char z[128];
    int h = 0;
    while (*t && n--) {
        size_t l = strlen(t);
        if (n) while (snprintf(z, sizeof z, "%.*s", (int)l, t), text_breite(s, z) > w) {
            size_t k = l;
            while (k && t[k - 1] != ' ') k--;
            while (k && t[k - 1] == ' ') k--;
            if (!k) break;              /* ein einzelnes zu langes Wort: kuerzen */
            l = k;
        }
        snprintf(z, sizeof z, "%.*s", (int)l, t);
        if (b) bild_text(b, s, x, y + h, w, f, z);
        h += s->hoehe;
        t += l;
        while (*t == ' ') t++;
    }
    return h;
}

/* Titel und Interpret neben Cover oder Ring, in der Hoehe um mitte_y; lange Titel in kleinerer Schrift */
static void textblock(struct bild *b, int x, int w, int mitte_y, const char *titel, const char *zweite)
{
    const struct schrift *s = zeilen(&schrift_titel, w, titel) <= 2 ? &schrift_titel : &schrift_menue;
    const struct schrift *s2 = zeilen(&schrift_menue, w, zweite) == 1 ? &schrift_menue : &schrift_klein;
    int n = s == &schrift_titel ? 2 : 3, h = absatz(NULL, s, 0, 0, w, n, 0, titel), h2 = absatz(NULL, s2, 0, 0, w, 2, 0, zweite);
    int y = mitte_y - (h + (h2 ? 6 + h2 : 0)) / 2;
    absatz(b, s, x, y, w, n, HELL, titel);
    absatz(b, s2, x, y + h + 6, w, 2, GRAU, zweite);
}

static const char *lautname(const struct modell *m) { return wort(m, m->stumm ? "Muted" : m->kopfhoerer ? "Headphones" : "Volume"); }

static void lautzeile(struct bild *b, const struct modell *m)
{
    char z[16];
    int breite = 146, voll = m->stumm ? 0 : m->laut * breite / 100;
    bild_text(b, &schrift_klein, 18, 204, 0, GRAU, lautname(m));
    bild_rund(b, 114, 212, breite, 6, 3, LINIE);
    if (voll > 5) bild_rund(b, 114, 212, voll, 6, 3, AKZENT);
    snprintf(z, sizeof z, "%d", m->laut);
    rechts(b, &schrift_klein, BILD_B - 18, 204, 40, m->stumm ? GRAU : HELL, z);
}

/* Durchschnittsfarbe des Covers, abgedunkelt fuer den Hintergrund */
static uint16_t toenung(const uint16_t *p)
{
    unsigned r = 0, g = 0, b = 0, n = 0, i;
    for (i = 0; i < COVER * COVER; i += 7, n++) { r += p[i] >> 11; g += p[i] >> 5 & 63; b += p[i] & 31; }
    return (uint16_t)((r / 2 / n) << 11 | (g / 2 / n) << 5 | b / 2 / n);
}

static int mit_uhr(const struct modell *m)      /* Klangbalken ohne Titel: grosse Uhr statt leerer Flaeche */
{
    return m->verbunden && !m->wartet && !m->titel[0] && m->stunde >= 0;
}

static void zeichne_balken(struct bild *b, const struct oberflaeche *u)
{
    int i, max = mit_uhr(&u->m) ? 68 : 80;
    bild_flaeche(b, 0, BALKEN_Y, BILD_B, BALKEN_H, GRUND);
    for (i = 0; i < BALKEN; i++) {
        int h = 6 + u->balken[i] * (max - 6) / 100, x = 18 + i * 12, y = BALKEN_Y + BALKEN_H - h;
        uint16_t f = i & 1 ? FARBE(52, 122, 101) : AKZENT;
        bild_flaeche(b, x + 2, y, 4, h, f);         /* Ecken einfach ausgespart: das hier laeuft staendig */
        bild_flaeche(b, x + 1, y + 1, 6, h - 2, f);
        bild_flaeche(b, x, y + 2, 8, h - 4, f);
    }
}

/* Nach einer Stationstaste: Balken am unteren Rand anstelle der Lautstaerke */
static void zeichne_meldung(struct bild *b, const struct modell *m)
{
    const char *t = m->hinweis ? wort(m, m->hinweis) : m->station;
    if (!*t) return;
    bild_flaeche(b, 0, 194, BILD_B, BILD_H_ - 194, GRUND);
    bild_rund(b, 8, 197, BILD_B - 16, 36, 8, m->hinweis ? LINIE : AKZENT);
    bild_text(b, &schrift_menue, 20, 204, BILD_B - 40, m->hinweis ? HELL : AUF_AKZENT, t);
}

static void zeichne_wiedergabe(struct bild *b, const struct oberflaeche *u)
{
    const struct modell *m = &u->m;
    const char *titel = m->wartet ? wort(m, "Not approved yet") : !m->verbunden ? wort(m, "Finding server") : m->titel[0] ? m->titel : wort(m, m->spielt ? "Playing" : "Ready");
    const char *zweite = m->wartet ? wort(m, "Allow it in Music Assistant") : !m->verbunden ? m->server : m->interpret;
    const char *quelle = m->quelle == QUELLE_SENDSPIN ? "Sendspin" : "Snapcast";
    char z[16];

    if (m->ansicht == ANSICHT_COVER) {
        int da = m->cover && u->cover;
        bild_verlauf(b, da ? toenung(u->cover) : FARBE(28, 58, 50), GRUND);
        kopfzeile(b, m, quelle);
        if (da) bild_kopie(b, 18, 46, COVER, u->cover);
        else {
            bild_rund(b, 18, 46, COVER, COVER, 10, FARBE(30, 74, 63));
            bild_logo(b, 18 + COVER / 2, 46 + COVER / 2, 44, HELL, AKZENT);
        }
        textblock(b, 172, 136, 46 + COVER / 2, titel, zweite);
        lautzeile(b, m);
    } else if (m->ansicht == ANSICHT_RING) {
        kopfzeile(b, m, quelle);
        bild_bogen(b, 92, 134, 74, 9, m->stumm ? 0 : m->laut, AKZENT, LINIE);
        snprintf(z, sizeof z, "%d", m->laut);
        bild_text(b, &schrift_titel, 92 - text_breite(&schrift_titel, z) / 2, 106, 0, m->stumm ? GRAU : HELL, z);
        bild_text(b, &schrift_klein, 92 - text_breite(&schrift_klein, lautname(m)) / 2, 140, 0, GRAU, lautname(m));
        textblock(b, 184, 124, 134, titel, zweite);
    } else {
        if (mit_uhr(m)) {
            uhrzeit(m, z, sizeof z);
            bild_text(b, &schrift_klein, 18, 12, 200, GRAU, quelle);
            zeichne_akku(b, m, BILD_B - 18, 15, 0);
            mitte(b, &schrift_uhr, 18, HELL, z);
        } else {
            kopfzeile(b, m, quelle);
            bild_text(b, &schrift_titel, 18, 42, BILD_B - 36, HELL, titel);
            bild_text(b, &schrift_menue, 18, 78, BILD_B - 36, GRAU, zweite);
        }
        zeichne_balken(b, u);
        lautzeile(b, m);
    }
}

int ui_bewegt(const struct oberflaeche *u)
{
    int i;
    if (u->seite != S_WIEDERGABE || u->m.ansicht != ANSICHT_BALKEN || u->start_us || u->m.firmware || u->m.akku.leer) return 0;
    if (u->m.spielt && !u->m.stumm) return 1;
    for (i = 0; i < BALKEN && !u->balken[i]; i++) ;     /* nach dem Ende noch auslaufen lassen */
    return i < BALKEN;
}

void ui_balken(struct oberflaeche *u, const uint8_t *soll, struct bild *b)
{
    int i;
    for (i = 0; i < BALKEN; i++) {      /* schnell hoch, langsam herunter */
        int s = u->m.spielt && !u->m.stumm ? soll[i] : 0, a = u->balken[i];
        u->balken[i] = (uint8_t)(s >= a ? a + (s - a + 1) * 3 / 4 : a - s < 9 ? s : a - 9);
    }
    if (!u->neu) zeichne_balken(b, u);
}

static void zeichne_standby(struct bild *b, const struct modell *m)
{
    static const char *const tage[] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
    static const char *const monate[] = {"January", "February", "March", "April", "May", "June", "July", "August",
                                         "September", "October", "November", "December"};
    static const char *const tage_de[] = {"Sonntag", "Montag", "Dienstag", "Mittwoch", "Donnerstag", "Freitag", "Samstag"};
    static const char *const monate_de[] = {"Januar", "Februar", "März", "April", "Mai", "Juni", "Juli", "August",
                                    "September", "Oktober", "November", "Dezember"};
    char z[64];
    if (m->standby == STANDBY_AUS) { bild_flaeche(b, 0, 0, BILD_B, BILD_H_, 0); return; }
    uhrzeit(m, z, sizeof z);
    mitte(b, &schrift_uhr, 48, HELL, z);
    zeichne_akku(b, m, BILD_B - 18, 15, 1);
    if (m->stunde < 0 || m->monat < 1 || m->monat > 12) return;
    if (m->sprache == SPRACHE_DE) snprintf(z, sizeof z, "%s, %d. %s", tage_de[m->wochentag % 7], m->tag, monate_de[m->monat - 1]);
    else snprintf(z, sizeof z, "%s, %d %s", tage[m->wochentag % 7], m->tag, monate[m->monat - 1]);
    mitte(b, &schrift_menue, 164, GRAU, z);
}

static void wert(const struct modell *m, const struct eintrag *e, char *z, size_t n)
{
    *z = 0;
    if (e->art == INFO) {
        const char *const t[] = {m->server, wort(m, m->netz), m->adresse, m->version, m->name, wort(m, m->wlan_stand)};
        snprintf(z, n, e->ziel == 3 ? "Ondo %s" : "%s", t[e->ziel][0] ? t[e->ziel] : "\xe2\x80\x93");
    } else if (e->art == WAHL || e->art == ZAHL) {
        switch (e->ziel) {
        case A_QUELLE: snprintf(z, n, "%s", m->quelle == QUELLE_SENDSPIN ? "Sendspin" : "Snapcast"); break;
        case A_HELLIGKEIT_AUTO: snprintf(z, n, "%s", wort(m, m->helligkeit_auto ? "On" : "Off")); break;
        case A_STUMM: snprintf(z, n, "%s", wort(m, m->stumm ? "On" : "Off")); break;
        case A_STANDBY: snprintf(z, n, "%s", wort(m, m->standby == STANDBY_AUS ? "Off" : "Clock")); break;
        case A_SPRACHE: snprintf(z, n, "%s", m->sprache == SPRACHE_DE ? "Deutsch" : "English"); break;
        case A_ZEITZONE: snprintf(z, n, "%s", zonen[m->zeitzone].name); break;
        case A_ANSICHT: snprintf(z, n, "%s", wort(m, m->ansicht == ANSICHT_COVER ? "Cover" : m->ansicht == ANSICHT_RING ? "Ring" : "Sound bars")); break;
        case A_LAUT_MAX: snprintf(z, n, "%d", m->laut_max); break;
        case A_KH_MAX: snprintf(z, n, "%d", m->kh_max); break;
        case A_BASS: snprintf(z, n, m->bass ? "%+d dB" : "%d dB", m->bass); break;
        case A_HOEHEN: snprintf(z, n, m->hoehen ? "%+d dB" : "%d dB", m->hoehen); break;
        case A_HELLIGKEIT: snprintf(z, n, "%d", m->helligkeit); break;
        }
    } else if (e->art == TUN && e->ziel == A_PASSWORT_WEG && !m->web_passwort) {
        snprintf(z, n, "%s", wort(m, "None"));
    } else if (e->ziel == S_WLAN && e->art == UNTER) {
        snprintf(z, n, "%s", m->wlan_ssid[0] ? m->wlan_ssid : "\xe2\x80\x93");
    } else if (e->ziel == S_NETZ && e->art == UNTER) {
        snprintf(z, n, "%s", wort(m, m->netz[0] ? m->netz : "Disconnected"));
    }
}

static void zeichne_menue(struct bild *b, const struct oberflaeche *u)
{
    const struct menue *m = &menues[u->seite];
    int i, w = u->wahl[u->seite], ab = w < ZEILEN ? 0 : w - ZEILEN + 1;
    kopfzeile(b, &u->m, wort(&u->m, m->titel));
    if (m->anzahl > ZEILEN) {           /* zeigt, dass es mehr Zeilen gibt */
        int h = 188 * ZEILEN / m->anzahl;
        bild_rund(b, BILD_B - 5, 42, 3, 188, 1, LINIE);
        bild_rund(b, BILD_B - 5, 42 + (188 - h) * ab / (m->anzahl - ZEILEN), 3, h, 1, GRAU);
    }
    for (i = ab; i < m->anzahl && i < ab + ZEILEN; i++) {
        int y = 42 + (i - ab) * 38, gewaehlt = i == w, aendern = gewaehlt && u->aendern, tb, wb;
        const char *text = wort(&u->m, m->e[i].text);
        char z[96];
        wert(&u->m, &m->e[i], z, sizeof z);
        if (aendern && m->e[i].art == TUN) strcpy(z, wort(&u->m, "Sure?"));
        tb = text_breite(&schrift_menue, text);
        wb = 280 - tb - 16;
        if (gewaehlt) bild_rund(b, 8, y, BILD_B - 16, 36, 8, AKZENT);
        if (aendern) {
            /* nur der Wert ist hervorgehoben, solange der Drehknopf ihn aendert */
            int zb = text_breite(&schrift_menue, z) + 24;
            bild_rund(b, 8, y, BILD_B - 16, 36, 8, LINIE);
            bild_rund(b, BILD_B - 8 - zb, y, zb, 36, 8, AKZENT);
        }
        bild_text(b, &schrift_menue, 20, y + 7, 0, gewaehlt && !aendern ? AUF_AKZENT : HELL, text);
        rechts(b, &schrift_menue, BILD_B - 20, y + 7, wb, gewaehlt ? AUF_AKZENT : GRAU, z);
    }
}

static void zeichne_netze(struct bild *b, const struct oberflaeche *u)
{
    const struct modell *m = &u->m;
    int i, k, w = u->wahl[S_WLAN], ab = w < ZEILEN ? 0 : w - ZEILEN + 1;
    kopfzeile(b, m, wort(m, m->wlan_sucht ? "Wi-Fi, searching" : "Wi-Fi"));
    if (!m->netze_anzahl) bild_text(b, &schrift_menue, 20, 49, 280, GRAU, wort(m, m->wlan_sucht ? "Searching networks" : "No networks found"));
    for (i = ab; i < m->netze_anzahl && i < ab + ZEILEN; i++) {
        const struct wlan_netz *n = &m->netze[i];
        int y = 42 + (i - ab) * 38, an = i == w;
        const char *z = n->art == WLAN_OFFEN ? wort(m, "Open") : n->art == WLAN_UNGEEIGNET ? wort(m, "Unsupported") : "";
        int zb = *z ? text_breite(&schrift_klein, z) + 12 : 0;
        if (an) bild_rund(b, 8, y, BILD_B - 16, 36, 8, AKZENT);
        bild_text(b, &schrift_menue, 20, y + 7, 240 - zb, an ? AUF_AKZENT : n->art == WLAN_UNGEEIGNET ? GRAU : HELL, n->ssid);
        if (*z) rechts(b, &schrift_klein, 264, y + 9, 120, an ? AUF_AKZENT : GRAU, z);
        for (k = 0; k < 4; k++)
            bild_flaeche(b, 276 + k * 7, y + 21 - k * 4, 5, 6 + k * 4, k < n->staerke ? (an ? AUF_AKZENT : HELL) : (an ? FARBE(70, 165, 134) : LINIE));
    }
}

static void zeichne_text(struct bild *b, const struct oberflaeche *u)
{
    const struct modell *m = &u->m;
    const char *t = u->text;
    char z[80];
    int i;
    snprintf(z, sizeof z, wort(m, "Password for %s"), u->ssid);
    bild_text(b, &schrift_klein, 18, 12, 284, GRAU, z);
    bild_rund(b, 12, 46, BILD_B - 24, 40, 8, LINIE);
    while (text_breite(&schrift_menue, t) > 262) t++;       /* nur ASCII; das Ende zeigen */
    bild_text(b, &schrift_menue, 24, 55, 0, HELL, t);
    bild_flaeche(b, 26 + text_breite(&schrift_menue, t), 54, 2, 24, AKZENT);
    for (i = -4; i <= 4; i++) {
        int c = (u->zeichen + i + ZEICHEN) % ZEICHEN, mitte_x = BILD_B / 2 + i * 34 + (i > 0 ? 8 : i < 0 ? -8 : 0);
        const struct schrift *s = i ? &schrift_menue : &schrift_titel;
        const char *x;
        z[0] = zeichen[c]; z[1] = 0;
        x = c == 0 ? (i ? "OK" : wort(m, "Done")) : z[0] == ' ' ? (i ? "_" : wort(m, "Space")) : z;
        if (!i) { int l = text_breite(s, x) + 24; bild_rund(b, mitte_x - l / 2, 110, l, 48, 8, AKZENT); }
        else if (!u->zeichen && (i == 1 || i == -1)) continue;      /* "Fertig" braucht mehr Platz */
        bild_text(b, s, mitte_x - text_breite(s, x) / 2, i ? 123 : 119, 0, i ? GRAU : AUF_AKZENT, x);
    }
    mitte(b, &schrift_klein, 178, u->zu_kurz ? HELL : GRAU, wort(m, u->zu_kurz ? "At least 8 characters" : "Press: accept character"));
    mitte(b, &schrift_klein, 204, GRAU, wort(m, "Volume knob: 0-9, a-z, A-Z, Done"));
}

static void zeichne_start(struct bild *b)
{
    bild_logo(b, BILD_B / 2, 92, 48, HELL, AKZENT);
    mitte(b, &schrift_titel, 166, HELL, "Ondo");
}

static void zeichne_firmware(struct bild *b, const struct modell *m)
{
    char z[16];
    int p = m->firmware - 1;
    mitte(b, &schrift_titel, 58, HELL, wort(m, "New firmware"));
    bild_rund(b, 40, 112, 240, 12, 6, LINIE);
    if (p >= 5) bild_rund(b, 40, 112, p * 240 / 100, 12, 6, AKZENT);
    snprintf(z, sizeof z, "%d %%", p);
    mitte(b, &schrift_klein, 134, GRAU, z);
    mitte(b, &schrift_klein, 180, HELL, wort(m, "Do not switch off"));
}

static void zeichne_leer(struct bild *b, const struct modell *m)
{
    bild_rund(b, 124, 40, 68, 36, 6, GRAU);
    bild_flaeche(b, 192, 51, 6, 14, GRAU);
    bild_rund(b, 128, 44, 60, 28, 3, GRUND);
    bild_flaeche(b, 132, 48, 6, 20, WARNUNG);
    mitte(b, &schrift_titel, 96, HELL, wort(m, "Battery empty"));
    mitte(b, &schrift_menue, 140, HELL, wort(m, "Connect the power supply"));
    mitte(b, &schrift_klein, 180, GRAU, wort(m, "The radio switches off soon"));
}

void ui_zeichnen(struct oberflaeche *u, struct bild *b)
{
    bild_flaeche(b, 0, 0, BILD_B, BILD_H_, GRUND);
    if (u->m.firmware) zeichne_firmware(b, &u->m);
    else if (u->m.akku.leer) zeichne_leer(b, &u->m);
    else if (u->start_us) zeichne_start(b);
    else if (u->seite == S_WIEDERGABE) { zeichne_wiedergabe(b, u); zeichne_meldung(b, &u->m); }
    else if (u->seite == S_STANDBY) zeichne_standby(b, &u->m);
    else if (u->seite == S_WLAN) zeichne_netze(b, u);
    else if (u->seite == S_TEXT) zeichne_text(b, u);
    else zeichne_menue(b, u);
    u->neu = 0;
}
