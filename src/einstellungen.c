#include "einstellungen.h"
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <io.h>
#define fsync _commit
#else
#include <sys/stat.h>
#include <unistd.h>
#endif

#define TEXT 64
static const struct { const char *name; size_t ort; int min, max, vorgabe; } zahlen[] = {
#define Z(n, a, b, v) {#n, offsetof(struct einstellungen, n), a, b, v}
    Z(laut_max, 10, 100, 40), Z(kh_max, 10, 100, 40), Z(bass, -6, 6, 0), Z(hoehen, -6, 6, 0),
    Z(helligkeit, 1, 10, 7), Z(standby, 0, 1, 0), Z(quelle, 0, 1, 0), Z(laut, 0, 100, 20),
    Z(sprache, 0, 1, 0), Z(ansicht, 0, 2, 2),
};
static const struct { const char *name; size_t ort; const char *vorgabe; } texte[] = {
    {"server", offsetof(struct einstellungen, server), ""},
    {"name", offsetof(struct einstellungen, name), "Ondo"},
    {"sendspin", offsetof(struct einstellungen, sendspin), ""},
    {"passwort", offsetof(struct einstellungen, passwort), ""},
};
#define ANZAHL(a) (sizeof a / sizeof *a)
#define ZAHL(e, i) (*(int *)((char *)(e) + zahlen[i].ort))
#define STR(e, i) ((char *)(e) + texte[i].ort)

int einst_text_ok(const char *s)
{
    size_t n = strlen(s);
    if (!n || n >= TEXT) return 0;
    for (; *s; s++) if ((unsigned char)*s < 32 || *s == '"' || *s == '\\') return 0;
    return 1;
}

/* ADRESSE oder ADRESSE:PORT, darf leer sein */
static int adresse_ok(const char *s)
{
    size_t n = strspn(s, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-");
    size_t z;
    if (!s[n]) return n < TEXT;
    if (!n || s[n] != ':' || strlen(s) >= TEXT) return 0;
    z = strspn(s + n + 1, "0123456789");
    return z && z < 6 && !s[n + 1 + z] && atoi(s + n + 1) > 0 && atoi(s + n + 1) < 65536;
}

static int passwort_ok(const char *s)
{
    size_t i;
    if (!*s) return 1;
    for (i = 0; s[i]; i++) if (i == 32 ? s[i] != ':' : !strchr("0123456789abcdef", s[i])) return 0;
    return i == PASSWORT_LAENGE - 1;
}

int einst_setzen(struct einstellungen *e, const char *name, const char *w)
{
    size_t i;
    for (i = 0; i < ANZAHL(zahlen); i++) if (!strcmp(name, zahlen[i].name)) {
        char *rest;
        long v = strtol(w, &rest, 10);
        if (rest == w || *rest || v < zahlen[i].min || v > zahlen[i].max) return -1;
        ZAHL(e, i) = (int)v;
        return 0;
    }
    for (i = 0; i < ANZAHL(texte); i++) if (!strcmp(name, texte[i].name)) {
        if (!strcmp(name, "passwort") ? !passwort_ok(w) : !strcmp(name, "sendspin") ? !adresse_ok(w) : (*w || strcmp(name, "server")) && !einst_text_ok(w)) return -1;
        strcpy(STR(e, i), w);
        return 0;
    }
    return -1;
}

int einst_laden(struct einstellungen *e, const char *pfad)
{
    char z[256];
    size_t i;
    FILE *f;
    memset(e, 0, sizeof *e);
    for (i = 0; i < ANZAHL(zahlen); i++) ZAHL(e, i) = zahlen[i].vorgabe;
    for (i = 0; i < ANZAHL(texte); i++) strcpy(STR(e, i), texte[i].vorgabe);
    if (!(f = fopen(pfad, "r"))) return -1;
    while (fgets(z, sizeof z, f)) {
        char *w = strchr(z, '=');
        if (!w) continue;
        *w++ = 0;
        w[strcspn(w, "\r\n")] = 0;
        einst_setzen(e, z, w);
    }
    fclose(f);
    return 0;
}

int einst_sichern(const struct einstellungen *e, const char *pfad)
{
    char neu[256];
    size_t i;
    int r;
    FILE *f;
    if (snprintf(neu, sizeof neu, "%s.neu", pfad) >= (int)sizeof neu || !(f = fopen(neu, "w"))) return -1;
#ifndef _WIN32
    fchmod(fileno(f), 0600);
#endif
    for (i = 0; i < ANZAHL(texte); i++) fprintf(f, "%s=%s\n", texte[i].name, STR(e, i));
    for (i = 0; i < ANZAHL(zahlen); i++) fprintf(f, "%s=%d\n", zahlen[i].name, ZAHL(e, i));
    r = fflush(f) || ferror(f) || fsync(fileno(f));
    if (fclose(f)) r = 1;
#ifdef _WIN32
    if (!r) remove(pfad);
#endif
    if (r || rename(neu, pfad)) { remove(neu); return -1; }
    return 0;
}

int einst_gleich(const struct einstellungen *a, const struct einstellungen *b)
{
    size_t i;
    for (i = 0; i < ANZAHL(texte); i++) if (strcmp(STR(a, i), STR(b, i))) return 0;
    for (i = 0; i < ANZAHL(zahlen); i++) if (ZAHL(a, i) != ZAHL(b, i)) return 0;
    return 1;
}
