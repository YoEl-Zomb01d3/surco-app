// Studio: how a song looks (cover, record, colors), its data, its lyrics in
// several languages with tap-to-sync, and export. Saves automatically.
#include "app.h"
#include "imaging.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_LINES 2048

static struct {
    Track *t;
    char title[160], artist[160], album[160], genre[64], year[8], trackno[8];
    TextArea text[MAX_LANGS];
    bool has[MAX_LANGS];
    float times[MAX_LINES];
    int ntimes;
    int tab;
    bool dirty;
    float dirty_t;
    bool sync;
    int sync_line;
    bool add_menu;
    bool confirm_delete;
    bool picker;
    int panel;     // 0 design, 1 data, 2 lyrics, 3 export
    Scroll scroll, picker_scroll;
    float content_h;
    float angle;
} S;

static const Color VINYL_COLORS[] = {
    {16, 16, 18, 255}, {58, 58, 62, 255}, {232, 228, 218, 255}, {128, 28, 36, 255},
    {28, 40, 92, 255}, {24, 70, 52, 255}, {196, 128, 40, 255}, {120, 120, 128, 255},
};
static const char *VINYL_NAMES[] = {"Negro", "Grafito", "Hueso", "Vino", "Noche", "Botella", "Ámbar", "Humo"};
static const Color ACCENTS[] = {{232, 104, 80, 255}, {96, 128, 232, 255}, {236, 200, 90, 255}, {110, 196, 160, 255}, {176, 150, 230, 255}, {230, 230, 228, 255}};

static int line_count(const char *s) {
    if (!s || !*s) return 0;
    int n = 1;
    for (; *s; s++) if (*s == '\n') n++;
    return n;
}

static void mark_dirty(void) { S.dirty = true; S.dirty_t = 1.2f; }

void studio_open(Track *t) {
    if (S.t == t && t) return;
    for (int i = 0; i < MAX_LANGS; i++) textarea_free(&S.text[i]);
    int panel = S.panel;
    memset(&S, 0, sizeof S);
    S.panel = panel;
    S.t = t;
    APP.studio_track = t;
    if (!t) return;
    snprintf(S.title, sizeof S.title, "%s", t->title);
    snprintf(S.artist, sizeof S.artist, "%s", t->artist);
    snprintf(S.album, sizeof S.album, "%s", t->album);
    snprintf(S.genre, sizeof S.genre, "%s", t->genre);
    if (t->year) snprintf(S.year, sizeof S.year, "%d", t->year);
    if (t->track_no) snprintf(S.trackno, sizeof S.trackno, "%d", t->track_no);
    int orig = lang_index(t->orig_lang);
    for (int i = 0; i < MAX_LANGS; i++) {
        Lyrics l;
        if (!(t->lang_mask & (1u << i)) || !lib_load_lyrics(t, i, &l)) continue;
        char *plain = lyrics_to_plain(&l);
        size_t n = strlen(plain);
        if (n && plain[n - 1] == '\n') plain[n - 1] = 0;
        textarea_set(&S.text[i], plain);
        free(plain);
        S.has[i] = true;
        if (i == orig) {
            S.ntimes = l.count < MAX_LINES ? l.count : MAX_LINES;
            for (int k = 0; k < S.ntimes; k++) S.times[k] = l.lines[k].t;
        }
        lyrics_free(&l);
    }
    if (orig >= 0) S.has[orig] = true;
    S.tab = orig >= 0 ? orig : 0;
}

bool studio_save(void) {
    Track *t = S.t;
    if (!t || t->deleted || !S.dirty) return true;
    snprintf(t->title, sizeof t->title, "%s", S.title);
    snprintf(t->artist, sizeof t->artist, "%s", S.artist);
    snprintf(t->album, sizeof t->album, "%s", S.album);
    snprintf(t->genre, sizeof t->genre, "%s", S.genre);
    t->year = atoi(S.year);
    t->track_no = atoi(S.trackno);
    int orig = lang_index(t->orig_lang);
    for (int i = 0; i < MAX_LANGS; i++) {
        Lyrics l = {0};
        if (S.has[i] && S.text[i].text && S.text[i].text[0]) {
            lyrics_parse(&l, S.text[i].text);
            // timestamps from the sync tool belong to the original's lines
            if (i == orig) for (int k = 0; k < l.count; k++) l.lines[k].t = k < S.ntimes ? S.times[k] : -1;
            else for (int k = 0; k < l.count; k++) l.lines[k].t = -1;
        }
        // keep empty lines too: they separate verses and keep translations aligned
        lib_save_lyrics(t, i, &l);
        lyrics_free(&l);
    }
    bool ok = lib_save_meta(t);
    if (PL.cur == t) player_reload_lyrics();
    S.dirty = false;
    return ok;
}

