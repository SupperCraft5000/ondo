#include "wlan.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int hex(int c) { return c >= '0' && c <= '9' ? c - '0' : (c | 32) >= 'a' && (c | 32) <= 'f' ? (c | 32) - 'a' + 10 : -1; }

/* wpa_supplicant schreibt Sonderzeichen als \xNN. -1 = leer, zu lang oder Steuerzeichen */
static int ssid_lesen(const char *p, const char *ende, char aus[33])
{
    int i = 0;
    while (p < ende) {
        int c = (unsigned char)*p++;
        if (c == '\\' && p < ende) {
            c = (unsigned char)*p++;
            if (c == 'x') {
                if (ende - p < 2 || hex(p[0]) < 0 || hex(p[1]) < 0) return -1;
                c = hex(p[0]) << 4 | hex(p[1]);
                p += 2;
            } else if (c == 'n' || c == 'r' || c == 't' || c == 'e') return -1;
        }
        if (c < 32 || c == 127 || i == 32) return -1;
        aus[i++] = (char)c;
    }
    aus[i] = 0;
    return i ? 0 : -1;
}

/* Beginn und Ende der Spalte k (Tabulator getrennt) */
static const char *spalte(const char *z, const char *ende, int k, const char **bis)
{
    while (k-- > 0) {
        z = memchr(z, '\t', (size_t)(ende - z));
        if (!z) return NULL;
        z++;
    }
    *bis = memchr(z, '\t', (size_t)(ende - z));
    if (!*bis) *bis = ende;
    return z;
}

static int enthaelt(const char *p, const char *bis, const char *w)
{
    size_t l = strlen(w);
    for (; p + l <= bis; p++) if (!memcmp(p, w, l)) return 1;
    return 0;
}

int wlan_liste(const char *z, struct wlan_netz *n, int max)
{
    int anzahl = 0, db[64], i;
    if (max > 64) max = 64;
    for (z = strchr(z, '\n'); z && *++z; z = strchr(z, '\n')) {
        const char *ende = z + strcspn(z, "\n"), *b, *f, *fb;
        struct wlan_netz x;
        int pegel;
        memset(&x, 0, sizeof x);
        if (!(b = spalte(z, ende, 4, &f)) || ssid_lesen(b, ende, x.ssid) || !(b = spalte(z, ende, 2, &f))) continue;
        pegel = atoi(b);
        if (pegel > 0) pegel -= 256;
        x.staerke = pegel > -55 ? 4 : pegel > -67 ? 3 : pegel > -78 ? 2 : 1;
        b = spalte(z, ende, 3, &fb);
        if (enthaelt(b, fb, "[IBSS]") || enthaelt(b, fb, "WEP")) x.art = WLAN_UNGEEIGNET;
        else if (enthaelt(b, fb, "-PSK")) x.art = WLAN_PASSWORT;
        else x.art = enthaelt(b, fb, "WPA") || enthaelt(b, fb, "RSN") ? WLAN_UNGEEIGNET : WLAN_OFFEN;
        /* mehrere Sender mit demselben Namen: der staerkste zaehlt */
        for (i = 0; i < anzahl && strcmp(n[i].ssid, x.ssid); i++) ;
        if (i < anzahl) {
            if (db[i] >= pegel) continue;
            for (anzahl--; i < anzahl; i++) { n[i] = n[i + 1]; db[i] = db[i + 1]; }
        }
        for (i = anzahl; i > 0 && db[i - 1] < pegel; i--) if (i < max) { n[i] = n[i - 1]; db[i] = db[i - 1]; }
        if (i < max) { n[i] = x; db[i] = pegel; if (anzahl < max) anzahl++; }
    }
    return anzahl;
}

int wlan_feld(const char *s, const char *name, char *b, size_t n)
{
    size_t l = strlen(name);
    for (; s && *s; s = strchr(s, '\n'), s = s ? s + 1 : NULL)
        if (!strncmp(s, name, l) && s[l] == '=') {
            snprintf(b, n, "%.*s", (int)strcspn(s + l + 1, "\n"), s + l + 1);
            return 1;
        }
    *b = 0;
    return 0;
}

