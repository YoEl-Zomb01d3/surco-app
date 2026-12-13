// The frame around the views: top navigation, floating player, bottom tabs on
// small screens, search, settings, help and the Now Playing sheet.
#include "app.h"
#include "devtools.h"

#include <math.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

static const char *NAV_NAMES[NAV_VIEWS] = {"Inicio", "Biblioteca", "Artistas", "Estudio"};
static const Icon NAV_ICONS[NAV_VIEWS] = {IC_HOME, IC_LIBRARY, IC_PERSON, IC_STUDIO};

static ViewId nav_of(ViewId v) {
    if (v == VIEW_ALBUM) return VIEW_LIBRARY;
    if (v == VIEW_ARTIST) return VIEW_ARTISTS;
    return v;
}

// ------------------------------------------------------------ brand

static float g_logo_angle;

static void wordmark(Vector2 c, bool small) {
    float fs = small ? 16 : 17, sp = 3.2f;
    float tw = text_width(FACE_DISPLAY, fs, sp, "SURCO");
    float disc = fs * 0.62f;
    float w = disc * 2 + 10 + tw;
    float x = c.x - w / 2;
    Vector2 dc = {x + disc, c.y};
    if (PL.playing) g_logo_angle += UI.dt * 180;
    DrawCircleV(dc, disc, TH.text);
    DrawCircleV(dc, disc * 0.36f, TH.accent);
    // a notch that shows the turn
    float a = g_logo_angle * DEG2RAD;
    DrawCircleV((Vector2){dc.x + cosf(a) * disc * 0.68f, dc.y + sinf(a) * disc * 0.68f}, disc * 0.09f, TH.bg);
    text_draw(FACE_DISPLAY, fs, sp, "SURCO", (Vector2){x + disc * 2 + 10, c.y - fs * 0.6f}, TH.text);
    Rectangle hit = {x, c.y - 16, w, 32};
    if (ui_click(hit)) app_go(VIEW_HOME);
}

// ------------------------------------------------------------ search

static TrackList g_search_list;

static void search_results(Rectangle field) {
    if (!APP.search[0] || UI.focus != ui_id("search", 0)) return;
    TrackList *L = app_tracks(&g_search_list, 1, APP.search, false, NULL);
    int shown = L->count < 7 ? L->count : 7;
    ui_layer(3);
    float w = fmaxf(field.width, fminf(420, UI.width - 2 * LAY.margin));
    float x = fminf(field.x, UI.width - LAY.margin - w);
    float h = shown ? shown * 56 + 12 : 60;
    Rectangle box = {x, field.y + field.height + 8, w, h};
    ui_overlay(box);
    art_shadow(box, 14, 30, 0.5f);
    ui_rrect(box, 14, TH.surface);
    ui_rrect_lines(box, 14, 1, TH.line);
    if (!shown) text_draw(FACE_BODY, T_BODY, 0, T("Nada coincide. Prueba con artista o álbum."), (Vector2){box.x + 18, box.y + 20}, TH.text2);
    if (APP.search_sel >= shown) APP.search_sel = shown - 1;
    if (APP.search_sel < 0) APP.search_sel = 0;
    for (int i = 0; i < shown; i++) {
        Rectangle r = {box.x + 6, box.y + 6 + i * 56, box.width - 12, 56};
        Track *t = L->items[i];
        if (ui_hover(r)) APP.search_sel = i;
        if (i == APP.search_sel) ui_rrect(r, 10, TH.surface2);
        art_track_cover(t, (Rectangle){r.x + 8, r.y + 8, 40, 40}, 6, 1);
        text_draw_fit(FACE_MEDIUM, T_BODY, 0, lib_display_title(t), (Vector2){r.x + 60, r.y + 9}, r.width - 72, TH.text);
        text_draw_fit(FACE_BODY, T_SMALL, 0, lib_display_artist(t), (Vector2){r.x + 60, r.y + 30}, r.width - 72, TH.text2);
        if (ui_click(r)) { app_play_tracks(L->items, L->count, i); ui_unfocus(); APP.search[0] = 0; APP.search_open = false; }
    }
    if (shown) {
        if (IsKeyPressed(KEY_DOWN)) APP.search_sel = (APP.search_sel + 1) % shown;
        if (IsKeyPressed(KEY_UP)) APP.search_sel = (APP.search_sel + shown - 1) % shown;
    }
    ui_layer(1);
}

