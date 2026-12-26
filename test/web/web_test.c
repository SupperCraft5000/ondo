/* Webserver ohne Sockets: Zugriffsschutz, Passwort, kaputte Anfragen */
#include "../../src/web/web.h"
#include "../../src/web/sha256.h"
#include "../../src/update.h"
#include "../../src/fremd/monocypher/monocypher.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static struct station st = {.m = PTHREAD_MUTEX_INITIALIZER, .fehler = "Access key is missing"};
static struct web w = {.m = PTHREAD_MUTEX_INITIALIZER};
static char aus[WEB_ANTWORT + 1], letzte[512], keks[64];
static int fehler, aufrufe;
static int64_t t;
#define PRUEFE(x) do { if (!(x)) { printf("FEHLER Zeile %d: %s\n%.300s\n", __LINE__, #x, aus); fehler = 1; } } while (0)
#define VOLL(s) web_vollstaendig(s, sizeof s - 1)
static int tun(void *a, const char *z)
{
    char b[512], *p;
    (void)a; aufrufe++;
    snprintf(letzte, sizeof letzte, "%s", z);
    strcpy(b, letzte); b[strcspn(b, "\n")] = 0;
    if ((p = strchr(b, '='))) { *p = 0; return einst_setzen(&w.e, b, p + 1); }
    return -1;
}
static int frage(const char *anfrage)
{
    static char a[WEB_ANFRAGE];
    size_t n;
    snprintf(a, sizeof a, "%s", anfrage);
    if (web_vollstaendig(a, strlen(a)) != 1) return -1;
    n = web_antworten(&w, a, aus, WEB_ANTWORT, t);
    aus[n] = 0;
    return atoi(aus + 9);
}
static int post(const char *pfad, const char *k)
{
    char a[2048];
    snprintf(a, sizeof a, "POST %s HTTP/1.1\r\nHost: 192.168.1.47\r\nOrigin: http://192.168.1.47\r\nx-snapradio: 1\r\nCookie: a=b; %s\r\nContent-Length: %d\r\n\r\n%s", pfad, keks, (int)strlen(k), k);
    return frage(a);
}
static int stand(void)
{
    char a[512];
    snprintf(a, sizeof a, "GET /api/stand HTTP/1.1\r\nHost: radio.fritz.box:80\r\nCookie: %s\r\n\r\n", keks);
    return frage(a);
}
static uint8_t offen[32], paket[5000];
/* Flash im Arbeitsspeicher. Merkt sich, ob das System in jedem Moment startfaehig waere. */
static struct { uint8_t *teil[2]; uint32_t soll[2], n; int offen, eingespielt, umgeschaltet, fehler_bei, schritt, verdreht; char firmware[128]; } fl;
static int klemmt(void) { return ++fl.schritt == fl.fehler_bei; }
static void f_weg(void *a) { int i; (void)a; for (i = 0; i < 2; i++) { free(fl.teil[i]); fl.teil[i] = NULL; } fl.offen = 0; }
static const char *f_anlegen(void *a, int t, uint32_t n)
{
    (void)a; if (klemmt()) return "anlegen";
    if (t == TEIL_KERN) f_weg(a);
    fl.teil[t] = calloc(1, n); fl.soll[t] = n; fl.n = 0; fl.offen = t + 1;
    return NULL;
}
static int f_schreiben(void *a, const uint8_t *d, size_t n)
{
    (void)a; PRUEFE(fl.offen && fl.n + n <= fl.soll[fl.offen - 1]);
    if (klemmt()) return -1;
    memcpy(fl.teil[fl.offen - 1] + fl.n, d, n); fl.n += (uint32_t)n;
    return 0;
}
static int f_schliessen(void *a) { (void)a; PRUEFE(fl.offen && fl.n == fl.soll[fl.offen - 1]); fl.offen = 0; if (fl.verdreht && fl.teil[1]) fl.teil[1][777] ^= 1; return klemmt() ? -1 : 0; }
static int f_lesen(void *a, int t, uint32_t ab, uint8_t *d, size_t n) { (void)a; PRUEFE(ab + n <= fl.soll[t]); if (klemmt()) return -1; memcpy(d, fl.teil[t] + ab, n); return 0; }
static const char *f_einspielen(void *a, const uint8_t *p, size_t n, const char *fw)
{
    (void)a; PRUEFE(n && !memcmp(p, "\177ELF", 4) && !fl.umgeschaltet);
    if (klemmt()) return "einspielen";
    fl.eingespielt++; snprintf(fl.firmware, sizeof fl.firmware, "%s", fw ? fw : "");
    return NULL;
}
static const char *f_umschalten(void *a) { (void)a; PRUEFE(fl.eingespielt); if (klemmt()) return "umschalten"; fl.umgeschaltet = 1; return NULL; }
static const struct flash f_flash = {f_anlegen, f_schreiben, f_schliessen, f_lesen, f_einspielen, f_umschalten, f_weg};
static struct empfang ein = {.flash = &f_flash, .oeffentlich = offen};
static void fl_neu(int bei) { f_weg(NULL); memset(&fl, 0, sizeof fl); fl.fehler_bei = bei; }