int wlan_gespeichert(const char *z, int nur, char ssid[33], int *gesperrt)
{
    ssid[0] = 0;
    *gesperrt = 0;
    for (z = strchr(z, '\n'); z && *++z; z = strchr(z, '\n')) {
        const char *ende = z + strcspn(z, "\n"), *bis, *b = spalte(z, ende, 1, &bis);
        if (!b || (nur >= 0 && atoi(z) != nur)) continue;
        if (ssid_lesen(b, bis, ssid)) continue;
        *gesperrt = enthaelt(bis, ende, "[TEMP-DISABLED]");
        return atoi(z);
    }
    return -1;
}

int dhcp_name(const char *mac, char b[16])
{
    char h[13];
    int n = 0;
    for (; *mac && n < 12; mac++) if (hex(*mac) >= 0) h[n++] = (char)(*mac >= 'A' && *mac <= 'F' ? *mac | 32 : *mac);
    h[n] = 0;
    *b = 0;
    if (n < 12) return 0;
    snprintf(b, 16, "ondo-%s", h + 6);
    return 1;
}

int netz_datei(const char *z, const char *name, char *b, size_t n)
{
    static const char kopf[] = "iface eth0 inet dhcp";
    size_t l = 0;
    int drin = 0, gefunden = 0, neu = 0;
    if (!*name || strlen(z) + strlen(name) + 16 > n) return 0;
    while (*z) {
        const char *ende = z + strcspn(z, "\n"), *w = z + strspn(z, " \t");
        size_t k = (size_t)(ende - z);
        if (w == z && k) drin = 0;              /* neuer Abschnitt beginnt am Zeilenanfang */
        if (drin && !strncmp(w, "hostname", 8) && (w[8] == ' ' || w[8] == '\t')) {
            /* Zwei hostname-Zeilen nimmt ifup nicht an: die alte faellt weg */
            const char *v = w + 8 + strspn(w + 8, " \t");
            if ((size_t)(ende - v) == strlen(name) && !memcmp(v, name, strlen(name)) && !neu) return 0;
            z = *ende ? ende + 1 : ende;
            continue;
        }
        memcpy(b + l, z, k);
        l += k;
        b[l++] = '\n';
        if (!gefunden && k == sizeof kopf - 1 && !memcmp(z, kopf, k)) {
            gefunden = drin = 1;
            l += (size_t)sprintf(b + l, "\thostname %s\n", name);
        }
        z = *ende ? ende + 1 : ende;
    }
    b[l] = 0;
    return gefunden;
}

int wlan_datei_ok(const char *a, size_t n)
{
    return !memchr(a, 0, n) && enthaelt(a, a + n, "ctrl_interface=");
}

int wlan_eingabe_ok(const char *ssid, const char *k)
{
    size_t n = strlen(ssid), l = strlen(k);
    if (!n || n > 32 || (l && (l < 8 || l > 63))) return 0;
    for (; *ssid; ssid++) if ((unsigned char)*ssid < 32 || *ssid == 127) return 0;
    for (; *k; k++) if ((unsigned char)*k < 32 || (unsigned char)*k > 126) return 0;
    return 1;
}

uint32_t wlan_router(const char *z)
{
    for (z = strchr(z, '\n'); z && *++z; z = strchr(z, '\n')) {
        unsigned ziel, router, art;
        if (sscanf(z, "eth1 %x %x %x", &ziel, &router, &art) == 3 && !ziel && router && (art & 3) == 3) return router;
    }
    return 0;
}

int wlan_nachbar(const char *z, uint32_t ip)
{
    uint8_t s[4];
    memcpy(s, &ip, 4);
    for (z = strchr(z, '\n'); z && *++z; z = strchr(z, '\n')) {
        unsigned a, b, c, d, art;
        char geraet[16];
        if (sscanf(z, "%u.%u.%u.%u %*x %x %*s %*s %15s", &a, &b, &c, &d, &art, geraet) == 6 &&
            a == s[0] && b == s[1] && c == s[2] && d == s[3] && !strcmp(geraet, "eth1")) return (art & 2) != 0;
    }
    return 0;
}