void studio_dialog_result(DialogKind kind, const char *path) {
    if (!S.t) return;
    char err[200];
    if (kind == DLG_OPEN_IMAGE) {
        if (lib_set_cover(S.t, path, err, sizeof err)) ui_toast(T("Portada actualizada"));
        else ui_toast(err);
    } else if (kind == DLG_OPEN_LYRICS) {
        size_t n;
        char *txt = (char *)plat_read_file(path, &n);
        if (!txt) { ui_toast(T("No se pudo leer la letra")); return; }
        Lyrics l = {0};
        lyrics_parse(&l, txt);
        free(txt);
        char *plain = lyrics_to_plain(&l);
        size_t pl = strlen(plain);
        if (pl && plain[pl - 1] == '\n') plain[pl - 1] = 0;
        textarea_set(&S.text[S.tab], plain);
        free(plain);
        S.has[S.tab] = true;
        if (S.tab == lang_index(S.t->orig_lang) && lyrics_synced(&l)) {
            S.ntimes = l.count < MAX_LINES ? l.count : MAX_LINES;
            for (int k = 0; k < S.ntimes; k++) S.times[k] = l.lines[k].t;
            ui_toast(T("Letra sincronizada importada (.lrc)"));
        } else {
            ui_toast(T("Letra importada"));
        }
        lyrics_free(&l);
        mark_dirty();
    }
}

// ------------------------------------------------------------ sync tool

static void sync_start(void) {
    int orig = lang_index(S.t->orig_lang);
    if (orig < 0 || !S.text[orig].text || !S.text[orig].text[0]) { ui_toast(T("Primero escribe o pega la letra original")); return; }
    S.panel = 2;
    studio_save();
    S.tab = orig;
    S.sync = true;
    S.sync_line = 0;
    int n = line_count(S.text[orig].text);
    S.ntimes = n < MAX_LINES ? n : MAX_LINES;
    for (int i = 0; i < S.ntimes; i++) S.times[i] = -1;
    if (PL.cur != S.t) player_play_track(S.t);
    player_seek(0);
    if (!PL.playing) player_toggle();
    ui_unfocus();
}

static void sync_skip_blank(const char *text) {
    // blank lines get the previous time so they do not need a tap
    while (S.sync_line < S.ntimes) {
        const char *p = text;
        for (int i = 0; i < S.sync_line && p; i++) { p = strchr(p, '\n'); if (p) p++; }
        if (p && (*p == '\n' || *p == 0)) { S.times[S.sync_line] = S.sync_line ? S.times[S.sync_line - 1] : 0; S.sync_line++; }
        else break;
    }
}

bool studio_shortcuts(void) {
    bool ctrl = IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL);
    if (ctrl && IsKeyPressed(KEY_S)) { S.dirty = true; if (studio_save()) ui_toast(T("Guardado")); return true; }
    if (!S.sync || !S.t) return false;
    int orig = lang_index(S.t->orig_lang);
    if (IsKeyPressed(KEY_SPACE) || IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_DOWN)) {
        if (S.sync_line < S.ntimes) {
            S.times[S.sync_line] = fmaxf(0, player_time() - 0.12f); // human reaction offset
            S.sync_line++;
            sync_skip_blank(S.text[orig].text);
            mark_dirty();
        }
        if (S.sync_line >= S.ntimes) { S.sync = false; studio_save(); ui_toast(T("¡Letra sincronizada!")); }
        return true;
    }
    if (IsKeyPressed(KEY_BACKSPACE) || IsKeyPressed(KEY_UP)) {
        if (S.sync_line > 0) {
            S.sync_line--;
            float back = S.sync_line > 0 ? S.times[S.sync_line - 1] : 0;
            S.times[S.sync_line] = -1;
            player_seek(fmaxf(0, back - 1.0f));
        }
        return true;
    }
    if (IsKeyPressed(KEY_ESCAPE)) { S.sync = false; studio_save(); ui_toast(T("Sincronización guardada hasta donde llegaste")); return true; }
    return false;
}

// ------------------------------------------------------------ sync panel

static void stamp_line(const char *text) {
    if (S.sync_line < S.ntimes) {
        S.times[S.sync_line] = fmaxf(0, player_time() - 0.12f);
        S.sync_line++;
        sync_skip_blank(text);
        mark_dirty();
    }
    if (S.sync_line >= S.ntimes) { S.sync = false; studio_save(); ui_toast(T("Letra sincronizada")); }
}

