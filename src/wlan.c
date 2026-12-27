#include "wlan.h"
#include "chip.h"
#include "update.h"
#include "zeit.h"
#include <netinet/in.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/klog.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>

#define WPA "/var/run/wpa_supplicant/eth1"
#define WPA_DATEI "/etc/wpa_supplicant.conf"
#define LAN_PID "/var/run/udhcpc.eth0.pid"
#define WLAN_PID "/var/run/udhcpc.eth1.pid"
#define PROBE_S 75                  /* so lange darf ein neues Netz brauchen, sonst zurueck zum alten */
#define SUCHE_S 25                  /* so lange nichts gefunden: "Not found" */
#define KABEL_WEG_S 4               /* so lange muss das Kabel fehlen, bevor umgeschaltet wird */

void wlan_suchen(struct wlan *w)
{
    pthread_mutex_lock(&w->m);
    w->suchen = w->sucht = 1;
    pthread_mutex_unlock(&w->m);
}

int wlan_waehlen(struct wlan *w, const char *ssid, const char *schluessel)
{
    if (!wlan_eingabe_ok(ssid, schluessel)) return -1;
    pthread_mutex_lock(&w->m);
    strcpy(w->neu_ssid, ssid);
    strcpy(w->schluessel, schluessel);
    w->waehlen = 1;
    pthread_mutex_unlock(&w->m);
    return 0;
}

void wlan_vergessen(struct wlan *w)
{
    pthread_mutex_lock(&w->m);
    w->waehlen = 2;
    pthread_mutex_unlock(&w->m);
}

static int steuer = -1;

static int wpa_oeffnen(void)
{
    struct sockaddr_un a;
    if (steuer >= 0) return 0;
    if ((steuer = socket(AF_UNIX, SOCK_DGRAM, 0)) < 0) return -1;
    memset(&a, 0, sizeof a);
    a.sun_family = AF_UNIX;
    snprintf(a.sun_path, sizeof a.sun_path, "/tmp/snapradio_wpa_%d", (int)getpid());
    unlink(a.sun_path);
    if (!bind(steuer, (struct sockaddr *)&a, sizeof a)) {
        strcpy(a.sun_path, WPA);
        if (!connect(steuer, (struct sockaddr *)&a, sizeof a)) return 0;
    }
    close(steuer);
    steuer = -1;
    return -1;
}

static void wpa_schliessen(void)
{
    char p[64];
    if (steuer >= 0) close(steuer);
    steuer = -1;
    snprintf(p, sizeof p, "/tmp/snapradio_wpa_%d", (int)getpid());
    unlink(p);
}

/* Antwort nach b (nullterminiert); -1 = keine */
static int wpa(const char *befehl, char *b, size_t n)
{
    struct timeval t = {3, 0};
    ssize_t r;
    fd_set f;
    *b = 0;
    if (wpa_oeffnen()) return -1;
    while (recv(steuer, b, n - 1, MSG_DONTWAIT) > 0) ;      /* verspaetete Antworten verwerfen */
    *b = 0;
    if (send(steuer, befehl, strlen(befehl), MSG_NOSIGNAL) < 0) { wpa_schliessen(); return -1; }
    FD_ZERO(&f); FD_SET(steuer, &f);
    if (select(steuer + 1, &f, NULL, NULL, &t) <= 0 || (r = recv(steuer, b, n - 1, 0)) < 0) { wpa_schliessen(); return -1; }
    b[r] = 0;
    return 0;
}

static int wpa_ok(const char *befehl)
{
    char b[64];
    return !wpa(befehl, b, sizeof b) && !strncmp(b, "OK", 2) ? 0 : -1;
}

/* Programm ohne unsere offenen Dateien starten, sonst haelt z. B. udhcpc den Webserver-Port fest */
static void rufen(const char *const *arg)
{
    int i, st;
    pid_t p = fork();
    if (p == 0) {
        for (i = 3; i < 256; i++) close(i);
        execv(arg[0], (char *const *)arg);
        _exit(127);
    }
    if (p > 0) waitpid(p, &st, 0);
}