static void search_field(Rectangle field) {
    unsigned sid = ui_id("search", 0);
    bool changed = false;
    Rectangle f = field;
    bool enter = ui_field(sid, f, APP.search, sizeof APP.search, T("Buscar canciones, artistas…"), &changed);
    if (changed) APP.search_sel = 0;
    if (enter && APP.search[0]) {
        TrackList *L = app_tracks(&g_search_list, 1, APP.search, false, NULL);
        if (L->count) {
            app_play_tracks(L->items, L->count, APP.search_sel < L->count ? APP.search_sel : 0);
            APP.search[0] = 0;
            APP.search_open = false;
            ui_unfocus();
        }
    }
    if (UI.focus != sid && !APP.search[0]) APP.search_open = false;
    search_results(field);
}

// ------------------------------------------------------------ top bar

static void top_bar(void) {
    Rectangle bar = {0, 0, (float)UI.width, LAY.top_h};
    ui_layer(1);
    ui_overlay(bar);
    DrawRectangleRec(bar, TH.bg);
    float cy = bar.height / 2, m = LAY.margin;
    float rx = UI.width - m;
    // right side: settings, import, search
    if (ui_icon_button(IC_SETTINGS, (Vector2){rx - 18, cy}, 18, BTN_GHOST)) APP.settings_open = !APP.settings_open;
    rx -= 44;
    if (UI.compact) {
        if (ui_icon_button(IC_PLUS, (Vector2){rx - 18, cy}, 18, BTN_GHOST)) app_request_import();
        rx -= 44;
    } else {
        float bw = text_width(FACE_MONO, 13.5f, 0, T("Importar")) + 60;
        if (ui_button(T("Importar"), (Rectangle){rx - bw, cy - 18, bw, 36}, BTN_BRACKET)) app_request_import();
        rx -= bw + 12;
    }
    if (APP.search_open) {
        float fw = UI.compact ? rx - m : fminf(300, rx - UI.width * 0.5f - 90);
        search_field((Rectangle){rx - fw, cy - 20, fw, 40});
    } else {
        if (ui_icon_button(IC_SEARCH, (Vector2){rx - 18, cy}, 18, BTN_GHOST)) { APP.search_open = true; ui_focus(ui_id("search", 0)); }
    }
    if (UI.compact) {
        if (!APP.search_open) wordmark((Vector2){m + 52, cy}, true);
    } else {
        // heavy uppercase sections; a raised block slides under the current one
        const float fs = 19, padx = 14;
        float x = m - padx, xs[NAV_VIEWS], ws[NAV_VIEWS];
        int cur = nav_of(APP.view);
        for (int v = 0; v < NAV_VIEWS; v++) {
            xs[v] = x;
            ws[v] = text_width_upper(FACE_HEAVY, fs, 0.3f, T(NAV_NAMES[v])) + padx * 2;
            x += ws[v] + 4;
        }
        float speed = UI.reduced ? 60 : 16;
        float ux = ui_anim(ui_id("nav-x", 0), xs[cur < NAV_VIEWS ? cur : 0], speed);
        float uw = ui_anim(ui_id("nav-w", 0), ws[cur < NAV_VIEWS ? cur : 0], speed);
        float a = ui_anim(ui_id("nav-a", 0), APP.np_open || cur >= NAV_VIEWS ? 0 : 1, 14);
        if (a > 0.01f) ui_key((Rectangle){ux, cy - 19, uw, 40}, 9, ui_alpha(TH.text, a), 0);
        for (int v = 0; v < NAV_VIEWS; v++) {
            Rectangle hit = {xs[v], cy - 19, ws[v], 40};
            bool hot = ui_hover(hit);
            float on = a * clampf(1 - fabsf(ux - xs[v]) / (ws[v] * 0.6f), 0, 1);
            float hk = ui_anim(ui_id("nav-h", v), hot ? 1 : 0, 22);
            Color c = ui_mix(ui_mix(TH.text3, TH.text, hk), TH.bg, on);
            text_draw_upper(FACE_HEAVY, fs, 0.3f, T(NAV_NAMES[v]), (Vector2){xs[v] + padx, cy - 19 + 20 - 3 - fs * 0.6f}, 0, c);
            if (ui_click(hit)) app_go((ViewId)v);
        }
        if ((!APP.search_open || UI.width > 1100) && x < UI.width / 2.0f - 70) wordmark((Vector2){UI.width / 2.0f, cy}, false);
    }
    ui_layer(0);
}

