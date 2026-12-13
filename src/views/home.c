// Home: what is playing (or the newest song), recent additions and recent plays.
#include "app.h"

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

static Scroll g_scroll;
static float g_content_h;
static TrackList g_recent_played;
static float g_hero_angle;

static const char *greeting(void) {
    time_t now = time(NULL);
    struct tm *tm = localtime(&now);
    int h = tm ? tm->tm_hour : 12;
    return h < 5 ? T("Buenas noches") : h < 12 ? T("Buenos días") : h < 20 ? T("Buenas tardes") : T("Buenas noches");
}

// The color of a block made from a cover: saturated and bright enough to read as a
// solid sign, whatever the cover looks like.
static Color block_color(Color c) {
    Vector3 hsv = ColorToHSV(c);
    if (hsv.y < 0.12f) return TH.brand; // grey covers: use Surco's orange
    hsv.y = clampf(hsv.y, 0.55f, 0.85f);
    hsv.z = clampf(hsv.z, 0.72f, 0.92f);
    return ColorFromHSV(hsv.x, hsv.y, hsv.z);
}

// The song playing (or the newest one) as a big colored block: cover with its record,
// a huge title and an arrow that opens Now Playing. Under it, a strip of facts.
static float hero(Rectangle r, Track *t, bool playing_now) {
    bool narrow = r.width < 640;
    float h = narrow ? 0 : 280;
    float pad = narrow ? 16 : 22;
    float cs = narrow ? fminf(r.width * 0.34f, 130) : h - 6 - 2 * pad;
    if (narrow) h = cs + 2 * pad + 6 + 86;
    Rectangle block = {r.x, r.y, r.width, h};
    bool hot = ui_hover(block);
    float lift = ui_anim(ui_id("hero-hot", 0), hot ? 1 : 0, 14);
    Color col = ui_mix(block_color(t->accent), C_WHITE, lift * 0.05f);
    Color ink = ui_luma(col) > 0.55f ? TH.on_brand : C_WHITE;
    Rectangle f = ui_key(block, 18, col, 0);

    // cover + record
    Rectangle cov = {f.x + pad, f.y + pad, cs, cs};
    bool vinyl = !UI.reduced && t->disc != DISC_CD;
    if (vinyl) {
        float out = ui_anim(ui_id("hero-out", 0), playing_now && PL.playing ? 1 : 0.3f + lift * 0.15f, 6);
        if (playing_now && PL.playing) g_hero_angle += UI.dt * 200;
        art_disc(t, art_look_of(t), (Vector2){cov.x + cs / 2 + cs * 0.36f * out, cov.y + cs / 2}, cs * 0.47f, g_hero_angle, 1);
    }
    art_shadow((Rectangle){cov.x, cov.y + 6, cs, cs}, 6, 16, 0.35f);
    art_track_cover(t, cov, 6, 1);

    // the arrow: opens Now Playing (or plays the song)
    float as = narrow ? 34 : 54;
    Rectangle arrow = {f.x + f.width - pad - as, f.y + pad, as, as};
    bool ah = ui_hover(arrow);
    float ak = ui_anim(ui_id("hero-arrow", 0), ah ? 1 : 0, 18);
    icon_draw(IC_ARROW_UR, (Vector2){arrow.x + as / 2 + ak * 3, arrow.y + as / 2 - ak * 3}, as, ink);
    if (ui_click(arrow)) {
        if (playing_now) app_open_nowplaying(true);
        else { player_play_track(t); app_open_nowplaying(true); }
    }

    // text: kicker, huge title, artist
    float tx = narrow ? f.x + pad : cov.x + cs + (vinyl ? cs * 0.36f + 34 : 30);
    float tr = narrow ? f.x + f.width - pad : arrow.x - 16;
    float tw = tr - tx;
    float ty = narrow ? cov.y + cs + 14 : f.y + pad + 4;
    float kx = narrow ? cov.x + cs + (vinyl ? cs * 0.36f : 0) + 16 : tx;
    comp_kicker(playing_now ? T("Sonando ahora") : T("Recién agregada"), (Vector2){kx, narrow ? cov.y + 4 : ty}, (narrow ? arrow.x : tr) - kx - 8, ui_alpha(ink, 0.72f));
    if (narrow) ty -= 4;
    else ty += 26;
    const char *title = lib_display_title(t);
    float w100 = text_width_upper(FACE_HEAVY, 100, -0.5f, title);
    float fs = narrow ? 44 : 104;
    if (w100 > 0) fs = clampf(100 * tw / w100, narrow ? 34 : 56, fs);
    text_draw_upper(FACE_HEAVY, fs, -0.5f, title, (Vector2){tx - fs * 0.03f, ty - fs * 0.14f}, tw, ink);
    ty += fs * 0.9f + 4;
    char sub[400];
    snprintf(sub, sizeof sub, "%s%s%s", lib_display_artist(t), t->album[0] ? " · " : "", t->album);
    text_draw_fit(FACE_BOLD, narrow ? 15 : 18, 0, sub, (Vector2){tx, ty}, tw, ui_alpha(ink, 0.85f));

    // progress (or the waveform) along the bottom of the block
    if (!narrow) {
        float len = playing_now ? player_length() : 0;
        Rectangle wave = {tx, f.y + f.height - pad - 30, tw, 30};
        comp_wave(t, wave, len > 0 ? player_time() / len : 0, ink, ui_alpha(ink, 0.25f), playing_now);
    }
    float y = r.y + h + 14;

    // fact strip: label over value, cells split by hairlines; buttons at the end
    bool playing = playing_now && PL.playing;
    const char *b1l = playing ? T("Pausar") : T("Reproducir");
    float b1 = ui_button_width(b1l, true), b2 = ui_button_width(T("Personalizar"), true);
    float buttons_w = narrow ? 0 : b1 + b2 + 12;
    char dur[16];
    fmt_time(t->duration, dur, sizeof dur);
    const char *labels[4] = {T("Artista"), T("Álbum"), T("Duración"), T("Disco")};
    const char *values[4] = {lib_display_artist(t), t->album[0] ? t->album : T("Sencillo"), dur, t->disc == DISC_CD ? "CD" : T("Vinilo")};
    int cells = narrow ? 2 : r.width < 900 ? 3 : 4;
    if (narrow) { labels[1] = labels[2]; values[1] = values[2]; }
    float sw = r.width - buttons_w - (narrow ? 0 : 20);
    float cw = sw / cells;
    DrawRectangleRec((Rectangle){r.x, y, r.width, 1}, TH.line);
    for (int i = 0; i < cells; i++) {
        float cx = r.x + i * cw;
        if (i > 0) DrawRectangleRec((Rectangle){cx, y, 1, 58}, TH.line);
        float ix = cx + (i > 0 ? 14 : 0);
        comp_kicker(labels[i], (Vector2){ix, y + 10}, cw - 20, TH.text3);
        text_draw_fit(FACE_BOLD, 16, 0, values[i], (Vector2){ix, y + 30}, cw - 24, TH.text);
    }
    float by = y + 9;
    float bx = narrow ? r.x : r.x + r.width - buttons_w;
    if (narrow) {
        by = y + 72;
        DrawRectangleRec((Rectangle){r.x, y + 58, r.width, 1}, TH.line);
    } else {
        DrawRectangleRec((Rectangle){r.x, y + 58, sw, 1}, TH.line);
    }
    if (ui_button_icon(playing ? IC_PAUSE : IC_PLAY, b1l, (Rectangle){bx, by, b1, 44}, BTN_PRIMARY)) {
        if (playing_now) player_toggle();
        else player_play_track(t);
    }
    if (ui_button_icon(IC_EDIT, T("Personalizar"), (Rectangle){bx + b1 + 12, by, b2, 44}, BTN_SECONDARY)) app_open_studio(t);
    return h + 14 + (narrow ? 72 + 48 : 60);
}

