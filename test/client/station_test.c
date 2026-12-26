/* Stationstasten: eigenen Player erkennen, Senderliste lesen und das Zusammenspiel mit einem nachgebauten Music Assistant.
   "station_test ADRESSE" fragt stattdessen einen echten Server mit falschem Schluessel (veraendert nichts). */
#include "../../src/station.h"
#include "../../src/netz.h"
#include "../../src/zeit.h"
#include <stdio.h>
#include <string.h>
#include <winsock2.h>
static int fehler;
#define PRUEFE(x) do { if (!(x)) { printf("FEHLER Zeile %d: %s\n", __LINE__, #x); fehler = 1; } } while (0)
#define KENNUNG "AbCdEfGhIjKlMnOpQrStUvWxYz0123456789-_AbCdE"
static const char spieler[] =
    "[{\"player_id\":\"grp\",\"type\":\"group\",\"name\":\"Kitchen\",\"group_members\":[\"" KENNUNG "\"]},"
    "{\"player_id\":\"tv\",\"type\":\"player\",\"name\":\"TV } ] \\\"\",\"can_group_with\":[\"" KENNUNG "\"],\"output_protocols\":[]},"
    "{\"player_id\":\"" KENNUNG "\",\"type\":\"protocol\",\"name\":\"x\"},"
    "{\"player_id\":\"up1\",\"type\":\"player\",\"name\":\"Radio\",\"output_protocols\":[{\"output_protocol_id\":\"" KENNUNG "\"}],\"device_info\":{\"model\":\"m\"}},"
    "{\"player_id\":\"up2\",\"type\":\"player\",\"name\":\"Kitchen\",\"device_info\":{\"identifiers\":{\"mac_address\":\"02:00:00:AA:BB:CC\"}}}]";
static char gefragt[4][2048];
static int anzahl, ablehnen;
static void *server(void *a)
{
    int l = *(int *)a;
    for (;;) {
        int c = (int)accept(l, NULL, NULL);
        char *b = gefragt[anzahl % 4], aus[4096]; int n = 0;
        const char *k = "null", *status = "200 OK";
        if (c < 0) return NULL;
        memset(b, 0, 2048);
        while (!strstr(b, "}}")) { int r = recv(c, b + n, 2047 - n, 0); if (r <= 0) break; n += r; }
        if (ablehnen) { status = "401 Unauthorized"; k = "{}"; }
        else if (strstr(b, "players/all")) k = spieler;
        else if (strstr(b, "music/radios")) k = "[{\"uri\":\"library://radio/1\",\"name\":\"R\\u00e4dio\"},{\"name\":\"no uri\"},{\"uri\":\"a b\",\"name\":\"x\"}]";
        else if (strstr(b, "music/playlists")) k = "[{\"uri\":\"library://playlist/7\",\"name\":\"\"}]";
        snprintf(aus, sizeof aus, "HTTP/1.0 %s\r\nContent-Type: application/json\r\n\r\n", status);
        anzahl++;
        send(c, aus, (int)strlen(aus), 0);
        for (n = 0; n < (int)strlen(k); n += 100) { int r = (int)strlen(k + n); send(c, k + n, r > 100 ? 100 : r, 0); }
        closesocket(c);
    }
}
static struct station s = {.m = PTHREAD_MUTEX_INITIALIZER, .c = PTHREAD_COND_INITIALIZER, .kennung = KENNUNG};
static void warten(volatile int *w, int soll) { int i; for (i = 0; i < 500 && *w != soll; i++) Sleep(10); PRUEFE(*w == soll); }
int main(int argc, char **argv)
{
    static struct einstellungen e;
    volatile int ende = 0;
    struct sender l[4];
    pthread_t t;
    char id[64];
    WSADATA d;
    WSAStartup(0x202, &d);
    einst_vorgaben(&e);
    s.ende = &ende;
    if (argc > 1) {
        strcpy(e.sendspin, argv[1]); strcpy(e.ma_schluessel, "wrong");
        if (!strcmp(argv[1], "-")) e.sendspin[0] = 0;       /* ueber mDNS suchen */
        pthread_create(&t, NULL, station_thread, &s);
        station_laden(&s, &e); warten(&s.laeuft, 0);
        printf("%s\n", s.fehler ? s.fehler : "no error");
        return 0;
    }
    PRUEFE(station_player(spieler, KENNUNG, "", "", id, sizeof id) && !strcmp(id, "up1"));
    PRUEFE(station_player(spieler, "", "02:00:00:aa:bb:cc", "", id, sizeof id) && !strcmp(id, "up2"));
    PRUEFE(station_player(spieler, "unbekannteKennung", "", "Kitchen", id, sizeof id) && !strcmp(id, "up2"));
    PRUEFE(!station_player(spieler, "unbekannteKennung", "02:00:00:00:00:01", "Bath", id, sizeof id));
    PRUEFE(!station_player("[]", KENNUNG, "", "", id, sizeof id) && !station_player("{", KENNUNG, "", "x", id, sizeof id));
    PRUEFE(station_liste("[{\"uri\":\"x://1\",\"name\":\"A\"},{\"uri\":\"x://2\",\"name\":\"B\"}]", l, 1, 1) == 1 && l[0].playlist == 1);
    PRUEFE(uri_ok("library://radio/5") && uri_ok("") && !uri_ok("radio") && !uri_ok("a://\"") && !uri_ok("a://b c"));
    {
        struct sockaddr_in a = {0};
        int h = (int)socket(AF_INET, SOCK_STREAM, 0);
        a.sin_family = AF_INET; a.sin_addr.s_addr = htonl(INADDR_LOOPBACK); a.sin_port = htons(8095);
        if (bind(h, (struct sockaddr *)&a, sizeof a) || listen(h, 4)) { puts("Port 8095 belegt"); return 1; }
        pthread_create(&t, NULL, server, &h);
        strcpy(e.sendspin, "127.0.0.1:8927");
        pthread_create(&t, NULL, station_thread, &s);
        station_laden(&s, &e); warten(&s.laeuft, 0);
        PRUEFE(!anzahl && s.fehler && strstr(s.fehler, "missing"));
        strcpy(e.ma_schluessel, "geheim.123");
        station_laden(&s, &e); warten(&s.laeuft, 0);
        PRUEFE(!s.fehler && s.anzahl == 2 && !strcmp(s.liste[0].name, "Rädio") && s.liste[1].playlist && !strcmp(s.liste[1].name, "library://playlist/7"));
        PRUEFE(strstr(gefragt[0], "Authorization: Bearer geheim.123\r\n"));
        station_spielen(&s, &e, "library://radio/1"); warten(&anzahl, 4);
        PRUEFE(strstr(gefragt[3], "play_media") && strstr(gefragt[3], "\"queue_id\":\"up1\"") && strstr(gefragt[3], "\"media\":\"library://radio/1\""));
        Sleep(100); PRUEFE(!s.spiel_nr);
        ablehnen = 1; station_spielen(&s, &e, "library://radio/1"); warten((volatile int *)&s.spiel_nr, 1);
        PRUEFE(strstr(s.spiel_fehler, "not valid"));
    }
    puts(fehler ? "FEHLER" : "OK Stationstasten");
    return fehler;
}
