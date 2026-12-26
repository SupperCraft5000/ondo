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

int wlan_eingabe_ok(const char *ssid, const char *k)
{
    size_t n = strlen(ssid), l = strlen(k);
    if (!n || n > 32 || (l && (l < 8 || l > 63))) return 0;
    for (; *ssid; ssid++) if ((unsigned char)*ssid < 32 || *ssid == 127) return 0;
    for (; *k; k++) if ((unsigned char)*k < 32 || (unsigned char)*k > 126) return 0;
    return 1;
}
