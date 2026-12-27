#ifndef CHIP_H
#define CHIP_H
/* Neuere Firmware (2.2.1.91) fuer den WLAN-Chip AR6002 in ordner ablegen und das Ladeskript des Radios darauf einstellen.
   Nur wenn dort genau der bekannte Treiber und das bekannte Skript liegen. Gilt ab dem naechsten Laden des Treibers.
   Gibt es die Datei aus, wird die neue Firmware entfernt; das Skript nimmt dann wieder die alte.
   1 = geaendert, 0 = nichts zu tun, -1 = passt nicht zu diesem Radio oder Fehler */
int chip_firmware(const char *ordner, const char *aus);
#endif
