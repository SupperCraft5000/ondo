/* Aktualisierung ueber den Browser. Pakete baut und signiert src/paket.c auf dem PC, siehe build.ps1. */
#ifndef UPDATE_H
#define UPDATE_H
#include <stddef.h>
#include <stdint.h>

/* Aufbau: Marke 16, Signatur 64, ab hier signiert: Art 4, Laenge 4 (beide little endian), Version 24, Programm */
#define PAKET_MARKE "snapradio-paket"       /* 16 Zeichen mit Nullbyte */
#define PAKET_KOPF 112
#define PAKET_PROGRAMM 1                    /* Art */
#define PAKET_GESAMT 2
#define PAKET_MAX (2 * 1024 * 1024)

/* Gesamtpaket (Art 2). Signiert ist nur der Kopf, er enthaelt die BLAKE2b-Summen der Teile. So laesst sich auch nur
   der Anfang (Kopf + Programm) schicken, wenn die Firmware schon passt.
   Marke 16, Signatur 64, ab hier signiert: Art 4, Laenge Programm 4, Version 24, Firmware 128 (Inhalt der neuen
   /etc/squeezeos.version), Laenge Kernel 4, Laenge Grundsystem 4, Summen 3 x 32; dann Programm, Kernel, Grundsystem */
#define GESAMT_KOPF 344
#define GESAMT_MAX (32 * 1024 * 1024)
struct gesamt { uint32_t programm, kern, wurzel; char version[24], firmware[128]; uint8_t hash[3][32]; };
#define UPDATE_ENDE 42                      /* Rueckgabewert: radio/start.sh startet die neue Fassung */

/* NULL = in Ordnung, sonst der Fehlertext. version bekommt 24 Zeichen. */
const char *paket_pruefen(const uint8_t *d, size_t n, const uint8_t oeffentlich[32], char *version);
const char *gesamt_kopf(const uint8_t d[GESAMT_KOPF], const uint8_t oeffentlich[32], struct gesamt *g);
/* Schreibt das gepruefte Programm in den Ordner. Die bisherige Fassung bleibt als snapradio.alt. */
const char *update_einspielen(const char *ordner, const uint8_t *programm, size_t n);
/* Ordner der festen Installation, NULL wenn das Programm nur probeweise laeuft */
const char *update_ordner(void);
/* Vor jedem gewollten Neustart: rcS.local zaehlt Starts, die keine zwei Minuten durchhalten. Ohne das galten drei
   schnelle Neustarts ueber das Menue als Fehlstarts, und die alte Oberflaeche kam. */
void start_gewollt(void);
#endif