static void tab_bar(void) {
    if (!UI.compact) return;
    float h = LAY.bottom_h;
    Rectangle bar = {0, UI.height - h, (float)UI.width, h};
    ui_layer(1);
    ui_overlay(bar);
    DrawRectangleRec(bar, TH.bg);
    ui_divider(0, (float)UI.width, bar.y);
    float w = bar.width / NAV_VIEWS;
    int cur = nav_of(APP.view);
    // cells split by hairlines; the current one is a solid block that slides
    float ux = ui_anim(ui_id("tab-x", 0), (cur < NAV_VIEWS ? cur : 0) * w, UI.reduced ? 60 : 16);
    float a = ui_anim(ui_id("tab-a", 0), APP.np_open || cur >= NAV_VIEWS ? 0 : 1, 14);
    if (a > 0.01f) DrawRectangleRec((Rectangle){ux, bar.y + 1, w, h - 1}, ui_alpha(TH.text, a));
    for (int v = 1; v < NAV_VIEWS; v++) DrawRectangleRec((Rectangle){v * w, bar.y + 1, 1, h - 1}, TH.line);
    for (int v = 0; v < NAV_VIEWS; v++) {
        Rectangle b = {v * w, bar.y, w, h};
        float on = a * clampf(1 - fabsf(ux - b.x) / (w * 0.6f), 0, 1);
        Color c = ui_mix(TH.text2, TH.bg, on);
        icon_draw(NAV_ICONS[v], (Vector2){b.x + w / 2, b.y + 21}, 20, c);
        float tw = text_width_upper(FACE_HEAVY, 15, 0.3f, T(NAV_NAMES[v]));
        text_draw_upper(FACE_HEAVY, 15, 0.3f, T(NAV_NAMES[v]), (Vector2){b.x + fmaxf(4, (w - tw) / 2), b.y + 34}, w - 8, c);
        if (ui_click(b)) app_go((ViewId)v);
    }
    ui_layer(0);
}

// ------------------------------------------------------------ player bar

static float g_mini_angle;

static Rectangle player_rect(void) {
    float ph = UI.compact ? 64 : 74;
    float w = UI.compact ? UI.width - 16.0f : fminf(UI.width - 2 * LAY.margin, 920);
    return (Rectangle){(UI.width - w) / 2, UI.height - LAY.bottom_h - ph - (UI.compact ? 8 : 18), w, ph};
}

