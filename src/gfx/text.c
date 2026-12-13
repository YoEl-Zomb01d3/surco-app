#include "text.h"
#include "platform.h"

#include "rlgl.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#include "stb_truetype.h"
#pragma GCC diagnostic pop

#define FACE_CJK FACE_COUNT
#define ALL_FACES (FACE_COUNT + 1)
#define CACHE_MAX 64

static const char *FACE_FILES[ALL_FACES] = {
    "InterDisplay-SemiBold.ttf", "Inter-Regular.ttf", "Inter-Medium.ttf", "Inter-SemiBold.ttf",
    "JetBrainsMono-Medium.ttf", "NotoSans-ExtraCondensedExtraBold.ttf", "NotoSansCJKsc-Regular.otf",
};

typedef struct {
    unsigned char *data;
    size_t size;
    stbtt_fontinfo info;
    unsigned char *has; // 2 bits per BMP codepoint: 0 unknown, 1 no, 2 yes
    bool ok;
} FaceData;

typedef struct {
    int face, size, gen;
    unsigned last_used;
    Font font;
    bool used;
} CacheEntry;

static FaceData g_faces[ALL_FACES];
static CacheEntry g_cache[CACHE_MAX];
static int g_gen = 1;
static unsigned g_frame;

// Global codepoint set (sorted) and pending flag.
static int *g_cps;
static int g_ncps, g_capcps;
static unsigned char g_inset[0x110000 / 8];
static bool g_pending;

// ------------------------------------------------------------ utf8

int utf8_decode(const char *s, int *len) {
    const unsigned char *p = (const unsigned char *)s;
    if (p[0] < 0x80) { *len = 1; return p[0]; }
    if ((p[0] & 0xE0) == 0xC0 && (p[1] & 0xC0) == 0x80) { *len = 2; return ((p[0] & 0x1F) << 6) | (p[1] & 0x3F); }
    if ((p[0] & 0xF0) == 0xE0 && (p[1] & 0xC0) == 0x80 && (p[2] & 0xC0) == 0x80) {
        *len = 3; return ((p[0] & 0x0F) << 12) | ((p[1] & 0x3F) << 6) | (p[2] & 0x3F);
    }
    if ((p[0] & 0xF8) == 0xF0 && (p[1] & 0xC0) == 0x80 && (p[2] & 0xC0) == 0x80 && (p[3] & 0xC0) == 0x80) {
        *len = 4; return ((p[0] & 0x07) << 18) | ((p[1] & 0x3F) << 12) | ((p[2] & 0x3F) << 6) | (p[3] & 0x3F);
    }
    *len = 1;
    return 0xFFFD;
}

int utf8_encode(int cp, char out[4]) {
    if (cp < 0x80) { out[0] = (char)cp; return 1; }
    if (cp < 0x800) { out[0] = (char)(0xC0 | (cp >> 6)); out[1] = (char)(0x80 | (cp & 0x3F)); return 2; }
    if (cp < 0x10000) { out[0] = (char)(0xE0 | (cp >> 12)); out[1] = (char)(0x80 | ((cp >> 6) & 0x3F)); out[2] = (char)(0x80 | (cp & 0x3F)); return 3; }
    out[0] = (char)(0xF0 | (cp >> 18)); out[1] = (char)(0x80 | ((cp >> 12) & 0x3F)); out[2] = (char)(0x80 | ((cp >> 6) & 0x3F)); out[3] = (char)(0x80 | (cp & 0x3F));
    return 4;
}

int utf8_prev(const char *s, int pos) {
    if (pos <= 0) return 0;
    pos--;
    while (pos > 0 && ((unsigned char)s[pos] & 0xC0) == 0x80) pos--;
    return pos;
}

int utf8_count(const char *s) {
    int n = 0;
    for (; *s; s++) if (((unsigned char)*s & 0xC0) != 0x80) n++;
    return n;
}

// ------------------------------------------------------------ codepoint set

static bool in_set(int cp) { return cp >= 0 && cp < 0x110000 && (g_inset[cp >> 3] & (1 << (cp & 7))); }

static void add_cp(int cp) {
    if (cp < 32 || cp >= 0x110000 || in_set(cp)) return;
    g_inset[cp >> 3] |= (unsigned char)(1 << (cp & 7));
    if (g_ncps == g_capcps) {
        g_capcps = g_capcps ? g_capcps * 2 : 512;
        g_cps = realloc(g_cps, sizeof *g_cps * (size_t)g_capcps);
    }
    int i = g_ncps++;
    while (i > 0 && g_cps[i - 1] > cp) { g_cps[i] = g_cps[i - 1]; i--; }
    g_cps[i] = cp;
}

static bool g_cjk_tried;
static bool load_face(int f);

