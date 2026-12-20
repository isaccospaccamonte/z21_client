/**
 * @file json.c
 * @brief Implementazione del lettore/scrittore JSON minimale (vedi json.h).
 */
#include "json.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ========================================================================== */
/*  Lettura                                                                   */
/* ========================================================================== */

/** Cursore sul testo JSON: posizione corrente e fine. */
typedef struct {
    const char *p;
    const char *end;
} cursor_t;

static void skip_ws(cursor_t *c)
{
    while (c->p < c->end && (*c->p == ' ' || *c->p == '\t' || *c->p == '\n' || *c->p == '\r'))
        c->p++;
}

/**
 * Legge una stringa JSON a partire da '"'. Se out != NULL la copia (gestendo
 * gli escape semplici \" \\ \/ \n \t; \uXXXX viene sostituito con '?').
 */
static int read_string(cursor_t *c, char *out, size_t out_size)
{
    size_t n = 0;
    if (c->p >= c->end || *c->p != '"')
        return -1;
    c->p++;
    while (c->p < c->end && *c->p != '"') {
        char ch = *c->p++;
        if (ch == '\\') {
            if (c->p >= c->end)
                return -1;
            char esc = *c->p++;
            switch (esc) {
            case 'n': ch = '\n'; break;
            case 't': ch = '\t'; break;
            case 'r': ch = '\r'; break;
            case 'b': ch = '\b'; break;
            case 'f': ch = '\f'; break;
            case 'u':
                if (c->end - c->p < 4)
                    return -1;
                c->p += 4;
                ch = '?';
                break;
            default: ch = esc; break;   /* \" \\ \/ */
            }
        }
        if (out != NULL && n + 1 < out_size)
            out[n++] = ch;
    }
    if (c->p >= c->end)
        return -1;
    c->p++;                              /* chiude '"' */
    if (out != NULL && out_size > 0)
        out[n] = '\0';
    return 0;
}

/** Salta un qualunque valore JSON (anche oggetti/array annidati). */
static int skip_value(cursor_t *c)
{
    skip_ws(c);
    if (c->p >= c->end)
        return -1;
    if (*c->p == '"')
        return read_string(c, NULL, 0);
    if (*c->p == '{' || *c->p == '[') {
        int depth = 0;
        while (c->p < c->end) {
            if (*c->p == '"') {
                if (read_string(c, NULL, 0) != 0)
                    return -1;
                continue;
            }
            if (*c->p == '{' || *c->p == '[')
                depth++;
            else if (*c->p == '}' || *c->p == ']') {
                if (--depth == 0) {
                    c->p++;
                    return 0;
                }
            }
            c->p++;
        }
        return -1;
    }
    /* numero, true, false, null: fino al prossimo separatore */
    while (c->p < c->end && *c->p != ',' && *c->p != '}' && *c->p != ']' &&
           *c->p != ' ' && *c->p != '\n' && *c->p != '\r' && *c->p != '\t')
        c->p++;
    return 0;
}

/**
 * Cerca la chiave `key` al primo livello dell'oggetto e posiziona il cursore
 * all'inizio del suo valore. Ritorna 0 se trovata.
 */
static int find_key(const char *json, size_t len, const char *key, cursor_t *c)
{
    char name[64];
    c->p = json;
    c->end = json + len;

    skip_ws(c);
    if (c->p >= c->end || *c->p != '{')
        return -1;
    c->p++;

    for (;;) {
        skip_ws(c);
        if (c->p < c->end && *c->p == '}')
            return -1;
        if (read_string(c, name, sizeof name) != 0)
            return -1;
        skip_ws(c);
        if (c->p >= c->end || *c->p != ':')
            return -1;
        c->p++;
        skip_ws(c);
        if (strcmp(name, key) == 0)
            return 0;
        if (skip_value(c) != 0)
            return -1;
        skip_ws(c);
        if (c->p < c->end && *c->p == ',')
            c->p++;
        else
            return -1;
    }
}

