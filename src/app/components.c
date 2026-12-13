// Reusable pieces used by several views.
#include "app.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

void fmt_time(float s, char *out, int cap) {
    if (s < 0 || s != s) s = 0;
    int t = (int)s;
    snprintf(out, (size_t)cap, "%d:%02d", t / 60, t % 60);
}

void fmt_duration(float s, char *out, int cap) {
    int m = (int)roundf(s / 60);
    if (m < 1) m = 1;
    if (m < 60) snprintf(out, (size_t)cap, T("%d min"), m);
    else snprintf(out, (size_t)cap, T("%d h %d min"), m / 60, m % 60);
}

void comp_kicker(const char *s, Vector2 pos, float max_w, Color c) {
    text_draw_upper(FACE_MONO, T_SMALL, 0.4f, s, pos, max_w, c);
}

static int page_index(void) {
    switch (APP.view) {
    case VIEW_LIBRARY: case VIEW_ALBUM: return 2;
    case VIEW_ARTISTS: case VIEW_ARTIST: return 3;
    case VIEW_STUDIO: return 4;
    default: return 1;
    }
}

float comp_page_title(const char *title, const char *sub, Vector2 pos, float max_w) {
    float fs = UI.phone ? 46 : UI.compact ? 56 : 76;
    char num[8];
    snprintf(num, sizeof num, "%02d", page_index());
    float nw = text_draw(FACE_MONO, T_SMALL, 0.4f, num, pos, TH.brand);
    if (sub) {
        char k[200];
        snprintf(k, sizeof k, " / %s", sub);
        comp_kicker(k, (Vector2){pos.x + nw, pos.y}, max_w - nw, TH.text3);
    }
    // the cap height of the condensed face sits a little low: pull it up
    text_draw_upper(FACE_HEAVY, fs, -0.5f, title, (Vector2){pos.x - fs * 0.03f, pos.y + 18 - fs * 0.16f}, max_w, TH.text);
    return 18 + fs * 0.92f;
}

float comp_section(const char *title, int index, Vector2 pos, float w) {
    float fs = UI.phone ? 26 : 30;
    char num[8];
    snprintf(num, sizeof num, "%02d", index);
    text_draw(FACE_MONO, T_SMALL, 0, num, (Vector2){pos.x, pos.y + fs * 0.12f}, TH.brand);
    float nx = pos.x + text_width(FACE_MONO, T_SMALL, 0, num) + 10;
    float tw = text_draw_upper(FACE_HEAVY, fs, -0.2f, title, (Vector2){nx, pos.y - fs * 0.18f}, w - (nx - pos.x), TH.text);
    float lx = nx + tw + 16;
    if (lx < pos.x + w) DrawRectangleRec((Rectangle){lx, pos.y + fs * 0.45f, pos.x + w - lx, 1}, TH.line);
    return fs + 14;
}

void comp_eq(Rectangle r, Color c, int bars) {
    float w = r.width / bars;
    for (int i = 0; i < bars; i++) {
        float v = PL.bands[(i * 7 + 2) % BANDS];
        if (!PL.playing) v = 0.15f;
        v = clampf(0.2f + v * 0.9f, 0.15f, 1);
        float h = r.height * v;
        DrawRectangleRec((Rectangle){r.x + i * w + w * 0.18f, r.y + r.height - h, w * 0.64f, h}, c);
    }
}

void comp_wave(Track *t, Rectangle r, float progress, Color played, Color rest, bool seekable) {
    int bars = (int)(r.width / 4);
    if (bars < 8) bars = 8;
    float w = r.width / bars;
    for (int i = 0; i < bars; i++) {
        float v = 0.3f;
        if (t && t->has_peaks) v = t->peaks[(i * PEAKS) / bars];
        float h = r.height * (0.15f + v * 0.85f);
        Color c = ((float)i / bars < progress) ? played : rest;
        DrawRectangleRec((Rectangle){r.x + i * w + w * 0.2f, r.y + r.height / 2 - h / 2, w * 0.6f, h}, c);
    }
    if (seekable && PL.cur == t && PL.loaded) {
        Rectangle hit = {r.x, r.y - 4, r.width, r.height + 8};
        if (ui_hover(hit)) {
            UI.cursor = MOUSE_CURSOR_POINTING_HAND;
            DrawRectangleRec((Rectangle){UI.mouse.x - 1, r.y - 2, 2, r.height + 4}, played);
            if (UI.pressed) { UI.clicked_any = true; player_seek((UI.mouse.x - r.x) / r.width * player_length()); }
        }
    }
}

