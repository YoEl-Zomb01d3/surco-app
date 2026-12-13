// Now Playing: a full-screen sheet with the record, controls and synced lyrics.
#include "app.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static float g_angle, g_spin;
static int g_mode; // compact screens: 0 record, 1 lyrics
static bool g_export_menu;

// ------------------------------------------------------------ lyrics

typedef struct {
    const Track *t;
    int version, lang;
    float width, fs, ft;
    int n;
    float ys[2049];
} LyrLayout;
static LyrLayout g_lay;
static float g_lyr_scroll;
static const Track *g_lyr_track;

static void lyr_layout(const Track *t, const Lyrics *L, const Lyrics *Tr, float w, float fs, float ft) {
    if (g_lay.t == t && g_lay.version == PL.lyrics_version && g_lay.lang == PL.show_lang && g_lay.width == w && g_lay.fs == fs) return;
    g_lay = (LyrLayout){.t = t, .version = PL.lyrics_version, .lang = PL.show_lang, .width = w, .fs = fs, .ft = ft};
    int n = L->count < 2048 ? L->count : 2048;
    float y = 0;
    for (int i = 0; i < n; i++) {
        g_lay.ys[i] = y;
        const char *txt = L->lines[i].text;
        if (!txt[0]) { y += fs * 0.8f; continue; }
        y += text_wrap(FACE_DISPLAY, fs, -0.3f, fs * 1.22f, txt, (Rectangle){0, 0, w, 1e6}, BLANK, false, 0);
        if (Tr && i < Tr->count && Tr->lines[i].text[0]) y += 4 + text_wrap(FACE_BODY, ft, 0, ft * 1.4f, Tr->lines[i].text, (Rectangle){0, 0, w, 1e6}, BLANK, false, 0);
        y += fs * 0.6f;
    }
    g_lay.ys[n] = y;
    g_lay.n = n;
}

static void lang_pills(Rectangle r, Track *t) {
    int orig = lang_index(t->orig_lang);
    float x = r.x;
    char lbl[48];
    snprintf(lbl, sizeof lbl, "%s%s%s", T("Original"), orig >= 0 ? " · " : "", orig >= 0 ? LANGS[orig].tag : "");
    float w = text_width(FACE_MEDIUM, 13.5f, 0, lbl) + 28;
    if (ui_chip(lbl, (Rectangle){x, r.y, w, 32}, PL.show_lang < 0)) PL.show_lang = -1;
    x += w + 8;
    for (int i = 0; i < MAX_LANGS; i++) {
        if (i == orig || !(t->lang_mask & (1u << i))) continue;
        float cw = text_width(FACE_MEDIUM, 13.5f, 0, LANGS[i].name) + 28;
        if (x + cw > r.x + r.width) break;
        if (ui_chip(LANGS[i].name, (Rectangle){x, r.y, cw, 32}, PL.show_lang == i)) PL.show_lang = PL.show_lang == i ? -1 : i;
        x += cw + 8;
    }
}

