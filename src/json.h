/* Lesezugriff auf JSON im Speicher (nullterminiert), ohne Kopien. NULL = nicht vorhanden. */
#ifndef JSON_H
#define JSON_H
#include <stddef.h>
#include <stdint.h>
const char *json_feld(const char *objekt, const char *name);
/* Elemente eines Feldes: erst json_erstes(feld), dann json_naechstes(element) */
const char *json_erstes(const char *feld);
const char *json_naechstes(const char *element);
/* Zeichenkette nach UTF-8; 1 = ok */
int json_text(const char *wert, char *aus, size_t n);
/* Ganze Zahl; 1 = ok */
int json_zahl(const char *wert, int64_t *aus);
/* Enthaelt das Feld diesen Text? */
int json_enthaelt(const char *feld, const char *text);
int json_gleich(const char *wert, const char *text);
#endif
