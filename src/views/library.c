// Library: albums (carousel, crate, ring or grid), songs and favorites.
#include "app.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static Coverflow g_cf;
static Scroll g_scroll;
static float g_content_h;
static TrackList g_songs;

static const char *SORT_NAMES[4] = {"Recientes", "A – Z", "Artista", "Más escuchadas"};

static int full_albums(Album **all, Album **out, int cap) {
    int n = lib_albums(all), k = 0;
    for (int i = 0; i < n && k < cap; i++) if ((*all)[i].count > 1) out[k++] = &(*all)[i];
    return k;
}

static void album_caption(Rectangle r, const Album *al, float alpha) {
    float fs = UI.phone ? 30 : UI.compact ? 36 : 42;
    float cx = r.x + r.width / 2;
    float maxw = r.width - 32;
    float w1 = fminf(text_width_upper(FACE_MONO, T_SMALL, 0.4f, al->artist), maxw);
    float w2 = fminf(text_width_upper(FACE_HEAVY, fs, 0, al->title), maxw);
    comp_kicker(al->artist, (Vector2){cx - w1 / 2, r.y}, maxw, ui_alpha(TH.text3, alpha));
    text_draw_upper(FACE_HEAVY, fs, 0, al->title, (Vector2){cx - w2 / 2, r.y + 20 - fs * 0.14f}, maxw, ui_alpha(TH.text, alpha));
    float y = r.y + 20 + fs * 0.9f + 16;
    const char *l1 = T("Reproducir"), *l2 = T("Ver álbum");
    float b1 = ui_button_width(l1, true), b2 = ui_button_width(l2, true);
    float x = cx - (b1 + b2 + 12) / 2;
    if (ui_button_icon(IC_PLAY, l1, (Rectangle){x, y, b1, 42}, BTN_PRIMARY)) app_play_album(al, 0);
    if (ui_button_icon(IC_CHEVRON_RIGHT, l2, (Rectangle){x + b1 + 12, y, b2, 42}, BTN_SECONDARY)) app_open_album(al);
}

// Carousel: the album in focus is captioned below; the counter on top has arrows.
static void albums_stage(Rectangle r) {
    Album *all, *list[512];
    int n = full_albums(&all, list, 512);
    if (!n) {
        comp_empty(r, T("Aún no hay álbumes completos"), T("Cuando tengas dos o más canciones del mismo álbum, aparecen aquí como discos. Las canciones sueltas están en Canciones."), false);
        return;
    }
    Track *covers[512];
    for (int i = 0; i < n; i++) covers[i] = list[i]->lead;
    // the first time, start in the middle so the carousel fills both sides
    static bool placed;
    if (!placed) { placed = true; g_cf.focus = g_cf.target = (float)((n - 1) / 2); }
    if (g_cf.target > n - 1) g_cf.target = g_cf.focus = (float)(n - 1);
    float cap_h = 20 + (UI.phone ? 30 : UI.compact ? 36 : 42) * 0.9f + 16 + 42 + 12;
    int fi = (int)roundf(g_cf.focus);
    if (fi >= n) fi = n - 1;
    float frac = fabsf(g_cf.focus - roundf(g_cf.focus));
    float top = 36;
    Rectangle stage = {r.x, r.y + top, r.width, fmaxf(180, r.height - cap_h - top - 8)};
    // position counter between two arrows
    char pos[32];
    snprintf(pos, sizeof pos, "%02d / %02d", fi + 1, n);
    float pw = text_width(FACE_MONO, T_SMALL, 0, pos), cx = r.x + r.width / 2;
    text_draw(FACE_MONO, T_SMALL, 0, pos, (Vector2){cx - pw / 2, r.y + 8}, TH.text2);
    if (fi > 0 && ui_icon_button(IC_CHEVRON_LEFT, (Vector2){cx - pw / 2 - 26, r.y + 16}, 15, BTN_GHOST)) g_cf.target = (float)(fi - 1);
    if (fi < n - 1 && ui_icon_button(IC_CHEVRON_RIGHT, (Vector2){cx + pw / 2 + 26, r.y + 16}, 15, BTN_GHOST)) g_cf.target = (float)(fi + 1);
    int hit = comp_coverflow(&g_cf, stage, covers, n, !APP.np_open);
    album_caption((Rectangle){r.x, stage.y + stage.height + 4, r.width, cap_h}, list[fi], 1 - frac * 2);
    if (hit >= 0) app_open_album(list[hit]);
}

// Carrusel · Cuadrícula
static void view_picker(Rectangle row) {
    const char *names[ALBUM_VIEWS] = {T("Carrusel"), T("Cuadrícula")};
    int v = APP.set.album_view;
    float w = 0;
    for (int i = 0; i < ALBUM_VIEWS; i++) w += text_width(FACE_BOLD, 14, 0, names[i]) + 34;
    w = fminf(w, row.width);
    if (ui_segmented(ui_id("album-view", 0), (Rectangle){row.x + row.width - w, row.y, w, 40}, names, ALBUM_VIEWS, &v)) app_set_album_view((AlbumView)v);
}