static void sync_panel(Rectangle r) {
    int orig = lang_index(S.t->orig_lang);
    const char *text = S.text[orig].text;
    ui_rrect(r, 16, TH.surface);
    float x = r.x + 20, y = r.y + 18;
    text_draw(FACE_BOLD, T_LARGE, 0, T("Sincronizando"), (Vector2){x, y}, TH.text);
    text_wrap(FACE_BODY, 14, 0, 20, T("Toca Espacio justo cuando empieza cada línea. ↑ o Retroceso deshace. Esc termina."),
              (Rectangle){x, y + 30, r.width - 40, 44}, TH.text2, true, 0);
    Rectangle wave = {x, y + 80, r.width - 40, 32};
    float len = player_length();
    comp_wave(S.t, wave, len > 0 ? player_time() / len : 0, TH.accent, ui_alpha(TH.text, 0.14f), true);
    for (int i = 0; i < S.ntimes; i++)
        if (S.times[i] >= 0 && len > 0) DrawRectangleRec((Rectangle){wave.x + wave.width * S.times[i] / len - 1, wave.y - 8, 2, 5}, TH.text);
    float top = y + 130, bottom = r.y + r.height - 74;
    float lh = 42, cy = top + (bottom - top) * 0.42f;
    BeginScissorMode((int)r.x, (int)top, (int)r.width, (int)(bottom - top));
    const char *p = text;
    for (int i = 0; p; i++) {
        const char *e = strchr(p, '\n');
        char line[512];
        int n = e ? (int)(e - p) : (int)strlen(p);
        if (n > 511) n = 511;
        memcpy(line, p, (size_t)n);
        line[n] = 0;
        float ly = cy + (i - S.sync_line) * lh;
        if (ly > top - lh && ly < bottom) {
            bool cur = i == S.sync_line;
            float a = cur ? 1 : clampf(0.55f - fabsf((float)(i - S.sync_line)) * 0.1f, 0.2f, 0.55f);
            if (cur) ui_rrect((Rectangle){r.x + 10, ly - 7, r.width - 20, lh - 2}, 10, TH.surface2);
            char tm[16] = "";
            if (i < S.ntimes && S.times[i] >= 0) fmt_time(S.times[i], tm, sizeof tm);
            text_draw(FACE_MONO, T_SMALL, 0, tm[0] ? tm : (cur ? "→" : "·"), (Vector2){x, ly + 4}, cur ? TH.text : TH.text3);
            text_draw_fit(cur ? FACE_BOLD : FACE_BODY, cur ? 19 : 16, 0, line[0] ? line : T("(pausa)"), (Vector2){x + 60, ly + (cur ? 0 : 2)}, r.width - 100, ui_alpha(TH.text, a));
        }
        p = e ? e + 1 : NULL;
    }
    EndScissorMode();
    float bw = ui_button_width(T("Marcar línea"), true);
    if (ui_button_icon(IC_CLOCK, T("Marcar línea"), (Rectangle){r.x + r.width - 20 - bw, r.y + r.height - 60, bw, 42}, BTN_PRIMARY)) stamp_line(text);
    if (ui_button(T("Terminar"), (Rectangle){x, r.y + r.height - 60, ui_button_width(T("Terminar"), false), 42}, BTN_SECONDARY)) { S.sync = false; studio_save(); }
}

// ------------------------------------------------------------ panels

static float field(const char *label, char *buf, int cap, const char *ph, Rectangle r) {
    text_draw(FACE_MEDIUM, T_SMALL, 0, label, (Vector2){r.x + 2, r.y}, TH.text2);
    bool ch = false;
    ui_field(ui_idp(buf, 1), (Rectangle){r.x, r.y + 22, r.width, 44}, buf, cap, ph, &ch);
    if (ch) mark_dirty();
    return 84;
}

static void reload_accent(Track *t) {
    char p[PATH_MAX_LEN];
    lib_path(t, "cover.jpg", p, sizeof p);
    size_t n;
    unsigned char *d = plat_read_file(p, &n);
    if (!d) return;
    Image img = LoadImageFromMemory(".jpg", d, (int)n);
    free(d);
    if (img.data) { t->accent = img_accent(img, t->title); UnloadImage(img); }
}