/* Nur ein laufendes udhcpc, nie ein fremdes Programm mit derselben Nummer; 0 = laeuft */
static int dhcp(const char *datei, int signal)
{
    char b[64];
    FILE *f = fopen(datei, "r");
    int pid = 0;
    if (!f) return -1;
    if (fscanf(f, "%d", &pid) != 1) pid = 0;
    fclose(f);
    if (pid <= 1) return -1;
    snprintf(b, sizeof b, "/proc/%d/cmdline", pid);
    if (!(f = fopen(b, "r"))) return -1;
    memset(b, 0, sizeof b);
    if (!fread(b, 1, sizeof b - 1, f)) b[0] = 0;
    fclose(f);
    if (!strstr(b, "udhcpc")) return -1;
    return signal ? kill(pid, signal) : 0;
}

static int kabel(void)
{
    FILE *f = fopen("/sys/class/net/eth0/carrier", "r");
    int c = f ? fgetc(f) : '1';
    if (f) fclose(f);
    return c != '0';                /* im Zweifel: Kabel steckt, nichts anfassen */
}

/* Normaler Energiemodus. Mit "maxperf" sucht der Chip auch bei stehender Verbindung jede Minute nach Netzen; zu lange
   Antworten fremder Netze machen ihn dann taub (github.com/ralph-irving/squeezeos/issues/25). */
static void funk_normal(void)
{
    static const char *const leistung[] = {"/bin/sh", "-c",
        "r=$(sed -n 's/^Revision[^:]*: *0*//p' /proc/cpuinfo); d=/lib/atheros; [ \"${r:-0}\" -ge 9 ] && d=/lib/atheros3; "
        "$d/wmiconfig -i eth1 --power rec >/dev/null 2>&1", NULL};
    rufen(leistung);
}

/* Die Suche laesst sich so nur beim AR6002 einstellen, die spaeteren Radios haben einen anderen Chip */
static int ar6002(void)
{
    static int ja = -1;
    char z[128];
    unsigned r = 99;
    FILE *f;
    if (ja >= 0) return ja;
    if ((f = fopen("/proc/cpuinfo", "r"))) {
        while (fgets(z, sizeof z, f)) if (sscanf(z, "Revision : %x", &r) == 1) break;
        fclose(f);
    }
    return ja = r < 9;
}

/* Aktive Suche: der Chip fragt, und jede zu lange Antwort kostet ihn Speicher. Passive Suche: er hoert nur zu. Der Treiber
   beginnt nach dem Laden mit aktiver Suche. 200 ms je Kanal, denn manche Netze melden sich nur alle 300 ms */
static int sucht_aktiv = 1, braucht_aktiv;         /* braucht_aktiv: dieses Netz wurde zuletzt nur so gefunden */
static struct wlan_verlust verlust;

static void suchart(int aktiv)
{
    const char *const arg[] = {"/lib/atheros/wmiconfig", "-i", "eth1", "--scan", "--pas=200", "--scanctrlflags",
                               "1", "1", aktiv ? "1" : "0", "1", "1", "1", NULL};
    if (aktiv == sucht_aktiv || !ar6002()) return;
    rufen(arg);
    sucht_aktiv = aktiv;
}

static void kernel_lesen(void)
{
    static char b[32769];           /* der Kernel des Radios merkt sich 16 KB */
    int n = klogctl(3, b, sizeof b - 1);
    if (n <= 0) return;
    b[n] = 0;
    wlan_kernel(&verlust, b);
}

static void ganz_lesen(const char *pfad, char *b, size_t n)
{
    FILE *f = fopen(pfad, "r");
    size_t k = f ? fread(b, 1, n - 1, f) : 0;
    b[k] = 0;
    if (f) fclose(f);
}

/* Antwortet der Router noch? Ein Paket an ihn zwingt den Kernel, seine MAC-Adresse zu pruefen; das Ergebnis steht beim
   naechsten Aufruf in der ARP-Tabelle. Haelt zugleich die Verbindung wach, wenn sonst nichts laeuft. */
