#include "geraet.h"
#include "oberflaeche.h"
#include "../client.h"
#include "../licht.h"
#include "../sendspin/sendspin.h"
#include "../update.h"
#include "../zeit.h"
#include "../zonen.h"
#include <arpa/inet.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <linux/input.h>
#include <linux/kd.h>
#include <net/if.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/reboot.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>

#define LICHT "/sys/class/backlight/mxc_lcdc_bl.0/"
#define AKKU "/sys/bus/i2c/devices/1-0010/"         /* dort sitzt auch der Lichtsensor */
#define EINGABEN 3

static struct fb_var_screeninfo var;
static struct oberflaeche u;
static uint16_t *fb;
static uint16_t cover_bild[COVER * COVER];     /* gehoert zu u.m.cover */

static int display_oeffnen(void)
{
    int f = open("/dev/fb0", O_RDWR);
    if (f < 0 || ioctl(f, FBIOGET_VSCREENINFO, &var) < 0) { perror("/dev/fb0"); return -1; }
    if (var.xres != BILD_H_ || var.yres != BILD_B || var.bits_per_pixel != 16) {
        fprintf(stderr, "Unexpected display: %ux%u, %u bit\n", var.xres, var.yres, var.bits_per_pixel);
        return -1;
    }
    fb = mmap(NULL, BILD_B * BILD_H_ * 2, PROT_READ | PROT_WRITE, MAP_SHARED, f, 0);
    if (fb == MAP_FAILED) { perror("mmap"); return -1; }
    return f;
}

/* Das Display ist hochkant eingebaut: Querformat (x, y) liegt in Zeile 319 - x, Spalte y. */
static void anzeigen(int f, const struct bild *b, int von, int bis)     /* Zeilen von <= y < bis */
{
    int x, y;
    for (x = 0; x < BILD_B; x++) {
        uint16_t *z = fb + (BILD_B - 1 - x) * BILD_H_;
        for (y = von; y < bis; y++) z[y] = b->p[y][x];
    }
    var.xoffset = var.yoffset = 0;
    ioctl(f, FBIOPAN_DISPLAY, &var);
}

static void schreibe(const char *pfad, int v)
{
    FILE *f = fopen(pfad, "w");
    if (!f) return;
    fprintf(f, "%d\n", v);
    fclose(f);
}

static void licht(int wert)             /* 0..255 */
{
    schreibe(LICHT "brightness", wert);
    schreibe(LICHT "bl_power", 0);
}

static void netz(struct modell *m)
{
    static const char *const karte[] = {"eth0", "eth1"};
    int s = socket(AF_INET, SOCK_DGRAM, 0), i;
    m->netz[0] = m->adresse[0] = 0;
    for (i = 0; i < 2 && s >= 0 && !m->netz[0]; i++) {
        struct ifreq r;
        memset(&r, 0, sizeof r);
        strcpy(r.ifr_name, karte[i]);
        if (ioctl(s, SIOCGIFFLAGS, &r) < 0 || !(r.ifr_flags & IFF_RUNNING) || ioctl(s, SIOCGIFADDR, &r) < 0) continue;
        strcpy(m->netz, i ? "Wi-Fi" : "Cable");
        inet_ntop(AF_INET, &((struct sockaddr_in *)&r.ifr_addr)->sin_addr, m->adresse, sizeof m->adresse);
    }
    if (s >= 0) close(s);
}

static int lesen(const char *pfad)
{
    int v = -1;
    FILE *f = fopen(pfad, "r");
    if (!f) return -1;
    if (fscanf(f, "%d", &v) != 1) v = -1;
    fclose(f);
    return v;
}

static void akku_lesen(struct akku *a)
{
    int z = lesen(AKKU "charger_state"), l, k;
    if (z < 0) return;                  /* einzelner Lesefehler: alter Stand bleibt */
    l = z == 1 ? 0 : lesen(AKKU "battery_charge");
    k = z == 1 ? 0 : lesen(AKKU "battery_capacity");
    if (z == 1 || (l >= 0 && k > 0)) akku_deuten(a, z, l, k);
}