static float panel_design(Rectangle r) {
    Track *t = S.t;
    float x = r.x, y = r.y, w = r.width;
    ui_section(T("Portada"), (Vector2){x, y});
    y += 26;
    float cs = 88;
    art_track_cover(t, (Rectangle){x, y, cs, cs}, 8, 1);
    float bx = x + cs + 18, bw = fminf(200, w - cs - 18);
    if (ui_button_icon(IC_IMAGE, T("Cambiar portada"), (Rectangle){bx, y, bw, 40}, BTN_SECONDARY)) plat_dialog_start(DLG_OPEN_IMAGE, NULL);
    text_wrap(FACE_BODY, T_SMALL, 0, 18,
              t->cover_generated ? T("Ahora tiene una portada generada. Usa JPG o PNG cuadrada de 1400 × 1400 px o más (mínimo 600).")
                                 : T("JPG o PNG cuadrada, 1400 × 1400 px o más (mínimo 600). Si no es cuadrada se recorta al centro. También puedes arrastrarla."),
              (Rectangle){bx, y + 50, w - cs - 18, 60}, TH.text3, true, 0);
    y += cs + 30;
    if (t->disc == DISC_VINYL) {
        ui_section(T("Acabado"), (Vector2){x, y});
        y += 26;
        const char *fin[] = {T("Brillo"), T("Mate"), T("Transparente"), T("Mármol")};
        int f = t->finish;
        if (ui_segmented(ui_id("st-finish", 0), (Rectangle){x, y, fminf(w, 460), 38}, fin, 4, &f)) { t->finish = (DiscFinish)f; mark_dirty(); }
        y += 60;
        ui_section(T("Color del vinilo"), (Vector2){x, y});
        int sel = -1;
        int nc = sizeof VINYL_COLORS / sizeof *VINYL_COLORS;
        for (int i = 0; i < nc; i++) {
            Color c = VINYL_COLORS[i];
            if (c.r == t->vinyl.r && c.g == t->vinyl.g && c.b == t->vinyl.b) sel = i;
        }
        if (sel >= 0) text_draw(FACE_BODY, T_SMALL, 0, T(VINYL_NAMES[sel]), (Vector2){x + 130, y}, TH.text3);
        y += 26;
        for (int i = 0; i < nc; i++)
            if (ui_swatch((Rectangle){x + i * 40, y, 32, 32}, VINYL_COLORS[i], sel == i)) { t->vinyl = VINYL_COLORS[i]; mark_dirty(); }
        y += 56;
    }
    ui_section(T("Color de acento"), (Vector2){x, y});
    y += 26;
    bool aut = t->accent_auto;
    if (ui_toggle(ui_id("st-auto", 0), (Rectangle){x, y, 300, 30}, &aut)) {
        t->accent_auto = aut;
        if (aut) reload_accent(t);
        mark_dirty();
    }
    text_draw(FACE_BODY, 14, 0, T("Tomarlo de la portada"), (Vector2){x + 54, y + 6}, TH.text);
    y += 42;
    if (!t->accent_auto) {
        int na = sizeof ACCENTS / sizeof *ACCENTS;
        for (int i = 0; i < na; i++) {
            Color c = ACCENTS[i];
            bool on = c.r == t->accent.r && c.g == t->accent.g && c.b == t->accent.b;
            if (ui_swatch((Rectangle){x + i * 40, y, 32, 32}, c, on)) { t->accent = c; mark_dirty(); }
        }
        y += 48;
    }
    text_wrap(FACE_BODY, T_SMALL, 0, 18, T("El acento colorea la barra de progreso y la traducción activa mientras suena."), (Rectangle){x, y, w, 40}, TH.text3, true, 0);
    return y + 40 - r.y;
}

static float panel_data(Rectangle r) {
    Track *t = S.t;
    float x = r.x, y = r.y, w = r.width, g = 14;
    bool two = w > 440;
    y += field(T("Título"), S.title, sizeof S.title, T("Nombre de la canción"), (Rectangle){x, y, w, 0});
    if (two) {
        float hw = (w - g) / 2;
        field(T("Artista"), S.artist, sizeof S.artist, "", (Rectangle){x, y, hw, 0});
        y += field(T("Álbum"), S.album, sizeof S.album, T("Vacío si es un sencillo"), (Rectangle){x + hw + g, y, hw, 0});
        float q = (w - 2 * g) / 4;
        field(T("Género"), S.genre, sizeof S.genre, T("Pop, Rock…"), (Rectangle){x, y, q * 2, 0});
        field(T("Año"), S.year, sizeof S.year, "", (Rectangle){x + q * 2 + g, y, q, 0});
        y += field(T("Pista"), S.trackno, sizeof S.trackno, "", (Rectangle){x + q * 3 + 2 * g, y, q, 0});
    } else {
        y += field(T("Artista"), S.artist, sizeof S.artist, "", (Rectangle){x, y, w, 0});
        y += field(T("Álbum"), S.album, sizeof S.album, T("Vacío si es un sencillo"), (Rectangle){x, y, w, 0});
        y += field(T("Género"), S.genre, sizeof S.genre, T("Pop, Rock…"), (Rectangle){x, y, w, 0});
        float hw = (w - g) / 2;
        field(T("Año"), S.year, sizeof S.year, "", (Rectangle){x, y, hw, 0});
        y += field(T("Pista"), S.trackno, sizeof S.trackno, "", (Rectangle){x + hw + g, y, hw, 0});
    }
    y += 6;
    ui_section(T("Idioma original de la canción"), (Vector2){x, y});
    y += 28;
    int cols = w > 520 ? 5 : w > 360 ? 3 : 2;
    float cw = (w - (cols - 1) * 8) / cols;
    int orig = lang_index(t->orig_lang);
    for (int i = 0; i < MAX_LANGS; i++) {
        Rectangle b = {x + (i % cols) * (cw + 8), y + (i / cols) * 44, cw, 36};
        if (ui_chip(LANGS[i].name, b, orig == i) && orig != i) {
            snprintf(t->orig_lang, sizeof t->orig_lang, "%s", LANGS[i].code);
            S.has[i] = true;
            S.tab = i;
            mark_dirty();
        }
    }
    y += ((MAX_LANGS + cols - 1) / cols) * 44 + 10;
    return y - r.y;
}