void comp_progress(Rectangle r, Track *t) {
    static float drag_v;
    float len = player_length();
    if (PL.cur != t) len = 0;
    float p = len > 0 ? player_time() / len : 0;
    unsigned id = ui_id("seek", (int)r.y);
    bool was_active = UI.active == id;
    float v = was_active ? drag_v : p;
    ui_slider(id, (Rectangle){r.x, r.y, r.width, 14}, &v, TH.text);
    if (UI.active == id) drag_v = v;
    if (was_active && !UI.down && len > 0) player_seek(drag_v * len); // released: seek once
    char a[16], b[16];
    fmt_time(was_active ? drag_v * len : (len > 0 ? player_time() : 0), a, sizeof a);
    fmt_time(len > 0 ? len : (t ? t->duration : 0), b, sizeof b);
    text_draw(FACE_MONO, T_SMALL, 0, a, (Vector2){r.x, r.y + 22}, TH.text3);
    float bw = text_width(FACE_MONO, T_SMALL, 0, b);
    text_draw(FACE_MONO, T_SMALL, 0, b, (Vector2){r.x + r.width - bw, r.y + 22}, TH.text3);
}

void comp_empty(Rectangle r, const char *title, const char *hint, bool import_button) {
    float cx = r.x + r.width / 2, cy = r.y + fminf(r.height * 0.4f, 260);
    // a quiet record outline
    DrawRing((Vector2){cx, cy - 70}, 46, 47.5f, 0, 360, 96, TH.line);
    DrawRing((Vector2){cx, cy - 70}, 16, 17.5f, 0, 360, 64, TH.line);
    float maxw = fminf(r.width - 40, 460);
    float tw = text_width(FACE_DISPLAY, T_TITLE, -0.3f, title);
    text_draw(FACE_DISPLAY, T_TITLE, -0.3f, title, (Vector2){cx - fminf(tw, maxw) / 2, cy}, TH.text);
    float h = text_wrap(FACE_BODY, T_BODY, 0, 22, hint, (Rectangle){cx - maxw / 2, cy + 44, maxw, 200}, TH.text2, true, 1);
    if (import_button) {
        float bw = ui_button_width(T("Importar música"), true);
        if (ui_button_icon(IC_PLUS, T("Importar música"), (Rectangle){cx - bw / 2, cy + 64 + h, bw, 44}, BTN_PRIMARY)) app_request_import();
    }
}