static void statistik(struct geraet *g, const struct modell *m, int64_t t)
{
    static int rssi;
    static int64_t rssi_t;
    struct player *p = g->player;
    struct messwert w = {m->spielt, m->verbunden, 0, 0, 0, 0, 0, 0, 0};
    if (t >= rssi_t) {                  /* nur ueber WLAN sagt der Wert etwas aus */
        char b[768];
        int d = strcmp(m->netz, "Wi-Fi") ? -1 : open("/proc/net/wireless", O_RDONLY);
        ssize_t n = d < 0 ? 0 : read(d, b, sizeof b - 1);
        if (d >= 0) close(d);
        b[n < 0 ? 0 : n] = 0;
        rssi = stat_rssi(b, "eth1");
        rssi_t = t + 2000000;
    }
    pthread_mutex_lock(&p->m);
    w.luecken = p->luecken;
    w.spruenge = p->spruenge;
    w.rate = p->rate;
    w.puffer_ms = p->rate ? (int)(p->gepuffert * 1000 / p->rate) : 0;
    w.puffer_max_ms = (int)(p->puffer_us / 1000);
    w.abweichung_us = (int)p->fehler_us;
    pthread_mutex_unlock(&p->m);
    w.rssi = rssi;
    pthread_mutex_lock(&g->web->m);
    stat_takt(&g->web->stat, &w, t);
    pthread_mutex_unlock(&g->web->m);
}

/* Meldung nach einer Stationstaste */
static struct { char name[SENDER_NAME]; const char *hinweis; int64_t bis; unsigned nr; } meldung;

static void station(struct geraet *g, int i)
{
    const struct einstellungen *e = g->e;
    meldung.hinweis = *e->taste[i] ? NULL : "No station on this key";
    snprintf(meldung.name, sizeof meldung.name, "%s", *e->taste_name[i] ? e->taste_name[i] : e->taste[i]);
    meldung.bis = zeit_us() + 4000000;
    if (*e->taste[i]) station_spielen(g->station, e, e->taste[i]);
}

/* Alles auf Anfang. Es bleiben das WLAN und die Kennung, unter der Music Assistant das Radio kennt. */
static void zuruecksetzen(struct geraet *g)
{
    einst_vorgaben(g->e);
    g->neu_starten = 1;
}

/* Bevor der Akku mitten im Schreiben versagt. Wie im Original ohne Umweg ueber init. */
static void ausschalten(struct geraet *g)
{
    fprintf(stderr, "Battery empty, switching off\n");
    einst_sichern(g->e, g->pfad);
    start_gewollt();
    client_ruhe = 1;
    usleep(500000);
    licht(0);
    sync();
    if (reboot(RB_POWER_OFF)) perror("Switching off");
}

static void aktion(void *arg, enum aktion a, int w)
{
    struct geraet *g = arg;
    struct player *p = g->player;
    struct einstellungen *e = g->e;
    switch (a) {
    case A_LAUT: player_laut(p, w, p->stumm); break;
    case A_STUMM: player_laut(p, p->laut, w); break;
    case A_LAUT_MAX: e->laut_max = w; player_grenzen(p, e->laut_max, e->kh_max); break;
    case A_KH_MAX: e->kh_max = w; player_grenzen(p, e->laut_max, e->kh_max); break;
    case A_BASS: e->bass = w; player_klang(p, e->bass, e->hoehen); break;
    case A_HOEHEN: e->hoehen = w; player_klang(p, e->bass, e->hoehen); break;
    case A_HELLIGKEIT: e->helligkeit = w; break;
    case A_HELLIGKEIT_AUTO: e->helligkeit_auto = w; break;
    case A_STANDBY: e->standby = w; break;
    case A_SPRACHE: e->sprache = w; break;
    case A_ANSICHT: e->ansicht = w; break;
    case A_ZEITZONE: strcpy(e->zeitzone, zonen[w].name); zone_setzen(e->zeitzone); break;
    case A_ZURUECKSETZEN: zuruecksetzen(g); break;
    case A_STATION: station(g, w); break;
    case A_QUELLE: e->quelle = w; break;        /* wirkt nach dem Bestaetigen, siehe geraet_thread */
    case A_WLAN_SUCHEN: wlan_suchen(g->wlan); break;
    case A_WLAN_WAEHLEN: wlan_waehlen(g->wlan, u.ssid, u.text); break;
    case A_PASSWORT_WEG: e->passwort[0] = 0; break;
    case A_NEUSTART: einst_sichern(e, g->pfad); start_gewollt(); sync(); client_ruhe = 1; usleep(300000); if (system("/sbin/reboot")) fprintf(stderr, "Restart failed\n"); break;
    default: break;                     /* wirkt nur auf die Anzeige */
    }
}