// Four numbered keys: albums, songs, favorites and the studio.
static float quick_keys(Rectangle r, int nalb) {
    int nfav = 0;
    for (int i = 0; i < LIB.count; i++) nfav += LIB.items[i]->fav;
    int cols = r.width < 640 ? 2 : 4;
    float gap = r.width < 640 ? 10 : 14;
    float w = (r.width - gap * (cols - 1)) / cols, h = r.width < 640 ? 104 : 128;
    const char *names[4] = {T("Álbumes"), T("Canciones"), T("Favoritas"), T("Estudio")};
    const Icon icons[4] = {IC_DISC, IC_QUEUE, IC_HEART_FILL, IC_STUDIO};
    int counts[4] = {nalb, LIB.count, nfav, -1};
    Color faces[4] = {TH.key, TH.brand, TH.text, TH.key};
    for (int i = 0; i < 4; i++) {
        Rectangle k = {r.x + (i % cols) * (w + gap), r.y + (i / cols) * (h + gap), w, h};
        bool over = ui_hover(k);
        float hot = ui_anim(ui_id("qk", i), over ? 1 : 0, 20);
        float press = ui_anim(ui_id("qk-p", i), over && UI.down ? 1 : 0, 40);
        Color face = ui_mix(faces[i], i == 2 ? TH.text2 : C_WHITE, hot * (TH.dark || i == 1 ? 0.07f : 0.0f));
        Color ink = i == 1 ? TH.on_brand : i == 2 ? TH.bg : TH.text;
        Rectangle f = ui_key(k, 14, face, press);
        char num[4];
        snprintf(num, sizeof num, "%02d", i + 1);
        text_draw(FACE_MONO, T_SMALL, 0, num, (Vector2){f.x + 14, f.y + 12}, ui_alpha(ink, 0.7f));
        icon_draw(icons[i], (Vector2){f.x + f.width - 26 - hot * 2, f.y + 26}, 22 + hot * 3, ink);
        float fs = r.width < 640 ? 24 : 30;
        text_draw_upper(FACE_HEAVY, fs, -0.2f, names[i], (Vector2){f.x + 14, f.y + f.height - fs - 24}, f.width - 28, ink);
        if (counts[i] >= 0) {
            char c[16];
            snprintf(c, sizeof c, "%d", counts[i]);
            text_draw(FACE_MONO, T_SMALL, 0, c, (Vector2){f.x + 14, f.y + f.height - 24}, ui_alpha(ink, 0.7f));
        }
        if (ui_click(k)) {
            if (i == 3) app_go(VIEW_STUDIO);
            else { APP.lib_tab = i == 0 ? LIB_ALBUMS : i == 1 ? LIB_SONGS : LIB_FAVS; app_go(VIEW_LIBRARY); }
        }
    }
    int rows = (4 + cols - 1) / cols;
    return rows * h + (rows - 1) * gap;
}

