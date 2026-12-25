#include "alsa.h"
#include <stdio.h>
#include <string.h>

#define X(r, n, a) r (*n) a;
ALSA(X)
#undef X

int alsa_laden(void)
{
    void *h = dlopen("libasound.so.2", RTLD_NOW | RTLD_GLOBAL);
    if (!h) { printf("libasound: %s\n", dlerror()); return -1; }
#define X(r, n, a) \
    *(void **)&n = dlsym(h, #n); \
    if (!n) { printf("Symbol missing: %s\n", #n); return -1; }
    ALSA(X)
#undef X
    return 0;
}

int mixer_lesen(struct mixer *m, int ausgeben)
{
    void *ctl = NULL, *liste = NULL, *id = NULL, *info = NULL, *wert = NULL;
    unsigned i, n;
    int r;

    m->crossover = -1;
    strcpy(m->endpoint, "?");
    if ((r = snd_ctl_open(&ctl, "hw:0", 0)) < 0) {
        printf("Mixer: %s\n", snd_strerror(r));
        return r;
    }
    r = -1;
    if (snd_ctl_elem_list_malloc(&liste) < 0 || snd_ctl_elem_id_malloc(&id) < 0 ||
        snd_ctl_elem_info_malloc(&info) < 0 || snd_ctl_elem_value_malloc(&wert) < 0)
        goto ende;
    if (snd_ctl_elem_list(ctl, liste) < 0) goto ende;
    n = snd_ctl_elem_list_get_count(liste);
    if (snd_ctl_elem_list_alloc_space(liste, n) < 0) goto ende;
    if (snd_ctl_elem_list(ctl, liste) < 0) goto frei;
    n = snd_ctl_elem_list_get_used(liste);
    if (ausgeben) printf("--- Mixer (%u Regler)\n", n);
    for (i = 0; i < n; i++) {
        const char *name;
        char text[64];
        int typ;
        snd_ctl_elem_list_get_id(liste, i, id);
        name = snd_ctl_elem_id_get_name(id);
        snd_ctl_elem_info_set_id(info, id);
        snd_ctl_elem_value_set_id(wert, id);
        if (snd_ctl_elem_info(ctl, info) < 0 || snd_ctl_elem_read(ctl, wert) < 0) continue;
        typ = snd_ctl_elem_info_get_type(info);
        if (typ == T_BOOL) {
            snprintf(text, sizeof text, "%d", snd_ctl_elem_value_get_boolean(wert, 0));
        } else if (typ == T_INT) {
            snprintf(text, sizeof text, "%ld", snd_ctl_elem_value_get_integer(wert, 0));
        } else if (typ == T_ENUM) {
            snd_ctl_elem_info_set_item(info, snd_ctl_elem_value_get_enumerated(wert, 0));
            if (snd_ctl_elem_info(ctl, info) < 0) continue;
            snprintf(text, sizeof text, "%s", snd_ctl_elem_info_get_item_name(info));
        } else {
            snprintf(text, sizeof text, "(Typ %d)", typ);
        }
        if (ausgeben) printf("%-32s %s\n", name, text);
        if (!strcmp(name, "Crossover")) {
            if (typ == T_BOOL) m->crossover = snd_ctl_elem_value_get_boolean(wert, 0);
            else if (typ == T_INT) m->crossover = snd_ctl_elem_value_get_integer(wert, 0) != 0;
        }
        if (!strcmp(name, "Endpoint")) snprintf(m->endpoint, sizeof m->endpoint, "%s", text);
    }
    r = 0;
frei:
    snd_ctl_elem_list_free_space(liste);
ende:
    if (wert) snd_ctl_elem_value_free(wert);
    if (info) snd_ctl_elem_info_free(info);
    if (id) snd_ctl_elem_id_free(id);
    if (liste) snd_ctl_elem_list_free(liste);
    snd_ctl_close(ctl);
    return r;
}

int mixer_sicher(const struct mixer *m)
{
    return !strcmp(m->endpoint, "Headphone") || (!strcmp(m->endpoint, "Speaker") && m->crossover == 1);
}

/* Dauerhaft offener Zugang fuer einzelne Regler */
static void *regler, *r_id, *r_info, *r_wert;

static int regler_finden(const char *name)
{
    int r;
    if (!regler) {
        if ((!r_id && snd_ctl_elem_id_malloc(&r_id) < 0) || (!r_info && snd_ctl_elem_info_malloc(&r_info) < 0) ||
            (!r_wert && snd_ctl_elem_value_malloc(&r_wert) < 0)) return -1;
        if ((r = snd_ctl_open(&regler, "hw:0", 0)) < 0) { regler = NULL; return r; }
    }
    snd_ctl_elem_id_set_interface(r_id, 2);     /* MIXER */
    snd_ctl_elem_id_set_name(r_id, name);
    snd_ctl_elem_info_set_id(r_info, r_id);
    if ((r = snd_ctl_elem_info(regler, r_info)) < 0) return r;
    /* info traegt jetzt die vollstaendige Kennung, fuer den Wert genuegt der Name */
    snd_ctl_elem_value_set_id(r_wert, r_id);
    return snd_ctl_elem_read(regler, r_wert);
}

int kopfhoerer_da(void)
{
    int r = regler_finden("Headphone Switch");
    return r < 0 ? r : snd_ctl_elem_value_get_integer(r_wert, 0) > 0;
}

static int weiche(int an)
{
    int r = regler_finden("Crossover");
    if (r < 0 || snd_ctl_elem_value_get_boolean(r_wert, 0) == an) return r;
    snd_ctl_elem_value_set_boolean(r_wert, 0, an);
    return snd_ctl_elem_write(regler, r_wert);
}

static int ausgang(const char *ziel)
{
    int r = regler_finden("Endpoint");
    unsigned i, n;
    if (r < 0) return r;
    n = snd_ctl_elem_info_get_items(r_info);
    for (i = 0; i < n; i++) {
        snd_ctl_elem_info_set_item(r_info, i);
        if ((r = snd_ctl_elem_info(regler, r_info)) < 0) return r;
        if (strcmp(snd_ctl_elem_info_get_item_name(r_info), ziel)) continue;
        if (snd_ctl_elem_value_get_enumerated(r_wert, 0) == i) return 0;
        snd_ctl_elem_value_set_enumerated(r_wert, 0, i);
        return snd_ctl_elem_write(regler, r_wert);
    }
    return -1;
}

int ausgang_setzen(int kopfhoerer)
{
    int r = kopfhoerer ? ausgang("Headphone") : weiche(1);
    if (r < 0) return r;
    return kopfhoerer ? weiche(0) : ausgang("Speaker");
}

int weiche_ein(void) { return weiche(1); }

int weiche_anlegen(void)
{
    void *pcm = NULL;
    int r;
    if (regler_finden("Crossover") >= 0) return 0;
    /* Nur oeffnen und schliessen, ohne Ton. Erst das naechste Oeffnen spielt, dann mit eingeschalteter Weiche. */
    if ((r = snd_pcm_open(&pcm, ALSA_GERAET, PLAYBACK, 0)) < 0) return r;
    snd_pcm_close(pcm);
    r = regler_finden("Crossover");
    return r < 0 ? r : 0;
}