static void player_bar(void) {
    Track *t = PL.cur;
    if (!t) return;
    Rectangle r = player_rect();
    ui_layer(2);
    ui_overlay(r);
    art_shadow(r, 18, 26, TH.dark ? 0.5f : 0.18f);
    Rectangle face = ui_key(r, 16, TH.key, 0);
    float cy = face.y + face.height / 2;
    // progress hairline along the bottom edge
    float len = player_length();
    float p = len > 0 ? clampf(player_time() / len, 0, 1) : 0;
    Rectangle pr = {face.x + 18, face.y + face.height - 4, face.width - 36, 3};
    DrawRectangleRec(pr, ui_alpha(TH.text, 0.08f));
    DrawRectangleRec((Rectangle){pr.x, pr.y, pr.width * p, 3}, TH.brand);
    Rectangle seek_hit = {pr.x, pr.y - 6, pr.width, 10};
    if (ui_hover(seek_hit) && UI.pressed && len > 0) { UI.clicked_any = true; player_seek((UI.mouse.x - pr.x) / pr.width * len); }

    float cs = face.height - 16;
    Rectangle cov = {r.x + 8, face.y + 8, cs, cs};
    if (!UI.reduced && t->disc != DISC_CD) {
        // the record peeks out of the cover while it plays
        float out = ui_anim(ui_id("mini-out", 0), PL.playing ? 1 : 0, 8);
        if (PL.playing) g_mini_angle += UI.dt * 200;
        if (out > 0.01f) art_disc(t, art_look_of(t), (Vector2){cov.x + cs / 2 + cs * 0.3f * out, cy - 4 * 0}, cs * 0.46f, g_mini_angle, 1);
    }
    art_track_cover(t, cov, 8, 1);
    float tx = cov.x + cs + (UI.reduced || t->disc == DISC_CD ? 14 : 14 + cs * 0.3f);
    float right_w = UI.compact ? 96 : fminf(300, r.width * 0.34f);
    float ctrl_w = UI.compact ? 0 : 150;
    float info_w = r.width - (tx - r.x) - right_w - ctrl_w - 16;
    text_draw_fit(FACE_BOLD, T_BODY, 0, lib_display_title(t), (Vector2){tx, cy - 19}, info_w, TH.text);
    text_draw_fit(FACE_BODY, T_SMALL, 0, lib_display_artist(t), (Vector2){tx, cy + 2}, info_w, TH.text2);
    if (ui_click((Rectangle){r.x, r.y, tx - r.x + info_w, r.height})) app_open_nowplaying(true);

    if (UI.compact) {
        float x = r.x + r.width - 30;
        if (ui_icon_button(IC_NEXT, (Vector2){x, cy}, 18, BTN_GHOST)) player_next();
        if (ui_icon_button(PL.playing ? IC_PAUSE : IC_PLAY, (Vector2){x - 44, cy}, 20, BTN_PRIMARY)) player_toggle();
    } else {
        float cx = r.x + r.width / 2 + (tx - r.x) * 0.1f;
        cx = fmaxf(cx, tx + info_w + 75);
        if (ui_icon_button(IC_PREV, (Vector2){cx - 48, cy}, 17, BTN_GHOST)) player_prev();
        if (ui_icon_button(PL.playing ? IC_PAUSE : IC_PLAY, (Vector2){cx, cy}, 21, BTN_PRIMARY)) player_toggle();
        if (ui_icon_button(IC_NEXT, (Vector2){cx + 48, cy}, 17, BTN_GHOST)) player_next();
        float x = r.x + r.width - 20;
        if (r.width > 700) {
            static float vol = -1;
            unsigned vid = ui_id("vol", 0);
            if (UI.active != vid) vol = PL.volume;
            if (ui_slider(vid, (Rectangle){x - 80, cy - 7, 80, 14}, &vol, TH.brand)) player_set_volume(vol);
            icon_draw(PL.muted || PL.volume < 0.01f ? IC_MUTE : IC_VOLUME, (Vector2){x - 100, cy}, 17, TH.text2);
            x -= 122;
        }
        if (ui_icon_button(IC_LYRICS, (Vector2){x - 14, cy}, 16, BTN_GHOST)) app_open_nowplaying(true);
        if (ui_icon_button(t->fav ? IC_HEART_FILL : IC_HEART, (Vector2){x - 50, cy}, 16, BTN_GHOST)) app_toggle_fav(t);
        char a[16], b[16], tt[40];
        fmt_time(player_time(), a, sizeof a);
        fmt_time(len, b, sizeof b);
        snprintf(tt, sizeof tt, "%s / %s", a, b);
        float tw = text_width(FACE_MONO, T_SMALL, 0, tt);
        if (x - 78 - tw > cx + 80) text_draw(FACE_MONO, T_SMALL, 0, tt, (Vector2){x - 76 - tw, cy - 8}, TH.text3);
    }
    ui_layer(0);
}