// Records floating in a row, tilted like discs on a table (A24 style). The one
// under the mouse lifts, turns to you and spins; its name shows underneath.
// Returns the height used.
static float disc_shelf(Rectangle r, Album *albums, int na) {
    int n = na < (UI.phone ? 4 : UI.compact ? 5 : 7) ? na : (UI.phone ? 4 : UI.compact ? 5 : 7);
    if (n <= 0) return 0;
    float stage_h = clampf(r.width * 0.2f, 170, 250);
    Rectangle stage = {r.x - 20, r.y, r.width + 40, stage_h};
    float D = 1.6f, spacing = 1.22f; // diameter and distance between centers
    float span = (n - 1) * spacing + D;
    Camera3D cam = {0};
    cam.position = (Vector3){0, 0.9f, 6};
    cam.target = (Vector3){0, 0, 0};
    cam.up = (Vector3){0, 1, 0};
    float H = fmaxf(1.9f, (span + 0.3f) / (stage.width / stage.height));
    cam.fovy = 2 * atanf(H / 12) * RAD2DEG;

    static int hovered = -1;
    static float spin[8];
    float lift[8], x[8];
    int order[8];
    for (int i = 0; i < n; i++) {
        lift[i] = ui_anim(ui_id("shelf-lift", i), i == hovered ? 1 : 0, 12);
        x[i] = (i - (n - 1) / 2.0f) * spacing;
        order[i] = i;
        if (i == hovered) { spin[i] += UI.dt * 50; ui_keep_alive(); }
    }
    // lifted discs are drawn last (in front)
    for (int a = 0; a < n; a++)
        for (int b = a + 1; b < n; b++)
            if (lift[order[b]] < lift[order[a]]) { int t = order[a]; order[a] = order[b]; order[b] = t; }
    Matrix mats[8];
    for (int i = 0; i < n; i++) {
        float tilt = -30 + lift[i] * 26;               // leaning back, rising toward you
        float yaw = sinf(i * 1.7f + 0.4f) * 14;        // each one turned a little differently
        float roll = spin[i] + i * 47;                 // label orientation
        mats[i] = MatrixMultiply(MatrixMultiply(MatrixMultiply(MatrixRotateZ(roll * DEG2RAD), MatrixRotateX(tilt * DEG2RAD)), MatrixRotateY(yaw * DEG2RAD)),
                                 MatrixTranslate(x[i], lift[i] * 0.18f, lift[i] * 0.6f));
    }
    // a soft spotlight so dark records read against a dark page
    art_glow((Rectangle){stage.x + stage.width * 0.04f, stage.y + stage.height * 0.02f, stage.width * 0.92f, stage.height * 1.02f},
             TH.dark ? (Color){255, 255, 255, 20} : (Color){0, 0, 0, 14});
    if (hovered >= 0) {
        Color a = albums[hovered].lead->accent;
        float hx = stage.x + stage.width / 2 + x[hovered] / H * stage.height;
        art_glow((Rectangle){hx - stage.height * 0.7f, stage.y, stage.height * 1.4f, stage.height}, ui_alpha(a, 0.16f * lift[hovered]));
    }
    art_begin3d(cam, stage);
    for (int k = 0; k < n; k++) {
        int i = order[k];
        Track *t = albums[i].lead;
        art_disc3d(t, art_look_of(t), mats[i], D, WHITE);
    }
    art_end3d();
    // hover: projected outline of each disc, front-most first
    int hit = -1;
    if (ui_hover(stage)) {
        for (int k = n - 1; k >= 0 && hit < 0; k--) {
            int i = order[k];
            Vector2 poly[16];
            for (int q = 0; q < 16; q++) {
                float a = q * 2 * PI / 16;
                poly[q] = art_project(Vector3Transform((Vector3){cosf(a) * D / 2, sinf(a) * D / 2, 0}, mats[i]), cam, stage);
            }
            if (CheckCollisionPointPoly(UI.mouse, poly, 16)) hit = i;
        }
    }
    hovered = hit;
    if (hit >= 0) {
        UI.cursor = MOUSE_CURSOR_POINTING_HAND;
        if (ui_click(stage)) app_activate_album(&albums[hit]);
    }
    // caption: the hovered record, else a hint
    float cy = stage.y + stage.height + 6;
    int show = hit >= 0 ? hit : -1;
    float k = ui_anim(ui_id("shelf-cap", 0), show >= 0 ? 1 : 0, 16);
    static int last_show;
    if (show >= 0) last_show = show;
    if (last_show < n && k > 0.01f) {
        Album *al = &albums[last_show];
        char meta[160];
        if (al->count > 1) snprintf(meta, sizeof meta, T("%d canciones"), al->count);
        else snprintf(meta, sizeof meta, "%s", T("Sencillo"));
        float w1 = text_width(FACE_DISPLAY, 20, -0.3f, al->title);
        float cx = r.x + r.width / 2;
        text_draw_fit(FACE_DISPLAY, 20, -0.3f, al->title, (Vector2){cx - fminf(w1, r.width) / 2, cy + (1 - k) * 6}, r.width, ui_alpha(TH.text, k));
        char sub[320];
        snprintf(sub, sizeof sub, "%s · %s", al->artist, meta);
        float w2 = text_width(FACE_BODY, 14, 0, sub);
        text_draw_fit(FACE_BODY, 14, 0, sub, (Vector2){cx - fminf(w2, r.width) / 2, cy + 28 + (1 - k) * 6}, r.width, ui_alpha(TH.text2, k));
    }
    if (k < 0.99f) {
        const char *hint = T("Pasa el mouse por un disco");
        float w = text_width(FACE_BODY, T_SMALL, 0, hint);
        text_draw(FACE_BODY, T_SMALL, 0, hint, (Vector2){r.x + (r.width - w) / 2, cy + 18}, ui_alpha(TH.text3, 1 - k));
    }
    return stage.height + 60;
}

