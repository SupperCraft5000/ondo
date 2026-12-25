/* libasound wird zur Laufzeit vom Radio geladen, daher eigene Deklarationen. */
#ifndef ALSA_H
#define ALSA_H
#include <dlfcn.h>

typedef long sframes;
typedef unsigned long uframes;

enum { PLAYBACK = 0, S16_LE = 2, RW_INTERLEAVED = 3 };
enum { T_BOOL = 1, T_INT = 2, T_ENUM = 3 };

#define ALSA(X) \
 X(const char *, snd_strerror, (int)) \
 X(const char *, snd_asoundlib_version, (void)) \
 X(int, snd_pcm_open, (void **, const char *, int, int)) \
 X(int, snd_pcm_close, (void *)) \
 X(int, snd_pcm_set_params, (void *, int, int, unsigned, unsigned, int, unsigned)) \
 X(int, snd_pcm_get_params, (void *, uframes *, uframes *)) \
 X(sframes, snd_pcm_writei, (void *, const void *, uframes)) \
 X(int, snd_pcm_recover, (void *, int, int)) \
 X(int, snd_pcm_delay, (void *, sframes *)) \
 X(int, snd_pcm_drain, (void *)) \
 X(int, snd_ctl_open, (void **, const char *, int)) \
 X(int, snd_ctl_close, (void *)) \
 X(int, snd_ctl_elem_list_malloc, (void **)) \
 X(int, snd_ctl_elem_list_alloc_space, (void *, unsigned)) \
 X(int, snd_ctl_elem_list, (void *, void *)) \
 X(unsigned, snd_ctl_elem_list_get_count, (const void *)) \
 X(unsigned, snd_ctl_elem_list_get_used, (const void *)) \
 X(void, snd_ctl_elem_list_get_id, (const void *, unsigned, void *)) \
 X(void, snd_ctl_elem_list_free_space, (void *)) \
 X(void, snd_ctl_elem_list_free, (void *)) \
 X(int, snd_ctl_elem_id_malloc, (void **)) \
 X(void, snd_ctl_elem_id_free, (void *)) \
 X(const char *, snd_ctl_elem_id_get_name, (const void *)) \
 X(int, snd_ctl_elem_info_malloc, (void **)) \
 X(void, snd_ctl_elem_info_free, (void *)) \
 X(void, snd_ctl_elem_info_set_id, (void *, const void *)) \
 X(int, snd_ctl_elem_info, (void *, void *)) \
 X(int, snd_ctl_elem_info_get_type, (const void *)) \
 X(void, snd_ctl_elem_info_set_item, (void *, unsigned)) \
 X(const char *, snd_ctl_elem_info_get_item_name, (const void *)) \
 X(int, snd_ctl_elem_value_malloc, (void **)) \
 X(void, snd_ctl_elem_value_free, (void *)) \
 X(void, snd_ctl_elem_value_set_id, (void *, const void *)) \
 X(int, snd_ctl_elem_read, (void *, void *)) \
 X(int, snd_ctl_elem_value_get_boolean, (const void *, unsigned)) \
 X(long, snd_ctl_elem_value_get_integer, (const void *, unsigned)) \
 X(unsigned, snd_ctl_elem_value_get_enumerated, (const void *, unsigned)) \
 X(void, snd_ctl_elem_id_set_interface, (void *, int)) \
 X(void, snd_ctl_elem_id_set_name, (void *, const char *)) \
 X(unsigned, snd_ctl_elem_info_get_items, (const void *)) \
 X(void, snd_ctl_elem_value_set_boolean, (void *, unsigned, long)) \
 X(void, snd_ctl_elem_value_set_enumerated, (void *, unsigned, unsigned)) \
 X(int, snd_ctl_elem_write, (void *, void *))

#define X(r, n, a) extern r (*n) a;
ALSA(X)
#undef X

/* Ausgabe immer hierueber: dort sitzt die Frequenzweiche (babydsp). "dac" und "hw" umgehen sie. */
#define ALSA_GERAET "default"

struct mixer { int crossover; char endpoint[32]; };   /* crossover -1 = unbekannt */

int alsa_laden(void);
int mixer_lesen(struct mixer *m, int ausgeben);
/* Darf Ton ausgegeben werden? Ueber den Lautsprecher nur mit aktiver Frequenzweiche. */
int mixer_sicher(const struct mixer *m);

/* Nur aus einem Thread aufrufen. */
int kopfhoerer_da(void);                /* 1 = eingesteckt, 0 = nein, < 0 = Fehler */
/* Ausgang waehlen, in der Reihenfolge der Originalsoftware: der Lautsprecher ist nie ohne Weiche an */
int ausgang_setzen(int kopfhoerer);
int weiche_ein(void);
/* Nach dem Einschalten fehlt der Regler "Crossover": das Plugin legt ihn erst beim Oeffnen an. 0 = ist da */
int weiche_anlegen(void);
#endif