/* Auftraege der Webseite werden hier im Anzeige-Thread ausgefuehrt, damit nur einer die Werte aendert */
static struct { pthread_mutex_t m; pthread_cond_t c; const char *z; int fertig, erg; } auftrag =
    {PTHREAD_MUTEX_INITIALIZER, PTHREAD_COND_INITIALIZER, NULL, 0, 0};

int geraet_auftrag(void *arg, const char *zeilen)
{
    struct geraet *g = arg;
    int r;
    pthread_mutex_lock(&auftrag.m);
    auftrag.z = zeilen;
    auftrag.fertig = 0;
    while (!auftrag.fertig && !g->player->beendet) {
        struct timespec w;
        clock_gettime(CLOCK_REALTIME, &w);
        w.tv_sec++;
        pthread_cond_timedwait(&auftrag.c, &auftrag.m, &w);
    }
    r = auftrag.fertig ? auftrag.erg : -1;
    auftrag.z = NULL;
    pthread_mutex_unlock(&auftrag.m);
    return r;
}

static void uebernehmen(struct modell *m, const struct einstellungen *e)
{
    strcpy(m->name, e->name);
    m->web_passwort = *e->passwort != 0;
    m->laut_max = e->laut_max;
    m->kh_max = e->kh_max;
    m->bass = e->bass;
    m->hoehen = e->hoehen;
    m->helligkeit = e->helligkeit;
    m->helligkeit_auto = e->helligkeit_auto;
    m->standby = e->standby;
    m->sprache = e->sprache;
    m->ansicht = e->ansicht;
    m->quelle = e->quelle;
    m->zeitzone = zone_nummer(e->zeitzone);
}

static int zahl(const char *w, int max)
{
    char *rest;
    long v = strtol(w, &rest, 10);
    return rest == w || *rest || v < 0 || v > max ? -1 : (int)v;
}

/* Erst alles pruefen, dann alles anwenden */
static int ausfuehren(struct oberflaeche *o, struct geraet *g, const char *zeilen)
{
    static const char *const befehle[] = {"playPause", "next", "previous"};
    struct einstellungen neu = *g->e;
    struct player *p = g->player;
    const char *befehl = NULL, *ssid = NULL, *schluessel = "";
    int laut = p->laut, stumm = p->stumm, neustart = 0, suchen = 0, vergessen = 0, alles_weg = 0, sender = 0;
    char b[WEB_ANFRAGE], *z, *ende, *w;

    snprintf(b, sizeof b, "%s", zeilen);
    for (z = b; (ende = strchr(z, '\n')); z = ende + 1) {
        *ende = 0;
        if (!(w = strchr(z, '='))) return -1;
        *w++ = 0;
        if (!strcmp(z, "laut")) { if ((laut = zahl(w, 100)) < 0) return -1; }
        else if (!strcmp(z, "stumm")) { if ((stumm = zahl(w, 1)) < 0) return -1; }
        else if (!strcmp(z, "neustart")) neustart = 1;
        else if (!strcmp(z, "zuruecksetzen")) alles_weg = 1;
        else if (!strcmp(z, "sender_laden")) sender = 1;
        else if (!strcmp(z, "wlan_suchen")) suchen = 1;
        else if (!strcmp(z, "wlan_vergessen")) vergessen = 1;
        else if (!strcmp(z, "wlan_ssid")) ssid = w;
        else if (!strcmp(z, "wlan_schluessel")) schluessel = w;
        else if (!strcmp(z, "befehl")) {
            unsigned i;
            for (befehl = NULL, i = 0; i < 3; i++) if (!strcmp(w, befehle[i])) befehl = befehle[i];
            if (!befehl) return -1;
        } else if (einst_setzen(&neu, z, w)) return -1;
    }
    if (alles_weg) { zuruecksetzen(g); return 0; }
    if (ssid && wlan_waehlen(g->wlan, ssid, schluessel)) return -1;
    if (vergessen) wlan_vergessen(g->wlan);
    if (suchen) wlan_suchen(g->wlan);
    if (strcmp(neu.name, g->e->name) || strcmp(neu.server, g->e->server) || strcmp(neu.sendspin, g->e->sendspin)) g->neu_starten = 1;
    if (laut != p->laut || stumm != p->stumm) player_laut(p, laut, stumm);
    if (befehl) g->steuerung->befehl = befehl;
    *g->e = neu;
    zone_setzen(neu.zeitzone);
    if (sender) station_laden(g->station, &neu);
    player_grenzen(p, neu.laut_max, neu.kh_max);
    player_klang(p, neu.bass, neu.hoehen);
    if (!o->aendern) {
        struct modell m = o->m;
        uebernehmen(&m, &neu);
        ui_modell(o, &m, zeit_us());
    }
    if (neustart) aktion(g, A_NEUSTART, 1);
    return 0;
}