void view_home(Rectangle r) {
    if (!LIB.count) {
        comp_empty(r, T("Tu música, a tu manera"), T("Importa tus MP3 (o un paquete .surco) y dale a cada canción su portada, su disco, su letra y sus traducciones."), true);
        return;
    }
    float m = LAY.margin;
    float W = fminf(r.width - 2 * m, 1180);
    float x0 = r.x + (r.width - W) / 2;
    float off = ui_scroll(ui_id("home-scroll", 0), r, g_content_h, &g_scroll);
    BeginScissorMode((int)r.x, (int)r.y, (int)r.width, (int)r.height);
    float y = r.y + (UI.compact ? 16 : 28) - off;
    Album *albums;
    int na = lib_albums(&albums);
    int nalb = 0;
    for (int i = 0; i < na; i++) nalb += albums[i].count > 1;
    char sub[96];
    char a[64], b[64];
    snprintf(a, sizeof a, TN(LIB.count, "%d canción", "%d canciones"), LIB.count);
    snprintf(b, sizeof b, TN(nalb, "%d álbum", "%d álbumes"), nalb);
    snprintf(sub, sizeof sub, "%s · %s", a, b);
    y += comp_page_title(greeting(), sub, (Vector2){x0, y}, W) + 30;

    Track *featured = PL.cur ? PL.cur : (APP.last_imported ? APP.last_imported : NULL);
    if (!featured) {
        double best = -1;
        for (int i = 0; i < LIB.count; i++) if (LIB.items[i]->added > best) { best = LIB.items[i]->added; featured = LIB.items[i]; }
    }
    y += hero((Rectangle){x0, y, W, 0}, featured, PL.cur == featured) + 24;
    y += quick_keys((Rectangle){x0, y, W, 0}, nalb) + 44;

    // recent additions: albums and singles as cards
    float vw = text_width(FACE_MEDIUM, 14, 0, T("Ver todo"));
    float sh = comp_section(T("Agregadas hace poco"), 2, (Vector2){x0, y}, W - vw - 24);
    if (ui_link(T("Ver todo"), (Vector2){x0 + W - vw, y + 6}, false, FACE_MEDIUM, 14)) app_go(VIEW_LIBRARY);
    y += sh + 8;
    if (!UI.reduced) {
        y += disc_shelf((Rectangle){x0, y, W, 0}, albums, na) + 16;
    } else {
    float minw = UI.phone ? 140 : 170, gap = UI.phone ? 14 : 22;
    int cols = (int)((W + gap) / (minw + gap));
    if (cols < 2) cols = 2;
    if (cols > 6) cols = 6;
    float cw = (W - gap * (cols - 1)) / cols;
    int shown = na < cols ? na : cols;
    if (UI.phone && na > 2) shown = na < 4 ? na : 4;
    for (int i = 0; i < shown; i++) {
        Rectangle card = {x0 + (i % cols) * (cw + gap), y + (i / cols) * (cw + 66), cw, cw + 52};
        if (comp_album_card(&albums[i], card)) app_activate_album(&albums[i]);
        comp_reveal((Rectangle){card.x - 4, card.y - 4, card.width + 8, cw + 66}, i + 2);
    }
    y += ((shown + cols - 1) / cols) * (cw + 66) + 26;
    }

    // recently played
    TrackList *L = app_tracks(&g_recent_played, 0, NULL, false, NULL);
    Track *played[8];
    int np = 0;
    // most recent plays first
    for (int pass = 0; pass < 8; pass++) {
        Track *best = NULL;
        for (int i = 0; i < L->count; i++) {
            Track *t = L->items[i];
            if (t->last_played <= 0) continue;
            bool used = false;
            for (int k = 0; k < np; k++) used |= played[k] == t;
            if (!used && (!best || t->last_played > best->last_played)) best = t;
        }
        if (!best) break;
        played[np++] = best;
    }
    if (np) {
        y += comp_section(T("Escuchadas hace poco"), 3, (Vector2){x0, y}, W) + 4;
        for (int i = 0; i < np && i < 6; i++) {
            Rectangle row = {x0 - 12, y, W + 24, 60};
            y += comp_track_row(played[i], row, i, played, np, true);
            comp_reveal(row, i + 6);
        }
        y += 20;
    }
    EndScissorMode();
    g_content_h = y + off - r.y + 24;
}