static bool face_has(int f, int cp) {
    if (f == FACE_CJK && !g_cjk_tried) { g_cjk_tried = true; load_face(FACE_CJK); } // 16 MB: only when needed
    FaceData *fd = &g_faces[f];
    if (!fd->ok) return false;
    if (cp >= 0x10000) return stbtt_FindGlyphIndex(&fd->info, cp) > 0;
    int byte = cp >> 2, shift = (cp & 3) * 2;
    int v = (fd->has[byte] >> shift) & 3;
    if (!v) {
        v = stbtt_FindGlyphIndex(&fd->info, cp) > 0 ? 2 : 1;
        fd->has[byte] |= (unsigned char)(v << shift);
    }
    return v == 2;
}

static bool load_face(int f) {
    char p[PATH_MAX_LEN];
    snprintf(p, sizeof p, "%s/fonts/%s", plat_assets_dir(), FACE_FILES[f]);
    FaceData *fd = &g_faces[f];
    fd->data = plat_read_file(p, &fd->size);
    if (!fd->has) fd->has = calloc(0x10000 / 4, 1);
    fd->ok = fd->data && stbtt_InitFont(&fd->info, fd->data, stbtt_GetFontOffsetForIndex(fd->data, 0));
    if (!fd->ok) fprintf(stderr, "surco: no se pudo cargar la fuente %s\n", p);
    return fd->ok;
}

bool text_init(void) {
    bool ok = true;
    for (int f = 0; f < FACE_COUNT; f++) if (!load_face(f)) ok = false;
    g_faces[FACE_CJK].has = calloc(0x10000 / 4, 1);
    for (int c = 32; c < 127; c++) add_cp(c);
    const char *extra = "áéíóúÁÉÍÓÚñÑüÜ¿¡·–—“”‘’…•×→←↑↓♥★°";
    for (const char *s = extra; *s;) { int l; add_cp(utf8_decode(s, &l)); s += l; }
    g_pending = false;
    return ok;
}

void text_shutdown(void) {
    for (int i = 0; i < CACHE_MAX; i++) if (g_cache[i].used) UnloadFont(g_cache[i].font);
    for (int f = 0; f < ALL_FACES; f++) { free(g_faces[f].data); free(g_faces[f].has); }
    free(g_cps);
}

bool text_pending(void) { return g_pending; }

void text_end_frame(void) {
    g_frame++;
    if (g_pending) { g_gen++; g_pending = false; }
}

// Builds the atlas for one face/size with the codepoints of the set the face can draw.
static Font build_font(int face, int size) {
    int *list = malloc(sizeof *list * (size_t)(g_ncps + 1));
    int n = 0;
    for (int i = 0; i < g_ncps; i++) {
        int cp = g_cps[i];
        if (face == FACE_CJK) {
            // only what some primary face is missing
            bool missing = false;
            for (int f = 0; f < FACE_COUNT && !missing; f++) if (!face_has(f, cp)) missing = true;
            if (missing && face_has(FACE_CJK, cp)) list[n++] = cp;
        } else if (cp == 32 || face_has(face, cp)) {
            list[n++] = cp;
        }
    }
    if (n == 0) list[n++] = 32;
    FaceData *fd = &g_faces[face];
    const char *ext = face == FACE_CJK ? ".otf" : ".ttf";
    Font font = LoadFontFromMemory(ext, fd->data, (int)fd->size, size, list, n);
    free(list);
    SetTextureFilter(font.texture, TEXTURE_FILTER_BILINEAR);
    return font;
}

static Font *get_font(int face, int size) {
    if (!g_faces[face].ok) return NULL;
    CacheEntry *free_slot = NULL, *oldest = NULL;
    for (int i = 0; i < CACHE_MAX; i++) {
        CacheEntry *e = &g_cache[i];
        if (!e->used) { if (!free_slot) free_slot = e; continue; }
        if (e->face == face && e->size == size) {
            if (e->gen != g_gen) {
                UnloadFont(e->font);
                e->font = build_font(face, size);
                e->gen = g_gen;
            }
            e->last_used = g_frame;
            return &e->font;
        }
        if (!oldest || e->last_used < oldest->last_used) oldest = e;
    }
    CacheEntry *e = free_slot;
    if (!e) { e = oldest; UnloadFont(e->font); }
    e->used = true;
    e->face = face;
    e->size = size;
    e->gen = g_gen;
    e->last_used = g_frame;
    e->font = build_font(face, size);
    return &e->font;
}

static int glyph_index(const Font *font, int cp) {
    int lo = 0, hi = font->glyphCount - 1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        int v = font->glyphs[mid].value;
        if (v == cp) return mid;
        if (v < cp) lo = mid + 1; else hi = mid - 1;
    }
    return -1;
}