static int router_da(uint32_t *gefragt)
{
    static char b[8192];
    struct sockaddr_in a;
    uint32_t r;
    int s, da;
    ganz_lesen("/proc/net/route", b, sizeof b);
    r = wlan_router(b);
    if (!r) { *gefragt = 0; return 1; }         /* Netz ohne Router: nichts zu pruefen */
    ganz_lesen("/proc/net/arp", b, sizeof b);
    da = r == *gefragt && wlan_nachbar(b, r);      /* erst nach der ersten Antwort gilt das Netz als gut */
    *gefragt = r;
    if ((s = socket(AF_INET, SOCK_DGRAM, 0)) >= 0) {
        memset(&a, 0, sizeof a);
        a.sin_family = AF_INET;
        a.sin_port = htons(9);                  /* discard */
        a.sin_addr.s_addr = r;
        sendto(s, "", 1, MSG_DONTWAIT, (struct sockaddr *)&a, sizeof a);
        close(s);
    }
    return da;
}

/* "wlan stop" entlaedt mit rmmod -w und wartet ohne Ende, wenn der Treiber noch benutzt wird. Deshalb hier selbst und mit
   Zeitgrenze. Geht er nicht heraus, darf er nicht noch einmal geladen werden: dann hilft nur ein Neustart des Radios. */
static void treiber_neu(void)
{
    static const char *const neu[] = {"/bin/sh", "-c",
        "killall wpa_cli wpa_supplicant; sleep 2; /sbin/ifconfig eth1 0.0.0.0 down; /sbin/rmmod ar6000 & n=0; "
        "while grep -q '^ar6000 ' /proc/modules; do n=$((n+1)); "
        "if [ $n -gt 15 ]; then echo 'Wi-Fi: the driver cannot be unloaded, restarting the radio'; "
        "dmesg | tail -n 80 > /etc/snapradio/wlan.log; rm -f /etc/snapradio/versuche; sync; /sbin/reboot; exit 1; fi; sleep 1; done; "
        "/etc/init.d/wlan start", NULL};
    if (!dhcp(WLAN_PID, SIGKILL)) usleep(300000);
    unlink(WLAN_PID);               /* sonst wartet das Skript auf ein Programm, das inzwischen diese Nummer hat */
    wpa_schliessen();
    rufen(neu);
    sucht_aktiv = 1;
}

static int lan_frei;               /* eth0 hat seine Adresse abgegeben und braucht beim Einstecken eine neue */

static void kabel_adresse(void)
{
    lan_frei = 0;
    dhcp(LAN_PID, SIGUSR1);
}

static void einschalten(int id)
{
    char b[32];
    fprintf(stderr, "No cable, Wi-Fi on\n");
    lan_frei = 1;
    dhcp(LAN_PID, SIGUSR2);         /* Adresse von eth0 freigeben, sonst zeigen die Routen weiter dorthin */
    funk_normal();
    suchart(braucht_aktiv && verlust.n < VERLUST_PAUSE);
    snprintf(b, sizeof b, "SELECT_NETWORK %d", id);
    wpa_ok(b);
    wpa_ok("REASSOCIATE");
}

/* Nach einem Neustart des Programms (Update, neue Einstellungen) steht die Verbindung meist noch. Neu anmelden wuerde
   sie trennen und eine neue Adresse holen: eine halbe Minute ohne Musik. */
static int schon_verbunden(const char *ssid)
{
    char b[1024], z[64];
    if (dhcp(WLAN_PID, 0) || wpa("STATUS", b, sizeof b)) return 0;
    wlan_feld(b, "wpa_state", z, sizeof z);
    if (strcmp(z, "COMPLETED")) return 0;
    wlan_feld(b, "ssid", z, sizeof z);
    if (strcmp(z, ssid)) return 0;
    return wlan_feld(b, "ip_address", z, sizeof z) != 0;
}

static void ausschalten(int kabel_da){
    static const char *const leer[] = {"/sbin/ifconfig", "eth1", "0.0.0.0", NULL};
    fprintf(stderr, "Wi-Fi off\n");
    dhcp(WLAN_PID, SIGTERM);
    wpa_ok("DISCONNECT");
    wpa_ok("DISABLE_NETWORK all");
    rufen(leer);
    if (kabel_da) kabel_adresse();
}

static int datei_schreiben(void)
{
    int i = wpa_ok("SAVE_CONFIG");
    chmod(WPA_DATEI, 0600);
    sync();                         /* wpa_supplicant sichert nicht: nach einem Stromausfall waere die Datei voller Nullen */
    return i;
}

