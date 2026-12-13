#include "i18n.h"
#include "platform.h"

#include <ctype.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const char *const UI_LANG_CODES[UI_LANGS] = {"en", "es", "zh", "ru", "pt", "fr", "de", "ja", "ko", "it"};

typedef struct {
    char *blob;       // the file, with tabs/newlines turned into terminators
    const char **key; // open addressing, power of two
    const char **val;
    uint32_t *hash;
    unsigned mask;
    char code[8];
} Table;

static _Atomic(Table *) g_table;
static char g_code[8] = "es";

static uint32_t fnv(const char *s) {
    uint32_t h = 2166136261u;
    while (*s) { h ^= (unsigned char)*s++; h *= 16777619u; }
    return h | 1; // 0 marks an empty slot
}

// "\n" and "\t" inside a field are written escaped in the file.
static void unescape(char *s) {
    char *w = s;
    for (char *r = s; *r; r++) {
        if (r[0] == '\\' && r[1] == 'n') { *w++ = '\n'; r++; }
        else if (r[0] == '\\' && r[1] == 't') { *w++ = '\t'; r++; }
        else *w++ = *r;
    }
    *w = 0;
}

static Table *load(const char *code) {
    char p[PATH_MAX_LEN];
    snprintf(p, sizeof p, "%s/lang/%s.tsv", plat_assets_dir(), code);
    size_t n;
    char *blob = (char *)plat_read_file(p, &n);
    if (!blob) return NULL;
    blob = realloc(blob, n + 1);
    blob[n] = 0;
    int lines = 1;
    for (size_t i = 0; i < n; i++) lines += blob[i] == '\n';
    unsigned cap = 64;
    while (cap < (unsigned)lines * 2) cap <<= 1;
    Table *t = calloc(1, sizeof *t);
    t->blob = blob;
    t->mask = cap - 1;
    t->key = calloc(cap, sizeof *t->key);
    t->val = calloc(cap, sizeof *t->val);
    t->hash = calloc(cap, sizeof *t->hash);
    snprintf(t->code, sizeof t->code, "%s", code);
    for (char *line = blob; line && *line;) {
        char *next = strchr(line, '\n');
        if (next) *next++ = 0;
        size_t len = strlen(line);
        if (len && line[len - 1] == '\r') line[len - 1] = 0;
        char *tab = strchr(line, '\t');
        if (line[0] != '#' && tab && tab[1]) {
            *tab = 0;
            unescape(line);
            unescape(tab + 1);
            uint32_t h = fnv(line);
            unsigned i = h & t->mask;
            while (t->hash[i] && !(t->hash[i] == h && !strcmp(t->key[i], line))) i = (i + 1) & t->mask;
            t->hash[i] = h;
            t->key[i] = line;
            t->val[i] = tab + 1;
        }
        line = next;
    }
    return t;
}

void i18n_set(const char *code) {
    bool known = false;
    for (int i = 0; i < UI_LANGS; i++) if (code && !strcmp(code, UI_LANG_CODES[i])) known = true;
    if (!known) code = "es";
    snprintf(g_code, sizeof g_code, "%s", code);
    Table *t = strcmp(code, "es") ? load(code) : NULL;
    // The previous table is kept: another thread may still be reading a string
    // from it. Switching languages a few times leaks a few kilobytes at most.
    atomic_store(&g_table, t);
}

const char *i18n_current(void) { return g_code; }

const char *i18n_detect(void) {
    char sys[64];
    plat_system_language(sys, sizeof sys);
    // "es_MX.UTF-8", "pt-BR", "zh_CN", "C" …
    char two[3] = {(char)tolower((unsigned char)sys[0]), sys[0] ? (char)tolower((unsigned char)sys[1]) : 0, 0};
    for (int i = 0; i < UI_LANGS; i++) if (!strcmp(two, UI_LANG_CODES[i])) return UI_LANG_CODES[i];
    return "en";
}

const char *T(const char *es) {
    Table *t = atomic_load(&g_table);
    if (!t || !es || !*es) return es;
    uint32_t h = fnv(es);
    for (unsigned i = h & t->mask; t->hash[i]; i = (i + 1) & t->mask)
        if (t->hash[i] == h && !strcmp(t->key[i], es)) return t->val[i];
    return es;
}

const char *TN(int n, const char *one, const char *many) { return T(n == 1 ? one : many); }