static void lyrics_panel(Rectangle r, Track *t, float alpha) {
    int orig = lang_index(t->orig_lang);
    const Lyrics *L = orig >= 0 ? player_lyrics(orig) : NULL;
    if (!L || !L->count) {
        float y = r.y + r.height * 0.3f;
        text_draw(FACE_DISPLAY, T_TITLE, -0.3f, T("Sin letra todavía"), (Vector2){r.x, y}, ui_alpha(TH.text, alpha));
        text_wrap(FACE_BODY, T_BODY, 0, 22, T("Pégala en el Estudio, sincronízala con la barra espaciadora y agrega traducciones en otros idiomas."),
                  (Rectangle){r.x, y + 44, fminf(r.width, 420), 100}, ui_alpha(TH.text2, alpha), true, 0);
        float bw = ui_button_width(T("Agregar letra"), true);
        if (ui_button_icon(IC_EDIT, T("Agregar letra"), (Rectangle){r.x, y + 110, bw, 42}, BTN_SECONDARY)) app_open_studio(t);
        return;
    }
    lang_pills((Rectangle){r.x, r.y, r.width, 32}, t);
    const Lyrics *Tr = PL.show_lang >= 0 && PL.show_lang != orig ? player_lyrics(PL.show_lang) : NULL;
    bool synced = lyrics_synced(L);
    Rectangle body = {r.x, r.y + 56, r.width, r.height - 56};
    if (!synced) text_draw(FACE_MEDIUM, T_SMALL, 0, T("Letra sin sincronizar"), (Vector2){r.x + r.width - text_width(FACE_MEDIUM, T_SMALL, 0, T("Letra sin sincronizar")), r.y + 8}, TH.text3);
    float fs = UI.phone ? 22 : r.width > 520 ? 28 : 24, ft = UI.phone ? 15 : 16;
    lyr_layout(t, L, Tr, body.width, fs, ft);
    int cur = synced ? lyrics_line_at(L, player_time()) : -1;
    if (t != g_lyr_track) { g_lyr_scroll = 0; g_lyr_track = t; }
    static float manual;
    if (!synced) {
        if (ui_hover(body)) manual -= UI.wheel * 80;
        manual = clampf(manual, 0, fmaxf(0, g_lay.ys[g_lay.n] - body.height * 0.6f));
    }
    float target = synced ? (cur >= 0 ? g_lay.ys[cur] - body.height * 0.3f : 0) : manual;
    if (target < 0) target = 0;
    ui_follow(&g_lyr_scroll, target, UI.reduced ? 30 : 7, 0.3f);
    BeginScissorMode((int)body.x - 4, (int)body.y, (int)body.width + 8, (int)body.height);
    for (int i = 0; i < g_lay.n; i++) {
        float ly = body.y + g_lay.ys[i] - g_lyr_scroll;
        float bh = g_lay.ys[i + 1] - g_lay.ys[i];
        if (ly + bh < body.y - 20 || ly > body.y + body.height + 20) continue;
        const char *txt = L->lines[i].text;
        if (!txt[0]) continue;
        float dist = cur >= 0 ? fabsf((float)(i - cur)) : 0;
        float a = !synced ? 0.85f : i == cur ? 1.0f : i < cur ? 0.28f : clampf(0.5f - dist * 0.05f, 0.25f, 0.45f);
        float edge = fminf((ly - body.y) / 50.0f + 0.2f, (body.y + body.height - ly) / 90.0f);
        a *= clampf(edge, 0, 1) * alpha;
        Rectangle box = {body.x, ly, body.width, bh};
        bool hot = synced && L->lines[i].t >= 0 && ui_hover(box);
        if (hot) a = fmaxf(a, 0.8f * alpha);
        float h = text_wrap(FACE_DISPLAY, fs, -0.3f, fs * 1.22f, txt, (Rectangle){body.x, ly, body.width, 1e6}, ui_alpha(TH.text, a), true, 0);
        if (Tr && i < Tr->count && Tr->lines[i].text[0])
            text_wrap(FACE_BODY, ft, 0, ft * 1.4f, Tr->lines[i].text, (Rectangle){body.x, ly + h + 4, body.width, 1e6},
                      ui_alpha(i == cur ? TH.text : TH.text2, a * (i == cur ? 0.78f : 1)), true, 0);
        if (hot && ui_click(box)) player_seek(L->lines[i].t);
    }
    EndScissorMode();
}

// ------------------------------------------------------------ record & controls

static void artwork(Rectangle r, Track *t, float alpha) {
    bool disc = !UI.reduced;
    float spread = disc ? 1.42f : 1.0f;
    float S = fminf(r.width / spread, r.height);
    float x = r.x + (r.width - S * spread) / 2;
    Rectangle cov = {x, r.y + (r.height - S) / 2, S, S};
    if (disc) {
        float out = ui_anim(ui_id("np-out", 0), PL.playing ? 1 : 0.18f, 4.5f);
        ui_follow(&g_spin, PL.playing ? 1.0f : 0.0f, 2.2f, 0.002f); // platter spin-up / spin-down
        g_angle += UI.dt * (t->disc == DISC_CD ? 300 : 200) * g_spin;
        float R = S * 0.47f;
        art_disc(t, art_look_of(t), (Vector2){cov.x + S / 2 + S * 0.42f * out, cov.y + S / 2}, R, g_angle, alpha);
    }
    art_shadow((Rectangle){cov.x, cov.y + S * 0.03f, S, S}, 14, S * 0.07f, 0.55f * alpha);
    art_track_cover(t, cov, fmaxf(8, S * 0.035f), alpha);
}