int json_get_string(const char *json, size_t len, const char *key, char *out, size_t out_size)
{
    cursor_t c;
    if (find_key(json, len, key, &c) != 0)
        return -1;
    return read_string(&c, out, out_size);
}

int json_get_number(const char *json, size_t len, const char *key, double *out)
{
    cursor_t c;
    char tmp[32];
    size_t n = 0;

    if (find_key(json, len, key, &c) != 0)
        return -1;
    /* copia in un buffer terminato: strtod non accetta un limite di lunghezza */
    while (c.p < c.end && n + 1 < sizeof tmp && strchr("+-0123456789.eE", *c.p) != NULL)
        tmp[n++] = *c.p++;
    tmp[n] = '\0';
    if (n == 0)
        return -1;

    char *endp = NULL;
    double v = strtod(tmp, &endp);
    if (endp == tmp || *endp != '\0')
        return -1;
    *out = v;
    return 0;
}

int json_get_bool(const char *json, size_t len, const char *key, bool *out)
{
    cursor_t c;
    if (find_key(json, len, key, &c) != 0)
        return -1;
    if (c.end - c.p >= 4 && memcmp(c.p, "true", 4) == 0) {
        *out = true;
        return 0;
    }
    if (c.end - c.p >= 5 && memcmp(c.p, "false", 5) == 0) {
        *out = false;
        return 0;
    }
    return -1;
}

/* ========================================================================== */
/*  Scrittura                                                                 */
/* ========================================================================== */

static void put_raw(json_writer_t *w, const char *s, size_t n)
{
    if (w->overflow || w->len + n >= sizeof w->data) {
        w->overflow = true;
        return;
    }
    memcpy(w->data + w->len, s, n);
    w->len += n;
    w->data[w->len] = '\0';
}

static void put_str(json_writer_t *w, const char *s)
{
    put_raw(w, s, strlen(s));
}

/** Scrive una stringa JSON tra virgolette con l'escape dei caratteri speciali. */
static void put_quoted(json_writer_t *w, const char *s)
{
    put_raw(w, "\"", 1);
    for (; *s; s++) {
        unsigned char ch = (unsigned char)*s;
        if (ch == '"' || ch == '\\') {
            char esc[2] = { '\\', (char)ch };
            put_raw(w, esc, 2);
        } else if (ch < 0x20) {
            char esc[8];
            snprintf(esc, sizeof esc, "\\u%04x", ch);
            put_str(w, esc);
        } else {
            put_raw(w, (const char *)&ch, 1);
        }
    }
    put_raw(w, "\"", 1);
}

/** Scrive la virgola (se serve) e "key": */
static void put_key(json_writer_t *w, const char *key)
{
    if (w->need_comma)
        put_raw(w, ",", 1);
    w->need_comma = true;
    put_quoted(w, key);
    put_raw(w, ":", 1);
}

void json_begin(json_writer_t *w)
{
    w->len = 0;
    w->overflow = false;
    w->need_comma = false;
    w->data[0] = '\0';
    put_raw(w, "{", 1);
}

void json_end(json_writer_t *w)
{
    put_raw(w, "}", 1);
}

void json_add_string(json_writer_t *w, const char *key, const char *value)
{
    put_key(w, key);
    put_quoted(w, value);
}

void json_add_int(json_writer_t *w, const char *key, long value)
{
    char num[24];
    put_key(w, key);
    snprintf(num, sizeof num, "%ld", value);
    put_str(w, num);
}

void json_add_bool(json_writer_t *w, const char *key, bool value)
{
    put_key(w, key);
    put_str(w, value ? "true" : "false");
}

void json_add_bool_array(json_writer_t *w, const char *key, const bool *values, size_t count)
{
    put_key(w, key);
    put_raw(w, "[", 1);
    for (size_t i = 0; i < count; i++) {
        if (i > 0)
            put_raw(w, ",", 1);
        put_str(w, values[i] ? "true" : "false");
    }
    put_raw(w, "]", 1);
}
