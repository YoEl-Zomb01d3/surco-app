// Buttons, links, segmented controls, tabs, toggles, sliders and swatches.
#include "ui.h"

#include "i18n.h"
#include "rlgl.h"
#include <math.h>
#include <stdio.h>

#define BTN_FONT FACE_MEDIUM
#define BTN_SIZE 14.0f

float ui_button_width(const char *label, bool icon) {
    float w = text_width(BTN_FONT, BTN_SIZE, 0, label) + 36;
    return icon ? w + 24 : w;
}

static void button_colors(ButtonStyle st, float hot, Color *bg, Color *fg) {
    Color white = {255, 255, 255, 255};
    switch (st) {
    case BTN_PRIMARY:
        *bg = ui_mix(TH.brand, white, hot * 0.12f);
        *fg = TH.on_brand;
        break;
    case BTN_SECONDARY:
    case BTN_BRACKET:
        *bg = ui_mix(TH.key, TH.dark ? white : TH.surface2, hot * (TH.dark ? 0.06f : 0.35f));
        *fg = TH.text;
        break;
    case BTN_DANGER:
        *bg = ui_alpha(TH.danger, 0.12f + hot * 0.1f);
        *fg = TH.danger;
        break;
    default:
        *bg = ui_alpha(TH.surface2, hot);
        *fg = TH.text;
        break;
    }
}

static bool raised(ButtonStyle st) { return st == BTN_PRIMARY || st == BTN_SECONDARY || st == BTN_BRACKET; }

bool ui_button_icon(Icon ic, const char *label, Rectangle r, ButtonStyle st) {
    bool clicked = ui_click(r);
    unsigned id = ui_id(label ? label : "", (int)(r.x * 31 + r.y * 7 + (int)ic));
    bool over = ui_hover(r);
    float hot = ui_anim(id, over ? 1 : 0, 22);
    float press = ui_anim(id + 1, over && UI.down ? 1 : 0, 40);
    bool has_label = label && *label, has_icon = (int)ic >= 0;
    Color bg, fg;
    button_colors(st, hot, &bg, &fg);
    Rectangle d = r;
    if (raised(st)) {
        d = ui_key(r, fminf(12, r.height * 0.3f), bg, press);
    } else {
        if (press > 0) { float s = press * 1.5f; d = (Rectangle){r.x + s, r.y + s * 0.6f, r.width - 2 * s, r.height - 1.2f * s}; }
        ui_rrect(d, fminf(12, d.height * 0.3f), bg);
    }
    Face f = st == BTN_BRACKET ? FACE_MONO : st == BTN_PRIMARY ? FACE_BOLD : BTN_FONT;
    float fs = st == BTN_BRACKET ? 13.5f : BTN_SIZE;
    char up[256];
    const char *txt = has_label ? (st == BTN_BRACKET ? text_upper(label, up, sizeof up) : label) : "";
    float tw = has_label ? text_width(f, fs, 0, txt) : 0;
    float iw = has_icon ? 16 : 0;
    float gap = (iw > 0 && tw > 0) ? 9 : 0;
    float x = d.x + (d.width - tw - iw - gap) / 2;
    float cy = d.y + d.height / 2;
    if (has_icon) icon_draw(ic, (Vector2){x + iw / 2, cy}, iw, fg);
    if (has_label) text_draw_fit(f, fs, 0, txt, (Vector2){x + iw + gap, cy - fs * 0.62f}, d.width - 16, fg);
    return clicked;
}

const char *ui_icon_label(Icon ic) {
    switch (ic) {
    case IC_PLAY: return T("Reproducir");
    case IC_PAUSE: return T("Pausar");
    case IC_NEXT: return T("Siguiente");
    case IC_PREV: return T("Anterior");
    case IC_SHUFFLE: return T("Aleatorio");
    case IC_REPEAT: case IC_REPEAT_ONE: return T("Repetir");
    case IC_HEART: return T("Agregar a favoritas");
    case IC_HEART_FILL: return T("Quitar de favoritas");
    case IC_SEARCH: return T("Buscar");
    case IC_PLUS: return T("Importar música");
    case IC_CLOSE: return T("Cerrar");
    case IC_SETTINGS: return T("Ajustes");
    case IC_LYRICS: return T("Letra");
    case IC_EXPORT: return T("Exportar");
    case IC_EDIT: return T("Personalizar");
    case IC_CHEVRON_DOWN: return T("Minimizar");
    case IC_CHEVRON_LEFT: return T("Anterior");
    case IC_CHEVRON_RIGHT: return T("Siguiente");
    default: return NULL;
    }
}

bool ui_button(const char *label, Rectangle r, ButtonStyle st) { return ui_button_icon((Icon)-1, label, r, st); }