static void entfernen(int id)
{
    char z[40];
    snprintf(z, sizeof z, "REMOVE_NETWORK %d", id);
    wpa_ok(z);
}

/* Alle anderen Netze loeschen, auch solche aus der alten Oberflaeche; -1 = wirklich alle */
static int nur_dieses(int id)
{
    char b[4096], *z;
    if (id < 0) return wpa_ok("REMOVE_NETWORK all");
    if (wpa("LIST_NETWORKS", b, sizeof b)) return -1;
    for (z = strchr(b, '\n'); z && *++z; z = strchr(z, '\n')) if (*z >= '0' && *z <= '9' && atoi(z) != id) entfernen(atoi(z));
    return 0;
}

/* Neues Netz anlegen, noch abgeschaltet und nicht in der Datei: Nummer oder -1 */
static int anlegen(const char *ssid, const char *schluessel)
{
    char b[256], z[128], h[65];
    int id, i, schlecht;
    if (wpa("ADD_NETWORK", b, sizeof b) || b[0] < '0' || b[0] > '9') return -1;
    id = atoi(b);
    for (i = 0; ssid[i]; i++) sprintf(h + 2 * i, "%02x", (unsigned char)ssid[i]);
    snprintf(z, sizeof z, "SET_NETWORK %d ssid %s", id, h);
    schlecht = wpa_ok(z);
    if (*schluessel) snprintf(z, sizeof z, "SET_NETWORK %d psk \"%s\"", id, schluessel);
    else snprintf(z, sizeof z, "SET_NETWORK %d key_mgmt NONE", id);
    schlecht |= wpa_ok(z);
    memset(z, 0, sizeof z);
    if (*schluessel) { snprintf(z, sizeof z, "SET_NETWORK %d key_mgmt WPA-PSK", id); schlecht |= wpa_ok(z); }
    snprintf(z, sizeof z, "SET_NETWORK %d scan_ssid 1", id);            /* auch versteckte Netze */
    schlecht |= wpa_ok(z);
    if (schlecht) { entfernen(id); return -1; }
    return id;
}

/* Ist die Datei durch einen Stromausfall zerstoert, oeffnet wpa_supplicant keinen Steueranschluss, und es gibt weder
   Suche noch Verbindung. Dann mit dem Auslieferungszustand neu anfangen; das gespeicherte Netz ist ohnehin weg. */
static void wpa_reparieren(void)
{
    static const char *const neu_starten[] = {"/bin/sh", "-c",
        "killall wpa_cli wpa_supplicant; sleep 1; /usr/sbin/wpa_supplicant -B -Dwext -ieth1 -c" WPA_DATEI " && sleep 1 && "
        "/usr/sbin/wpa_cli -B -a/etc/network/wpa_action", NULL};
    static const char neu[] = WPA_DATEI ".neu";
    char a[8192];
    FILE *f = fopen(WPA_DATEI, "r");
    size_t n = 0;
    int schlecht;
    if (f) {
        n = fread(a, 1, sizeof a - 1, f);
        if (ferror(f)) { fclose(f); return; }
        fclose(f);
    }
    a[n] = 0;
    if (wlan_datei_ok(a, n)) return;
    if (!(f = fopen(neu, "w"))) return;
    schlecht = fputs("update_config=1\nctrl_interface=/var/run/wpa_supplicant\n", f) < 0 || fflush(f) || fsync(fileno(f));
    if (fclose(f) || schlecht || chmod(neu, 0600) || rename(neu, WPA_DATEI)) { unlink(neu); return; }
    sync();
    fprintf(stderr, "The Wi-Fi file was damaged and has been reset\n");
    rufen(neu_starten);
}

/* Name fuer die Adresse ueber das Kabel. ifup liest ihn beim naechsten Start des Radios */
static void kabel_name(const char *name)
{
    static const char datei[] = "/etc/network/interfaces", neu[] = "/etc/network/interfaces.neu";
    char a[4096], b[4096];
    FILE *f = fopen(datei, "r");
    size_t n;
    int schlecht;
    if (!f) return;
    n = fread(a, 1, sizeof a, f);
    fclose(f);
    if (n >= sizeof a) return;
    a[n] = 0;
    if (!netz_datei(a, name, b, sizeof b) || !(f = fopen(neu, "w"))) return;
    schlecht = fputs(b, f) < 0 || fflush(f) || fsync(fileno(f));
    if (fclose(f) || schlecht || chmod(neu, 0644) || rename(neu, datei)) { unlink(neu); return; }
    sync();
    fprintf(stderr, "Network name for the cable: %s\n", name);
}

