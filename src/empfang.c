#include "empfang.h"
#include "fremd/monocypher/monocypher.h"
#include <stdlib.h>
#include <string.h>

int empfang_beginn(struct empfang *e, size_t laenge)
{
    if (e->laeuft) return -1;
    e->art = 0; e->teil = -1; e->n = 0; e->teil_n = 0; e->fehler = NULL; e->prozent = 0;
    e->laenge = laenge;
    e->puffer_soll = laenge < GESAMT_KOPF ? laenge : GESAMT_KOPF;
    if (!(e->puffer = malloc(e->puffer_soll))) return -1;
    e->laeuft = 1;
    return 0;
}

static void aufhoeren(struct empfang *e, const char *fehler)
{
    e->fehler = fehler;
    if (e->teil >= 0) { e->flash->verwerfen(e->arg); e->teil = -1; }
    e->prozent = 0;
    free(e->puffer);
    e->puffer = NULL;
}

static size_t groesse(const struct empfang *e, int teil) { return teil == TEIL_KERN ? e->g.kern : e->g.wurzel; }

static int hash_ok(const uint8_t *d, size_t n, const uint8_t *soll)
{
    uint8_t h[32];
    crypto_blake2b(h, sizeof h, d, n);
    return !memcmp(h, soll, sizeof h);
}

/* Der Kopf ist da: Was kommt, und wie viel davon in den Arbeitsspeicher? */
static void kopf(struct empfang *e)
{
    const char *f;
    uint8_t *p;
    if (e->laenge >= GESAMT_KOPF && !memcmp(e->puffer, PAKET_MARKE, 16) && e->puffer[80] == PAKET_GESAMT) {
        if ((f = gesamt_kopf(e->puffer, e->oeffentlich, &e->g))) { aufhoeren(e, f); return; }
        e->puffer_soll = GESAMT_KOPF + e->g.programm;
        if (e->laenge != e->puffer_soll && e->laenge != e->puffer_soll + e->g.kern + e->g.wurzel) { aufhoeren(e, "The file is incomplete"); return; }
        e->art = PAKET_GESAMT;
    } else {
        if (e->laenge > PAKET_MAX) { aufhoeren(e, "This is not an update file"); return; }
        e->puffer_soll = e->laenge;
        e->art = PAKET_PROGRAMM;
    }
    if (!(p = realloc(e->puffer, e->puffer_soll))) { aufhoeren(e, "Not enough memory, please restart the radio"); return; }
    e->puffer = p;
}

static void teil_beginnen(struct empfang *e, int teil)
{
    const char *f;
    e->teil = teil;
    e->teil_n = 0;
    if ((f = e->flash->anlegen(e->arg, teil, (uint32_t)groesse(e, teil)))) aufhoeren(e, f);
}

void empfang_daten(struct empfang *e, const uint8_t *d, size_t n)
{
    if (!e->laeuft || e->n + n > e->laenge) return;
    while (n && !e->fehler) {
        size_t k;
        if (e->n < e->puffer_soll) {
            k = e->puffer_soll - e->n;
            if (k > n) k = n;
            memcpy(e->puffer + e->n, d, k);
            e->n += k;
            if (e->n == e->puffer_soll && !e->art) kopf(e);
            if (!e->fehler && e->n == e->puffer_soll && e->art == PAKET_GESAMT) {
                if (!hash_ok(e->puffer + GESAMT_KOPF, e->g.programm, e->g.hash[0])) aufhoeren(e, "The file is damaged");
                else if (e->laenge > e->n) { e->prozent = 1; teil_beginnen(e, TEIL_KERN); }
            }
        } else {
            k = groesse(e, e->teil) - e->teil_n;
            if (k > n) k = n;
            if (e->flash->schreiben(e->arg, d, k)) { aufhoeren(e, "Der Flash liess sich nicht beschreiben"); break; }
            e->n += k;
            e->teil_n += (uint32_t)k;
            e->prozent = 1 + (int)((uint64_t)e->n * 85 / e->laenge);
            if (e->teil_n == groesse(e, e->teil)) {
                if (e->flash->schliessen(e->arg)) { aufhoeren(e, "Der Flash liess sich nicht beschreiben"); break; }
                if (e->teil == TEIL_KERN) teil_beginnen(e, TEIL_WURZEL);
            }
        }
        d += k;
        n -= k;
    }
    if (e->fehler) e->n = e->laenge;        /* Rest nur noch verwerfen */
}

/* Zaehlt nur, was wirklich im Flash steht */
static int flash_ok(struct empfang *e, int teil)
{
    crypto_blake2b_ctx c;
    uint8_t h[32], *b = malloc(65536);
    uint32_t i, k, n = (uint32_t)groesse(e, teil);
    int ok = b != NULL;
    crypto_blake2b_init(&c, sizeof h);
    for (i = 0; ok && i < n; i += k) {
        k = n - i < 65536 ? n - i : 65536;
        if (e->flash->lesen(e->arg, teil, i, b, k)) ok = 0;
        else crypto_blake2b_update(&c, b, k);
        e->prozent = 86 + (int)((uint64_t)((teil == TEIL_WURZEL ? e->g.kern : 0) + i) * 14 / (e->g.kern + e->g.wurzel));
    }
    free(b);
    crypto_blake2b_final(&c, h);
    return ok && !memcmp(h, e->g.hash[1 + teil], sizeof h);
}

int empfang_ende(struct empfang *e, const char **fehler)
{
    char version[24];
    const char *f = e->fehler;
    int r = 0;
    if (!f && e->n != e->laenge) f = "The file is incomplete";
    if (!f && e->art == PAKET_PROGRAMM) {
        if (!(f = paket_pruefen(e->puffer, e->n, e->oeffentlich, version))) f = e->flash->einspielen(e->arg, e->puffer + PAKET_KOPF, e->n - PAKET_KOPF, NULL);
    } else if (!f && e->teil < 0) f = e->flash->einspielen(e->arg, e->puffer + GESAMT_KOPF, e->g.programm, NULL);
    else if (!f) {
        if (!flash_ok(e, TEIL_KERN) || !flash_ok(e, TEIL_WURZEL)) f = "The firmware did not arrive intact, the current system stays";
        else if (!(f = e->flash->einspielen(e->arg, e->puffer + GESAMT_KOPF, e->g.programm, e->g.firmware)) && !(f = e->flash->umschalten(e->arg))) r = 1;
    }
    if (r) e->teil = -1;                    /* Bereiche gehoeren jetzt zum System */
    if (f) aufhoeren(e, f);
    free(e->puffer);
    e->puffer = NULL;
    e->laeuft = 0;
    *fehler = f;
    return f ? -1 : r;
}

void empfang_abbruch(struct empfang *e)
{
    if (!e->laeuft) return;
    aufhoeren(e, "Übertragung abgebrochen");
    e->laeuft = 0;
}
