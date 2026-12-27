/* Displayhelligkeit nach dem Umgebungslicht */
#ifndef LICHT_H
#define LICHT_H
/* Nummer der Bauart aus /proc/cpuinfo; 99 = unbekannt */
int radio_bauart(void);
/* Wert des Lichtsensors in 0 (dunkel) bis 100 (hell). Er misst eine Zeit: je dunkler, desto groesser. Kein Wert (< 0) gilt als hell */
int licht_umgebung(int wert, int bauart);
/* Wert fuer die Beleuchtung (0..255) aus der eingestellten Stufe 0..10. Stufe 0 und 1 haengen nicht vom Umgebungslicht ab */
int licht_ziel(int stufe, int umgebung);
/* Sanfter Uebergang, etwa zehnmal je Sekunde aufrufen */
struct licht { int mittel, ist, stufe, laeuft; };     /* mit {-1, -1, -1, 0} beginnen */
void licht_messwert(struct licht *l, int umgebung);     /* einmal je Sekunde */
int licht_takt(struct licht *l, int stufe, int automatik);      /* liefert den neuen Wert fuer die Beleuchtung */
#endif
