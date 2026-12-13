// Artists: a grid of portraits (their newest cover) and a page per artist.
#include "app.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

typedef struct { char name[160]; Track *cover; int count; } Artist;

static Artist g_artists[1024];
static int g_nart, g_built = -1;
static Scroll g_scroll, g_scroll2;
static float g_content_h, g_content_h2;
static TrackList g_artist_songs;

static void build(void) {
    if (g_built == LIB.version) return;
    g_built = LIB.version;
    g_nart = 0;
    for (int i = 0; i < LIB.count; i++) {
        Track *t = LIB.items[i];
        const char *a = lib_display_artist(t);
        Artist *dst = NULL;
        for (int k = 0; k < g_nart; k++) if (!strcasecmp(g_artists[k].name, a)) { dst = &g_artists[k]; break; }
        if (!dst) {
            if (g_nart >= 1024) continue;
            dst = &g_artists[g_nart++];
            snprintf(dst->name, sizeof dst->name, "%s", a);
            dst->count = 0;
            dst->cover = t;
        }
        dst->count++;
        if (t->added > dst->cover->added) dst->cover = t;
    }
    for (int a = 0; a < g_nart; a++)
        for (int b = a + 1; b < g_nart; b++)
            if (strcasecmp(g_artists[b].name, g_artists[a].name) < 0) { Artist tmp = g_artists[a]; g_artists[a] = g_artists[b]; g_artists[b] = tmp; }
}

void view_artists(Rectangle r) {
    if (!LIB.count) { comp_empty(r, T("Sin artistas todavía"), T("Importa música y aquí aparecerán sus artistas."), true); return; }
    build();
    float m = LAY.margin;
    float W = fminf(r.width - 2 * m, 1240);
    float x0 = r.x + (r.width - W) / 2;
    float off = ui_scroll(ui_id("artists-scroll", 0), r, g_content_h, &g_scroll);
    BeginScissorMode((int)r.x, (int)r.y, (int)r.width, (int)r.height);
    float y = r.y + (UI.compact ? 14 : 26) - off;
    char sub[48];
    snprintf(sub, sizeof sub, TN(g_nart, "%d artista", "%d artistas"), g_nart);
    y += comp_page_title(T("Artistas"), sub, (Vector2){x0, y}, W) + 34;
    float minw = UI.phone ? 120 : 160, gap = UI.phone ? 16 : 28;
    int cols = (int)((W + gap) / (minw + gap));
    if (cols < 2) cols = 2;
    float cw = (W - gap * (cols - 1)) / cols;
    float rowh = cw + 64;
    for (int i = 0, seq = 0; i < g_nart; i++) {
        Artist *a = &g_artists[i];
        Rectangle cell = {x0 + (i % cols) * (cw + gap), y + (i / cols) * rowh, cw, cw + 52};
        if (cell.y > r.y + r.height || cell.y + rowh < r.y) continue;
        bool hot = ui_hover(cell);
        float k = ui_anim(ui_idp(a, 5), hot ? 1 : 0, 20);
        float pad = (1 - k) * 4;
        Rectangle circ = {cell.x + pad, cell.y + pad, cw - 2 * pad, cw - 2 * pad};
        art_track_cover(a->cover, circ, circ.width / 2, 1);
        float tw = text_width(FACE_MEDIUM, T_BODY, 0, a->name);
        text_draw_fit(FACE_MEDIUM, T_BODY, 0, a->name, (Vector2){cell.x + fmaxf(0, (cw - tw) / 2), cell.y + cw + 12}, cw, TH.text);
        char c[32];
        snprintf(c, sizeof c, TN(a->count, "%d canción", "%d canciones"), a->count);
        float w2 = text_width(FACE_BODY, T_SMALL, 0, c);
        text_draw(FACE_BODY, T_SMALL, 0, c, (Vector2){cell.x + (cw - w2) / 2, cell.y + cw + 34}, TH.text3);
        if (ui_click(cell)) app_open_artist(a->name);
        comp_reveal((Rectangle){cell.x - 4, cell.y - 4, cell.width + 8, rowh}, seq++);
    }
    y += ((g_nart + cols - 1) / cols) * rowh;
    EndScissorMode();
    g_content_h = y + off - r.y + 30;
}