// ------------------------------------------------------------ popovers

static void settings_popover(void) {
    float k = ui_anim(ui_id("settings", 0), APP.settings_open ? 1 : 0, 24);
    if (k < 0.01f) return;
    float w = fminf(340, UI.width - 16.0f), h = 478;
    Rectangle r = {UI.width - LAY.margin - w + (UI.compact ? LAY.margin - 8 : 0), LAY.top_h - 4 + (1 - k) * -8, w, h};
    ui_layer(4);
    ui_overlay(r);
    art_shadow(r, 16, 34, 0.55f * k);
    ui_rrect(r, 16, ui_alpha(TH.surface, k));
    ui_rrect_lines(r, 16, 1, ui_alpha(TH.line, k));
    if (k < 0.6f) { ui_layer(0); return; }
    float x = r.x + 20, y = r.y + 18, iw = r.width - 40;
    text_draw(FACE_BOLD, T_LARGE, 0, T("Ajustes"), (Vector2){x, y}, TH.text);
    y += 40;
    ui_section(T("Animaciones"), (Vector2){x, y});
    y += 22;
    int m = APP.set.motion;
    const char *ml[] = {T("Completas"), T("Simples")};
    if (ui_segmented(ui_id("set-motion", 0), (Rectangle){x, y, iw, 38}, ml, 2, &m)) app_set_motion((Motion)m);
    y += 46;
    text_wrap(FACE_BODY, T_SMALL, 0, 18, m == MOTION_FULL ? T("Discos que giran, carrusel 3D y transiciones.") : T("Portadas quietas y cambios directos. Más liviano."),
              (Rectangle){x, y, iw, 40}, TH.text3, true, 0);
    y += 34;
    ui_section(T("Tema"), (Vector2){x, y});
    y += 22;
    int d = APP.set.dark ? 0 : 1;
    const char *dl[] = {T("Oscuro"), T("Claro")};
    if (ui_segmented(ui_id("set-theme", 0), (Rectangle){x, y, iw, 38}, dl, 2, &d)) app_set_dark(d == 0);
    y += 56;
    // Interface language, each shown in its own language. "Auto" follows the system.
    ui_section(T("Idioma"), (Vector2){x, y});
    y += 22;
    float cw = (iw - 16) / 3;
    for (int i = 0; i <= UI_LANGS; i++) {
        Rectangle b = {x + (i % 3) * (cw + 8), y + (i / 3) * 40, cw, 34};
        const char *code = i == 0 ? "" : UI_LANG_CODES[i - 1];
        const char *name = i == 0 ? T("Automático") : LANGS[lang_index(code)].name;
        bool on = !strcmp(APP.set.lang, code);
        if (ui_chip(name, b, on) && !on) app_set_lang(code);
    }
    y += ((UI_LANGS + 1 + 2) / 3) * 40 + 16;
    ui_divider(r.x, r.x + r.width, y - 6);
    if (ui_button_icon(IC_FOLDER, T("Abrir carpeta"), (Rectangle){x - 6, y + 2, iw / 2 - 2, 38}, BTN_GHOST)) {
        char p[PATH_MAX_LEN];
        snprintf(p, sizeof p, "%s/library", plat_data_dir());
        plat_open_folder(p);
    }
    if (ui_button(T("Atajos  ·  F1"), (Rectangle){x + iw / 2 + 2, y + 2, iw / 2, 38}, BTN_GHOST)) { APP.help_open = true; APP.settings_open = false; }
    if (UI.pressed && !CheckCollisionPointRec(UI.mouse, r) && !CheckCollisionPointRec(UI.mouse, (Rectangle){UI.width - LAY.margin - 44, 0, 52, LAY.top_h}))
        APP.settings_open = false;
    ui_layer(0);
}