int wlan_wachen(struct wlan_waechter *w, int gut, int64_t t)
{
    int64_t geduld = 60;            /* Anmelden und Adresse holen dauern bis zu 35 s */
    if (gut || !w->seit) { w->seit = t; w->stufe = 0; return WLAN_NICHTS; }
    if (w->stufe > 1) geduld = w->stufe > 4 ? 1800 : 300 << (w->stufe - 2);     /* Router aus: immer seltener */
    if (t - w->seit < geduld * 1000000) return WLAN_NICHTS;
    w->seit = t;
    return w->stufe++ ? WLAN_TREIBER_NEU : WLAN_NEU_ANMELDEN;
}

void wlan_kernel(struct wlan_verlust *v, const char *z)
{
    static const char gekuerzt[] = " AR6000 Truncated Management frame", geladen[] = " AR6000 Driver Rev";
    const char *p, *ende, *neu = z;
    size_t l = strlen(v->marke);
    /* Hinter der letzten schon gelesenen Zeile weiter. Fehlt sie, ist das Protokoll uebergelaufen und alles darin neu */
    if (l) for (p = z; (p = strstr(p, v->marke)); p += l) neu = p + l;
    if (neu != z) { neu = strchr(neu, '\n'); if (!neu++) return; }
    for (z = neu; (ende = strchr(z, '\n')); z = ende + 1) {
        if (*z == '<' && (p = memchr(z, '>', (size_t)(ende - z)))) z = p + 1;
        if (*z != '[' || !(p = memchr(z, ']', (size_t)(ende - z))) || (size_t)(p + 1 - z) >= sizeof v->marke) continue;
        l = (size_t)(p + 1 - z);
        memcpy(v->marke, z, l);
        v->marke[l] = 0;
        if (!strncmp(p + 1, geladen, sizeof geladen - 1)) v->n = 0;
        else if (!strncmp(p + 1, gekuerzt, sizeof gekuerzt - 1)) v->n++;
    }
}

int wlan_verbraucht(struct wlan_verlust *v, int verbunden, int spielt, int64_t t)
{
    int64_t abstand;
    int folge = v->folge > 4 ? 4 : v->folge;
    if (!v->musik) { v->musik = v->netz = t; v->beim_verbinden = v->n; }
    if (spielt) v->musik = t;
    if (!verbunden) v->beim_verbinden = -1;
    else {
        v->netz = t;
        if (v->beim_verbinden < 0) v->seit = t;
        /* Das Protokoll wird nur alle paar Sekunden gelesen: was gleich nach dem Verbinden auftaucht, stammt noch von der Suche */
        if (v->beim_verbinden < 0 || v->beim_verbinden > v->n || t - v->seit < 5 * 1000000LL) v->beim_verbinden = v->n;
        if (v->n < VERLUST_PAUSE && t - v->geladen > 1800 * 1000000LL) v->folge = 0;
    }
    if (v->n < VERLUST_PAUSE) return 0;
    if (!verbunden) {
        if (t - v->netz < (v->n < VERLUST_ENDE ? 30 : 10) * 1000000LL) return 0;    /* das Verbinden selbst braucht schon einige */
        abstand = folge > 2 ? 240 : 60 << folge;
    } else {
        /* Verbunden sucht das Radio kaum noch. Neu laden und verbinden kostet gleich wieder so viele: nur, wenn es mehr werden */
        if (v->n == v->beim_verbinden || (v->n < VERLUST_ENDE && t - v->musik < 30 * 1000000LL)) return 0;
        abstand = 600 << folge;
    }
    /* Kommen nach jedem Laden gleich wieder so viele zusammen, hilft es nicht: immer seltener */
    if (v->folge && t - v->geladen < abstand * 1000000) return 0;
    v->folge++;
    v->geladen = t;
    v->n = 0;
    return 1;
}

int wlan_entsperren(struct wlan_sperre *s, int gesperrt, int verbunden, int64_t t)
{
    if (verbunden) { s->seit = 0; s->folge = 0; }
    if (!gesperrt) { s->seit = 0; return 0; }
    if (!s->seit) s->seit = t;
    if (t - s->seit < (s->folge > 4 ? 300 : 15 << s->folge) * 1000000LL) return 0;
    s->seit = t;
    s->folge++;
    return 1;
}