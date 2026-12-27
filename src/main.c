#include "ausgabe.h"
#include "client.h"
#include "einstellungen.h"
#include "sendspin/sendspin.h"
#include "station.h"
#include "steuerung.h"
#include "uhr.h"
#include "ui/geraet.h"
#include "firmware.h"
#include "mdns.h"
#include "zonen.h"
#include "../build/update_daten.h"
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static struct player player;
static struct steuerung steuerung = {.m = PTHREAD_MUTEX_INITIALIZER};
static struct web web = {.m = PTHREAD_MUTEX_INITIALIZER};
static struct wlan wlan = {.m = PTHREAD_MUTEX_INITIALIZER, .stand = "Off"};
static struct station station = {.m = PTHREAD_MUTEX_INITIALIZER, .c = PTHREAD_COND_INITIALIZER};
static struct schluessel schluessel;
static struct uhr uhr = {.server = "pool.ntp.org"};

static void ende(int sig) { (void)sig; player.beendet = 1; }

static int mac_lesen(char *b, int n)
{
    static const char *const karten[] = {"eth0", "eth1", "wlan0"};
    unsigned i;
    for (i = 0; i < sizeof karten / sizeof *karten; i++) {
        char pfad[64];
        FILE *f;
        snprintf(pfad, sizeof pfad, "/sys/class/net/%s/address", karten[i]);
        if (!(f = fopen(pfad, "r"))) continue;
        if (!fgets(b, n, f)) *b = 0;
        fclose(f);
        b[strcspn(b, "\r\n")] = 0;
        if (strlen(b) == 17 && strcmp(b, "00:00:00:00:00:00")) return 0;
    }
    return -1;
}

static struct empfang empfang = {.flash = &firmware_flash, .oeffentlich = update_schluessel};

/* Kein Snapserver eingestellt: der erste, der sich im Heimnetz meldet */
static void snapserver_suchen(struct client_optionen *o)
{
    static struct dienst d;
    fprintf(stderr, "Searching for a Snapserver\n");
    while (!player.beendet && mdns_suchen("_snapcast._tcp.local", &d, 3000)) sleep(2);
    if (player.beendet) return;
    fprintf(stderr, "Snapserver found: %s:%s\n", d.host, d.port);
    o->host = d.host;
    o->port = d.port;
}

static int spielt(void)
{
    int s;
    pthread_mutex_lock(&player.m);
    s = player.synchron;
    pthread_mutex_unlock(&player.m);
    return s;
}

