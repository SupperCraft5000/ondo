/* Antworten von wpa_supplicant auswerten */
#include "../../src/wlan.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int fehler;
#define PRUEFE(x) do { if (!(x)) { printf("FEHLER Zeile %d: %s\n", __LINE__, #x); fehler = 1; } } while (0)
#define Z(b, p, f, s) b "\t2412\t" p "\t" f "\t" s "\n"
int main(void)
{
    static const char scan[] = "bssid / frequency / signal level / flags / ssid\n"
        Z("a", "-80", "[WPA2-PSK-CCMP][ESS]", "Heim") Z("b", "-50", "[WPA2-PSK-CCMP][WPS][ESS]", "K\\xc3\\xbcche \\\"1\\\"")
        Z("c", "-60", "[WPA2-PSK-CCMP][ESS]", "Heim") Z("d", "-70", "[ESS]", "Gast") Z("e", "-40", "[WPA2-EAP-CCMP][ESS]", "Firma")
        Z("f", "-45", "[WEP][ESS]", "Alt") Z("g", "-30", "[WPA2-PSK-CCMP][ESS]", "") Z("h", "-30", "[ESS]", "\\x00\\x00") Z("i", "190", "[WPA2-SAE-CCMP][ESS]", "Drei")
        "kaputt\n" Z("j", "-90", "[ESS]", "123456789012345678901234567890123");
    struct wlan_netz n[WLAN_MAX];
    char ssid[33], b[600], f[32];
    int i, k = wlan_liste(scan, n, WLAN_MAX), g;
    PRUEFE(k == 6);
    PRUEFE(!strcmp(n[0].ssid, "Firma") && n[0].art == WLAN_UNGEEIGNET && !strcmp(n[1].ssid, "Alt") && n[1].art == WLAN_UNGEEIGNET);
    PRUEFE(!strcmp(n[2].ssid, "Küche \"1\"") && n[2].staerke == 4 && n[2].art == WLAN_PASSWORT);
    PRUEFE(!strcmp(n[3].ssid, "Heim") && n[3].staerke == 3 && !strcmp(n[4].ssid, "Drei") && n[4].art == WLAN_UNGEEIGNET);
    PRUEFE(!strcmp(n[5].ssid, "Gast") && n[5].art == WLAN_OFFEN);
    PRUEFE(wlan_liste(scan, n, 2) == 2 && !strcmp(n[1].ssid, "Alt"));
    PRUEFE(wlan_liste("", n, 4) == 0 && wlan_liste("FAIL\n", n, 4) == 0);
    PRUEFE(wlan_feld("bssid=x\nssid=Heim=1\nwpa_state=COMPLETED\n", "ssid", f, sizeof f) && !strcmp(f, "Heim=1"));
    PRUEFE(!wlan_feld("bssid=x\n", "ssid", f, sizeof f) && !*f);
    PRUEFE(wlan_gespeichert("network id / ssid / bssid / flags\n3\tHeim\tany\t[TEMP-DISABLED]\n", -1, ssid, &g) == 3 && g && !strcmp(ssid, "Heim"));
    PRUEFE(wlan_gespeichert("network id / ssid / bssid / flags\n0\tHeim\tany\t[DISABLED]\n", -1, ssid, &g) == 0 && !g);
    PRUEFE(wlan_gespeichert("network id / ssid / bssid / flags\n", -1, ssid, &g) == -1 && !*ssid);
    PRUEFE(wlan_gespeichert("network id / ssid / bssid / flags\n0\tHeim\tany\t[DISABLED]\n4\tNeu\tany\t[CURRENT]\n", 4, ssid, &g) == 4 && !strcmp(ssid, "Neu"));
    PRUEFE(wlan_gespeichert("network id / ssid / bssid / flags\n0\tHeim\tany\t[DISABLED]\n", 4, ssid, &g) == -1 && !*ssid);
    PRUEFE(wlan_eingabe_ok("Heim", "12345678") && wlan_eingabe_ok("Heim", "") && !wlan_eingabe_ok("Heim", "1234567") && !wlan_eingabe_ok("", "12345678"));
    PRUEFE(!wlan_eingabe_ok("Heim", "1234567ü") && !wlan_eingabe_ok("Hei\nm", ""));
    {
        /* Netzwerkdatei der Firmware 9.0.2 */
        static const char kopf[] = "auto lo\niface lo inet loopback\nauto eth0\niface eth0 inet dhcp\n", rest[] = "\tscript /etc/network/udhcpc_action\nmapping eth1\n\tscript /etc/network/if_mapping\niface Heim inet dhcp\n\thostname bleibt\n";
        char alt[600], neu[600], soll[600], name[16];
        PRUEFE(dhcp_name("00:04:20:AB:cd:01", name) && !strcmp(name, "ondo-abcd01"));
        snprintf(alt, sizeof alt, "%s%s", kopf, rest);
        snprintf(soll, sizeof soll, "%s\thostname ondo-abcd01\n%s", kopf, rest);
        PRUEFE(netz_datei(alt, name, neu, sizeof neu) == 1 && !strcmp(neu, soll));
        PRUEFE(!netz_datei(soll, name, neu, sizeof neu));
        snprintf(alt, sizeof alt, "%s\thostname altername\n%s", kopf, rest);
        PRUEFE(netz_datei(alt, name, neu, sizeof neu) == 1 && !strcmp(neu, soll));
        PRUEFE(!netz_datei("iface eth0 inet static\n\taddress 1.2.3.4\n", name, neu, sizeof neu));
        PRUEFE(!netz_datei(alt, name, neu, 100) && !netz_datei(alt, "", neu, sizeof neu));
        PRUEFE(!dhcp_name("", name) && !*name);
    }
    {
        static const char gut[] = "ctrl_interface=/var/run/wpa_supplicant\nupdate_config=1\n", nullen[165] = {0};
        PRUEFE(wlan_datei_ok(gut, sizeof gut - 1) && !wlan_datei_ok(gut, sizeof gut));
        PRUEFE(!wlan_datei_ok(nullen, sizeof nullen) && !wlan_datei_ok("", 0) && !wlan_datei_ok("network={\n", 10));
    }
    {
        static const char route[] = "Iface\tDestination\tGateway \tFlags\tRefCnt\tUse\tMetric\tMask\t\tMTU\tWindow\tIRTT\n"
            "eth0\t00000000\t0201A8C0\t0003\t0\t0\t0\t00000000\t0\t0\t0\neth1\t0001A8C0\t00000000\t0001\t0\t0\t0\t00FFFFFF\t0\t0\t0\neth1\t00000000\t0101A8C0\t0003\t0\t0\t0\t00000000\t0\t0\t0\n";
        static const char arp[] = "IP address       HW type     Flags       HW address            Mask     Device\n"
            "192.168.1.1      0x1         0x2         00:11:22:33:44:55     *        eth0\n192.168.1.1      0x1         0x%d         00:11:22:33:44:55     *        eth1\n";
        struct wlan_waechter w = {0, 0};
        int64_t t = 1000000, letzte = 0;
        uint32_t r = wlan_router(route);
        int was, anmelden = 0, treiber = 0;
        PRUEFE(r == 0x0101A8C0 && !wlan_router("Iface\n") && !wlan_router(""));
        snprintf(b, sizeof b, arp, 2); PRUEFE(wlan_nachbar(b, r) && !wlan_nachbar(b, r + 1));
        snprintf(b, sizeof b, arp, 0); PRUEFE(!wlan_nachbar(b, r) && !wlan_nachbar("", r));
        for (i = 0; i < 1000; i++, t += 500000) PRUEFE(!wlan_wachen(&w, i % 100 < 40, t));     /* kurze Ausfaelle: nichts tun */
        wlan_wachen(&w, 1, t); letzte = t;
        for (i = 0; i < 2 * 3600 * 2; i++) {                    /* zwei Stunden taub */
            t += 500000;
            if (!(was = wlan_wachen(&w, 0, t))) continue;
            if (was == WLAN_NEU_ANMELDEN) { anmelden++; PRUEFE(!treiber && t - letzte == 60000000); }
            else if (++treiber == 1) PRUEFE(anmelden == 1 && t - letzte == 60000000);
            else PRUEFE(t - letzte >= 300000000);
            letzte = t;
        }
        PRUEFE(anmelden == 1 && treiber >= 4 && treiber < 8);
        PRUEFE(!wlan_wachen(&w, 1, t) && !w.stufe);             /* geht wieder: von vorn */
    }
    {
        /* Zeilen aus dem Kernelprotokoll zaehlen */
        #define KURZ(z) "[" z "] AR6000 Truncated Management frame ? Type=Probe response BSSID=00:11:22:33:44:55 SSID=\"Nachbar\" Length=504\n"
        #define NEU(z) "[" z "] AR6000 Driver Rev = 0x22010053(2.2.1.83), ROM Rev = 0x20000188(2.0.0.392)\n"
        struct wlan_verlust v = {0};
        wlan_kernel(&v, ""); PRUEFE(v.n == 0);
        wlan_kernel(&v, "ende einer Zeile\n" KURZ("    3.000001") NEU("   14.913891") KURZ("   76.996671") KURZ("   77.011779")); PRUEFE(v.n == 2);
        wlan_kernel(&v, NEU("   14.913891") KURZ("   76.996671") KURZ("   77.011779")); PRUEFE(v.n == 2);      /* nichts Neues */
        wlan_kernel(&v, KURZ("   77.011779") "<4>" KURZ("  101.574245") "[  102.000000] AR6000 disc"); PRUEFE(v.n == 3);     /* letzte Zeile unfertig */
        wlan_kernel(&v, KURZ("  101.574245") "[  102.000000] AR6000 disconnected\n" "[  103.000000] SSID=\"x\" AR6000 Truncated Management frame\n"); PRUEFE(v.n == 3);
        wlan_kernel(&v, KURZ("  200.000000") KURZ("  201.000000")); PRUEFE(v.n == 5);            /* uebergelaufen: alles neu */
        wlan_kernel(&v, KURZ("  201.000000") NEU("  233.306495")); PRUEFE(v.n == 0);            /* Treiber neu geladen */
        wlan_kernel(&v, "AR6000 Truncated Management frame ohne Zeit\n"); PRUEFE(v.n == 0);
    }
    {
        #define S 1000000LL
        struct wlan_verlust v = {0};
        int64_t t = 5 * S, letzte = 0;
        int geladen = 0;
        v.n = 7;
        for (i = 0; i < 100; i++) PRUEFE(!wlan_verbraucht(&v, 1, 0, t += S));                   /* normal nach dem Start */
        v.n = 9;
        for (i = 0; i < 29; i++) PRUEFE(!wlan_verbraucht(&v, 0, 1, t += S));                    /* kurz weg */
        PRUEFE(wlan_verbraucht(&v, 0, 0, t += S) && v.n == 0);                                    /* laenger weg: sofort */
        PRUEFE(!wlan_verbraucht(&v, 1, 0, t += S));
        memset(&v, 0, sizeof v); v.n = 13;
        for (i = 0; i < 10; i++) PRUEFE(!wlan_verbraucht(&v, 0, 0, t += S));
        PRUEFE(wlan_verbraucht(&v, 0, 0, t += S));                                               /* schon viele: frueher */
        /* Router mit langen Antworten nebenan: neun beim Verbinden, eine wird erst danach gezaehlt. Nie neu laden */
        memset(&v, 0, sizeof v); v.n = 9;
        for (i = 0; i < 17; i++) PRUEFE(!wlan_verbraucht(&v, 0, 0, t += S));
        for (i = 0; i < 24 * 3600; i++) { if (i == 2) v.n = 10; if (wlan_verbraucht(&v, 1, i % 7200 < 3600, t += S)) { PRUEFE(0); break; } }
        memset(&v, 0, sizeof v); v.n = 7;
        for (i = 0; i < 9; i++) PRUEFE(!wlan_verbraucht(&v, 1, 1, t += S));
        v.n = 9;
        for (i = 0; i < 7200; i++) PRUEFE(!wlan_verbraucht(&v, 1, 1, t += S));                  /* Musik: warten */
        for (i = 0; i < 29; i++) PRUEFE(!wlan_verbraucht(&v, 1, 0, t += S));
        PRUEFE(wlan_verbraucht(&v, 1, 0, t += S));                                               /* Pause */
        memset(&v, 0, sizeof v); v.n = 14;
        for (i = 0; i < 7200; i++) PRUEFE(!wlan_verbraucht(&v, 1, 1, t += S));                  /* schon beim Verbinden so viele, und es geht */
        v.n = 15; PRUEFE(wlan_verbraucht(&v, 1, 1, t += S));                                     /* es werden mehr */
        /* Laden hilft nicht: hoechstens jede Minute, spaeter alle vier */
        memset(&v, 0, sizeof v);
        for (i = 0; i < 4 * 3600; i++) {
            v.n = 20;
            if (!wlan_verbraucht(&v, 0, 0, t += S)) continue;
            PRUEFE(!geladen || t - letzte >= (geladen > 2 ? 240 : 60) * S);
            geladen++; letzte = t;
        }
        PRUEFE(geladen >= 55 && geladen <= 64);
        memset(&v, 0, sizeof v); geladen = 0;
        for (i = 0; i < 24 * 3600; i++) { v.n = i % 60 < 20 ? 19 : 20; geladen += wlan_verbraucht(&v, 1, 0, t += S); }      /* ebenso mit Verbindung */
        PRUEFE(geladen >= 5 && geladen <= 14);
        v.n = 0; for (i = 0; i < 4 * 3600; i++) wlan_verbraucht(&v, 1, 0, t += S);
        PRUEFE(v.folge == 0);
    }
    {
        struct wlan_sperre s = {0, 0};
        int64_t t = S;
        for (i = 0, g = 0; i < 3600; i++) g += wlan_entsperren(&s, 1, 0, t += S);
        PRUEFE(g >= 12 && g <= 17);                                         /* falsches Passwort: am Ende alle fuenf Minuten */
        wlan_entsperren(&s, 0, 1, t); PRUEFE(!s.folge);
        for (i = 0; i < 15; i++) PRUEFE(!wlan_entsperren(&s, 1, 0, t += S));
        PRUEFE(wlan_entsperren(&s, 1, 0, t += S));
    }
    srand(1);
    for (i = 0; i < 300000; i++) {          /* verfaelschte Antworten */
        int l = rand() % (int)sizeof scan, m;
        memcpy(b, scan, sizeof scan); b[l] = 0;
        for (m = rand() % 6; m > 0; m--) if (l) b[rand() % l] = "\t\n\\x-"[rand() % 5];
        k = wlan_liste(b, n, 1 + rand() % WLAN_MAX);
        if (k < 0 || k > WLAN_MAX) { PRUEFE(0); break; }
        wlan_gespeichert(b, -1, ssid, &g);
    }
    puts(fehler ? "FEHLER" : "OK WLAN");
    return fehler;
}
