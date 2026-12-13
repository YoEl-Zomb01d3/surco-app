// Frame state, hit testing, animation and the theme.
#include "ui.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

Theme TH;
Ui UI;

static Color g_accent_target;

void theme_set(bool dark) {
    Color accent = TH.accent;
    TH.dark = dark;
    if (dark) {
        TH.bg = (Color){13, 13, 14, 255};
        TH.surface = (Color){22, 22, 24, 255};
        TH.surface2 = (Color){34, 34, 37, 255};
        TH.line = (Color){255, 255, 255, 24};
        TH.text = (Color){242, 242, 240, 255};
        TH.text2 = (Color){170, 170, 172, 255};
        TH.text3 = (Color){128, 128, 132, 255};
        TH.danger = (Color){240, 100, 88, 255};
        TH.key = (Color){40, 40, 43, 255};
    } else {
        TH.bg = (Color){236, 234, 228, 255};
        TH.surface = (Color){250, 249, 245, 255};
        TH.surface2 = (Color){224, 222, 215, 255};
        TH.line = (Color){0, 0, 0, 22};
        TH.text = (Color){17, 17, 18, 255};
        TH.text2 = (Color){84, 84, 88, 255};
        TH.text3 = (Color){108, 108, 114, 255};
        TH.danger = (Color){200, 56, 44, 255};
        TH.key = (Color){250, 249, 245, 255};
    }
    TH.brand = (Color){255, 94, 31, 255};
    TH.on_brand = (Color){20, 18, 16, 255};
    if (!accent.a) accent = TH.text2;
    TH.accent = accent;
    if (!g_accent_target.a) g_accent_target = accent;
}

void theme_accent(Color c) {
    // on a light background very bright accents get darker so they stay legible
    if (!TH.dark && ui_luma(c) > 0.62f) c = ui_mix(c, C_BLACK, 0.35f);
    g_accent_target = c;
}

unsigned ui_id(const char *s, int n) {
    unsigned h = 2166136261u;
    for (; *s; s++) h = (h ^ (unsigned char)*s) * 16777619u;
    h = (h ^ (unsigned)n) * 16777619u;
    return h ? h : 1;
}

unsigned ui_idp(const void *p, int n) {
    unsigned long long v = (unsigned long long)(size_t)p;
    unsigned h = (unsigned)(v ^ (v >> 32)) * 2654435761u;
    h ^= (unsigned)n * 40503u;
    return h ? h : 1;
}

#define MAX_OVERLAYS 32
typedef struct { Rectangle r; int layer; } Overlay;
static Overlay g_ov[MAX_OVERLAYS], g_ov_next[MAX_OVERLAYS];
static int g_nov, g_nov_next;
static Vector2 g_press_pos;

void ui_begin(void) {
    UI.dt = UI.dt_override > 0 ? UI.dt_override : GetFrameTime();
    if (UI.dt > 0.1f) UI.dt = 1.0f / 120; // woke up after waiting for input: start motion from rest
    else if (UI.dt > 0.05f) UI.dt = 0.05f; // a stall never turns into a jump
    UI.time += UI.dt;
    UI.mouse = GetMousePosition();
    UI.down = IsMouseButtonDown(MOUSE_BUTTON_LEFT);
    UI.pressed = IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
    UI.released = IsMouseButtonReleased(MOUSE_BUTTON_LEFT);
    UI.wheel = GetMouseWheelMove();
    UI.width = GetScreenWidth();
    UI.height = GetScreenHeight();
    UI.compact = UI.width < 760;
    UI.phone = UI.width < 520;
    UI.cursor = MOUSE_CURSOR_DEFAULT;
    UI.clicked_any = false;
    UI.layer = 0;
    if (UI.pressed) g_press_pos = UI.mouse;
    memcpy(g_ov, g_ov_next, sizeof g_ov);
    g_nov = g_nov_next;
    g_nov_next = 0;
    UI.typing = UI.focus != 0;
    UI.busy = UI.focus != 0; // the text cursor blinks
    float k = 1.0f - expf(-6 * UI.dt);
    Color before = TH.accent;
    TH.accent = ui_mix(TH.accent, g_accent_target, k);
    if (memcmp(&before, &TH.accent, sizeof before)) UI.busy = true;
}

void ui_end(void) {
    if (!UI.down) UI.active = 0;
    if (UI.pressed && !UI.clicked_any && UI.focus) UI.focus = 0;
    SetMouseCursor(UI.cursor);
}

void ui_layer(int layer) { UI.layer = layer; }

void ui_overlay(Rectangle r) {
    if (g_nov_next < MAX_OVERLAYS) g_ov_next[g_nov_next++] = (Overlay){r, UI.layer};
}