bool ui_icon_button(Icon ic, Vector2 c, float radius, ButtonStyle st) {
    Rectangle box = {c.x - radius, c.y - radius, radius * 2, radius * 2};
    bool clicked = ui_click(box);
    unsigned id = ui_id("ib", (int)(c.x * 131 + c.y * 7 + ic));
    bool over = ui_hover(box);
    float hot = ui_anim(id, over ? 1 : 0, 22);
    float press = ui_anim(id + 1, over && UI.down ? 1 : 0, 40);
    Color bg, fg;
    button_colors(st, hot, &bg, &fg);
    if (st == BTN_PRIMARY) {
        Vector2 f = ui_key_circle(c, radius, bg, press);
        icon_draw(ic, (Vector2){f.x + (ic == IC_PLAY ? radius * 0.06f : 0), f.y}, radius * 0.8f, fg);
    } else if (raised(st)) {
        Rectangle f = ui_key(box, radius * 0.5f, bg, press);
        icon_draw(ic, (Vector2){f.x + f.width / 2, f.y + f.height / 2}, radius * 0.82f, fg);
    } else {
        float k = 1 - press * 0.06f;
        bg = ui_alpha(TH.text, 0.08f * hot);
        if (bg.a) DrawCircleV(c, radius * k, bg);
        icon_draw(ic, c, radius * 0.9f * k, fg);
    }
    ui_tip(id, box, ui_icon_label(ic));
    return clicked;
}

bool ui_link(const char *label, Vector2 pos, bool active, Face f, float size) {
    float w = text_width(f, size, 0, label);
    Rectangle hit = {pos.x - 8, pos.y - 10, w + 16, size + 20};
    bool clicked = ui_click(hit);
    float hot = ui_anim(ui_id(label, (int)pos.x), ui_hover(hit) ? 1 : 0, 22);
    Color c = active ? TH.text : ui_mix(TH.text3, TH.text, hot * 0.6f);
    text_draw(f, size, 0, label, pos, c);
    return clicked;
}

bool ui_segmented(unsigned id, Rectangle r, const char *const *labels, int n, int *sel) {
    float pad = 4, w = (r.width - pad * 2) / n;
    ui_well(r, fminf(12, r.height * 0.32f));
    float x = ui_anim(id, (float)*sel, 20);
    Rectangle thumb = {r.x + pad + x * w, r.y + pad - 1, w, r.height - pad * 2 + 1};
    ui_key(thumb, fminf(9, thumb.height * 0.3f), TH.key, 0);
    bool changed = false;
    for (int i = 0; i < n; i++) {
        Rectangle b = {r.x + pad + i * w, r.y, w, r.height};
        if (ui_click(b) && *sel != i) { *sel = i; changed = true; }
        float on = 1 - fminf(1, fabsf(x - i));
        Color c = ui_mix(TH.text3, TH.text, on);
        float fs = 14;
        Face f = on > 0.5f ? FACE_BOLD : FACE_MEDIUM;
        float tw = text_width(f, fs, 0, labels[i]);
        text_draw_fit(f, fs, 0, labels[i], (Vector2){b.x + fmaxf(6, (w - tw) / 2), r.y + r.height / 2 - fs * 0.62f - 2 * on}, w - 12, c);
    }
    return changed;
}

bool ui_tabs(unsigned id, Rectangle r, const char *const *labels, int n, int *sel) {
    float x = r.x, gap = 24, fs = 15;
    float xs[16], ws[16];
    bool changed = false;
    for (int i = 0; i < n && i < 16; i++) {
        float w = text_width(FACE_BOLD, fs, 0, labels[i]);
        xs[i] = x;
        ws[i] = w;
        Rectangle b = {x - 6, r.y, w + 12, r.height};
        bool hot = ui_hover(b);
        if (ui_click(b) && *sel != i) { *sel = i; changed = true; }
        Color c = *sel == i ? TH.text : hot ? TH.text2 : TH.text3;
        text_draw(*sel == i ? FACE_BOLD : FACE_MEDIUM, fs, 0, labels[i], (Vector2){x, r.y + r.height / 2 - fs * 0.62f}, c);
        x += w + gap;
    }
    DrawRectangleRec((Rectangle){r.x, r.y + r.height - 1, r.width, 1}, TH.line);
    float ux = ui_anim(id, xs[*sel], 22), uw = ui_anim(id + 1, ws[*sel], 22);
    DrawRectangleRec((Rectangle){ux, r.y + r.height - 3, uw, 3}, TH.brand);
    return changed;
}