static void add_language_menu(Rectangle anchor, Rectangle bounds) {
    ui_layer(3);
    int left = 0;
    for (int i = 0; i < MAX_LANGS; i++) left += !S.has[i];
    float mw = fminf(300, bounds.width), mh = 16 + ((left + 1) / 2) * 44;
    Rectangle m = {fminf(anchor.x, bounds.x + bounds.width - mw), anchor.y + anchor.height + 8, mw, mh};
    ui_overlay(m);
    art_shadow(m, 14, 26, 0.5f);
    ui_rrect(m, 14, TH.surface);
    ui_rrect_lines(m, 14, 1, TH.line);
    int k = 0;
    for (int i = 0; i < MAX_LANGS; i++) {
        if (S.has[i]) continue;
        Rectangle b = {m.x + 8 + (k % 2) * (mw - 16) / 2, m.y + 8 + (k / 2) * 44, (mw - 16) / 2 - 4, 40};
        if (ui_button(LANGS[i].name, b, BTN_GHOST)) {
            S.has[i] = true;
            S.tab = i;
            S.add_menu = false;
            if (!S.text[i].text) textarea_set(&S.text[i], "");
        }
        k++;
    }
    if (UI.pressed && !CheckCollisionPointRec(UI.mouse, m) && !CheckCollisionPointRec(UI.mouse, anchor)) S.add_menu = false;
    ui_layer(0);
}

static void panel_lyrics(Rectangle r) {
    Track *t = S.t;
    int orig = lang_index(t->orig_lang);
    if (S.sync) { sync_panel(r); return; }
    if (!S.has[S.tab]) S.tab = orig >= 0 ? orig : 0;
    // language chips: original first
    float x = r.x, y = r.y;
    Rectangle add = {0};
    for (int pass = 0; pass < 2; pass++) {
        for (int i = 0; i < MAX_LANGS; i++) {
            if (!S.has[i] || (pass == 0) != (i == orig)) continue;
            char lbl[48];
            snprintf(lbl, sizeof lbl, i == orig ? T("%s · original") : "%s", LANGS[i].name);
            float w = text_width(FACE_MEDIUM, 13.5f, 0, lbl) + 28;
            if (x + w > r.x + r.width - 110) { x = r.x; y += 42; }
            if (ui_chip(lbl, (Rectangle){x, y, w, 34}, S.tab == i)) S.tab = i;
            x += w + 8;
        }
    }
    if (orig >= 0) {
        add = (Rectangle){x, y, 104, 34};
        if (ui_button_icon(IC_PLUS, T("Idioma"), add, BTN_GHOST)) S.add_menu = !S.add_menu;
    }
    float ty = y + 48;
    float footer = 56;
    Rectangle area = {r.x, ty, r.width, fmaxf(160, r.y + r.height - ty - footer)};
    int hl = -1;
    if (S.tab == orig && PL.cur == t)
        for (int k = 0; k < S.ntimes; k++) if (S.times[k] >= 0 && S.times[k] <= player_time()) hl = k;
    char ph[220];
    if (S.tab == orig) snprintf(ph, sizeof ph, T("Pega aquí la letra original (%s), una línea por verso. Si pegas un .lrc con tiempos, se sincroniza sola."), LANGS[S.tab].name);
    else snprintf(ph, sizeof ph, T("Traducción al %s: una línea por cada línea del original, para que cada verso quede debajo del suyo."), LANGS[S.tab].name);
    if (ui_textarea(ui_id("lyrics", S.tab), area, &S.text[S.tab], ph, hl, S.tab == orig ? S.times : NULL, S.tab == orig ? S.ntimes : 0)) {
        mark_dirty();
        if (S.tab == orig && strchr(S.text[S.tab].text, '[')) { // pasted LRC: move the stamps out of the text
            Lyrics l = {0};
            lyrics_parse(&l, S.text[S.tab].text);
            if (lyrics_synced(&l)) {
                char *plain = lyrics_to_plain(&l);
                size_t pl = strlen(plain);
                if (pl && plain[pl - 1] == '\n') plain[pl - 1] = 0;
                textarea_set(&S.text[S.tab], plain);
                free(plain);
                S.ntimes = l.count < MAX_LINES ? l.count : MAX_LINES;
                for (int k = 0; k < S.ntimes; k++) S.times[k] = l.lines[k].t;
                ui_unfocus();
                ui_toast(T("Detecté tiempos LRC: letra sincronizada"));
            }
            lyrics_free(&l);
        }
    }
    // footer
    float fy = area.y + area.height + 12;
    int nl_orig = orig >= 0 ? line_count(S.text[orig].text) : 0;
    int nl = line_count(S.text[S.tab].text);
    char info[96];
    if (S.tab == orig) {
        int stamped = 0;
        for (int k = 0; k < S.ntimes && k < nl; k++) stamped += S.times[k] >= 0;
        snprintf(info, sizeof info, T("%d líneas · %d con tiempo"), nl, stamped);
    } else snprintf(info, sizeof info, T("%d de %d líneas"), nl, nl_orig);
    bool narrow = r.width < 560;
    if (!narrow) text_draw(FACE_BODY, T_SMALL, 0, info, (Vector2){r.x + 2, fy + 12}, (S.tab != orig && nl && nl != nl_orig) ? TH.danger : TH.text3);
    float bx = r.x + r.width;
    if (S.tab == orig) {
        float w1 = ui_button_width(T("Sincronizar"), true);
        if (ui_button_icon(IC_CLOCK, T("Sincronizar"), (Rectangle){bx - w1, fy, w1, 40}, BTN_PRIMARY)) sync_start();
        bx -= w1 + 8;
        const char *cl = narrow ? T("Copiar") : T("Copiar para traducir");
        float w2 = ui_button_width(cl, true);
        if (ui_button_icon(IC_COPY, cl, (Rectangle){bx - w2, fy, w2, 40}, BTN_GHOST)) {
            SetClipboardText(S.text[orig].text ? S.text[orig].text : "");
            ui_toast(T("Copiada. Tradúcela y pégala en otro idioma"));
        }
        bx -= w2 + 4;
    } else {
        float w1 = ui_button_width(T("Quitar"), true);
        if (ui_button_icon(IC_TRASH, T("Quitar"), (Rectangle){bx - w1, fy, w1, 40}, BTN_DANGER)) {
            S.has[S.tab] = false;
            textarea_set(&S.text[S.tab], "");
            S.tab = orig;
            mark_dirty();
        }
        bx -= w1 + 8;
    }
    if (!narrow || S.tab != orig) {
        float w3 = ui_button_width(".lrc", true);
        if (ui_button_icon(IC_FOLDER, ".lrc", (Rectangle){bx - w3, fy, w3, 40}, BTN_GHOST)) plat_dialog_start(DLG_OPEN_LYRICS, NULL);
    }
    if (S.add_menu) add_language_menu(add, r);
}