void *wlan_thread(void *arg)
{
    static const char *const radio_neu[] = {"/sbin/reboot", NULL};
    struct wlan *w = arg;
    /* ohne -a: die Pruefung, ob jemand die Adresse schon hat, schlug beim Verlaengern falschen Alarm, und die Adresse war weg.
       ohne -R: beim Beenden bleibt die Adresse reserviert, sonst gibt der Router beim naechsten Mal eine andere */
    const char *const holen[] = {"/sbin/udhcpc", "-p", WLAN_PID, "-b", "--syslog", "-i", "eth1",
                                        "-H", *w->dhcp_name ? w->dhcp_name : "ondo", "-s", "/etc/network/udhcpc_action", NULL};
    static char b[16384];
    int aktiv = 0, id = -1, geaendert = 1, gesperrt = 0, fehler = 0, erstes = 1;
    int alt = -1;                   /* >= 0: id ist ein neues Netz auf Probe, alt das bisherige */
    char altname[33] = "", gemeldet[32] = "";
    struct wlan_waechter wache = {0, 0};
    struct wlan_sperre sperre = {0, 0};
    int64_t kernel_t = 0;
    uint32_t router = 0;
    int antwort = 0;
    int64_t gefragt_t = 0, wpa_weg = 0;     /* wpa_weg: seit wann wpa_supplicant nicht mehr antwortet */
    int hatte_netz = 0, versuche = 0;
    int64_t kabel_t = zeit_us(), suche_t = 0, probe_t = 0, such_seit = 0;

    kabel_name(w->dhcp_name);
    if (chip_firmware("/lib/atheros", "/etc/snapradio/old-wifi-firmware") > 0) fprintf(stderr, "Wi-Fi chip firmware changed, used from the next restart of the radio\n");
    wpa_reparieren();
    kernel_lesen();
    while (!*w->ende) {
        static char ssid[33];
        char neu[33], schluessel[64], zustand[32];
        const char *stand;
        int suchen, waehlen, da = kabel();
        int64_t t = zeit_us();

        pthread_mutex_lock(&w->m);
        suchen = w->suchen; w->suchen = 0;
        waehlen = w->waehlen; w->waehlen = 0;
        strcpy(neu, w->neu_ssid);
        strcpy(schluessel, w->schluessel);
        memset(w->schluessel, 0, sizeof w->schluessel);
        pthread_mutex_unlock(&w->m);

        if (waehlen) {
            int probe = -1;
            braucht_aktiv = 0;
            sperre.folge = 0;
            if (alt >= 0) { entfernen(id); id = alt; alt = -1; strcpy(ssid, altname); if (aktiv) ausschalten(da); aktiv = 0; }
            fehler = 0;
            if (waehlen == 1 && (probe = anlegen(neu, schluessel)) < 0) {
                fehler = 1;
                fprintf(stderr, "Wi-Fi not saved\n");
            } else if (waehlen == 1 && !da && id >= 0) {
                /* Ohne Kabel ist das bisherige Netz der einzige Weg zum Radio: erst loeschen, wenn das neue geht */
                if (aktiv) ausschalten(da);
                strcpy(altname, ssid);
                alt = id;
                id = probe;
                strcpy(ssid, neu);
                einschalten(id);
                aktiv = 1;
                probe_t = t;
                fprintf(stderr, "Wi-Fi: trying the new network\n");
            } else {
                /* Es gibt immer nur ein gespeichertes Netz. Es wird abgeschaltet gespeichert: sonst verbaende sich
                   wpa_supplicant beim naechsten Start des Radios auch bei gestecktem Kabel. */
                if (aktiv) ausschalten(da);
                aktiv = 0;
                fehler = nur_dieses(probe) || datei_schreiben();
                fprintf(stderr, fehler ? "Wi-Fi not saved\n" : waehlen == 1 ? "Wi-Fi saved\n" : "Wi-Fi forgotten\n");
            }
            such_seit = 0;
            geaendert = 1;
        }
        memset(schluessel, 0, sizeof schluessel);
        if (geaendert || aktiv || id < 0) {
            int stumm = wpa("LIST_NETWORKS", b, sizeof b), n;
            wpa_weg = !stumm ? 0 : wpa_weg ? wpa_weg : t;
            /* eine ausgebliebene Antwort trennt die Verbindung noch nicht */
            n = !stumm ? wlan_gespeichert(b, alt >= 0 ? id : -1, ssid, &gesperrt) : t - wpa_weg < 10 * 1000000LL ? id : -1;
            if (n < 0) { ssid[0] = 0; if (alt >= 0) alt = -1; }
            id = n;
            if (id >= 0) hatte_netz = 1;
            pthread_mutex_lock(&w->m);
            strcpy(w->ssid, ssid);
            pthread_mutex_unlock(&w->m);
            geaendert = 0;
        }
        /* Nach dem Neuladen kam der Treiber nicht hoch: noch zweimal versuchen, dann hilft nur ein Neustart des Radios.
           Nur wenn es in diesem Lauf schon ein Netz gab, sonst startete ein Radio ohne WLAN endlos neu. */
        if (!wpa_weg) versuche = 0;
        else if (!da && hatte_netz && t - wpa_weg > 20 * 1000000LL) {
            if (versuche++ < 2) {
                fprintf(stderr, "Wi-Fi: the driver did not come back, trying again\n");
                treiber_neu();
                wpa_weg = 0;
                geaendert = 1;
                aktiv = 0;
                continue;
            }
            fprintf(stderr, "Wi-Fi: the driver does not come back, restarting the radio\n");
            start_gewollt();
            sync();
            rufen(radio_neu);
            versuche = 0;
        }
        if (da) kabel_t = t;
        if (da && lan_frei && !aktiv) kabel_adresse();     /* das WLAN ging schon vor dem Einstecken aus */
        if (erstes && !aktiv && id >= 0 && !da && schon_verbunden(ssid)) { aktiv = 1; funk_normal(); fprintf(stderr, "Wi-Fi: still connected\n"); }
        erstes = 0;
        if (!aktiv && id >= 0 && t - kabel_t > KABEL_WEG_S * 1000000LL) { einschalten(id); aktiv = 1; }
        else if (aktiv && (da || id < 0)) { ausschalten(da); aktiv = 0; }

        stand = fehler == 1 ? "Not saved" : id < 0 ? "Off" : "Ready";
        if (aktiv) {
            wpa("STATUS", b, sizeof b);
            wlan_feld(b, "wpa_state", zustand, sizeof zustand);
            if (strcmp(zustand, "COMPLETED")) {
                /* Zwischen zwei Suchlaeufen meldet wpa_supplicant DISCONNECTED */
                if (!strcmp(zustand, "SCANNING") || !strcmp(zustand, "DISCONNECTED") || !strcmp(zustand, "INACTIVE")) {
                    strcpy(zustand, "searching");
                    if (!such_seit) such_seit = t;
                } else {
                    if (such_seit) braucht_aktiv = sucht_aktiv;     /* gerade gefunden */
                    such_seit = 0;
                }
                stand = gesperrt || sperre.folge ? "Check password" : such_seit && t - such_seit > SUCHE_S * 1000000LL ? "Not found" : "Connecting";
            } else {
                char ip[32];
                if (such_seit) braucht_aktiv = sucht_aktiv;
                such_seit = 0;
                if (dhcp(WLAN_PID, 0)) rufen(holen);
                stand = wlan_feld(b, "ip_address", ip, sizeof ip) ? "Connected" : "Getting address";
            }
            if (strcmp(zustand, gemeldet)) { strcpy(gemeldet, zustand); fprintf(stderr, "Wi-Fi: %s\n", zustand); }
        }
        /* Auch ein tauber Chip laesst die Anmeldung scheitern. wpa_supplicant sperrt das Netz dann fuer immer laengere Zeit */
        if (wlan_entsperren(&sperre, aktiv && alt < 0 && gesperrt, aktiv && !strcmp(stand, "Connected"), t)) {
            char z[32];
            fprintf(stderr, "Wi-Fi: signing in failed, trying again\n");
            snprintf(z, sizeof z, "DISABLE_NETWORK %d", id);
            wpa_ok(z);
            snprintf(z, sizeof z, "ENABLE_NETWORK %d", id);
            wpa_ok(z);
            wpa_ok("REASSOCIATE");
        }
        if (t - kernel_t > 2000000) { kernel_t = t; kernel_lesen(); }
        if (suchen) suchart(1);                 /* die Liste im Menue soll vollstaendig sein */
        else if (aktiv && !suche_t && (such_seit || !strcmp(stand, "Connected"))) suchart(such_seit && verlust.n < VERLUST_PAUSE && wlan_suchart(t - such_seit, braucht_aktiv));
        if (aktiv && !da && alt < 0 && ar6002() && wlan_verbraucht(&verlust, !strcmp(stand, "Connected"), w->spielt && w->spielt(), t)) {
            fprintf(stderr, "Wi-Fi: too many long answers from other networks, restarting the driver\n");
            treiber_neu();
            aktiv = 0;                          /* der naechste Durchlauf verbindet wieder */
            geaendert = 1;
        }
        if (!aktiv || alt >= 0 || gesperrt) { wache.seit = 0; router = 0; antwort = 0; }
        else {
            int verbunden = !strcmp(stand, "Connected");
            if (!verbunden) { router = 0; antwort = 0; }
            else if (t - gefragt_t > 10000000) { antwort = router_da(&router); gefragt_t = t; }
            switch (wlan_wachen(&wache, verbunden && antwort, t)) {
            case WLAN_NEU_ANMELDEN:
                fprintf(stderr, "Wi-Fi: %s for a minute, signing in again\n", verbunden ? "no answer from the router" : stand);
                dhcp(WLAN_PID, SIGTERM);        /* wird nach dem Verbinden neu gestartet */
                wpa_ok("DISCONNECT");
                wpa_ok("REASSOCIATE");
                break;
            case WLAN_TREIBER_NEU:
                fprintf(stderr, "Wi-Fi: still %s, restarting the driver\n", verbunden ? "no answer from the router" : stand);
                treiber_neu();
                aktiv = 0;                      /* der naechste Durchlauf verbindet wieder */
                geaendert = 1;
                break;
            }
        }
        if (alt >= 0 && aktiv && !strcmp(stand, "Connected")) {
            nur_dieses(id);
            alt = -1;
            fprintf(stderr, datei_schreiben() ? "Wi-Fi not saved\n" : "Wi-Fi saved\n");
        } else if (alt >= 0 && (da || t - probe_t > PROBE_S * 1000000LL)) {
            fprintf(stderr, "Wi-Fi: the new network did not work (%s), back to the previous one\n", stand);
            if (aktiv) ausschalten(da);
            aktiv = 0;                  /* der naechste Durchlauf verbindet wieder mit dem alten */
            entfernen(id);
            id = alt;
            alt = -1;
            strcpy(ssid, altname);
            fehler = 2;
            geaendert = 1;
        }
        if (fehler == 2 && t - probe_t > 600 * 1000000LL) fehler = 0;
        if (fehler == 2 && id >= 0) stand = "New one failed";
        if (suchen && wpa_ok("SCAN") == 0) suche_t = t;
        if (suchen || (suche_t && t - suche_t > 1000000)) {
            struct wlan_netz n[WLAN_MAX];
            int k;
            memset(n, 0, sizeof n);
            wpa("SCAN_RESULTS", b, sizeof b);
            k = wlan_liste(b, n, WLAN_MAX);
            pthread_mutex_lock(&w->m);
            memcpy(w->netze, n, sizeof n);
            w->anzahl = k;
            if (!suche_t || t - suche_t > 6000000) { w->sucht = 0; suche_t = 0; }
            pthread_mutex_unlock(&w->m);
        }
        pthread_mutex_lock(&w->m);
        w->stand = stand;
        pthread_mutex_unlock(&w->m);
        usleep(500000);
    }
    /* Ein laufendes WLAN bleibt beim Beenden an, sonst waere das Radio ohne Kabel nicht mehr erreichbar */
    wpa_schliessen();
    return NULL;
}