bool ui_hover(Rectangle r) {
    if (!CheckCollisionPointRec(UI.mouse, r)) return false;
    for (int i = 0; i < g_nov; i++)
        if (g_ov[i].layer > UI.layer && CheckCollisionPointRec(UI.mouse, g_ov[i].r)) return false;
    return true;
}

bool ui_click(Rectangle r) {
    if (!ui_hover(r)) return false;
    UI.cursor = MOUSE_CURSOR_POINTING_HAND;
    if (UI.pressed) UI.clicked_any = true;
    if (UI.released && CheckCollisionPointRec(g_press_pos, r) && !UI.active) {
        UI.clicked_any = true;
        return true;
    }
    return false;
}

#define ANIM_SLOTS 2048
static struct { unsigned id; float v; } g_anim[ANIM_SLOTS];

float ui_anim(unsigned id, float target, float speed) {
    unsigned i = id & (ANIM_SLOTS - 1);
    for (int probe = 0; probe < 8; probe++, i = (i + 1) & (ANIM_SLOTS - 1))
        if (g_anim[i].id == id || g_anim[i].id == 0) break;
    if (g_anim[i].id != id) { g_anim[i].id = id; g_anim[i].v = target; }
    if (UI.reduced) speed *= 2.5f; // simple mode: same feedback, quicker
    float k = 1.0f - expf(-speed * UI.dt);
    g_anim[i].v += (target - g_anim[i].v) * k;
    if (fabsf(target - g_anim[i].v) < 0.0005f) g_anim[i].v = target;
    else UI.busy = true;
    return g_anim[i].v;
}

float ui_follow(float *v, float target, float speed, float eps) {
    *v += (target - *v) * (1.0f - expf(-speed * UI.dt));
    if (fabsf(target - *v) < eps) *v = target;
    else UI.busy = true;
    return *v;
}

float ease_out(float t) {
    if (t <= 0) return 0;
    if (t >= 1) return 1;
    return 1 - powf(1 - t, 3);
}

// ------------------------------------------------------------ drawing helpers

Color ui_alpha(Color c, float a) {
    if (a < 0) a = 0;
    if (a > 1) a = 1;
    c.a = (unsigned char)(c.a * a);
    return c;
}

Color ui_mix(Color a, Color b, float t) {
    return (Color){(unsigned char)(a.r + (b.r - a.r) * t), (unsigned char)(a.g + (b.g - a.g) * t),
                   (unsigned char)(a.b + (b.b - a.b) * t), (unsigned char)(a.a + (b.a - a.a) * t)};
}

float ui_luma(Color c) { return (0.299f * c.r + 0.587f * c.g + 0.114f * c.b) / 255.0f; }
Color ui_on(Color bg) { return ui_luma(bg) > 0.6f ? C_BLACK : C_WHITE; }
Rectangle ui_inset(Rectangle r, float d) { return (Rectangle){r.x + d, r.y + d, r.width - 2 * d, r.height - 2 * d}; }

static float key_depth(float h) { return fminf(6, fmaxf(3, h * 0.085f)); }

static Color key_skirt(Color face) { return ui_mix(face, (Color){0, 0, 0, face.a}, TH.dark ? 0.45f : 0.2f); }

Rectangle ui_key(Rectangle r, float radius, Color face, float press) {
    float d = key_depth(r.height);
    Color sh = ui_alpha(C_BLACK, (TH.dark ? 0.45f : 0.16f) * face.a / 255.0f);
    ui_rrect((Rectangle){r.x + 1, r.y + d * 0.9f + 2, r.width - 2, r.height - d * 0.5f}, radius, sh);
    ui_rrect(r, radius, key_skirt(face));
    float dy = press * d * 0.75f;
    Rectangle f = {r.x, r.y + dy, r.width, r.height - d};
    Color rim = ui_mix(face, (Color){255, 255, 255, face.a}, TH.dark ? 0.16f : 0.6f);
    ui_rrect(f, radius, rim);
    ui_rrect((Rectangle){f.x, f.y + 1.5f, f.width, f.height - 1.5f}, radius, face);
    return f;
}

Vector2 ui_key_circle(Vector2 c, float radius, Color face, float press) {
    float d = key_depth(radius * 2);
    DrawCircleV((Vector2){c.x, c.y + d * 0.9f + 1.5f}, radius, ui_alpha(C_BLACK, (TH.dark ? 0.4f : 0.15f) * face.a / 255.0f));
    DrawCircleV((Vector2){c.x, c.y + d * 0.5f}, radius, key_skirt(face));
    Vector2 f = {c.x, c.y - d * 0.5f + press * d * 0.75f};
    DrawCircleV(f, radius, ui_mix(face, (Color){255, 255, 255, face.a}, TH.dark ? 0.18f : 0.6f));
    DrawCircleV((Vector2){f.x, f.y + 1.2f}, radius - 0.6f, face);
    return f;
}

