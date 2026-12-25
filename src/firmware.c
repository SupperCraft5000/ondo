#include "firmware.h"
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <unistd.h>

#define HAKEN "/etc/init.d/rcS.local"
#define UBI "/sys/class/ubi/ubi0_%d/"
static const uint8_t start_sh[] = {
#embed "../radio/start.sh"
};
static const uint8_t rcs_local[] = {
#embed "../radio/rcS.local"
};
static const char *const neu[] = {"kernel_upg", "cramfs_upg"};
static FILE *rohr;
static int lesend = -1;

static int datei(const char *pfad, char *b, size_t n)
{
    int f = open(pfad, O_RDONLY);
    ssize_t r = f < 0 ? -1 : read(f, b, n - 1);
    if (f >= 0) close(f);
    b[r > 0 ? r : 0] = 0;
    return r > 0 ? 0 : -1;
}

void firmware_version(char *b, size_t n)
{
    datei("/etc/squeezeos.version", b, n);
    b[strcspn(b, "\r\n")] = 0;
}

static int nummer(const char *name)
{
    char p[64], b[64];
    int i;
    for (i = 0; i < 32; i++) {
        snprintf(p, sizeof p, UBI "name", i);
        if (datei(p, b, sizeof b)) continue;
        b[strcspn(b, "\r\n")] = 0;
        if (!strcmp(b, name)) return i;
    }
    return -1;
}

static int befehl(const char *b)
{
    int r = system(b);
    fprintf(stderr, "Firmware: %s -> %d\n", b, r);
    return r;
}

static void loeschen(const char *name)
{
    char b[96];
    if (nummer(name) < 0) return;
    snprintf(b, sizeof b, "/usr/sbin/ubirmvol /dev/ubi0 -N %s", name);
    befehl(b);
}

/* Geraetedatei des Bereichs. udev legt sie an, aber nicht immer (steht so auch im Updater von Logitech). */
static int geraetedatei(const char *name, char *p, size_t n)
{
    char q[64], b[32];
    unsigned haupt, neben;
    struct stat s;
    int i = nummer(name), v;
    snprintf(q, sizeof q, UBI "dev", i);
    if (i < 0 || datei(q, b, sizeof b) || sscanf(b, "%u:%u", &haupt, &neben) != 2) return -1;
    snprintf(p, n, "/dev/ubi0_%d", i);
    for (v = 0; v < 20; v++) {
        if (!stat(p, &s) && S_ISCHR(s.st_mode) && major(s.st_rdev) == haupt && minor(s.st_rdev) == neben) return 0;
        usleep(100000);
    }
    snprintf(p, n, "/tmp/ondo_ubi_%d", i);
    unlink(p);
    return mknod(p, S_IFCHR | 0600, makedev(haupt, neben));
}

static int passendes_radio(void)
{
    char b[2048], *p;
    int r;
    if (datei("/proc/cpuinfo", b, sizeof b) || !strstr(b, "Baby Board")) return 0;
    for (p = b; (p = strstr(p, "Revision")); p++)
        if ((p == b || p[-1] == '\n') && sscanf(p, "Revision : %d", &r) == 1) return r >= 1 && r <= 9;
    return 0;
}

static int sicherung_laeuft(void)
{
    char b[512];
    return !datei("/proc/cmdline", b, sizeof b) && strstr(b, "cramfs_bak");
}

static const char *anlegen(void *arg, int teil, uint32_t n)
{
    char b[128], p[64];
    (void)arg;
    if (teil == TEIL_KERN) {
        if (!passendes_radio()) return "This firmware is not for this radio";
        loeschen(neu[0]);
        loeschen(neu[1]);
    }
    snprintf(b, sizeof b, "/usr/sbin/ubimkvol /dev/ubi0 -N %s -s %u", neu[teil], n);
    if (befehl(b) || geraetedatei(neu[teil], p, sizeof p)) return "There is no room in the flash for the new firmware";
    snprintf(b, sizeof b, "/usr/sbin/ubiupdatevol %s -s %u -", p, n);
    fprintf(stderr, "Firmware: %s\n", b);
    return (rohr = popen(b, "w")) ? NULL : "The flash could not be written";
}

