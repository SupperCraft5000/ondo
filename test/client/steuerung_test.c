/* steuerung_test: feste Beispiele. steuerung_test HOST ID: echte Abfrage (nur lesend). */
#include <winsock2.h>
#include <stdio.h>
#include <string.h>
#include "../../src/cover.h"
#include "../../src/steuerung.h"

/* Kleiner Bildserver: /langsam wartet, bevor er weiss liefert, /weg gibt 404, sonst schwarz */
static int port;
static volatile int abrufe;
static void *bildserver(void *arg)
{
    SOCKET l = *(SOCKET *)arg, v;
    while ((v = accept(l, NULL, NULL)) != INVALID_SOCKET) {
        static const char ok[] = "HTTP/1.0 200 OK\r\nContent-Type: image/png\r\n\r\n", weg[] = "HTTP/1.0 404 Not Found\r\n\r\nx";
        /* 2 x 1 Punkte grau, unkomprimiert, ohne Pruefsummen */
        uint8_t png[] = {137, 'P', 'N', 'G', 13, 10, 26, 10, 0, 0, 0, 13, 'I', 'H', 'D', 'R', 0, 0, 0, 2, 0, 0, 0, 1, 8, 0, 0, 0, 0, 0, 0, 0, 0,
                         0, 0, 0, 10, 'I', 'D', 'A', 'T', 0x78, 1, 1, 3, 0, 0xfc, 0xff, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 'I', 'E', 'N', 'D', 0, 0, 0, 0};
        char b[1000];
        int n = recv(v, b, sizeof b - 1, 0);
        b[n > 0 ? n : 0] = 0;
        abrufe++;
        if (strstr(b, "langsam")) { png[49] = png[50] = 255; Sleep(900); }
        if (strstr(b, "/weg")) send(v, weg, sizeof weg - 1, 0);
        else { send(v, ok, sizeof ok - 1, 0); send(v, (char *)png, sizeof png, 0); }
        closesocket(v);
    }
    return NULL;
}

static void titel(struct steuerung *s, const char *bild)
{
    char j[900], strom[64];
    snprintf(j, sizeof j, "{\"result\":{\"server\":{\"groups\":[{\"clients\":[{\"id\":\"x\"}],\"stream_id\":\"s\"}],\"streams\":[{\"id\":\"s\",\"properties\":"
             "{\"metadata\":{\"title\":\"t\",\"artUrl\":\"http:\\/\\/127.0.0.1:%d%s\"}},\"status\":\"playing\"}]}}}", port, bild);
    steuerung_status(s, j, strom, sizeof strom);
}

static int adresse(const char *art, const char *soll)
{
    char a[600];
    steuerung_bild_adresse(art, a, sizeof a);
    if (!strcmp(a, soll)) return 0;
    printf("FEHLER Bildadresse %s -> %s\n", art, a);
    return 1;
}