void ui_well(Rectangle r, float radius) {
    // the page is near-black in the dark theme: there the well is lighter than it,
    // with a dark lip along the top edge (an inner shadow)
    Color base = TH.dark ? (Color){27, 27, 29, 255} : ui_mix(TH.bg, C_BLACK, 0.07f);
    Color lip = TH.dark ? (Color){6, 6, 7, 255} : ui_mix(TH.bg, C_BLACK, 0.16f);
    ui_rrect(r, radius, lip);
    ui_rrect((Rectangle){r.x, r.y + 2, r.width, r.height - 2}, radius, base);
    ui_rrect_lines(r, radius, 1, TH.dark ? (Color){255, 255, 255, 14} : (Color){255, 255, 255, 120});
}

void ui_rrect(Rectangle r, float radius, Color c) {
    float m = fminf(r.width, r.height);
    if (m <= 0 || c.a == 0) return;
    float rn = fminf(1.0f, radius * 2 / m);
    int seg = radius > 24 ? 16 : 8;
    DrawRectangleRounded(r, rn, seg, c);
}

void ui_rrect_lines(Rectangle r, float radius, float thick, Color c) {
    float m = fminf(r.width, r.height);
    if (m <= 0 || c.a == 0) return;
    float rn = fminf(1.0f, radius * 2 / m);
    DrawRectangleRoundedLinesEx(r, rn, radius > 24 ? 16 : 8, thick, c);
}

// ------------------------------------------------------------ toast

static char g_toast[256];
static float g_toast_t;

void ui_toast(const char *msg) {
    snprintf(g_toast, sizeof g_toast, "%s", msg);
    g_toast_t = 3.0f;
}

void ui_draw_toast(float bottom) {
    if (g_toast_t <= 0) return;
    g_toast_t -= UI.dt;
    UI.busy = true;
    float a = fminf(1, g_toast_t * 4);
    float in = ease_out(fminf(1, (3.0f - g_toast_t) * 6));
    float maxw = UI.width - 32.0f;
    float w = fminf(maxw, text_width(FACE_MEDIUM, T_BODY, 0, g_toast) + 40);
    Rectangle r = {UI.width / 2.0f - w / 2, bottom - 48 + (1 - in) * 12, w, 44};
    Color bg = TH.dark ? (Color){242, 242, 240, 255} : (Color){22, 22, 24, 255};
    ui_rrect(r, 22, ui_alpha(bg, a));
    text_draw_fit(FACE_MEDIUM, T_BODY, 0, g_toast, (Vector2){r.x + 20, r.y + 13}, w - 40, ui_alpha(ui_on(bg), a));
}

// ------------------------------------------------------------ tooltips
//
// A label appears under (or over) a control after the mouse rests on it for a
// moment. Widgets call ui_tip every frame they are hovered; ui_draw_tip draws
// the one that survived, on top of everything.

static struct { unsigned id; float t; Rectangle r; const char *label; bool seen; } g_tip;

void ui_tip(unsigned id, Rectangle r, const char *label) {
    if (!label || !*label || !ui_hover(r) || UI.down) return;
    if (g_tip.id != id) { g_tip.id = id; g_tip.t = 0; }
    g_tip.r = r;
    g_tip.label = label;
    g_tip.seen = true;
}

void ui_draw_tip(void) {
    if (!g_tip.seen || UI.pressed) { g_tip.id = 0; g_tip.t = 0; g_tip.seen = false; return; }
    g_tip.seen = false;
    const float delay = 0.5f;
    g_tip.t += UI.dt;
    float a = fminf(1, fmaxf(0, (g_tip.t - delay) / 0.12f));
    if (a < 1) UI.busy = true; // keep frames coming until it is fully shown
    if (a <= 0) return;
    float fs = T_SMALL, padx = 10, h = 28;
    float w = text_width(FACE_MEDIUM, fs, 0, g_tip.label) + padx * 2;
    float x = g_tip.r.x + g_tip.r.width / 2 - w / 2;
    float y = g_tip.r.y + g_tip.r.height + 8;
    if (y + h > UI.height - 4) y = g_tip.r.y - h - 8; // no room below: above
    x = fmaxf(6, fminf(x, UI.width - w - 6));
    y += (1 - a) * 4;
    Color bg = TH.dark ? (Color){242, 242, 240, 255} : (Color){22, 22, 24, 255};
    ui_rrect((Rectangle){x, y, w, h}, 7, ui_alpha(bg, a));
    text_draw(FACE_MEDIUM, fs, 0, g_tip.label, (Vector2){x + padx, y + h / 2 - fs * 0.62f}, ui_alpha(ui_on(bg), a));
}