static int schreiben(void *arg, const uint8_t *d, size_t n) { (void)arg; return fwrite(d, 1, n, rohr) != n; }

static int schliessen(void *arg)
{
    int r = pclose(rohr);
    (void)arg;
    rohr = NULL;
    if (r) fprintf(stderr, "Firmware: ubiupdatevol returned %d\n", r);
    return r;
}

static int lesen(void *arg, int teil, uint32_t ab, uint8_t *d, size_t n)
{
    char p[64];
    (void)arg;
    if (!ab) {
        if (lesend >= 0) close(lesend);
        lesend = geraetedatei(neu[teil], p, sizeof p) ? -1 : open(p, O_RDONLY);
    }
    while (n && lesend >= 0) {
        ssize_t r = read(lesend, d, n);
        if (r <= 0) return -1;
        d += r;
        n -= (size_t)r;
    }
    return lesend < 0 ? -1 : 0;
}

static void zu(void)
{
    if (rohr) { pclose(rohr); rohr = NULL; }
    if (lesend >= 0) { close(lesend); lesend = -1; }
}

static int ablegen(const char *pfad, const void *d, size_t n, int rechte)
{
    char t[128];
    FILE *f;
    int r = -1;
    snprintf(t, sizeof t, "%s.neu", pfad);
    if (!(f = fopen(t, "wb"))) return -1;
    if (fwrite(d, 1, n, f) == n && !fflush(f) && !fsync(fileno(f))) r = 0;
    if (fclose(f)) r = -1;
    if (!r) r = chmod(t, (mode_t)rechte) || rename(t, pfad);
    if (r) unlink(t);
    return r;
}

static const char *einspielen(void *arg, const uint8_t *programm, size_t n, const char *firmware)
{
    char p[112];
    const char *f = update_einspielen(update_ordner(), programm, n);
    (void)arg;
    if (f || !firmware) return f;
    /* rcS.local uebernimmt sie beim ersten Start des neuen Systems; bis dahin gilt weiter das alte */
    snprintf(p, sizeof p, "%s/system.neu", update_ordner());
    return ablegen(p, firmware, strlen(firmware), 0644) ? "No space left on the radio" : NULL;
}

static const char *umschalten(void *arg)
{
    int r;
    (void)arg;
    zu();
    sync();
    /* Bis zum Umbenennen startet immer das bisherige System. Umbenannt wird alles in einem Schritt. */
    if (sicherung_laeuft()) {
        loeschen("kernel");
        loeschen("cramfs");
        r = befehl("/usr/sbin/ubirename /dev/ubi0 kernel_upg kernel cramfs_upg cramfs");
    } else {
        loeschen("kernel_bak");
        loeschen("cramfs_bak");
        r = befehl("/usr/sbin/ubirename /dev/ubi0 kernel kernel_bak kernel_upg kernel cramfs cramfs_bak cramfs_upg cramfs");
    }
    if (r || nummer("kernel") < 0 || nummer("cramfs") < 0 || nummer("cramfs_upg") >= 0) return "Switching failed, the current system stays";
    sync();
    return NULL;
}

static void verwerfen(void *arg)
{
    (void)arg;
    zu();
    loeschen(neu[0]);
    loeschen(neu[1]);
}

const struct flash firmware_flash = {anlegen, schreiben, schliessen, lesen, einspielen, umschalten, verwerfen};

static void erneuern(const char *pfad, const uint8_t *d, size_t n)
{
    char *b = malloc(n + 2);
    FILE *f = fopen(pfad, "rb");
    size_t l = b && f ? fread(b, 1, n + 1, f) : 0;
    if (f) fclose(f);
    /* Nur ersetzen, was da ist und von uns stammt */
    if (l) b[l] = 0;
    if (l && (l != n || memcmp(b, d, n)) && strstr(b, "snapradio"))
        fprintf(stderr, "%s %s\n", pfad, ablegen(pfad, d, n, 0755) ? "not updated" : "updated");
    free(b);
}

void skripte_erneuern(const char *ordner)
{
    char p[112];
    snprintf(p, sizeof p, "%s/start.sh", ordner);
    erneuern(p, start_sh, sizeof start_sh);
    if (!strcmp(ordner, "/etc/snapradio")) erneuern(HAKEN, rcs_local, sizeof rcs_local);
}