float comp_track_row(Track *t, Rectangle r, int index, Track **list, int n, bool show_cover) {
    bool hot = ui_hover(r);
    bool current = PL.cur == t;
    float k = ui_anim(ui_idp(t, 77 + (int)r.y), hot ? 1 : 0, 24);
    if (k > 0.01f) ui_rrect(r, 10, ui_alpha(TH.surface2, k));
    float cs = r.height - 16;
    float x = r.x + 12;
    float cy = r.y + r.height / 2;
    if (show_cover) {
        Rectangle cov = {x, r.y + 8, cs, cs};
        art_track_cover(t, cov, 6, 1);
        if (hot || current) {
            DrawRectangleRounded(cov, 0.2f, 6, ui_alpha(C_BLACK, 0.45f));
            if (current && PL.playing && !hot) comp_eq((Rectangle){cov.x + cs * 0.25f, cov.y + cs * 0.3f, cs * 0.5f, cs * 0.4f}, C_WHITE, 3);
            else icon_draw(current && PL.playing ? IC_PAUSE : IC_PLAY, (Vector2){cov.x + cs / 2, cov.y + cs / 2}, cs * 0.42f, C_WHITE);
        }
        x += cs + 14;
    } else {
        char num[8];
        snprintf(num, sizeof num, "%d", index + 1);
        if (current && PL.playing && !hot) comp_eq((Rectangle){x + 2, cy - 7, 16, 14}, TH.accent, 3);
        else if (hot) icon_draw(current && PL.playing ? IC_PAUSE : IC_PLAY, (Vector2){x + 10, cy}, 14, TH.text);
        else text_draw(FACE_MONO, T_SMALL, 0, num, (Vector2){x + 2, cy - 8}, current ? TH.accent : TH.text3);
        x += 36;
    }
    float right = r.x + r.width;
    bool wide = r.width > 640;
    float actions_w = 140; // duration + favorite + edit, constant so columns never move
    float title_w = wide ? (right - x - actions_w) * 0.5f : right - x - (hot ? actions_w : 64);
    text_draw_fit(FACE_MEDIUM, T_BODY, 0, lib_display_title(t), (Vector2){x, cy - 18}, title_w, current ? TH.accent : TH.text);
    text_draw_fit(FACE_BODY, T_SMALL, 0, lib_display_artist(t), (Vector2){x, cy + 2}, title_w, TH.text2);
    if (wide) text_draw_fit(FACE_BODY, 14, 0, t->album[0] ? t->album : T("Sencillo"), (Vector2){x + title_w + 20, cy - 9}, right - x - title_w - 20 - actions_w, TH.text2);
    char dur[16];
    fmt_time(t->duration, dur, sizeof dur);
    float dw = text_width(FACE_MONO, T_SMALL, 0, dur);
    text_draw(FACE_MONO, T_SMALL, 0, dur, (Vector2){right - 16 - dw, cy - 8}, TH.text3);
    bool used = false;
    if (hot) {
        Vector2 fav = {right - 84, cy}, edit = {right - 118, cy};
        if (ui_icon_button(t->fav ? IC_HEART_FILL : IC_HEART, fav, 15, BTN_GHOST)) { app_toggle_fav(t); used = true; }
        if (ui_icon_button(IC_EDIT, edit, 15, BTN_GHOST)) { app_open_studio(t); used = true; }
    } else if (t->fav) {
        icon_draw(IC_HEART_FILL, (Vector2){right - 84, cy}, 13, TH.text3);
    }
    if (!used && ui_click((Rectangle){r.x, r.y, r.width - (hot ? 140 : 0), r.height})) {
        if (current) player_toggle();
        else app_play_tracks(list, n, index);
    }
    return r.height;
}

bool comp_album_card(const Album *al, Rectangle r) {
    Track *lead = al->lead;
    float s = r.width;
    Rectangle cov = {r.x, r.y, s, s};
    bool hot = ui_hover((Rectangle){r.x, r.y, r.width, r.height});
    float k = ui_anim(ui_idp(al->lead, 91), hot ? 1 : 0, 18);
    bool playing = PL.cur && PL.playing;
    if (playing) {
        playing = false;
        for (int i = 0; i < al->count; i++) if (al->tracks[i] == PL.cur) playing = true;
    }
    // albums: the record peeks out on hover (animated mode)
    if (al->count > 1 && !UI.reduced) {
        float out = k * 0.16f + (playing ? 0.1f : 0);
        if (out > 0.005f) {
            float R = s * 0.46f;
            static float spin;
            spin += UI.dt * 30;
            art_disc(lead, art_look_of(lead), (Vector2){cov.x + s / 2 + s * out, cov.y + s / 2}, R, playing ? spin * 6 : 0, 1);
        }
    }
    if (!UI.reduced) art_shadow((Rectangle){cov.x, cov.y + 6, s, s}, 10, 18, 0.35f * k);
    art_track_cover(lead, cov, 10, 1);
    float y = r.y + s + 12;
    text_draw_fit(FACE_MEDIUM, T_BODY, 0, al->title[0] ? al->title : lib_display_title(lead), (Vector2){r.x, y}, s, TH.text);
    char meta[200];
    if (al->count > 1) {
        char n[48];
        snprintf(n, sizeof n, T("%d canciones"), al->count);
        snprintf(meta, sizeof meta, "%s · %s", al->artist, n);
    }
    else snprintf(meta, sizeof meta, T("%s · Sencillo"), al->artist);
    text_draw_fit(FACE_BODY, T_SMALL, 0, meta, (Vector2){r.x, y + 22}, s, TH.text2);
    return ui_click(r);
}

