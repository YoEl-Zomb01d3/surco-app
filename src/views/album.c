// Album detail: the record slides out of its sleeve, track list beside it.
#include "app.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static Scroll g_scroll;
static float g_content_h;
static float g_angle;

static bool album_playing(const Album *al) {
    if (!PL.cur) return false;
    for (int i = 0; i < al->count; i++) if (al->tracks[i] == PL.cur) return true;
    return false;
}

static void back_link(float x, float y, const char *label) {
    Rectangle hit = {x - 8, y - 8, text_width(FACE_MEDIUM, 14, 0, label) + 40, 36};
    bool hot = ui_hover(hit);
    icon_draw(IC_BACK, (Vector2){x + 8, y + 9}, 16, hot ? TH.text : TH.text2);
    text_draw(FACE_MEDIUM, 14, 0, label, (Vector2){x + 24, y}, hot ? TH.text : TH.text2);
    if (ui_click(hit)) app_back();
}

// Sleeve + record. `open` 0..1 is how far the record is out.
static void record_stage(const Album *al, Rectangle r, float open) {
    Track *lead = al->lead;
    float S = fminf(r.width / (UI.reduced ? 1.0f : 1.45f), r.height);
    float x = r.x + (r.width - S * (UI.reduced ? 1.0f : 1.45f)) / 2;
    Rectangle sleeve = {x, r.y + (r.height - S) / 2, S, S};
    if (!UI.reduced) {
        bool playing = album_playing(al) && PL.playing;
        float spin = ui_anim(ui_id("alb-spin", 0), playing ? 1 : 0, 2.5f);
        g_angle += UI.dt * 200 * spin;
        float R = S * 0.48f;
        Vector2 c = {sleeve.x + S / 2 + S * 0.45f * open, sleeve.y + S / 2};
        art_disc(lead, art_look_of(lead), c, R, g_angle, 1);
    }
    art_shadow((Rectangle){sleeve.x, sleeve.y + S * 0.03f, S, S}, 8, S * 0.06f, 0.5f);
    art_track_cover(lead, sleeve, 6, 1);
}

void view_album(Rectangle r) {
    const Album *al = app_current_album();
    if (!al) { app_go(VIEW_LIBRARY); return; }
    float m = LAY.margin;
    float W = fminf(r.width - 2 * m, 1240);
    float x0 = r.x + (r.width - W) / 2;
    static float slide; // the record slides out after the page appears
    if (APP.view_t < 0.05f) slide = 0;
    ui_follow(&slide, 1, 4.5f, 0.001f);

    float off = ui_scroll(ui_id("album-scroll", 0), r, g_content_h, &g_scroll);
    BeginScissorMode((int)r.x, (int)r.y, (int)r.width, (int)r.height);
    float y = r.y + (UI.compact ? 12 : 22) - off;
    back_link(x0, y, T("Biblioteca"));
    y += 44;

    bool stacked = UI.compact || W < 900;
    float stage_w = stacked ? W : W * 0.48f;
    float stage_h = stacked ? fminf(W * (UI.reduced ? 0.8f : 0.6f), 340) : fminf(stage_w / 1.45f, r.height - 120);
    record_stage(al, (Rectangle){x0, y, stage_w, stage_h}, slide);
    float ix = stacked ? x0 : x0 + stage_w + 48;
    float iw = stacked ? W : W - stage_w - 48;
    float iy = stacked ? y + stage_h + 28 : y + 8;

    float nw = text_draw(FACE_MONO, T_SMALL, 0.4f, "02", (Vector2){ix, iy}, TH.brand);
    char kick[64];
    snprintf(kick, sizeof kick, " / %s", T("Álbum"));
    comp_kicker(kick, (Vector2){ix + nw, iy}, iw - nw, TH.text3);
    iy += 22;
    float fs = UI.phone ? 44 : 64;
    char up[400];
    text_upper(al->title, up, sizeof up);
    float th = text_wrap(FACE_HEAVY, fs, -0.4f, fs * 0.92f, up, (Rectangle){ix - 2, iy - fs * 0.14f, iw, 400}, TH.text, true, 0);
    iy += th + 2;
    Rectangle artist_hit = {ix, iy, fminf(iw, text_width(FACE_MEDIUM, T_LARGE, 0, al->artist)), 26};
    bool ah = ui_hover(artist_hit);
    text_draw_fit(FACE_MEDIUM, T_LARGE, 0, al->artist, (Vector2){ix, iy}, iw, ah ? TH.text : TH.text2);
    if (ui_click(artist_hit)) app_open_artist(al->artist);
    iy += 30;
    float total = 0;
    int year = 0;
    for (int i = 0; i < al->count; i++) { total += al->tracks[i]->duration; if (al->tracks[i]->year) year = al->tracks[i]->year; }
    char dur[32], meta[96];
    fmt_duration(total, dur, sizeof dur);
    char cnt[48];
    snprintf(cnt, sizeof cnt, TN(al->count, "%d canción", "%d canciones"), al->count);
    if (year) snprintf(meta, sizeof meta, "%s · %s · %d", cnt, dur, year);
    else snprintf(meta, sizeof meta, "%s · %s", cnt, dur);
    text_draw(FACE_BODY, 14, 0, meta, (Vector2){ix, iy}, TH.text3);
    iy += 36;
    bool playing = album_playing(al) && PL.playing;
    float b1 = ui_button_width(playing ? T("Pausar") : T("Reproducir"), true);
    if (ui_button_icon(playing ? IC_PAUSE : IC_PLAY, playing ? T("Pausar") : T("Reproducir"), (Rectangle){ix, iy, b1, 42}, BTN_PRIMARY)) {
        if (album_playing(al)) player_toggle();
        else app_play_album(al, 0);
    }
    float b2 = ui_button_width(T("Aleatorio"), true);
    if (ui_button_icon(IC_SHUFFLE, T("Aleatorio"), (Rectangle){ix + b1 + 10, iy, b2, 42}, BTN_SECONDARY)) {
        if (!PL.shuffle) player_toggle_shuffle();
        app_play_album(al, GetRandomValue(0, al->count - 1));
    }
    iy += 64;
    for (int i = 0; i < al->count; i++) {
        Rectangle row = {ix - 12, iy, iw + 24, 56};
        iy += comp_track_row(al->tracks[i], row, i, (Track **)al->tracks, al->count, false);
        comp_reveal(row, i + 4); // after the title and buttons
    }
    float end = fmaxf(iy, stacked ? iy : y + stage_h);
    EndScissorMode();
    g_content_h = end + off - r.y + 30;
}
