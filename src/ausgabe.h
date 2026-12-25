#ifndef AUSGABE_H
#define AUSGABE_H
/* Thread-Funktion, Argument struct player *. Endet, wenn player->beendet gesetzt ist. */
void *ausgabe_thread(void *player);
#endif
