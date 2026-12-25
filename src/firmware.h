/* Firmware des Radios: schreibt Kernel und Grundsystem neben das laufende System und schaltet um */
#ifndef FIRMWARE_H
#define FIRMWARE_H
#include "empfang.h"
extern const struct flash firmware_flash;
/* erste Zeile von /etc/squeezeos.version, z. B. "9.0.1 r17084" */
void firmware_version(char *b, size_t n);
/* Bringt start.sh und rcS.local der festen Installation auf den Stand dieses Programms */
void skripte_erneuern(const char *ordner);
#endif
