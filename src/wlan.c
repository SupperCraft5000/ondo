#include "wlan.h"
#include "zeit.h"
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>

#define WPA "/var/run/wpa_supplicant/eth1"
#define LAN_PID "/var/run/udhcpc.eth0.pid"
#define WLAN_PID "/var/run/udhcpc.eth1.pid"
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

static void einschalten(int id)
{
    static const char *const leistung[] = {"/bin/sh", "-c",
        "r=$(sed -n 's/^Revision[^:]*: *0*//p' /proc/cpuinfo); d=/lib/atheros; [ \"${r:-0}\" -ge 9 ] && d=/lib/atheros3; "
        "$d/wmiconfig -i eth1 --power maxperf >/dev/null 2>&1", NULL};
    char b[32];
    fprintf(stderr, "No cable, Wi-Fi on\n");
    dhcp(LAN_PID, SIGUSR2);         /* Adresse von eth0 freigeben, sonst zeigen die Routen weiter dorthin */
    rufen(leistung);                /* Stromsparen aus: sonst kommen Pakete schubweise */
    snprintf(b, sizeof b, "SELECT_NETWORK %d", id);
    wpa_ok(b);
    wpa_ok("REASSOCIATE");
}

static void ausschalten(int kabel_da)
{
    static const char *const leer[] = {"/sbin/ifconfig", "eth1", "0.0.0.0", NULL};
    fprintf(stderr, "Wi-Fi off\n");
    dhcp(WLAN_PID, SIGTERM);
    wpa_ok("DISCONNECT");
    wpa_ok("DISABLE_NETWORK all");
    rufen(leer);
    if (kabel_da) dhcp(LAN_PID, SIGUSR1);
}

/* Es gibt immer nur ein gespeichertes Netz. Es wird abgeschaltet gespeichert: sonst verbaende sich
   wpa_supplicant beim naechsten Start des Radios auch bei gestecktem Kabel. */
static int speichern(const char *ssid, const char *schluessel)
{
    char b[256], z[128], h[65];
    int id, i;
    wpa_ok("DISCONNECT");
    if (wpa_ok("REMOVE_NETWORK all")) return -1;
    if (ssid) {
        if (wpa("ADD_NETWORK", b, sizeof b) || b[0] < '0' || b[0] > '9') return -1;
        id = atoi(b);
        for (i = 0; ssid[i]; i++) sprintf(h + 2 * i, "%02x", (unsigned char)ssid[i]);
        snprintf(z, sizeof z, "SET_NETWORK %d ssid %s", id, h);
        if (wpa_ok(z)) return -1;
        if (*schluessel) snprintf(z, sizeof z, "SET_NETWORK %d psk \"%s\"", id, schluessel);
        else snprintf(z, sizeof z, "SET_NETWORK %d key_mgmt NONE", id);
        i = wpa_ok(z);
        memset(z, 0, sizeof z);
        if (i) return -1;
        if (*schluessel) { snprintf(z, sizeof z, "SET_NETWORK %d key_mgmt WPA-PSK", id); if (wpa_ok(z)) return -1; }
        snprintf(z, sizeof z, "SET_NETWORK %d scan_ssid 1", id);        /* auch versteckte Netze */
        if (wpa_ok(z)) return -1;
    }
    i = wpa_ok("SAVE_CONFIG");
    chmod("/etc/wpa_supplicant.conf", 0600);
    return i;
}

void *wlan_thread(void *arg)
{
    static const char *const holen[] = {"/sbin/udhcpc", "-R", "-a", "-p", WLAN_PID, "-b", "--syslog", "-i", "eth1",
                                        "-H", "SqueezeboxRadio", "-s", "/etc/network/udhcpc_action", NULL};
    struct wlan *w = arg;
    static char b[16384];
    int aktiv = 0, id = -1, geaendert = 1, gesperrt = 0, fehler = 0;
    int64_t kabel_t = zeit_us(), suche_t = 0;

    while (!*w->ende) {
        char ssid[33], neu[33], schluessel[64], zustand[32];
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
            if (aktiv) ausschalten(da);
            aktiv = 0;
            fehler = speichern(waehlen == 1 ? neu : NULL, schluessel) != 0;
            fprintf(stderr, fehler ? "Wi-Fi not saved\n" : waehlen == 1 ? "Wi-Fi saved\n" : "Wi-Fi forgotten\n");
            geaendert = 1;
        }
        memset(schluessel, 0, sizeof schluessel);
        if (geaendert || aktiv || id < 0) {
            if (wpa("LIST_NETWORKS", b, sizeof b)) { id = -1; ssid[0] = 0; }
            else id = wlan_gespeichert(b, ssid, &gesperrt);
            pthread_mutex_lock(&w->m);
            strcpy(w->ssid, ssid);
            pthread_mutex_unlock(&w->m);
            geaendert = 0;
        }
        if (da) kabel_t = t;
        if (!aktiv && id >= 0 && t - kabel_t > KABEL_WEG_S * 1000000LL) { einschalten(id); aktiv = 1; }
        else if (aktiv && (da || id < 0)) { ausschalten(da); aktiv = 0; }

        stand = fehler ? "Not saved" : id < 0 ? "Off" : "Ready";
        if (aktiv) {
            wpa("STATUS", b, sizeof b);
            wlan_feld(b, "wpa_state", zustand, sizeof zustand);
            if (strcmp(zustand, "COMPLETED")) stand = gesperrt ? "Check password" : "Connecting";
            else {
                char ip[32];
                if (dhcp(WLAN_PID, 0)) rufen(holen);
                stand = wlan_feld(b, "ip_address", ip, sizeof ip) ? "Connected" : "Getting address";
            }
        }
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
