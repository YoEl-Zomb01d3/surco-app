#include "library.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// The most spoken languages that the bundled fonts render well.
const Language LANGS[MAX_LANGS] = {
    {"en", "eng", "English", "EN"},
    {"es", "spa", "Español", "ES"},
    {"zh", "zho", "中文", "中文"},
    {"ru", "rus", "Русский", "RU"},
    {"pt", "por", "Português", "PT"},
    {"fr", "fra", "Français", "FR"},
    {"de", "deu", "Deutsch", "DE"},
    {"ja", "jpn", "日本語", "日本"},
    {"ko", "kor", "한국어", "한국"},
    {"it", "ita", "Italiano", "IT"},
};

int lang_index(const char *code) {
    if (!code) return -1;
    for (int i = 0; i < MAX_LANGS; i++) if (!strcmp(LANGS[i].code, code)) return i;
    return -1;
}

int lang_index3(const char *code3) {
    if (!code3) return -1;
    for (int i = 0; i < MAX_LANGS; i++) if (!strcmp(LANGS[i].code3, code3)) return i;
    if (!strcmp(code3, "chi")) return lang_index("zh");
    if (!strcmp(code3, "ger")) return lang_index("de");
    if (!strcmp(code3, "fre")) return lang_index("fr");
    return -1;
}

void lyrics_free(Lyrics *l) {
    for (int i = 0; i < l->count; i++) free(l->lines[i].text);
    free(l->lines);
    memset(l, 0, sizeof *l);
}

static void push(Lyrics *l, float t, const char *s, size_t n) {
    if (l->count == l->cap) {
        l->cap = l->cap ? l->cap * 2 : 32;
        l->lines = realloc(l->lines, sizeof *l->lines * (size_t)l->cap);
    }
    char *txt = malloc(n + 1);
    memcpy(txt, s, n);
    txt[n] = 0;
    l->lines[l->count++] = (LyricLine){t, txt};
}

// Parses "[mm:ss.xx]" at s. Returns chars consumed or 0.
static int parse_stamp(const char *s, float *t) {
    if (s[0] != '[') return 0;
    int i = 1, mm = 0, digits = 0;
    while (s[i] >= '0' && s[i] <= '9') { mm = mm * 10 + (s[i] - '0'); i++; digits++; }
    if (!digits || s[i] != ':') return 0;
    i++;
    float ss = 0;
    digits = 0;
    while (s[i] >= '0' && s[i] <= '9') { ss = ss * 10 + (float)(s[i] - '0'); i++; digits++; }
    if (!digits) return 0;
    if (s[i] == '.' || s[i] == ':') {
        i++;
        float scale = 0.1f;
        while (s[i] >= '0' && s[i] <= '9') { ss += (float)(s[i] - '0') * scale; scale *= 0.1f; i++; }
    }
    if (s[i] != ']') return 0;
    *t = (float)mm * 60.0f + ss;
    return i + 1;
}

static int cmp_line(const void *a, const void *b) {
    float x = ((const LyricLine *)a)->t, y = ((const LyricLine *)b)->t;
    return (x > y) - (x < y);
}

void lyrics_parse(Lyrics *l, const char *text) {
    lyrics_free(l);
    if (!text) return;
    const char *p = text;
    if ((unsigned char)p[0] == 0xEF && (unsigned char)p[1] == 0xBB && (unsigned char)p[2] == 0xBF) p += 3;
    int all_timed = 1, any = 0;
    while (*p) {
        const char *end = strchr(p, '\n');
        size_t n = end ? (size_t)(end - p) : strlen(p);
        while (n && (p[n - 1] == '\r')) n--;
        // ID tags like [ar:Artist] are skipped
        if (n > 3 && p[0] == '[' && ((p[1] >= 'a' && p[1] <= 'z') || (p[1] >= 'A' && p[1] <= 'Z'))) {
            const char *colon = memchr(p, ':', n);
            if (colon && p[n - 1] == ']') { p = end ? end + 1 : p + strlen(p); continue; }
        }
        float stamps[16];
        int ns = 0, off = 0, c;
        float t;
        while (ns < 16 && (c = parse_stamp(p + off, &t)) > 0) { stamps[ns++] = t; off += c; }
        const char *body = p + off;
        size_t bn = n - (size_t)off;
        while (bn && (*body == ' ' || *body == '\t')) { body++; bn--; }
        if (ns == 0) { push(l, -1.0f, body, bn); all_timed = 0; }
        else for (int i = 0; i < ns; i++) push(l, stamps[i], body, bn);
        any = 1;
        p = end ? end + 1 : p + strlen(p);
    }
    // trim trailing blank lines
    while (l->count && !l->lines[l->count - 1].text[0] && l->lines[l->count - 1].t < 0) {
        free(l->lines[--l->count].text);
    }
    if (any && all_timed && l->count > 1) qsort(l->lines, (size_t)l->count, sizeof *l->lines, cmp_line);
}

static char *join(const Lyrics *l, int stamps) {
    size_t cap = 64;
    for (int i = 0; i < l->count; i++) cap += strlen(l->lines[i].text) + 16;
    char *s = malloc(cap);
    size_t o = 0;
    for (int i = 0; i < l->count; i++) {
        if (stamps && l->lines[i].t >= 0) {
            int cs = (int)(l->lines[i].t * 100.0f + 0.5f);
            o += (size_t)snprintf(s + o, cap - o, "[%02d:%02d.%02d]", cs / 6000, (cs / 100) % 60, cs % 100);
        }
        o += (size_t)snprintf(s + o, cap - o, "%s\n", l->lines[i].text);
    }
    s[o] = 0;
    return s;
}

char *lyrics_to_lrc(const Lyrics *l) { return join(l, 1); }
char *lyrics_to_plain(const Lyrics *l) { return join(l, 0); }

bool lyrics_synced(const Lyrics *l) {
    for (int i = 0; i < l->count; i++) if (l->lines[i].t >= 0) return true;
    return false;
}

int lyrics_line_at(const Lyrics *l, float t) {
    int best = -1;
    for (int i = 0; i < l->count; i++) {
        if (l->lines[i].t < 0) continue;
        if (l->lines[i].t <= t + 0.05f) best = i;
        else break;
    }
    return best;
}