bool ui_chip(const char *label, Rectangle r, bool on) {
    bool clicked = ui_click(r);
    float hot = ui_anim(ui_id(label, (int)(r.x * 13 + r.y)), ui_hover(r) ? 1 : 0, 22);
    if (on) r = ui_key(r, r.height * 0.3f, TH.brand, 0);
    else {
        ui_rrect(r, r.height / 2, ui_alpha(TH.surface2, hot));
        ui_rrect_lines(r, r.height / 2, 1, ui_alpha(TH.text, 0.18f + hot * 0.1f));
    }
    float fs = 13.5f;
    float tw = text_width(FACE_MEDIUM, fs, 0, label);
    text_draw_fit(FACE_MEDIUM, fs, 0, label, (Vector2){r.x + fmaxf(8, (r.width - tw) / 2), r.y + r.height / 2 - fs * 0.62f}, r.width - 16,
                  on ? TH.on_brand : TH.text);
    return clicked;
}

bool ui_toggle(unsigned id, Rectangle r, bool *on) {
    bool clicked = ui_click(r);
    if (clicked) *on = !*on;
    float k = ui_anim(id, *on ? 1 : 0, 20);
    Rectangle tr = {r.x, r.y + (r.height - 24) / 2, 42, 24};
    ui_well(tr, 12);
    if (k > 0.01f) ui_rrect(tr, 12, ui_alpha(TH.brand, k));
    ui_key_circle((Vector2){tr.x + 12 + k * 18, tr.y + 13}, 9.5f, TH.dark ? (Color){235, 235, 232, 255} : TH.surface, 0);
    return clicked;
}

bool ui_slider(unsigned id, Rectangle r, float *v, Color fill) {
    Rectangle hit = {r.x - 6, r.y - 10, r.width + 12, r.height + 20};
    bool hot = ui_hover(hit);
    if (hot) UI.cursor = MOUSE_CURSOR_POINTING_HAND;
    if (hot && UI.pressed) { UI.active = id; UI.clicked_any = true; }
    bool changed = false;
    if (UI.active == id && UI.down) {
        float nv = (UI.mouse.x - r.x) / r.width;
        nv = nv < 0 ? 0 : nv > 1 ? 1 : nv;
        if (nv != *v) { *v = nv; changed = true; }
    }
    float k = ui_anim(id, (hot || UI.active == id) ? 1 : 0, 22);
    float th = 4;
    Rectangle tr = {r.x, r.y + r.height / 2 - th / 2, r.width, th};
    ui_rrect(tr, 2, ui_alpha(TH.text, 0.16f));
    ui_rrect((Rectangle){tr.x, tr.y, tr.width * *v, th}, 2, fill);
    if (k > 0.01f) DrawCircleV((Vector2){r.x + r.width * *v, r.y + r.height / 2}, 6 * k, fill);
    return changed;
}

bool ui_swatch(Rectangle r, Color c, bool on) {
    bool clicked = ui_click(r);
    float hot = ui_anim(ui_id("sw", (int)(r.x * 17 + r.y)), ui_hover(r) ? 1 : 0, 22);
    Vector2 ctr = {r.x + r.width / 2, r.y + r.height / 2};
    float rad = r.width / 2;
    if (on) DrawRing(ctr, rad - 1.5f, rad, 0, 360, 40, TH.text);
    float inner = on ? rad - 5 : rad - 2 - (1 - hot) * 1.5f;
    DrawCircleV(ctr, inner, c);
    if (fabsf(ui_luma(c) - ui_luma(TH.bg)) < 0.12f) DrawRing(ctr, inner - 1, inner, 0, 360, 40, TH.line);
    return clicked;
}

void ui_section(const char *label, Vector2 pos) { text_draw(FACE_MEDIUM, T_SMALL, 0, label, pos, TH.text2); }

void ui_divider(float x0, float x1, float y) { DrawRectangleRec((Rectangle){x0, y, x1 - x0, 1}, TH.line); }

float ui_scroll(unsigned id, Rectangle r, float content_h, Scroll *s) {
    float maxs = fmaxf(0, content_h - r.height);
    if (ui_hover(r) && UI.wheel != 0 && !IsKeyDown(KEY_LEFT_SHIFT)) s->target -= UI.wheel * 110;
    if (s->target < 0) s->target = 0;
    if (s->target > maxs) s->target = maxs;
    ui_follow(&s->cur, s->target, 20, 0.3f);
    if (maxs > 0) {
        float bh = fmaxf(30, r.height * r.height / content_h);
        float by = r.y + (r.height - bh) * (s->cur / maxs);
        float a = ui_anim(id, ui_hover(r) ? 0.3f : 0.0f, 10);
        if (a > 0.01f) ui_rrect((Rectangle){r.x + r.width - 5, by, 3, bh}, 2, ui_alpha(TH.text, a));
    }
    return s->cur;
}