static void help_overlay(void) {
    float k = ui_anim(ui_id("help", 0), APP.help_open ? 1 : 0, 24);
    if (k < 0.01f) return;
    ui_layer(5);
    Rectangle full = {0, 0, (float)UI.width, (float)UI.height};
    ui_overlay(full);
    DrawRectangleRec(full, ui_alpha(C_BLACK, 0.55f * k));
    static const char *rows[][2] = {
        {"Espacio", "Reproducir / pausar"}, {"← →", "Retroceder / adelantar 5 s"}, {"Ctrl + ← →", "Canción anterior / siguiente"},
        {"↑ ↓", "Volumen"}, {"L", "Abrir o cerrar Reproduciendo"}, {"T", "Cambiar traducción"}, {"F", "Favorita"},
        {"S  ·  R", "Aleatorio  ·  Repetir"}, {"M", "Silenciar"}, {"Ctrl + 1…4", "Inicio, Biblioteca, Artistas, Estudio"},
        {"Ctrl + F  ·  /", "Buscar"}, {"Ctrl + O", "Importar MP3 o .surco"}, {"Ctrl + E", "Exportar MP3 (Shift: .surco)"},
        {"Ctrl + S", "Guardar en el Estudio"}, {"Ctrl + D", "Tema claro / oscuro"}, {"F11", "Pantalla completa"}, {"Esc", "Cerrar / volver"},
    };
    int n = sizeof rows / sizeof *rows;
    float w = fminf(560, UI.width - 24.0f), h = fminf(110 + n * 30, UI.height - 24.0f);
    Rectangle r = {(UI.width - w) / 2, (UI.height - h) / 2 + (1 - k) * 12, w, h};
    ui_rrect(r, 18, ui_alpha(TH.surface, k));
    text_draw(FACE_DISPLAY, T_TITLE, -0.3f, T("Atajos de teclado"), (Vector2){r.x + 28, r.y + 26}, ui_alpha(TH.text, k));
    float keyw = UI.phone ? 120 : 170;
    BeginScissorMode((int)r.x, (int)r.y + 76, (int)r.width, (int)r.height - 90);
    for (int i = 0; i < n; i++) {
        float y = r.y + 84 + i * 30;
        text_draw(FACE_MONO, T_SMALL, 0, T(rows[i][0]), (Vector2){r.x + 28, y + 2}, ui_alpha(TH.text2, k));
        text_draw_fit(FACE_BODY, T_BODY, 0, T(rows[i][1]), (Vector2){r.x + 28 + keyw, y}, r.width - keyw - 56, ui_alpha(TH.text, k));
    }
    EndScissorMode();
    if (ui_icon_button(IC_CLOSE, (Vector2){r.x + r.width - 36, r.y + 40}, 18, BTN_GHOST) ||
        (UI.pressed && !CheckCollisionPointRec(UI.mouse, r)))
        APP.help_open = false;
    ui_layer(0);
}