void view_artist(Rectangle r) {
    build();
    Artist *a = NULL;
    for (int i = 0; i < g_nart; i++) if (!strcasecmp(g_artists[i].name, APP.artist_sel)) a = &g_artists[i];
    if (!a) { app_go(VIEW_ARTISTS); return; }
    TrackList *L = app_tracks(&g_artist_songs, 1, NULL, false, a->name);
    float m = LAY.margin;
    float W = fminf(r.width - 2 * m, 1240);
    float x0 = r.x + (r.width - W) / 2;
    float off = ui_scroll(ui_id("artist-scroll", 0), r, g_content_h2, &g_scroll2);
    BeginScissorMode((int)r.x, (int)r.y, (int)r.width, (int)r.height);
    float y = r.y + (UI.compact ? 12 : 22) - off;
    Rectangle back = {x0 - 8, y - 8, 120, 36};
    bool bh = ui_hover(back);
    icon_draw(IC_BACK, (Vector2){x0 + 8, y + 9}, 16, bh ? TH.text : TH.text2);
    text_draw(FACE_MEDIUM, 14, 0, T("Artistas"), (Vector2){x0 + 24, y}, bh ? TH.text : TH.text2);
    if (ui_click(back)) app_back();
    y += 50;
    float s = UI.phone ? 96 : 150;
    art_track_cover(a->cover, (Rectangle){x0, y, s, s}, s / 2, 1);
    float tx = x0 + s + 28, tw = W - s - 28;
    comp_kicker(T("Artista"), (Vector2){tx, y + s / 2 - 56}, tw, TH.brand);
    float afs = UI.phone ? 38 : 60;
    text_draw_upper(FACE_HEAVY, afs, -0.4f, a->name, (Vector2){tx - 2, y + s / 2 - 34 - afs * 0.14f}, tw, TH.text);
    char sub[48];
    snprintf(sub, sizeof sub, TN(a->count, "%d canción", "%d canciones"), a->count);
    text_draw(FACE_BODY, 14, 0, sub, (Vector2){tx, y + s / 2 + (UI.phone ? 4 : 16)}, TH.text3);
    y += s + 28;
    float b1 = ui_button_width(T("Reproducir todo"), true);
    if (ui_button_icon(IC_PLAY, T("Reproducir todo"), (Rectangle){x0, y, b1, 42}, BTN_PRIMARY)) app_play_tracks(L->items, L->count, 0);
    y += 66;
    // albums by this artist
    Album *albums;
    int na = lib_albums(&albums);
    int shown = 0;
    float minw = UI.phone ? 140 : 170, gap = 22;
    int cols = (int)((W + gap) / (minw + gap));
    if (cols < 2) cols = 2;
    float cw = (W - gap * (cols - 1)) / cols;
    for (int i = 0; i < na; i++) {
        if (albums[i].count < 2 || strcasecmp(albums[i].artist, a->name)) continue;
        if (!shown) y += comp_section(T("Álbumes"), 1, (Vector2){x0, y}, W) + 4;
        Rectangle card = {x0 + (shown % cols) * (cw + gap), y + (shown / cols) * (cw + 66), cw, cw + 52};
        if (comp_album_card(&albums[i], card)) app_open_album(&albums[i]);
        comp_reveal((Rectangle){card.x - 4, card.y - 4, card.width + 8, cw + 66}, shown + 2);
        shown++;
    }
    if (shown) y += ((shown + cols - 1) / cols) * (cw + 66) + 16;
    y += comp_section(T("Canciones"), shown ? 2 : 1, (Vector2){x0, y}, W) + 4;
    for (int i = 0; i < L->count; i++) {
        Rectangle row = {x0 - 12, y, W + 24, 60};
        y += comp_track_row(L->items[i], row, i, L->items, L->count, true);
        comp_reveal(row, shown + 3 + i);
    }
    EndScissorMode();
    g_content_h2 = y + off - r.y + 30;
}
