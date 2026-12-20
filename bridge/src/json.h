/**
 * @file json.h
 * @brief Lettore/scrittore JSON minimale per i messaggi del ponte.
 *
 * I messaggi scambiati con il browser sono oggetti JSON "piatti", ad esempio
 *   {"type":"loco.drive","address":3,"speed":40,"forward":true}
 * Per non introdurre dipendenze esterne il ponte include un lettore che sa
 * estrarre un campo di primo livello (stringa, numero o booleano) da un
 * oggetto, saltando correttamente eventuali valori annidati, e un piccolo
 * scrittore a buffer fisso per comporre le risposte.
 *
 * Se in futuro i messaggi diventassero complessi conviene passare a una
 * libreria completa (es. cJSON, MIT) senza toccare il resto del codice.
 */
#ifndef Z21_BRIDGE_JSON_H
#define Z21_BRIDGE_JSON_H

#include <stdbool.h>
#include <stddef.h>

/* ---- Lettura -------------------------------------------------------------- */

/** Copia in out (terminata da '\0') la stringa del campo key. 0 se trovato. */
int json_get_string(const char *json, size_t len, const char *key, char *out, size_t out_size);
/** Legge il numero del campo key. 0 se trovato e numerico. */
int json_get_number(const char *json, size_t len, const char *key, double *out);
/** Legge il booleano del campo key. 0 se trovato e true/false. */
int json_get_bool(const char *json, size_t len, const char *key, bool *out);

/* ---- Scrittura ------------------------------------------------------------ */

/**
 * Buffer di uscita a dimensione fissa. Se lo spazio finisce, `overflow`
 * diventa true e le scritture successive vengono ignorate: il chiamante
 * controlla un'unica volta alla fine (stile "sticky error").
 */
typedef struct {
    char   data[1024];
    size_t len;
    bool   overflow;
    bool   need_comma;   /* gestione automatica delle virgole tra i campi */
} json_writer_t;

void json_begin(json_writer_t *w);                                  /* scrive "{"   */
void json_end(json_writer_t *w);                                    /* scrive "}"   */
void json_add_string(json_writer_t *w, const char *key, const char *value);
void json_add_int(json_writer_t *w, const char *key, long value);
void json_add_bool(json_writer_t *w, const char *key, bool value);
/** Aggiunge un array di booleani: "key":[true,false,...]. */
void json_add_bool_array(json_writer_t *w, const char *key, const bool *values, size_t count);

#endif /* Z21_BRIDGE_JSON_H */