static int size_px(float size) {
    int s = (int)lroundf(size);
    if (s < 6) s = 6;
    if (s > 220) s = 220;
    return s;
}

// Font metrics in units of the raylib font size (raylib sizes by ascent - descent,
// so faces with tall line metrics, like Noto CJK, come out smaller per em).
static float face_em(int f) { // em height per unit of font size
    const stbtt_fontinfo *i = &g_faces[f].info;
    return stbtt_ScaleForPixelHeight(i, 1) / stbtt_ScaleForMappingEmToPixels(i, 1);
}
static float face_ascent(int f) { // ascent per unit of font size
    int a, d, g;
    stbtt_GetFontVMetrics(&g_faces[f].info, &a, &d, &g);
    return a * stbtt_ScaleForPixelHeight(&g_faces[f].info, 1);
}

static bool g_last_cjk; // set by resolve(): the glyph came from the fallback face

// Resolves which atlas draws `cp`. Returns NULL when not available yet.
static const Font *resolve(Face f, int size, int cp, int *idx) {
    g_last_cjk = false;
    if (!in_set(cp)) { add_cp(cp); g_pending = true; return NULL; }
    if (face_has(f, cp) || cp == 32) {
        Font *font = get_font(f, size);
        if (font && (*idx = glyph_index(font, cp)) >= 0) return font;
        return NULL;
    }
    if (face_has(FACE_CJK, cp)) {
        // same em size as the primary face
        int cs = size_px(size * face_em(f) / face_em(FACE_CJK));
        Font *font = get_font(FACE_CJK, cs);
        if (font && (*idx = glyph_index(font, cp)) >= 0) { g_last_cjk = true; return font; }
    }
    return NULL;
}

// Vertical shift that puts a fallback glyph on the primary face's baseline.
static float cjk_dy(Face f, int px, const Font *font) {
    return px * face_ascent(f) - font->baseSize * face_ascent(FACE_CJK);
}

static float advance(const Font *font, int idx) {
    float a = (float)font->glyphs[idx].advanceX;
    return a > 0 ? a : font->recs[idx].width;
}


float text_width(Face f, float size, float spacing, const char *s) {
    if (!s) return 0;
    int px = size_px(size);
    float w = 0;
    int count = 0;
    while (*s) {
        int l, cp = utf8_decode(s, &l);
        s += l;
        if (cp == '\n') break;
        int idx;
        const Font *font = resolve(f, px, cp, &idx);
        w += font ? advance(font, idx) : px * 0.5f;
        count++;
    }
    if (count > 1) w += spacing * (float)(count - 1);
    return w;
}

static void draw_glyph(const Font *font, int idx, float x, float y, Color c) {
    float pad = (float)font->glyphPadding;
    Rectangle r = font->recs[idx];
    Rectangle src = {r.x - pad, r.y - pad, r.width + 2 * pad, r.height + 2 * pad};
    Rectangle dst = {x + font->glyphs[idx].offsetX - pad, y + font->glyphs[idx].offsetY - pad, src.width, src.height};
    DrawTexturePro(font->texture, src, dst, (Vector2){0, 0}, 0, c);
}

float text_draw(Face f, float size, float spacing, const char *s, Vector2 pos, Color c) {
    if (!s) return 0;
    int px = size_px(size);
    float x = roundf(pos.x), y = roundf(pos.y);
    float start = x;
    while (*s) {
        int l, cp = utf8_decode(s, &l);
        s += l;
        if (cp == '\n') break;
        int idx;
        const Font *font = resolve(f, px, cp, &idx);
        if (!font) { x += px * 0.5f + spacing; continue; }
        // CJK glyphs sit a bit high next to Latin ones in the fallback font
        float dy = g_last_cjk ? roundf(cjk_dy(f, px, font)) : 0;
        if (cp != ' ') draw_glyph(font, idx, roundf(x), y + dy, c);
        x += advance(font, idx) + spacing;
    }
    return x - start - (x > start ? spacing : 0);
}

float text_draw_fit(Face f, float size, float spacing, const char *s, Vector2 pos, float max_w, Color c) {
    if (!s) return 0;
    float w = text_width(f, size, spacing, s);
    if (w <= max_w) return text_draw(f, size, spacing, s, pos, c);
    float ell = text_width(f, size, spacing, "…");
    char buf[512];
    int n = 0;
    float acc = 0;
    const char *p = s;
    while (*p && n < (int)sizeof buf - 8) {
        int l;
        utf8_decode(p, &l);
        char one[8] = {0};
        memcpy(one, p, (size_t)l);
        float cw = text_width(f, size, spacing, one) + spacing;
        if (acc + cw + ell > max_w) break;
        memcpy(buf + n, p, (size_t)l);
        n += l;
        acc += cw;
        p += l;
    }
    while (n > 0 && buf[n - 1] == ' ') n--;
    memcpy(buf + n, "…", 4);
    return text_draw(f, size, spacing, buf, pos, c);
}