static int bilder(struct steuerung *s)
{
    struct sockaddr_in a = {.sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
    int l = sizeof a, i, f = 0;
    static SOCKET h;
    pthread_t t;
    unsigned nr;
    f |= adresse("http://ma:8097/imageproxy/ab12?size=512", "http://ma:8097/imageproxy/ab12?size=160&fmt=png");
    f |= adresse("http://ma/x/imageproxy?path=a%20b&size=0&fmt=jpeg&provider=c", "http://ma/x/imageproxy?size=160&fmt=png&path=a%20b&provider=c");
    f |= adresse("http://ma/imageproxy", "http://ma/imageproxy?size=160&fmt=png");
    f |= adresse("https://ma/imageproxy/1", "") | adresse("http://snap:1780/__image_cache?name=1.jpg", "") | adresse("http://x/a?b=/imageproxy/", "");
    f |= adresse("http://x/imageproxy/a\r\nB: c", "") | adresse("http:///imageproxy/", "") | adresse("http://x", "") | adresse("", "");
    h = socket(AF_INET, SOCK_STREAM, 0);
    if (bind(h, (struct sockaddr *)&a, sizeof a) || listen(h, 5) || getsockname(h, (struct sockaddr *)&a, &l)) { puts("FEHLER Bildserver"); return 1; }
    port = ntohs(a.sin_port);
    pthread_create(&t, NULL, bildserver, &h);
    pthread_create(&t, NULL, steuerung_bild_thread, s);
#define SOLL(b, was) if (!(b)) { printf("FEHLER Bild: %s\n", was); f = 1; }
    titel(s, "/imageproxy/a"); Sleep(700);
    nr = cover.nr;
    SOLL(nr && cover.p[COVER * COVER / 2] == 0 && abrufe == 1, "laden");
    titel(s, "/imageproxy/a"); Sleep(500);
    SOLL(cover.nr == nr && abrufe == 1, "gleiches Bild nicht neu laden");
    titel(s, "/imageproxy/langsam"); Sleep(400);
    SOLL(!cover.nr && abrufe == 2, "altes Bild sofort weg");
    titel(s, "/imageproxy/b");
    for (i = 0; i < 25; i++) { Sleep(60); SOLL(!cover.nr || !cover.p[COVER * COVER / 2], "veraltetes Bild erschienen"); }
    SOLL(cover.nr && abrufe == 3, "neues Bild nach dem langsamen");
    titel(s, "/imageproxy/langsam"); Sleep(1500);
    SOLL(cover.nr && cover.p[COVER * COVER / 2] == 0xffff, "weisses Bild");
    titel(s, "/cover.jpg"); Sleep(300);
    SOLL(!cover.nr && abrufe == 4, "fremde Adresse zeigt das Logo");
    titel(s, "/imageproxy/weg"); Sleep(6500);
    SOLL(!cover.nr && abrufe == 7, "nach drei Versuchen Schluss");
    return f;
}

int main(int c, char **v)
{
    static struct steuerung s = {.m = PTHREAD_MUTEX_INITIALIZER, .id = "x"};
    static volatile int ende;
    char strom[64] = "", k[600];
    size_t i;
    const char *j = "{\"id\":1,\"result\":{\"server\":{\"groups\":[{\"clients\":[{\"id\":\"a\"}],\"stream_id\":\"q\"},"
        "{\"clients\":[{\"id\":\"b\"},{\"id\":\"x\"}],\"stream_id\":\"s\\/1\"}],\"streams\":[{\"id\":\"q\",\"status\":\"idle\"},"
        "{\"id\":\"s/1\",\"properties\":{\"canControl\":true,\"metadata\":{\"artist\":[\"A, B\",\"\\u00c4\"],\"title\":\"T \\\"1\\\" \\ud83d\\ude00\"}},\"status\":\"playing\"}]}}}";
    steuerung_status(&s, j, strom, sizeof strom);
    if (strcmp(strom, "s/1") || !s.spielt || !s.steuerbar || strcmp(s.interpret, "A, B, \xc3\x84") || strcmp(s.titel, "T \"1\" \xf0\x9f\x98\x80")) {
        printf("FEHLER %s|%s|%s\n", strom, s.titel, s.interpret); return 1;
    }
    for (i = 0; i < strlen(j); i++) { memcpy(k, j, i); k[i] = 0; steuerung_status(&s, k, strom, sizeof strom); }
    WSADATA w;
    WSAStartup(0x202, &w);
    s.ende = &ende;
    if (c < 3 && bilder(&s)) return 1;
    puts("OK Steuerung");
    if (c > 2) {
        pthread_t t;
        SetConsoleOutputCP(65001);
        s.host = v[1]; s.id = v[2]; s.ende = &ende;
        pthread_create(&t, NULL, steuerung_thread, &s); Sleep(2500);
        printf("spielt %d | %s | %s | Bild %u\n", s.spielt, s.titel, s.interpret, cover.nr);
        if (cover.nr && c > 3) { FILE *f = fopen(v[3], "wb"); fwrite(cover.p, 2, COVER * COVER, f); fclose(f); }      /* RGB565 */
    }
    return 0;
}