static void controls(Rectangle r, Track *t) {
    // title row
    float fs = UI.phone ? 34 : 42;
    text_draw_upper(FACE_HEAVY, fs, -0.3f, lib_display_title(t), (Vector2){r.x - 1, r.y - fs * 0.16f}, r.width - 50, TH.text);
    Rectangle ah = {r.x, r.y + fs + 8, fminf(r.width - 50, text_width(FACE_BODY, 17, 0, lib_display_artist(t))), 24};
    bool hot = ui_hover(ah);
    text_draw_fit(FACE_BODY, 17, 0, lib_display_artist(t), (Vector2){r.x, ah.y}, r.width - 50, hot ? TH.text : TH.text2);
    if (ui_click(ah)) app_open_artist(lib_display_artist(t));
    if (ui_icon_button(t->fav ? IC_HEART_FILL : IC_HEART, (Vector2){r.x + r.width - 18, r.y + 22}, 19, BTN_GHOST)) app_toggle_fav(t);
    float y = r.y + fs + 50;
    comp_progress((Rectangle){r.x, y, r.width, 40}, t);
    y += 64;
    float cx = r.x + r.width / 2, cy = y + 30;
    float gap = fminf(70, r.width / 5.2f);
    Color sh = PL.shuffle ? TH.text : TH.text3, rp = PL.repeat != REPEAT_OFF ? TH.text : TH.text3;
    if (ui_icon_button(IC_SHUFFLE, (Vector2){cx - gap * 2, cy}, 19, BTN_GHOST)) player_toggle_shuffle();
    icon_draw(IC_SHUFFLE, (Vector2){cx - gap * 2, cy}, 17, sh);
    if (PL.shuffle) DrawCircleV((Vector2){cx - gap * 2, cy + 16}, 2, TH.text);
    if (ui_icon_button(IC_PREV, (Vector2){cx - gap, cy}, 22, BTN_GHOST)) player_prev();
    if (ui_icon_button(PL.playing ? IC_PAUSE : IC_PLAY, (Vector2){cx, cy}, 30, BTN_PRIMARY)) player_toggle();
    if (ui_icon_button(IC_NEXT, (Vector2){cx + gap, cy}, 22, BTN_GHOST)) player_next();
    Icon ri = PL.repeat == REPEAT_ONE ? IC_REPEAT_ONE : IC_REPEAT;
    if (ui_icon_button(ri, (Vector2){cx + gap * 2, cy}, 19, BTN_GHOST)) player_cycle_repeat();
    icon_draw(ri, (Vector2){cx + gap * 2, cy}, 17, rp);
    if (PL.repeat != REPEAT_OFF) DrawCircleV((Vector2){cx + gap * 2, cy + 16}, 2, TH.text);
}

// ------------------------------------------------------------ sheet

static void header(Rectangle r, Track *t) {
    float cy = r.y + 32, m = LAY.margin;
    if (ui_icon_button(IC_CHEVRON_DOWN, (Vector2){r.x + m + 4, cy}, 20, BTN_SECONDARY)) app_open_nowplaying(false);
    const char *ctx = t->album[0] ? t->album : T("Sencillo");
    float w1 = text_width(FACE_MEDIUM, T_SMALL, 0, T("Reproduciendo"));
    if (!UI.phone) {
        w1 = text_width_upper(FACE_MONO, T_SMALL, 0.4f, T("Reproduciendo"));
        comp_kicker(T("Reproduciendo"), (Vector2){r.x + (r.width - w1) / 2, cy - 19}, 0, TH.brand);
        float w2 = fminf(text_width(FACE_MEDIUM, 14, 0, ctx), r.width * 0.4f);
        text_draw_fit(FACE_MEDIUM, 14, 0, ctx, (Vector2){r.x + (r.width - w2) / 2, cy + 1}, r.width * 0.4f, TH.text);
    }
    float rx = r.x + r.width - m;
    if (ui_icon_button(IC_EXPORT, (Vector2){rx - 20, cy}, 20, BTN_SECONDARY)) g_export_menu = !g_export_menu;
    rx -= 50;
    if (UI.compact) {
        if (ui_icon_button(IC_EDIT, (Vector2){rx - 20, cy}, 20, BTN_SECONDARY)) app_open_studio(t);
    } else {
        float bw = ui_button_width(T("Personalizar"), true);
        if (ui_button_icon(IC_EDIT, T("Personalizar"), (Rectangle){rx - bw, cy - 20, bw, 40}, BTN_SECONDARY)) app_open_studio(t);
    }
}