static float export_card(Rectangle r, const char *title, const char *body, const char *button, bool primary, bool pack) {
    ui_rrect(r, 16, TH.surface);
    text_draw(FACE_BOLD, T_LARGE, 0, title, (Vector2){r.x + 20, r.y + 18}, TH.text);
    float h = text_wrap(FACE_BODY, 14, 0, 21, body, (Rectangle){r.x + 20, r.y + 50, r.width - 40, 200}, TH.text2, true, 0);
    float bw = ui_button_width(button, true);
    if (ui_button_icon(IC_EXPORT, button, (Rectangle){r.x + 20, r.y + 66 + h, bw, 42}, primary ? BTN_PRIMARY : BTN_SECONDARY)) app_export(S.t, pack);
    return 130 + h;
}

static float panel_export(Rectangle r) {
    float y = r.y, g = 16;
    bool two = r.width > 620;
    float cw = two ? (r.width - g) / 2 : r.width;
    const char *mp3 = T("Portada, datos y letras dentro del archivo. Funciona en cualquier reproductor; si lo vuelves a abrir en Surco, recupera también el disco y la sincronización.");
    const char *pk = T("Todo junto para publicar en tu web: audio, portada, disco, colores, letras y traducciones. Quien lo importa en Surco lo ve exactamente así.");
    float h1 = text_wrap(FACE_BODY, 14, 0, 21, mp3, (Rectangle){0, 0, cw - 40, 200}, BLANK, false, 0);
    float h2 = text_wrap(FACE_BODY, 14, 0, 21, pk, (Rectangle){0, 0, cw - 40, 200}, BLANK, false, 0);
    float ch = 130 + fmaxf(h1, h2);
    export_card((Rectangle){r.x, y, cw, ch}, T("Paquete .surco"), pk, T("Exportar .surco"), true, true);
    if (two) export_card((Rectangle){r.x + cw + g, y, cw, ch}, "MP3", mp3, T("Exportar MP3"), false, false);
    else { y += ch + g; export_card((Rectangle){r.x, y, cw, ch}, "MP3", mp3, T("Exportar MP3"), false, false); }
    y += ch + 32;
    ui_divider(r.x, r.x + r.width, y);
    y += 20;
    if (!S.confirm_delete) {
        float bw = ui_button_width(T("Eliminar de la biblioteca"), true);
        if (ui_button_icon(IC_TRASH, T("Eliminar de la biblioteca"), (Rectangle){r.x, y, bw, 40}, BTN_DANGER)) S.confirm_delete = true;
    } else {
        text_draw(FACE_MEDIUM, 14, 0, T("¿Eliminarla? No se puede deshacer."), (Vector2){r.x, y + 11}, TH.text);
        float tx = r.x + text_width(FACE_MEDIUM, 14, 0, T("¿Eliminarla? No se puede deshacer.")) + 16;
        float w1 = ui_button_width(T("Sí, eliminar"), false), w2 = ui_button_width(T("Cancelar"), false);
        if (tx + w1 + w2 + 8 > r.x + r.width) { tx = r.x; y += 40; }
        if (ui_button(T("Sí, eliminar"), (Rectangle){tx, y, w1, 40}, BTN_DANGER)) {
            Track *gone = S.t;
            studio_open(NULL);
            app_delete_track(gone);
            app_go(VIEW_LIBRARY);
            return 0;
        }
        if (ui_button(T("Cancelar"), (Rectangle){tx + w1 + 8, y, w2, 40}, BTN_GHOST)) S.confirm_delete = false;
    }
    return y + 60 - r.y;
}

