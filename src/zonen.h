/* Zeitzonen zur Auswahl. Das Radio hat keine Zeitzonen-Datenbank, deshalb stehen die Regeln hier. */
#ifndef ZONEN_H
#define ZONEN_H
#define ZONEN 32
struct zone { const char *name, *regel; };      /* Name: so gespeichert und angezeigt; Regel: Inhalt von TZ */
extern const struct zone zonen[ZONEN];
/* Nummer in der Liste oder -1 */
int zone_nummer(const char *name);
/* Fuer das ganze Programm einstellen; unbekannte Namen gelten als "Berlin" */
void zone_setzen(const char *name);
#endif