// ------------------------------------------------------------ coverflow
//
// Cards on a gentle arc: the focused one faces you, the rest turn toward it and
// stack tightly, like a shelf seen from the front.

static void cf_pose(float d, float S, Vector3 *pos, float *rot, float *scale) {
    float ad = fabsf(d), sg = d < 0 ? -1.0f : 1.0f;
    float t = fminf(ad, 1);
    float e = t * t * (3 - 2 * t);
    pos->x = sg * (e * 0.66f + fmaxf(0, ad - 1) * 0.22f) * S;
    pos->z = -e * 0.8f * S - fmaxf(0, ad - 1) * 0.06f * S;
    *rot = sg * e * 68.0f;
    *scale = 1.0f + (1 - e) * 0.1f;
    pos->y = (*scale - 1) * S / 2; // every sleeve stands on the same floor (y = -S/2)
}

// Rows and cards fade in one after another when a page opens: draw the item,
// then call this to lay the page background over it while it is still hidden.
void comp_reveal(Rectangle r, int i) {
    if (UI.reduced) return;
    if (i > 14) i = 14; // long pages: everything after the first screenful arrives together
    float t = (APP.enter_t - 0.04f - i * 0.035f) / 0.28f;
    if (t >= 1) return;
    float e = ease_out(clampf(t, 0, 1));
    DrawRectangleRec(r, ui_alpha(TH.bg, 1 - e));
}