static float albums_grid(Rectangle r, float y) {
    Album *all, *list[512];
    int n = full_albums(&all, list, 512);
    if (!n) {
        comp_empty((Rectangle){r.x, y, r.width, 400}, T("Aún no hay álbumes completos"), T("Cuando tengas dos o más canciones del mismo álbum, aparecen aquí. Las canciones sueltas están en Canciones."), false);
        return 420;
    }
    float W = r.width;
    float minw = UI.phone ? 140 : 180, gap = UI.phone ? 14 : 24;
    int cols = (int)((W + gap) / (minw + gap));
    if (cols < 2) cols = 2;
    float cw = (W - gap * (cols - 1)) / cols;
    float rowh = cw + 70;
    for (int i = 0, k = 0; i < n; i++) {
        Rectangle card = {r.x + (i % cols) * (cw + gap), y + (i / cols) * rowh, cw, cw + 52};
        if (card.y > r.y + r.height + 40 || card.y + rowh < r.y - 40) continue; // off screen
        if (comp_album_card(list[i], card)) app_open_album(list[i]);
        comp_reveal((Rectangle){card.x - 4, card.y - 4, card.width + 8, rowh}, k++);
    }
    return ((n + cols - 1) / cols) * rowh;
}

static float songs_list(Rectangle r, float y, bool favs) {
    TrackList *L = app_tracks(&g_songs, APP.lib_sort, NULL, favs, NULL);
    if (!L->count) {
        comp_empty((Rectangle){r.x, y, r.width, 400}, favs ? T("Sin favoritas todavía") : T("Sin canciones"),
                   favs ? T("Toca el corazón de una canción (o la tecla F mientras suena) y aparecerá aquí.") : T("Importa MP3 o paquetes .surco para empezar."), !favs);
        return 420;
    }
    // column headers
    if (r.width > 640) {
        // same geometry as comp_track_row: text starts after the cover, album column at half
        float tx = r.x + 58, tw = ((r.x + r.width + 12) - tx - 140) * 0.5f;
        text_draw(FACE_MEDIUM, T_SMALL, 0, T("Título"), (Vector2){tx, y}, TH.text3);
        text_draw(FACE_MEDIUM, T_SMALL, 0, T("Álbum"), (Vector2){tx + tw + 20, y}, TH.text3);
        ui_divider(r.x, r.x + r.width, y + 26);
        y += 34;
    }
    float rh = 60;
    float y0 = y;
    for (int i = 0, k = 0; i < L->count; i++) {
        Rectangle row = {r.x - 12, y0 + i * rh, r.width + 24, rh};
        if (row.y > r.y + r.height + 10 || row.y + rh < r.y - 10) continue; // draw only what is visible
        comp_track_row(L->items[i], row, i, L->items, L->count, true);
        comp_reveal(row, k++);
    }
    return (y0 - y) + L->count * rh + (r.width > 640 ? 34 : 0);
}

void view_library(Rectangle r) {
    if (!LIB.count) {
        comp_empty(r, T("Tu biblioteca está vacía"), T("Arrastra MP3 o paquetes .surco a la ventana, o usa Importar."), true);
        return;
    }
    float m = LAY.margin;
    float W = fminf(r.width - 2 * m, 1240);
    float x0 = r.x + (r.width - W) / 2;
    float y = r.y + (UI.compact ? 14 : 26);
    // header: title, tabs and sort
    char cnt[64];
    snprintf(cnt, sizeof cnt, TN(LIB.count, "%d canción", "%d canciones"), LIB.count);
    float title_h = comp_page_title(T("Biblioteca"), cnt, (Vector2){x0, y}, UI.compact ? W - 150 : W * 0.5f);
    const char *tabs[] = {T("Álbumes"), T("Canciones"), T("Favoritas")};
    int tab = APP.lib_tab;
    float th = 40;
    float ty = y + title_h + 16;
    Rectangle tr = {x0, ty, W, th};
    if (ui_tabs(ui_id("lib-tabs", 0), tr, tabs, 3, &tab)) { APP.lib_tab = (LibTab)tab; g_scroll = (Scroll){0}; APP.enter_t = 0.1f; }
    float py = y + title_h - 40;
    if (APP.lib_tab == LIB_ALBUMS) view_picker((Rectangle){x0 + W * 0.45f, py, W * 0.55f, 40});
    else {
        char lbl[48];
        snprintf(lbl, sizeof lbl, "%s", T(SORT_NAMES[APP.lib_sort]));
        float bw = text_width(FACE_MEDIUM, 14, 0, lbl) + 56;
        if (ui_button_icon(IC_CHEVRON_DOWN, lbl, (Rectangle){x0 + W - bw, py, bw, 40}, BTN_SECONDARY)) APP.lib_sort = (APP.lib_sort + 1) % 4;
    }
    float body_y = ty + th + 18;
    Rectangle body = {r.x, body_y, r.width, r.y + r.height - body_y};
    if (APP.lib_tab == LIB_ALBUMS && APP.set.album_view != ALBUMS_GRID) {
        albums_stage((Rectangle){r.x, body.y, r.width, body.height});
        return;
    }
    float off = ui_scroll(ui_id("lib-scroll", APP.lib_tab), body, g_content_h, &g_scroll);
    BeginScissorMode((int)body.x, (int)body.y, (int)body.width, (int)body.height);
    Rectangle inner = {x0, body.y, W, body.height};
    float h;
    if (APP.lib_tab == LIB_ALBUMS) h = albums_grid(inner, body.y + 4 - off);
    else h = songs_list(inner, body.y + 4 - off, APP.lib_tab == LIB_FAVS);
    EndScissorMode();
    g_content_h = h + 40;
}
