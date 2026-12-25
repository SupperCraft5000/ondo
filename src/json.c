#include "json.h"
#include <stdlib.h>
#include <string.h>

static const char *leer(const char *p) { while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++; return p; }

static const char *nach_text(const char *p)
{
    for (p++; *p && *p != '"'; p++) if (*p == '\\' && p[1]) p++;
    return *p ? p + 1 : p;
}

/* Ende eines beliebigen Werts */
static const char *nach_wert(const char *p)
{
    int tiefe = 0;
    p = leer(p);
    if (*p != '{' && *p != '[' && *p != '"') { while (*p && !strchr(",]} \t\r\n", *p)) p++; return p; }
    do {
        if (*p == '"') { p = nach_text(p); continue; }
        if (*p == '{' || *p == '[') tiefe++;
        else if (*p == '}' || *p == ']') tiefe--;
        if (*p) p++;
    } while (*p && tiefe > 0);
    return p;
}

const char *json_feld(const char *p, const char *name)
{
    size_t n = strlen(name);
    if (!p || *(p = leer(p)) != '{') return NULL;
    p = leer(p + 1);
    while (*p == '"') {
        const char *k = p + 1;
        p = nach_text(p);
        int treffer = (size_t)(p - k) == n + 1 && !memcmp(k, name, n);
        p = leer(p);
        if (*p != ':') return NULL;
        p = leer(p + 1);
        if (treffer) return p;
        p = leer(nach_wert(p));
        if (*p != ',') return NULL;
        p = leer(p + 1);
    }
    return NULL;
}

const char *json_erstes(const char *p)
{
    if (!p || *(p = leer(p)) != '[') return NULL;
    p = leer(p + 1);
    return *p && *p != ']' ? p : NULL;
}

const char *json_naechstes(const char *p)
{
    p = leer(nach_wert(p));
    return *p == ',' ? leer(p + 1) : NULL;
}

static int hex4(const char *p, unsigned *v)
{
    int i;
    for (*v = 0, i = 0; i < 4; i++) {
        char c = p[i];
        int d = c >= '0' && c <= '9' ? c - '0' : (c | 32) >= 'a' && (c | 32) <= 'f' ? (c | 32) - 'a' + 10 : -1;
        if (d < 0) return 0;
        *v = *v << 4 | (unsigned)d;
    }
    return 1;
}

int json_text(const char *p, char *aus, size_t n)
{
    size_t i = 0;
    if (!n) return 0;
    *aus = 0;
    if (!p || *p != '"') return 0;
    for (p++; *p && *p != '"'; ) {
        char z[4];
        size_t k = 1;
        unsigned c, d;
        if (*p != '\\') {
            /* ganze UTF-8-Folge uebernehmen, damit nichts mittendrin abreisst */
            z[0] = *p++;
            while (k < 4 && ((unsigned char)*p & 0xc0) == 0x80) z[k++] = *p++;
        } else {
            char e = p[1];
            if (!e) break;
            p += 2;
            if (e != 'u') z[0] = strchr("\"\\/", e) ? e : ' ';
            else {
                if (!hex4(p, &c)) break;
                p += 4;
                if (c >= 0xd800 && c < 0xdc00 && p[0] == '\\' && p[1] == 'u' && hex4(p + 2, &d) && d >= 0xdc00 && d < 0xe000) {
                    c = 0x10000 + ((c - 0xd800) << 10) + (d - 0xdc00);
                    p += 6;
                }
                if (c < 32) c = ' ';
                if (c < 0x80) z[0] = (char)c;
                else if (c < 0x800) { k = 2; z[0] = (char)(0xc0 | c >> 6); }
                else if (c < 0x10000) { k = 3; z[0] = (char)(0xe0 | c >> 12); }
                else { k = 4; z[0] = (char)(0xf0 | c >> 18); }
                for (d = 1; d < k; d++) z[d] = (char)(0x80 | (c >> 6 * (k - 1 - d) & 0x3f));
            }
        }
        if (i + k >= n) break;
        memcpy(aus + i, z, k);
        i += k;
    }
    aus[i] = 0;
    return 1;
}

int json_gleich(const char *p, const char *t)
{
    char b[256];
    return json_text(p, b, sizeof b) && !strcmp(b, t);
}

int json_zahl(const char *p, int64_t *aus)
{
    char *rest;
    if (!p || (*p != '-' && (*p < '0' || *p > '9'))) return 0;
    *aus = strtoll(p, &rest, 10);
    return rest != p;
}

int json_enthaelt(const char *p, const char *t)
{
    for (p = json_erstes(p); p; p = json_naechstes(p)) if (json_gleich(p, t)) return 1;
    return 0;
}