// ------------------------------------------------------------ preview & picker

static void preview(Rectangle r) {
    Track *t = S.t;
    ui_rrect(r, 20, TH.surface);
    Rectangle stage = ui_inset(r, UI.compact ? 18 : 28);
    stage.height -= 58;
    bool disc = !UI.reduced;
    float spread = disc ? 1.42f : 1;
    float s = fminf(stage.width / spread, stage.height);
    Rectangle cov = {stage.x + (stage.width - s * spread) / 2, stage.y + (stage.height - s) / 2, s, s};
    if (disc) {
        if (PL.cur == t && PL.playing) S.angle += UI.dt * (t->disc == DISC_CD ? 300 : 200); // turns only while it plays
        art_disc(t, art_look_of(t), (Vector2){cov.x + s / 2 + s * 0.42f, cov.y + s / 2}, s * 0.47f, S.angle, 1);
    }
    art_shadow((Rectangle){cov.x, cov.y + s * 0.03f, s, s}, 10, s * 0.06f, 0.5f);
    art_track_cover(t, cov, 8, 1);
    const char *styles[] = {T("Vinilo"), "CD", T("Picture disc")};
    int st = t->disc;
    Rectangle seg = {r.x + 18, r.y + r.height - 56, r.width - 36, 38};
    if (ui_segmented(ui_id("st-disc", 0), seg, styles, 3, &st)) { t->disc = (DiscStyle)st; mark_dirty(); }
}

static void picker_button(Rectangle r) {
    Track *t = S.t;
    bool hot = ui_hover(r);
    ui_rrect(r, r.height / 2, hot || S.picker ? TH.surface2 : TH.surface);
    art_track_cover(t, (Rectangle){r.x + 6, r.y + 6, r.height - 12, r.height - 12}, (r.height - 12) / 2, 1);
    char lbl[400];
    snprintf(lbl, sizeof lbl, "%s · %s", lib_display_title(t), lib_display_artist(t));
    text_draw_fit(FACE_MEDIUM, 14, 0, lbl, (Vector2){r.x + r.height + 2, r.y + r.height / 2 - 9}, r.width - r.height - 40, TH.text);
    icon_draw(IC_CHEVRON_DOWN, (Vector2){r.x + r.width - 20, r.y + r.height / 2}, 14, TH.text2);
    if (ui_click(r)) S.picker = !S.picker;
}

static void picker_menu(Rectangle anchor) {
    static TrackList list;
    TrackList *L = app_tracks(&list, 1, NULL, false, NULL);
    float w = fmaxf(anchor.width, 320), rh = 52;
    float h = fminf(L->count * rh + 12, UI.height * 0.6f);
    Rectangle m = {fminf(anchor.x, UI.width - w - 8), anchor.y + anchor.height + 8, w, h};
    ui_layer(3);
    ui_overlay(m);
    art_shadow(m, 14, 28, 0.5f);
    ui_rrect(m, 14, TH.surface);
    ui_rrect_lines(m, 14, 1, TH.line);
    float off = ui_scroll(ui_id("st-pick", 0), m, L->count * rh + 12, &S.picker_scroll);
    BeginScissorMode((int)m.x, (int)m.y + 4, (int)m.width, (int)m.height - 8);
    for (int i = 0; i < L->count; i++) {
        Rectangle row = {m.x + 6, m.y + 6 + i * rh - off, m.width - 12, rh};
        if (row.y + rh < m.y || row.y > m.y + m.height) continue;
        Track *t = L->items[i];
        if (ui_hover(row) || t == S.t) ui_rrect(row, 10, TH.surface2);
        art_track_cover(t, (Rectangle){row.x + 8, row.y + 8, 36, 36}, 6, 1);
        text_draw_fit(FACE_MEDIUM, 14, 0, lib_display_title(t), (Vector2){row.x + 56, row.y + 8}, row.width - 66, TH.text);
        text_draw_fit(FACE_BODY, T_SMALL, 0, lib_display_artist(t), (Vector2){row.x + 56, row.y + 27}, row.width - 66, TH.text2);
        if (ui_click(row)) { studio_save(); studio_open(t); S.picker = false; }
    }
    EndScissorMode();
    if (UI.pressed && !CheckCollisionPointRec(UI.mouse, m) && !CheckCollisionPointRec(UI.mouse, anchor)) S.picker = false;
    ui_layer(0);
}