int main(int argc, char **argv)
{
    static char mac[32];
    static struct einstellungen e, datei;
    const char *pfad = EINSTELLUNGEN_PFAD;
    struct client_optionen o = {NULL, "1704", NULL, mac, NULL};
    struct sigaction sa;
    pthread_t ton, t, st;
    const char *port;
    struct geraet geraet;
    int anzeige = 1;
    int i, dauer = 0, laut_max = 0, gelesen, sendspin;

    for (i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--port") && i + 1 < argc) o.port = argv[++i];
        else if (!strcmp(argv[i], "--name") && i + 1 < argc) o.name = argv[++i];
        else if (!strcmp(argv[i], "--id") && i + 1 < argc) o.id = argv[++i];
        else if (!strcmp(argv[i], "--laut-max") && i + 1 < argc) laut_max = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--einstellungen") && i + 1 < argc) pfad = argv[++i];
        else if (!strcmp(argv[i], "--ntp") && i + 1 < argc) uhr.server = argv[++i];
        else if (!strcmp(argv[i], "--ohne-anzeige")) anzeige = 0;
        else if (!strcmp(argv[i], "--dauer") && i + 1 < argc) dauer = atoi(argv[++i]);
        else if (argv[i][0] != '-' && !o.host) o.host = argv[i];
        else { o.host = ""; break; }
    }
    /* Angaben beim Aufruf gelten vor der Datei und werden mit gesichert */
    gelesen = !einst_laden(&datei, pfad);
    e = datei;
    if (o.host && einst_text_ok(o.host)) strcpy(e.server, o.host);
    if (o.name && einst_text_ok(o.name)) strcpy(e.name, o.name);
    if (laut_max) e.laut_max = laut_max < 10 ? 10 : laut_max > 100 ? 100 : laut_max;
    if ((o.host && !einst_text_ok(o.host)) || (o.name && !einst_text_ok(o.name)) ||
        (!*e.server && !gelesen && !update_ordner())) {
        fprintf(stderr, "Usage: snapradio [SERVER] [--port 1704] [--name NAME] [--id ID] [--dauer SECONDS] [--laut-max PERCENT]\n"
                        "       [--einstellungen FILE] [--ntp SERVER] [--ohne-anzeige]\n");
        return 2;
    }
    if (o.host) e.quelle = QUELLE_SNAPCAST;         /* ein angegebener Snapserver soll auch gelten */
    sendspin = e.quelle == QUELLE_SENDSPIN;
    port = o.port;
    o.host = e.server;
    o.name = e.name;
    if (o.id == mac && mac_lesen(mac, sizeof mac)) { fprintf(stderr, "No MAC address found, use --id\n"); return 1; }

    if (schluessel_laden(&schluessel, SCHLUESSEL_PFAD)) {
        perror(SCHLUESSEL_PFAD);
        if (sendspin) return 1;
    }

    memset(&sa, 0, sizeof sa);
    sa.sa_handler = ende;           /* ohne SA_RESTART: weckt select und sleep */
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);
    sigaction(SIGHUP, &sa, NULL);
    sigaction(SIGALRM, &sa, NULL);
    signal(SIGPIPE, SIG_IGN);
    if (dauer > 0) alarm((unsigned)dauer);

    player_neu(&player);
    player_grenzen(&player, e.laut_max, e.kh_max);
    player_klang(&player, e.bass, e.hoehen);
    if (sendspin) player_einstellen(&player, 0, 0, e.laut, 0);
    if (pthread_create(&ton, NULL, ausgabe_thread, &player)) return 1;
    if (anzeige) {
        zone_setzen(e.zeitzone);
        steuerung.id = o.id;
        o.st = &steuerung;
        steuerung.ende = uhr.ende = &player.beendet;
        geraet = (struct geraet){&player, &steuerung, &uhr, !sendspin ? *e.server ? e.server : "Snapserver" : *e.sendspin ? e.sendspin : "Music Assistant", &web, VERSION, &wlan, &station, 0, &e, pfad, gelesen && einst_gleich(&e, &datei)};
        wlan.ende = station.ende = &player.beendet;
        wlan.spielt = spielt;
        web.station = &station;
        b64_schreiben(schluessel.oeffentlich, 32, station.kennung);
        mac_lesen(station.mac, sizeof station.mac);
        {
            char m[32];
            if (!mac_lesen(m, sizeof m)) dhcp_name(m, wlan.dhcp_name);
        }
        web.e = e;
        schluessel_token(&schluessel, web.kopplung);
        web.tun = geraet_auftrag;
        if (update_ordner()) { web.update = &empfang; skripte_erneuern(update_ordner()); }
        firmware_version(web.firmware, sizeof web.firmware);
        web.arg = &geraet;
        web.ende = &player.beendet;
        /* Bei Sendspin kommen Titel und Befehle ueber dieselbe Verbindung wie der Ton */
        if (pthread_create(&t, NULL, uhr_thread, &uhr) ||
            pthread_create(&t, NULL, station_thread, &station) || pthread_create(&t, NULL, wlan_thread, &wlan) || pthread_create(&t, NULL, web_thread, &web) || pthread_create(&t, NULL, geraet_thread, &geraet)) return 1;
    }
    if (sendspin) {
        struct sendspin_optionen so = {e.sendspin, e.name, mac, SCHLUESSEL_PFAD, &schluessel};
        static char ziel[sizeof e.sendspin], name[sizeof e.name];       /* e aendert sich waehrend des Laufs */
        so.server = strcpy(ziel, e.sendspin);
        so.name = strcpy(name, e.name);
        if (!*mac && mac_lesen(mac, sizeof mac)) *mac = 0;
        sendspin_laufen(&so, &player, &steuerung);
    } else {
        if (!*e.server) snapserver_suchen(&o);
        steuerung.host = o.host;
        if (!player.beendet && anzeige && pthread_create(&st, NULL, steuerung_thread, &steuerung)) return 1;
        if (!player.beendet) client_laufen(&o, &player);
    }
    pthread_mutex_lock(&player.m);
    pthread_cond_broadcast(&player.neu);
    pthread_mutex_unlock(&player.m);
    pthread_join(ton, NULL);
    if (!anzeige) return 0;
    pthread_join(t, NULL);
    if (web.neue_fassung == 2) {            /* neues System: das ganze Radio neu starten */
        start_gewollt();
        sync();
        if (system("/sbin/reboot")) fprintf(stderr, "Restart failed\n");
        sleep(60);
    }
    if (web.neue_fassung) return UPDATE_ENDE;
    if (geraet.neu_starten) {
        /* Name und Server stehen jetzt in der Datei. Ein mit --dauer gestellter Wecker laeuft ueber exec weiter. */
        for (i = 3; i < 64; i++) close(i);
        execl("/proc/self/exe", argv[0], "--port", port, "--id", o.id, "--einstellungen", pfad, "--ntp", uhr.server, (char *)NULL);
        perror("restart");
        return 1;
    }
    return 0;
}