static void auftraege(struct oberflaeche *o, struct geraet *g)
{
    pthread_mutex_lock(&auftrag.m);
    if (auftrag.z && !auftrag.fertig) {
        auftrag.erg = ausfuehren(o, g, auftrag.z);
        auftrag.fertig = 1;
        /* noch vor der Antwort: ein neues Passwort muss sofort gelten */
        pthread_mutex_lock(&g->web->m);
        g->web->e = *g->e;
        pthread_mutex_unlock(&g->web->m);
        pthread_cond_signal(&auftrag.c);
    }
    pthread_mutex_unlock(&auftrag.m);
}

/* Erst sichern, wenn 3 s nichts mehr verstellt wurde: schont den Flash */
static void sichern(struct geraet *g, int64_t t, int sofort)
{
    static struct einstellungen zuletzt, datei;
    static int64_t seit;
    static int da;
    if (!da) { zuletzt = *g->e; if (g->gesichert) datei = *g->e; da = 1; seit = t; }
    if (!einst_gleich(g->e, &zuletzt)) { zuletzt = *g->e; seit = t; }
    if (einst_gleich(g->e, &datei) || (!sofort && t - seit < 3000000)) return;
    if (einst_sichern(g->e, g->pfad)) { fprintf(stderr, "Settings not saved: "); perror(g->pfad); seit = t + 60000000; return; }
    datei = *g->e;
    fprintf(stderr, "Settings saved\n");
}

static void eingabe(struct oberflaeche *o, struct geraet *g, const struct input_event *e, int64_t t)
{
    if (e->type == EV_REL && (e->code == REL_WHEEL || e->code == REL_MISC)) {
        int n = abs(e->value), rechts = e->value < 0;   /* beide Knoepfe melden rechts negativ */
        for (n = n > 10 ? 10 : n; n > 0; n--)
            ui_ereignis(o, e->code == REL_MISC ? (rechts ? E_LAUTER : E_LEISER) : (rechts ? E_RECHTS : E_LINKS), t);
        return;
    }
    if (e->type != EV_KEY || e->value != 1) return;
    fprintf(stderr, "Key %d\n", e->code);
    switch (e->code) {
    case KEY_RIGHT: case KEY_ENTER: ui_ereignis(o, E_DRUECKEN, t); break;
    case KEY_LEFT: ui_ereignis(o, E_ZURUECK, t); break;
    case KEY_HOME: ui_ereignis(o, E_HEIM, t); break;
    case KEY_MUTE: ui_ereignis(o, E_STUMM, t); break;
    case KEY_POWER: ui_ereignis(o, E_AUSTASTE, t); break;
    case KEY_PLAY: case KEY_PLAYPAUSE: g->steuerung->befehl = "playPause"; break;
    case KEY_NEXTSONG: g->steuerung->befehl = "next"; break;
    case KEY_F1: case KEY_F2: case KEY_F3: case KEY_F4: case KEY_F5: case KEY_F6:
        ui_ereignis(o, (enum ereignis)(E_STATION1 + e->code - KEY_F1), t); break;
    case KEY_PREVIOUSSONG: g->steuerung->befehl = "previous"; break;
    }
}