void view_studio(Rectangle r) {
    if (!LIB.count) {
        comp_empty(r, T("Nada que editar aún"), T("Importa un MP3 y aquí le das portada, disco, letra y traducciones."), true);
        return;
    }
    if (!S.t || S.t->deleted) studio_open(APP.studio_track && !APP.studio_track->deleted ? APP.studio_track : LIB.items[LIB.count - 1]);
    if (S.dirty) {
        S.dirty_t -= UI.dt;
        if (S.dirty_t <= 0 && !UI.focus && !S.sync) studio_save();
    }
    float m = LAY.margin;
    float W = fminf(r.width - 2 * m, 1240);
    float x0 = r.x + (r.width - W) / 2;
    bool stacked = UI.compact || W < 900;
    float off = 0;
    if (stacked) off = ui_scroll(ui_id("st-scroll", 0), r, S.content_h, &S.scroll);
    BeginScissorMode((int)r.x, (int)r.y, (int)r.width, (int)r.height);
    float y = r.y + (UI.compact ? 30 : 40) - off;
    // header: title, song picker, save state
    float tfs = UI.phone ? 40 : 56;
    text_draw(FACE_MONO, T_SMALL, 0.4f, "04", (Vector2){x0, y - 14}, TH.brand);
    text_draw_upper(FACE_HEAVY, tfs, -0.4f, T("Estudio"), (Vector2){x0 - 1, y + 4 - tfs * 0.14f}, 0, TH.text);
    const char *state = S.sync ? T("Sincronizando") : S.dirty ? T("Guardando…") : T("Guardado");
    float sw = text_width(FACE_MEDIUM, T_SMALL, 0, state);
    if (!S.dirty && !S.sync) icon_draw(IC_CHECK, (Vector2){x0 + W - sw - 14, y + tfs / 2}, 12, TH.text3);
    text_draw(FACE_MEDIUM, T_SMALL, 0, state, (Vector2){x0 + W - sw, y + tfs / 2 - 8}, TH.text3);
    Rectangle pick;
    if (UI.phone) { y += tfs + 14; pick = (Rectangle){x0, y, W, 44}; y += 60; }
    else {
        float tw = text_width_upper(FACE_HEAVY, tfs, -0.4f, T("Estudio"));
        pick = (Rectangle){x0 + tw + 24, y + tfs / 2 - 22, fminf(380, W - tw - 24 - sw - 40), 44};
        y += tfs + 30;
    }
    picker_button(pick);

    const char *panels[] = {T("Diseño"), T("Datos"), T("Letra"), T("Exportar")};
    float content_end;
    if (!stacked) {
        float pw = fminf(W * 0.4f, 480);
        float bottom = r.y + r.height - 16;
        preview((Rectangle){x0, y, pw, fminf(bottom - y, pw + 60)});
        float px = x0 + pw + 40, pwid = W - pw - 40;
        ui_tabs(ui_id("st-tabs", 0), (Rectangle){px, y - 6, pwid, 40}, panels, 4, &S.panel);
        Rectangle body = {px, y + 54, pwid, bottom - y - 54};
        switch (S.panel) {
        case 0: panel_design(body); break;
        case 1: panel_data(body); break;
        case 2: panel_lyrics(body); break;
        default: panel_export(body); break;
        }
        content_end = bottom;
    } else {
        float ph = fminf(W * 0.62f, 320) + 60;
        preview((Rectangle){x0, y, W, ph});
        y += ph + 22;
        ui_tabs(ui_id("st-tabs", 0), (Rectangle){x0, y, W, 40}, panels, 4, &S.panel);
        y += 56;
        Rectangle body = {x0, y, W, 0};
        float h;
        switch (S.panel) {
        case 0: h = panel_design(body); break;
        case 1: h = panel_data(body); break;
        case 2: body.height = fmaxf(420, r.height * 0.7f); panel_lyrics(body); h = body.height; break;
        default: h = panel_export(body); break;
        }
        content_end = y + h;
    }
    EndScissorMode();
    S.content_h = content_end + off - r.y + 30;
    if (S.picker && S.t) picker_menu(pick);
}