int comp_coverflow(Coverflow *cf, Rectangle r, Track **covers, int n, bool keys) {
    if (n <= 0) return -1;
    APP.arrows_taken_next |= keys;
    // input
    bool hot = ui_hover(r);
    if (hot && UI.wheel != 0) cf->target -= UI.wheel;
    Vector2 wh = GetMouseWheelMoveV();
    if (hot && fabsf(wh.x) > 0.01f) cf->target += wh.x;
    if (keys && !UI.typing) {
        if (IsKeyPressed(KEY_RIGHT) || IsKeyPressedRepeat(KEY_RIGHT)) cf->target += 1;
        if (IsKeyPressed(KEY_LEFT) || IsKeyPressedRepeat(KEY_LEFT)) cf->target -= 1;
    }
    float S = 1.0f;
    float unit = r.width * 0.11f; // pixels per item while dragging
    if (hot && UI.pressed) { cf->dragging = true; cf->dragged = false; cf->drag_from = UI.mouse.x; cf->drag_focus = cf->target; }
    if (cf->dragging) {
        float dx = UI.mouse.x - cf->drag_from;
        if (fabsf(dx) > 6) cf->dragged = true;
        if (cf->dragged) { cf->target = cf->drag_focus - dx / unit; UI.cursor = MOUSE_CURSOR_RESIZE_EW; }
        if (!UI.down) { cf->dragging = false; cf->target = roundf(cf->target); }
    } else {
        cf->target = roundf(cf->target);
    }
    cf->target = clampf(cf->target, 0, (float)(n - 1));
    ui_follow(&cf->focus, cf->target, 11, 0.0005f);

    // scene
    Camera3D cam = {0};
    // a little above the sleeves, looking slightly down: the floor and the
    // reflections show under them
    cam.position = (Vector3){0, 0.1f, 4.2f};
    cam.target = (Vector3){0, -0.2f, 0};
    cam.up = (Vector3){0, 1, 0};
    int vis = UI.phone ? 3 : UI.compact ? 5 : 7;
    // frame the focused card large (with its reflection); on wide screens the whole
    // fan fits, on narrow ones the outer sleeves run off the edges
    float spread = UI.compact ? 2 * 0.66f + 0.55f : 2 * (0.66f + (vis - 1) * 0.22f) + 0.7f;
    float H = fmaxf(1.62f, spread / (r.width / r.height));
    cam.fovy = 2 * atanf(H / (2 * 4.2f)) * RAD2DEG;
    int first = (int)floorf(cf->focus) - vis, last = (int)ceilf(cf->focus) + vis;
    if (first < 0) first = 0;
    if (last > n - 1) last = n - 1;
    int order[64], no = 0;
    for (int i = first; i <= last && no < 64; i++) order[no++] = i;
    // back to front
    for (int a = 0; a < no; a++)
        for (int b = a + 1; b < no; b++)
            if (fabsf(order[b] - cf->focus) > fabsf(order[a] - cf->focus)) { int tmp = order[a]; order[a] = order[b]; order[b] = tmp; }
    art_begin3d(cam, r);
    // reflections on the floor first, then the sleeves
    for (int pass = 0; pass < 2; pass++)
    for (int j = 0; j < no; j++) {
        int i = order[j];
        float d = i - cf->focus;
        Vector3 p;
        float rot, sc;
        cf_pose(d, S, &p, &rot, &sc);
        float fade = clampf(1.0f - (fabsf(d) - vis + 1.5f) / 1.5f, 0, 1);
        if (fade <= 0) continue;
        float near = fmaxf(0, 1 - fabsf(d));
        (void)near;
        Matrix m = MatrixMultiply(MatrixMultiply(MatrixScale(sc, sc, 1), MatrixRotateY(rot * DEG2RAD)), MatrixTranslate(p.x, p.y, p.z));
        Track *t = covers[i];
        Color ph = ui_mix(t->accent, TH.surface2, 0.6f);
        float shade = 1 - clampf(fabsf(d) * 0.08f, 0, 0.35f);
        Color tint = {(unsigned char)(255 * shade), (unsigned char)(255 * shade), (unsigned char)(255 * shade), (unsigned char)(255 * fade)};
        if (pass == 0) {
            // mirror across the floor (y = -S/2), with a hairline gap; fades with depth
            float floor_y = -S / 2 - 0.003f;
            Matrix mirror = MatrixMultiply(MatrixMultiply(MatrixTranslate(0, -floor_y, 0), MatrixScale(1, -1, 1)), MatrixTranslate(0, floor_y, 0));
            float a = (TH.dark ? 0.2f : 0.16f) * fade;
            art_card3d_fade(lib_thumb(t), MatrixMultiply(m, mirror), S, S, 0.42f, ph, ui_alpha(tint, 0), ui_alpha(tint, a));
        } else {
            art_card3d(lib_thumb(t), m, S, S, 0, ph, tint);
        }
    }
    art_end3d();

    // picking: front-most card under the mouse
    int hit = -1;
    if (hot && !cf->dragged) {
        for (int j = no - 1; j >= 0 && hit < 0; j--) {
            int i = order[j];
            Vector3 p;
            float rot, sc;
            cf_pose(i - cf->focus, S, &p, &rot, &sc);
            Matrix m = MatrixMultiply(MatrixMultiply(MatrixScale(sc, sc, 1), MatrixRotateY(rot * DEG2RAD)), MatrixTranslate(p.x, p.y, p.z));
            Vector3 c3[4] = {{-S / 2, S / 2, 0}, {-S / 2, -S / 2, 0}, {S / 2, -S / 2, 0}, {S / 2, S / 2, 0}};
            Vector2 poly[4];
            for (int q = 0; q < 4; q++) poly[q] = art_project(Vector3Transform(c3[q], m), cam, r);
            if (CheckCollisionPointPoly(UI.mouse, poly, 4)) hit = i;
        }
    }
    int activated = -1;
    if (hit >= 0) {
        UI.cursor = MOUSE_CURSOR_POINTING_HAND;
        if (UI.released && !cf->dragged) {
            UI.clicked_any = true;
            if (hit == (int)roundf(cf->focus)) activated = hit;
            else cf->target = (float)hit;
        }
    }
    if (UI.released) cf->dragged = false;
    return activated;
}