static int senden(const uint8_t *d, size_t n, size_t angekuendigt, unsigned stueck)     /* wie der Webserver */
{
    const char *f = NULL; size_t i, k; int r;
    PRUEFE(!empfang_beginn(&ein, angekuendigt) && empfang_beginn(&ein, 5));
    for (i = 0; i < n; i += k) { k = 1 + (stueck > 1 ? (size_t)rand() % stueck : 0); if (k > n - i) k = n - i; empfang_daten(&ein, d + i, k); }
    r = empfang_ende(&ein, &f);
    PRUEFE((r < 0) == (f != NULL) && !ein.puffer && !ein.laeuft);
    return r;
}
static uint8_t *ganz;
static struct { size_t p, k, w, n; } gr = {5000, 70001, 200003, 0};
static void ganz_bauen(const char *version, const char *firmware)
{
    uint8_t keim[32] = {7}, geheim[64]; size_t l[3], o = GESAMT_KOPF, i, j; static const int ort[] = {84, 240, 244};
    l[0] = gr.p; l[1] = gr.k; l[2] = gr.w;
    crypto_eddsa_key_pair(geheim, offen, keim);
    gr.n = o + gr.p + gr.k + gr.w;
    if (!ganz) ganz = malloc(gr.n);
    memset(ganz, 0, GESAMT_KOPF); for (i = o; i < gr.n; i++) ganz[i] = (uint8_t)rand();
    memcpy(ganz, PAKET_MARKE, 16); memcpy(ganz + o, "\177ELF", 4); ganz[80] = PAKET_GESAMT;
    memcpy(ganz + 88, version, strlen(version)); memcpy(ganz + 112, firmware, strlen(firmware));
    for (i = 0; i < 3; i++) { for (j = 0; j < 4; j++) ganz[ort[i] + (int)j] = (uint8_t)(l[i] >> 8 * j); crypto_blake2b(ganz + 248 + 32 * i, 32, ganz + o, l[i]); o += l[i]; }
    crypto_eddsa_sign(ganz + 16, geheim, ganz + 80, GESAMT_KOPF - 80);
}
static void gesamt_pruefen(void)
{
    static const char fw[] = "9.0.2 r17164\nroot@poky\n";
    size_t i, klein = GESAMT_KOPF + gr.p; int schritte, r;
    ganz_bauen("9.9", fw);
    fl_neu(0); PRUEFE(senden(ganz, gr.n, gr.n, 16384) == 1 && fl.umgeschaltet && fl.eingespielt == 1 && !strcmp(fl.firmware, fw) && ein.prozent > 90);
    PRUEFE(!memcmp(fl.teil[0], ganz + klein, gr.k) && !memcmp(fl.teil[1], ganz + klein + gr.k, gr.w));
    schritte = fl.schritt;
    /* Firmware passt schon: nur der Anfang */
    fl_neu(0); PRUEFE(senden(ganz, klein, klein, 1460) == 0 && fl.eingespielt == 1 && !fl.umgeschaltet && !*fl.firmware && !fl.teil[0] && !ein.prozent);
    /* An jeder Stelle klemmt der Flash einmal: nie umschalten, nichts liegen lassen (rand gibt andere Stueckelung, daher fest) */
    for (r = 1; r < 60; r++) {
        fl_neu(r); i = (size_t)senden(ganz, gr.n, gr.n, 1); (void)i;
        if (r < 40) PRUEFE(!fl.umgeschaltet && !fl.teil[0] && !fl.teil[1] && !ein.prozent);
        if (r == 3) r = 38;
    }
    for (r = 1; r <= schritte + 20; r++) {
        srand(5); fl_neu(r); i = (size_t)(senden(ganz, gr.n, gr.n, 16384) + 1);
        PRUEFE(i == 0 ? !fl.umgeschaltet && !fl.teil[0] && !fl.teil[1] && !ein.prozent : fl.schritt < r && fl.umgeschaltet);
    }
    fl_neu(0); fl.verdreht = 1; PRUEFE(senden(ganz, gr.n, gr.n, 9000) < 0 && !fl.umgeschaltet && !fl.eingespielt && !fl.teil[1]);     /* Flash vergisst */
    /* jedes veraenderte Byte faellt auf, auch in den Teilen */
    for (i = 0; i < gr.n; i += i < 360 ? 1 : 9973) { ganz[i] ^= 2; fl_neu(0); PRUEFE(senden(ganz, gr.n, gr.n, 16384) < 0 && !fl.umgeschaltet && !fl.eingespielt); ganz[i] ^= 2; }
    /* abgeschnitten, falsche Laenge */
    for (i = 0; i < gr.n; i += 7919) { fl_neu(0); PRUEFE(senden(ganz, i, gr.n, 16384) < 0 && !fl.umgeschaltet && !fl.eingespielt && !fl.teil[0]); }
    fl_neu(0); PRUEFE(senden(ganz, klein + 5, klein + 5, 999) < 0 && senden(ganz, klein - 1, klein - 1, 999) < 0 && senden(ganz, gr.n - 1, gr.n - 1, 9999) < 0 && !fl.eingespielt);
    /* Verbindung bricht ab, danach geht es wieder */
    fl_neu(0); PRUEFE(!empfang_beginn(&ein, gr.n)); empfang_daten(&ein, ganz, 90000); PRUEFE(fl.teil[0] && ein.prozent > 1); empfang_abbruch(&ein);
    PRUEFE(!fl.teil[0] && !ein.prozent && !ein.puffer); PRUEFE(senden(ganz, gr.n, gr.n, 16384) == 1);
    ganz_bauen("9\"9", fw); fl_neu(0); PRUEFE(senden(ganz, gr.n, gr.n, 16384) < 0);
    ganz_bauen("9.9", ""); PRUEFE(senden(ganz, gr.n, gr.n, 16384) < 0 && !fl.eingespielt);
    fl_neu(0); free(ganz);
}
static size_t paket_bauen(unsigned art, unsigned laenge, const char *version)
{
    uint8_t keim[32] = {7}, geheim[64];
    crypto_eddsa_key_pair(geheim, offen, keim);
    memset(paket, 0, sizeof paket);
    memcpy(paket, PAKET_MARKE, 16);
    paket[80] = (uint8_t)art; paket[84] = (uint8_t)laenge; paket[85] = (uint8_t)(laenge >> 8);
    memcpy(paket + 88, version, strlen(version));
    memcpy(paket + PAKET_KOPF, "\177ELF", 4);
    crypto_eddsa_sign(paket + 16, geheim, paket + 80, 32 + 4000);
    return PAKET_KOPF + 4000;
}
static long beginn(const char *mehr, const char *laenge)     /* > 0 Laenge, sonst -Status */
{
    char a[1024]; size_t kopf, n = 0; long l;
    snprintf(a, sizeof a, "POST /api/update HTTP/1.1\r\nHost: 192.168.1.47\r\n%s\r\nContent-Length: %s\r\n\r\nrest", mehr, laenge);
    l = web_update_beginn(&w, a, &kopf, aus, WEB_ANTWORT, &n);
    aus[n] = 0;
    PRUEFE(l < 0 || !strcmp(a + kopf, "rest"));
    return l < 0 ? -atoi(aus + 9) : l;
}
static void update_pruefen(void)
{
    static const char gut[] = "X-Snapradio: 1\r\nOrigin: http://192.168.1.47";
    size_t n = paket_bauen(1, 4000, "9.9"), i;
    char v[24];
    PRUEFE(beginn(gut, "4112") == -409);                    /* nicht fest installiert */
    w.update = &ein;
    PRUEFE(beginn(gut, "4112") == 4112 && beginn("Origin: http://192.168.1.47", "4112") == -403 && beginn("X-Snapradio: 1\r\nOrigin: http://boese.example", "4112") == -403);
    w.modell.akku.art = AKKU_BETRIEB; w.modell.akku.prozent = 19; PRUEFE(beginn(gut, "4112") == -409 && strstr(aus, "battery is low"));
    w.modell.akku.prozent = 20; PRUEFE(beginn(gut, "4112") == 4112); w.modell.akku.leer = 1; PRUEFE(beginn(gut, "4112") == -409);
    w.modell.akku.art = AKKU_LAEDT; w.modell.akku.leer = 0; w.modell.akku.prozent = 1; PRUEFE(beginn(gut, "4112") == 4112);
    PRUEFE(beginn(gut, "0") == -400 && beginn(gut, "-5") == -400 && beginn(gut, "999999999999") == -400 && beginn(gut, "40000000") == -413);
    strcpy(w.e.passwort, "x"); PRUEFE(beginn(gut, "4112") == -401); w.e.passwort[0] = 0;
    PRUEFE(!paket_pruefen(paket, n, offen, v) && !strcmp(v, "9.9"));
    for (i = 0; i < n; i += i < 120 ? 1 : 97) { paket[i] ^= 4; PRUEFE(paket_pruefen(paket, n, offen, v)); paket[i] ^= 4; }
    for (i = 0; i < n; i += i < 120 ? 1 : 97) PRUEFE(paket_pruefen(paket, i, offen, v));
    offen[3] ^= 1; PRUEFE(paket_pruefen(paket, n, offen, v)); offen[3] ^= 1;     /* fremder Schluessel */
    n = paket_bauen(2, 4000, "9.9"); PRUEFE(paket_pruefen(paket, n, offen, v));
    n = paket_bauen(1, 3999, "9.9"); PRUEFE(paket_pruefen(paket, n, offen, v));
    n = paket_bauen(1, 4000, "9\"9"); PRUEFE(paket_pruefen(paket, n, offen, v));
    n = paket_bauen(1, 4000, "123456789012345678901234"); PRUEFE(paket_pruefen(paket, n, offen, v));
    fl_neu(0);
    empfang_beginn(&ein, n); empfang_daten(&ein, paket, n);
    PRUEFE(web_update_fertig(&w, aus, WEB_ANTWORT) && atoi(aus + 9) == 400 && !w.neue_fassung && !fl.eingespielt);
    fl_neu(0); PRUEFE(senden((const uint8_t *)"muell", 5, 5, 1) < 0); PRUEFE(senden(paket, 20, 3000000, 1) < 0);
    n = paket_bauen(1, 4000, "9.9");
    fl_neu(0); empfang_beginn(&ein, n); empfang_daten(&ein, paket, 50); empfang_daten(&ein, paket + 50, n - 50);
    PRUEFE(web_update_fertig(&w, aus, WEB_ANTWORT) && atoi(aus + 9) == 200 && w.neue_fassung == 1 && fl.eingespielt == 1 && !fl.teil[0]);
    PRUEFE(beginn(gut, "4112") == -409);
}
static void keks_merken(void) { char *p = strstr(aus, "sitzung="); keks[0] = 0; if (p) snprintf(keks, sizeof keks, "%.40s", p); }
int main(int argc, char **argv)     /* Argument: Zahl der Zufallsanfragen */
{
    uint8_t h[32];
    static const uint8_t soll[] = {0xc5,0xe4,0x78,0xd5,0x92,0x88,0xc8,0x41,0xaa,0x53,0x0d,0xb6,0x84,0x5c,0x4c,0x8d};
    int i;
    pbkdf2("password", (const uint8_t *)"salt", 4, 4096, h);
    PRUEFE(!memcmp(h, soll, sizeof soll));      /* bekannter Pruefwert */
    einst_laden(&w.e, "gibt/es/nicht");
    w.tun = tun; w.station = &st;
    PRUEFE(post("/api/setzen", "ma_schluessel=abc.GEHEIM-1") == 200 && !strcmp(w.e.ma_schluessel, "abc.GEHEIM-1") && post("/api/setzen", "ma_schluessel=a%22b") == 400);
    PRUEFE(stand() == 200 && !strstr(aus, "GEHEIM") && strstr(aus, "\"ma_zugang\":1"));     /* der Schluessel geht nie hinaus */
    PRUEFE(post("/api/setzen", "zeitzone=New+York") == 200 && post("/api/setzen", "zeitzone=Mond") == 400 && !strcmp(w.e.zeitzone, "New York"));
    PRUEFE(frage("GET /api/zeitzonen HTTP/1.1\r\nHost: radio\r\n\r\n") == 200 && strstr(aus, "[\"Honolulu\",") && strstr(aus, ",\"Auckland\"]"));
    PRUEFE(frage("GET /api/sender HTTP/1.1\r\nHost: radio\r\n\r\n") == 200 && strstr(aus, "{\"laeuft\":0,\"fehler\":\"Access key is missing\",\"liste\":[]}"));
    st.anzahl = SENDER_MAX;
    for (i = 0; i < SENDER_MAX; i++) { memset(st.liste[i].uri, 'x', URI_LAENGE - 1); memset(st.liste[i].name, '"', SENDER_NAME - 1); }
    PRUEFE(frage("GET /api/sender HTTP/1.1\r\nHost: radio\r\n\r\n") == 200 && strstr(aus, "\"}]}"));       /* gekuerzt, aber gueltig */
    for (i = 0; i < TASTEN; i++) { memset(w.e.taste[i], 'x', URI_LAENGE - 1); memset(w.e.taste_name[i], '\'', SENDER_NAME - 1); }
    strcpy(w.modell.titel, "A \"b\" \\ <script>\n");
    PRUEFE(frage("GET / HTTP/1.1\r\nHost: radio\r\n\r\n") == 200 && strstr(aus, "Content-Encoding: gzip") && !memcmp(strstr(aus, "\r\n\r\n") + 4, "\x1f\x8b", 2));
    PRUEFE(stand() == 200 && strstr(aus, "\"titel\":\"A \\\"b\\\" \\\\ <script> \""));
    w.modell.netze_anzahl = WLAN_MAX;
    for (i = 0; i < WLAN_MAX; i++) memset(w.modell.netze[i].ssid, '"', 32);       /* laengster Fall */
    w.stat.anzahl = STAT_MINUTEN; w.stat.naechste = 7; w.stat.aussetzer = 3;
    for (i = 0; i < STAT_MINUTEN; i++) { w.stat.verlauf[i].rssi = -100; w.stat.verlauf[i].aussetzer = 255; w.stat.verlauf[i].puffer_ms = 32767; }
    w.stat.verlauf[7].rssi = -61; w.stat.verlauf[6].puffer_ms = -1;
    memset(w.modell.titel, '"', sizeof w.modell.titel - 1); memset(w.modell.interpret, '"', sizeof w.modell.interpret - 1);
    PRUEFE(stand() == 200 && strstr(aus, "\"}],\"laeuft_s\":") && strstr(aus, "\"aussetzer\":3,") && strstr(aus, "\"verlauf\":[[-61,255,32767],[") && strstr(aus, ",[-100,255,-1]]}"));
    PRUEFE(post("/api/setzen", "bass=3") == 200 && w.e.bass == 3);
    PRUEFE(post("/api/setzen", "name=K%C3%BCche+%26+Bad") == 200 && !strcmp(w.e.name, "Küche & Bad"));
    aufrufe = 0;
    PRUEFE(post("/api/setzen", "bass=99") == 400);
    PRUEFE(post("/api/setzen", "") == 400 && post("/api/setzen", "name=a%0Apasswort=x") == 400 && post("/api/setzen", "bass=1&passwort=") == 400);
    PRUEFE(post("/api/setzen", "name=%4") == 400 && post("/api/setzen", "name=%zz") == 400 && aufrufe == 1);
    /* fremde Seiten */
    aufrufe = 0;
    PRUEFE(frage("GET /api/stand HTTP/1.1\r\nHost: boese.example\r\n\r\n") == 403);
    PRUEFE(frage("GET /api/stand HTTP/1.1\r\nHost: 192.168.1.47.boese.example\r\n\r\n") == 403);
    PRUEFE(frage("GET /api/stand HTTP/1.1\r\n\r\n") == 403);
    PRUEFE(frage("POST /api/setzen HTTP/1.1\r\nHost: 192.168.1.47\r\nContent-Length: 6\r\n\r\nbass=1") == 403);
    PRUEFE(frage("POST /api/setzen HTTP/1.1\r\nHost: 192.168.1.47\r\nX-Snapradio: 1\r\nOrigin: http://boese.example\r\nContent-Length: 6\r\n\r\nbass=1") == 403);
    PRUEFE(aufrufe == 0);
    /* Passwort */
    PRUEFE(post("/api/passwort", "neu=kurz") == 400);
    PRUEFE(post("/api/passwort", "neu=geheim+123") == 200 && strlen(w.e.passwort) == 97 && !strstr(w.e.passwort, "geheim"));
    keks_merken();
    PRUEFE(stand() == 200 && !strstr(aus, w.e.passwort));
    keks[0] = 0; aufrufe = 0;
    PRUEFE(stand() == 401 && !strstr(aus, "bass") && post("/api/setzen", "bass=1") == 401 && post("/api/passwort", "neu=") == 401 && !aufrufe);
    strcpy(w.kopplung, "SP:0GEHEIM");
    PRUEFE(frage("GET /api/sender HTTP/1.1\r\nHost: 192.168.1.47\r\n\r\n") == 401);
    PRUEFE(frage("GET /api/kopplung HTTP/1.1\r\nHost: 192.168.1.47\r\n\r\n") == 401 && !strstr(aus, "GEHEIM"));
    strcpy(keks, "sitzung="); PRUEFE(stand() == 401);
    strcpy(keks, "sitzung=00000000000000000000000000000000"); PRUEFE(stand() == 401);
    PRUEFE(post("/api/anmelden", "passwort=falsch") == 403 && post("/api/anmelden", "passwort=geheim+123") == 429);
    t += 1100000;
    PRUEFE(post("/api/anmelden", "passwort=geheim+123") == 200); keks_merken();
    PRUEFE(stand() == 200 && post("/api/setzen", "bass=-1") == 200 && w.e.bass == -1);
    PRUEFE(post("/api/passwort", "neu=") == 200 && !*w.e.passwort); keks[0] = 0;
    PRUEFE(stand() == 200);
    gesamt_pruefen();
    update_pruefen();
    /* unvollstaendig, zu gross, Zufall */
    PRUEFE(VOLL("GET / HTTP/1.1\r\nHo") == 0);
    PRUEFE(VOLL("POST / HTTP/1.1\r\nContent-Length: 5\r\n\r\nabc") == 0);
    PRUEFE(VOLL("POST / HTTP/1.1\r\nContent-Length: 99999\r\n\r\n") == -1);
    PRUEFE(VOLL("POST / HTTP/1.1\r\nContent-Length: -5\r\n\r\n") == -1);
    for (i = 0; i < (argc > 1 ? atoi(argv[1]) : 200000); i++) {
        static const char *const stuecke[] = {"POST ", "GET ", "/api/setzen", "/api/passwort", " HTTP/1.1", "\r\n", "\r\n\r\n", "Host: 192.168.1.1", "X-Snapradio: 1",
            "Content-Length: 4", "Cookie: sitzung=", "bass=", "%", "%4", "neu=", "&", "=", ":", "\n", "Origin: http://192.168.1.1", "ä", "Host:"};
        char a[1024] = ""; int k = rand() % 16;
        while (k--) strcat(a, stuecke[rand() % (int)(sizeof stuecke / sizeof *stuecke)]);
        if (web_vollstaendig(a, strlen(a)) == 1 && !web_antworten(&w, a, aus, WEB_ANTWORT, t)) { PRUEFE(0); break; }
    }
    puts(fehler ? "FEHLER" : "OK Webserver");
    return fehler;
}