static void modell(struct modell *m, struct geraet *g)
{
    struct player *p = g->player;
    struct tm t;
    m->stunde = -1;
    if (uhr_lokal(g->uhr, &t)) {
        m->stunde = t.tm_hour; m->minute = t.tm_min;
        m->wochentag = t.tm_wday; m->tag = t.tm_mday; m->monat = t.tm_mon + 1;
    }
    pthread_mutex_lock(&g->wlan->m);
    memcpy(m->netze, g->wlan->netze, sizeof m->netze);
    m->netze_anzahl = g->wlan->anzahl;
    m->wlan_sucht = g->wlan->sucht;
    strcpy(m->wlan_ssid, g->wlan->ssid);
    snprintf(m->wlan_stand, sizeof m->wlan_stand, "%s", g->wlan->stand);
    pthread_mutex_unlock(&g->wlan->m);
    pthread_mutex_lock(&g->station->m);
    if (g->station->spiel_nr != meldung.nr) {
        meldung.nr = g->station->spiel_nr;
        meldung.hinweis = g->station->spiel_fehler;
        meldung.bis = zeit_us() + 6000000;
    }
    pthread_mutex_unlock(&g->station->m);
    snprintf(m->station, sizeof m->station, "%s", zeit_us() < meldung.bis && !meldung.hinweis ? meldung.name : "");
    m->hinweis = zeit_us() < meldung.bis ? meldung.hinweis : NULL;
    m->firmware = g->web->update ? g->web->update->prozent : 0;
    m->verbunden = client_verbunden;
    m->wartet = sendspin_wartet;
    m->spielt = p->synchron;
    m->kopfhoerer = p->kopfhoerer;
    m->laut = p->laut > player_grenze(p) ? player_grenze(p) : p->laut;
    m->stumm = p->stumm;
    pthread_mutex_lock(&g->steuerung->m);
    m->steuerbar = g->steuerung->steuerbar;
    strcpy(m->titel, g->steuerung->titel);
    strcpy(m->interpret, g->steuerung->interpret);
    pthread_mutex_unlock(&g->steuerung->m);
    pthread_mutex_lock(&cover.m);
    if (cover.nr && cover.nr != m->cover) memcpy(cover_bild, cover.p, sizeof cover_bild);
    m->cover = cover.nr;
    pthread_mutex_unlock(&cover.m);
}