static void import_progress(void) {
    if (!APP.importing) return;
    char msg[96];
    int cur = APP.import_done + 1 > APP.import_total ? APP.import_total : APP.import_done + 1;
    snprintf(msg, sizeof msg, T("Importando %d de %d"), cur, APP.import_total);
    float w = text_width(FACE_MEDIUM, 14, 0, msg) + 54;
    Rectangle r = {(UI.width - w) / 2, LAY.top_h + 6, w, 36};
    ui_rrect(r, 18, TH.surface2);
    ui_keep_alive(); // spinner
    DrawRing((Vector2){r.x + 20, r.y + 18}, 6, 8, UI.time * 360, UI.time * 360 + 260, 24, TH.text);
    text_draw(FACE_MEDIUM, 14, 0, msg, (Vector2){r.x + 36, r.y + 10}, TH.text);
}

// ------------------------------------------------------------ frame

static void draw_view(Rectangle area) {
    switch (APP.view) {
    case VIEW_HOME: view_home(area); break;
    case VIEW_LIBRARY: view_library(area); break;
    case VIEW_ARTISTS: view_artists(area); break;
    case VIEW_STUDIO: view_studio(area); break;
    case VIEW_ALBUM: view_album(area); break;
    case VIEW_ARTIST: view_artist(area); break;
    default: break;
    }
}

void shell_frame(void) {
    ui_begin();
    lib_thumb_budget_reset();
    app_update();
    ClearBackground(TH.bg);
    // the playing song tints the top of the window, faintly
    float glow = ui_anim(ui_id("ambient", 0), PL.cur ? (PL.playing ? 1.0f : 0.55f) : 0, 3);
    if (glow > 0.01f) {
        float w = UI.width, h = UI.height;
        art_glow((Rectangle){w * 0.25f, -h * 0.55f, w * 1.0f, h * 1.0f}, ui_alpha(TH.accent, (TH.dark ? 0.13f : 0.09f) * glow));
    }

    LAY.margin = UI.phone ? 16 : UI.compact ? 24 : 40;
    LAY.top_h = UI.compact ? 56 : 68;
    LAY.bottom_h = UI.compact ? 62 : 0;
    float player_space = PL.cur ? (UI.compact ? 64 + 16 : 74 + 30) : 0;
    LAY.content = (Rectangle){0, LAY.top_h, (float)UI.width, UI.height - LAY.top_h - LAY.bottom_h - player_space};

    APP.view_t = UI.reduced ? 1 : fminf(1, APP.view_t + UI.dt * 7);
    if (APP.view_t < 1) ui_keep_alive();
    if (APP.enter_t < 1.2f) { APP.enter_t += UI.dt; ui_keep_alive(); }
    float np_target = APP.np_open && PL.cur ? 1.0f : 0.0f;
    if (!PL.cur) APP.np_open = false;
    ui_follow(&APP.np_t, np_target, UI.reduced ? 40 : 13, 0.002f);

    if (APP.np_t < 1) {
        float e = ease_out(APP.view_t);
        Rectangle area = LAY.content;
        area.y += (1 - e) * 10;
        draw_view(area);
        if (e < 1) DrawRectangleRec(LAY.content, ui_alpha(TH.bg, 1 - e));
        top_bar();
        player_bar();
        tab_bar();
    }
    if (APP.np_t > 0) {
        float e = ease_out(APP.np_t);
        ui_layer(3);
        Rectangle sheet = {0, (1 - e) * UI.height * 0.35f, (float)UI.width, (float)UI.height};
        ui_overlay(sheet);
        view_nowplaying(sheet, e);
        ui_layer(0);
    }
    settings_popover();
    import_progress();
    help_overlay();
    float toast_bottom = PL.cur && APP.np_t < 0.5f ? player_rect().y - 8 : UI.height - LAY.bottom_h - 16.0f;
    ui_draw_toast(toast_bottom);
    ui_draw_tip();
    ui_end();
    bool glyphs = text_pending();
    text_end_frame();
    // Is there a reason to draw the next frame without new input?
    DialogState dlg = plat_dialog_poll();
    APP.frame_busy = UI.busy || glyphs || PL.playing || art_busy() || lib_thumbs_busy() || APP.importing || dlg != DLG_NONE;
}