void text_draw_centered(Face f, float size, float spacing, const char *s, Vector2 center, Color c) {
    float w = text_width(f, size, spacing, s);
    text_draw(f, size, spacing, s, (Vector2){center.x - w / 2, center.y - size / 2}, c);
}

static bool is_cjk(int cp) {
    return (cp >= 0x2E80 && cp <= 0x9FFF) || (cp >= 0xAC00 && cp <= 0xD7AF) || (cp >= 0xF900 && cp <= 0xFAFF) || (cp >= 0xFF00 && cp <= 0xFFEF);
}

float text_wrap(Face f, float size, float spacing, float line_h, const char *s, Rectangle box, Color c, bool draw, int align) {
    if (!s) return 0;
    float y = box.y;
    const char *line = s;
    while (*line) {
        // find the longest prefix that fits
        const char *p = line, *brk = NULL;
        float w = 0, w_at_brk = 0;
        while (*p && *p != '\n') {
            int l, cp = utf8_decode(p, &l);
            char one[8] = {0};
            memcpy(one, p, (size_t)l);
            float cw = text_width(f, size, 0, one) + spacing;
            if (w + cw > box.width && p != line) {
                if (!brk) brk = p;
                break;
            }
            if (cp == ' ') { brk = p; w_at_brk = w; }
            else if (is_cjk(cp)) { brk = p + l; w_at_brk = w + cw; }
            w += cw;
            p += l;
        }
        const char *end;
        float lw;
        if (!*p || *p == '\n') { end = p; lw = w; }
        else { end = brk; lw = w_at_brk ? w_at_brk : w; }
        if (end == line) { int l; utf8_decode(line, &l); end = line + l; }
        if (draw) {
            char buf[1024];
            size_t n = (size_t)(end - line);
            if (n > sizeof buf - 1) n = sizeof buf - 1;
            memcpy(buf, line, n);
            buf[n] = 0;
            float x = box.x;
            if (align == 1) x = box.x + (box.width - lw) / 2;
            else if (align == 2) x = box.x + box.width - lw;
            text_draw(f, size, spacing, buf, (Vector2){x, y}, c);
        }
        y += line_h;
        line = end;
        while (*line == ' ') line++;
        if (*line == '\n') line++;
    }
    return y - box.y;
}

void text_draw_rotated(Face f, float size, float spacing, const char *s, Vector2 pos, float deg, Color c) {
    rlPushMatrix();
    rlTranslatef(pos.x, pos.y, 0);
    rlRotatef(deg, 0, 0, 1);
    text_draw(f, size, spacing, s, (Vector2){0, 0}, c);
    rlPopMatrix();
}

// ------------------------------------------------------------ uppercase

static int cp_upper(int c) {
    if (c >= 'a' && c <= 'z') return c - 32;
    if (c >= 0xE0 && c <= 0xFE && c != 0xF7) return c - 32;     // à..þ
    if (c == 0xFF) return 0x178;                                   // ÿ
    if ((c >= 0x101 && c <= 0x137 && (c & 1)) || (c >= 0x14B && c <= 0x177 && (c & 1))) return c - 1; // ā, ę, ő, ş...
    if ((c >= 0x13A && c <= 0x148 && !(c & 1)) || (c >= 0x17A && c <= 0x17E && !(c & 1))) return c - 1; // ł, ń, ž...
    if (c >= 0x3B1 && c <= 0x3C9 && c != 0x3C2) return c - 32;    // Greek
    if (c >= 0x430 && c <= 0x44F) return c - 32;                   // Cyrillic а..я
    if (c >= 0x450 && c <= 0x45F) return c - 80;                   // ѐ..џ
    return c;
}

const char *text_upper(const char *s, char *out, int cap) {
    int o = 0;
    while (*s && o < cap - 5) {
        int l;
        int cp = utf8_decode(s, &l);
        s += l;
        o += utf8_encode(cp_upper(cp), out + o);
    }
    out[o] = 0;
    return out;
}

float text_draw_upper(Face f, float size, float spacing, const char *s, Vector2 pos, float max_w, Color c) {
    char buf[512];
    text_upper(s, buf, sizeof buf);
    return max_w > 0 ? text_draw_fit(f, size, spacing, buf, pos, max_w, c) : text_draw(f, size, spacing, buf, pos, c);
}

float text_width_upper(Face f, float size, float spacing, const char *s) {
    char buf[512];
    return text_width(f, size, spacing, text_upper(s, buf, sizeof buf));
}