void *geraet_thread(void *arg)
{
    struct geraet *g = arg;
    static struct bild b;
    int d = display_oeffnen(), e[EINGABEN], i, hell = -1, tty, modus = KD_TEXT, quelle = g->e->quelle;
    struct akku_wache wache = {0, 0};
    struct licht umgebung = {-1, -1, -1, 0};
    int64_t sensor_t = 0;
    int64_t naechstes = 0, netz_t = 0, akku_t = 0, neustart_t = 0, balken_t = 0;

    if (d < 0) return NULL;
    /* Grafikmodus: sonst blinkt der Textcursor der Konsole ins Bild */
    tty = open("/dev/tty0", O_RDWR | O_NOCTTY);
    if (tty < 0 || ioctl(tty, KDGETMODE, &modus) < 0 || ioctl(tty, KDSETMODE, KD_GRAPHICS) < 0) perror("/dev/tty0");
    for (i = 0; i < EINGABEN; i++) {
        char p[32];
        snprintf(p, sizeof p, "/dev/input/event%d", i);
        if ((e[i] = open(p, O_RDONLY | O_NONBLOCK)) < 0) perror(p);
    }
    ui_neu(&u, aktion, g);
    u.cover = cover_bild;
    snprintf(u.m.server, sizeof u.m.server, "%s", g->server);
    snprintf(u.m.version, sizeof u.m.version, "%s", g->version);
    uebernehmen(&u.m, g->e);
    u.letzte_us = zeit_us();
    ui_start(&u, u.letzte_us);

    while (!g->player->beendet) {
        struct timeval w = {0, ui_bewegt(&u) ? 80000 : 100000};
        fd_set f;
        int max = -1;
        int64_t t;
        FD_ZERO(&f);
        for (i = 0; i < EINGABEN; i++) if (e[i] >= 0) { FD_SET(e[i], &f); if (e[i] > max) max = e[i]; }
        if (select(max + 1, &f, NULL, NULL, &w) < 0) continue;
        t = zeit_us();
        for (i = 0; i < EINGABEN; i++) {
            struct input_event ev[16];
            ssize_t n, k;
            if (e[i] < 0 || !FD_ISSET(e[i], &f)) continue;
            n = read(e[i], ev, sizeof ev) / (ssize_t)sizeof *ev;
            for (k = 0; k < n; k++) eingabe(&u, g, &ev[k], t);
        }
        auftraege(&u, g);
        if (!u.aendern && g->e->quelle != quelle) g->neu_starten = 1;
        if (g->neu_starten == 1 && !neustart_t) neustart_t = t + 500000;    /* Antwort geht noch hinaus */
        if (g->web->neue_fassung && !neustart_t) { client_ruhe = 1; neustart_t = t + 1000000; }
        if (neustart_t && t >= neustart_t) { sichern(g, t, 1); g->player->beendet = 1; }
        if (t >= naechstes) {
            struct modell m = u.m;
            modell(&m, g);
            if (t >= netz_t) { netz(&m); netz_t = t + 5000000; }
            if (t >= akku_t) {
                int art = m.akku.art;
                akku_lesen(&m.akku);
                akku_t = t + 10000000;
                if (m.akku.art != art) fprintf(stderr, "Battery: %s, %d %%\n", m.akku.art == AKKU_KEINER ? "none" : m.akku.art == AKKU_BETRIEB ? "in use" : m.akku.art == AKKU_LAEDT ? "charging" : m.akku.art == AKKU_VOLL ? "full" : "plugged in", m.akku.prozent);
            }
            if (!m.firmware && !g->web->neue_fassung) switch (akku_takt(&wache, &m.akku, t)) {
                case AKKU_HINWEIS: meldung.hinweis = "Battery is low"; meldung.bis = t + 10000000; break;
                case AKKU_AUSSCHALTEN: ausschalten(g); wache.leer_seit = 0; break;
            }
            statistik(g, &m, t);
            ui_modell(&u, &m, t);
            ui_takt(&u, t);
            if (quelle == QUELLE_SENDSPIN && !g->neu_starten) g->e->laut = g->player->laut;
            if (!u.aendern) { sichern(g, t, 0); uebernehmen(&u.m, g->e); }
            pthread_mutex_lock(&g->web->m);
            g->web->e = *g->e;
            g->web->modell = u.m;
            pthread_mutex_unlock(&g->web->m);
            naechstes = t + 200000;
        }
        if (ui_bewegt(&u) && t >= balken_t) {
            int16_t probe[PROBE];
            uint8_t soll[BALKEN];
            player_probe(g->player, probe, PROBE);
            klangbild(probe, soll);
            ui_balken(&u, soll, &b);
            if (!u.neu) anzeigen(d, &b, BALKEN_Y, BALKEN_Y + BALKEN_H);
            balken_t = t + 70000;
        }
        if (u.neu) { ui_zeichnen(&u, &b); anzeigen(d, &b, 0, BILD_H_); }
        if (g->e->helligkeit_auto && t >= sensor_t) {
            licht_messwert(&umgebung, licht_umgebung(lesen(AKKU "ambient"), radio_bauart()));
            sensor_t = t + 1000000;
        }
        i = licht_takt(&umgebung, ui_helligkeit(&u), g->e->helligkeit_auto);
        if (i != hell) licht(hell = i);
    }
    sichern(g, zeit_us(), 1);
    for (i = 0; i < EINGABEN; i++) if (e[i] >= 0) close(e[i]);
    if (tty >= 0) { ioctl(tty, KDSETMODE, modus); close(tty); }
    close(d);
    return NULL;
}