void nowplaying_show_export(bool open) { g_export_menu = open; }

// Drawn after everything else in the sheet, so nothing paints over it.
static void export_menu(Rectangle r, Track *t) {
    if (!g_export_menu) return;
    float cy = r.y + 32, m = LAY.margin;
    float rx = r.x + r.width - m;
    float mw = fmaxf(270, ui_button_width(T("Exportar paquete .surco"), true) + 24);
    Rectangle menu = {fmaxf(r.x + 8, rx - mw), cy + 30, mw, 124};
    ui_layer(4);
    ui_overlay(menu);
    art_shadow(menu, 14, 30, TH.dark ? 0.7f : 0.3f);
    Rectangle f = ui_key(menu, 14, TH.dark ? TH.surface2 : TH.surface, 0);
    if (ui_button_icon(IC_EXPORT, T("Exportar MP3"), (Rectangle){f.x + 8, f.y + 8, f.width - 16, 48}, BTN_GHOST)) { g_export_menu = false; app_export(t, false); }
    if (ui_button_icon(IC_DISC, T("Exportar paquete .surco"), (Rectangle){f.x + 8, f.y + 60, f.width - 16, 48}, BTN_GHOST)) { g_export_menu = false; app_export(t, true); }
    // a click anywhere else closes it (the export button toggles it itself)
    if (UI.pressed && !CheckCollisionPointRec(UI.mouse, menu) && !CheckCollisionPointRec(UI.mouse, (Rectangle){rx - 44, cy - 24, 48, 48})) g_export_menu = false;
    ui_layer(3);
}

void view_nowplaying(Rectangle r, float alpha) {
    Track *t = PL.cur;
    if (!t) return;
    DrawRectangleRec(r, ui_alpha(TH.bg, alpha));
    // a hint of the cover's color, kept dark and quiet
    art_blur_bg(t, r, (TH.dark ? 0.32f : 0.22f) * alpha);
    DrawRectangleGradientV((int)r.x, (int)r.y, (int)r.width, (int)r.height, ui_alpha(TH.bg, 0.55f * alpha), ui_alpha(TH.bg, 0.95f * alpha));
    if (alpha < 0.5f) return;
    header(r, t);
    float m = LAY.margin;
    Rectangle body = {r.x + m, r.y + 80, r.width - 2 * m, r.height - 80 - (UI.compact ? 16 : 36)};
    bool wide = body.width >= 900;
    if (wide) {
        float lw = body.width * 0.46f;
        float ctrl_h = 210;
        Rectangle art = {body.x, body.y + 10, lw, body.height - ctrl_h - 20};
        artwork(art, t, 1);
        float S = fminf(art.width / (UI.reduced ? 1.0f : 1.42f), art.height);
        float cw = fminf(lw, fmaxf(S * (UI.reduced ? 1.0f : 1.42f), 380));
        controls((Rectangle){body.x + (lw - cw) / 2, body.y + body.height - ctrl_h, cw, ctrl_h}, t);
        float lx = body.x + lw + fminf(90, body.width * 0.07f);
        lyrics_panel((Rectangle){lx, body.y + 10, body.x + body.width - lx, body.height - 10}, t, 1);
        export_menu(r, t);
        return;
    }
    // compact: record or lyrics
    const char *modes[] = {T("Disco"), T("Letra")};
    float sw = fminf(260, body.width);
    ui_segmented(ui_id("np-mode", 0), (Rectangle){body.x + (body.width - sw) / 2, body.y, sw, 38}, modes, 2, &g_mode);
    Rectangle rest = {body.x, body.y + 58, body.width, body.height - 58};
    if (g_mode == 0) {
        float ctrl_h = 200;
        artwork((Rectangle){rest.x, rest.y, rest.width, rest.height - ctrl_h - 16}, t, 1);
        controls((Rectangle){rest.x, rest.y + rest.height - ctrl_h, rest.width, ctrl_h}, t);
    } else {
        lyrics_panel(rest, t, 1);
    }
    export_menu(r, t);
}
