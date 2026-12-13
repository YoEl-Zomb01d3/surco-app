// Single-line fields and the multi-line lyrics editor (UTF-8 aware).
#include "ui.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// ------------------------------------------------------------ text editing

static struct {
    unsigned id;
    int cursor;
    bool select_all;
    float blink;
    int want_col; // remembered column for up/down
} ED;

void ui_focus(unsigned id) {
    if (ED.id != id) { ED.cursor = -1; ED.select_all = false; ED.want_col = -1; }
    ED.id = id;
    UI.focus = id;
    ED.blink = 0;
}
void ui_unfocus(void) { UI.focus = 0; }

int utf8_count_n(const char *s, int n);
static bool key(int k) { return IsKeyPressed(k) || IsKeyPressedRepeat(k); }
static bool ctrl(void) { return IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL); }

// Inserts `s` at the cursor; grows the buffer when `grow` points to the area.
static void ed_insert(char **buf, int *cap, bool can_grow, const char *s, bool single_line) {
    int len = (int)strlen(*buf);
    int add = (int)strlen(s);
    if (len + add + 1 > *cap) {
        if (!can_grow) add = *cap - 1 - len;
        else {
            *cap = (len + add + 1) * 2;
            *buf = realloc(*buf, (size_t)*cap);
        }
    }
    if (add <= 0) return;
    // never split a UTF-8 sequence when truncating
    while (add > 0 && add < (int)strlen(s) && (((unsigned char)s[add]) & 0xC0) == 0x80) add--;
    memmove(*buf + ED.cursor + add, *buf + ED.cursor, (size_t)(len - ED.cursor + 1));
    for (int i = 0; i < add; i++) {
        char ch = s[i];
        if (single_line && (ch == '\n' || ch == '\t')) ch = ' ';
        (*buf)[ED.cursor + i] = ch;
    }
    ED.cursor += add;
}

static int line_start(const char *b, int pos) { while (pos > 0 && b[pos - 1] != '\n') pos--; return pos; }
static int line_end(const char *b, int pos) { while (b[pos] && b[pos] != '\n') pos++; return pos; }

// Shared key handling. Returns 1 changed, 2 enter (single line).
static int ed_keys(char **buf, int *cap, bool can_grow, bool single_line) {
    int result = 0;
    int len = (int)strlen(*buf);
    if (ED.cursor < 0 || ED.cursor > len) ED.cursor = len;
    if (ctrl() && IsKeyPressed(KEY_A)) ED.select_all = true;
    if (ctrl() && IsKeyPressed(KEY_C)) SetClipboardText(*buf);
    if (ctrl() && IsKeyPressed(KEY_X) && ED.select_all) { SetClipboardText(*buf); (*buf)[0] = 0; ED.cursor = 0; ED.select_all = false; result = 1; }
    if (ctrl() && IsKeyPressed(KEY_V)) {
        const char *clip = GetClipboardText();
        if (clip) {
            if (ED.select_all) { (*buf)[0] = 0; ED.cursor = 0; ED.select_all = false; }
            char *clean = malloc(strlen(clip) + 1);
            int o = 0;
            for (const char *p = clip; *p; p++) if (*p != '\r') clean[o++] = *p;
            clean[o] = 0;
            ed_insert(buf, cap, can_grow, clean, single_line);
            free(clean);
            result = 1;
        }
    }
    int ch;
    while ((ch = GetCharPressed()) > 0) {
        if (ctrl()) continue;
        if (ED.select_all) { (*buf)[0] = 0; ED.cursor = 0; ED.select_all = false; }
        char enc[5] = {0};
        utf8_encode(ch, enc);
        ed_insert(buf, cap, can_grow, enc, single_line);
        result = 1;
    }
    len = (int)strlen(*buf);
    if (key(KEY_BACKSPACE)) {
        if (ED.select_all) { (*buf)[0] = 0; ED.cursor = 0; ED.select_all = false; result = 1; }
        else if (ED.cursor > 0) {
            int p = utf8_prev(*buf, ED.cursor);
            memmove(*buf + p, *buf + ED.cursor, (size_t)(len - ED.cursor + 1));
            ED.cursor = p;
            result = 1;
        }
    }
    if (key(KEY_DELETE)) {
        if (ED.select_all) { (*buf)[0] = 0; ED.cursor = 0; ED.select_all = false; result = 1; }
        else if (ED.cursor < len) {
            int l;
            utf8_decode(*buf + ED.cursor, &l);
            memmove(*buf + ED.cursor, *buf + ED.cursor + l, (size_t)(len - ED.cursor - l + 1));
            result = 1;
        }
    }
    bool moved = false;
    if (key(KEY_LEFT)) { ED.cursor = utf8_prev(*buf, ED.cursor); moved = true; }
    if (key(KEY_RIGHT) && (*buf)[ED.cursor]) { int l; utf8_decode(*buf + ED.cursor, &l); ED.cursor += l; moved = true; }
    if (key(KEY_HOME)) { ED.cursor = single_line ? 0 : line_start(*buf, ED.cursor); moved = true; }
    if (key(KEY_END)) { ED.cursor = single_line ? (int)strlen(*buf) : line_end(*buf, ED.cursor); moved = true; }
    if (!single_line && (key(KEY_UP) || key(KEY_DOWN))) {
        bool up = IsKeyDown(KEY_UP);
        int ls = line_start(*buf, ED.cursor);
        int col = ED.want_col >= 0 ? ED.want_col : utf8_count_n(*buf + ls, ED.cursor - ls);
        int target;
        if (up) { if (ls == 0) target = 0; else target = line_start(*buf, ls - 1); }
        else { int le = line_end(*buf, ED.cursor); target = (*buf)[le] ? le + 1 : -1; }
        if (target >= 0) {
            int p = target;
            for (int c = 0; c < col && (*buf)[p] && (*buf)[p] != '\n'; c++) { int l; utf8_decode(*buf + p, &l); p += l; }
            ED.cursor = p;
        }
        ED.want_col = col;
        ED.select_all = false;
        ED.blink = 0;
        return result;
    }
    if (moved) { ED.select_all = false; ED.want_col = -1; ED.blink = 0; }
    if (key(KEY_ENTER) || key(KEY_KP_ENTER)) {
        if (single_line) result = 2;
        else {
            if (ED.select_all) { (*buf)[0] = 0; ED.cursor = 0; ED.select_all = false; }
            ed_insert(buf, cap, can_grow, "\n", false);
            result = 1;
        }
    }
    if (IsKeyPressed(KEY_ESCAPE)) UI.focus = 0;
    if (result) { ED.blink = 0; ED.want_col = -1; }
    return result;
}

int utf8_count_n(const char *s, int n) {
    int c = 0;
    for (int i = 0; i < n && s[i]; i++) if (((unsigned char)s[i] & 0xC0) != 0x80) c++;
    return c;
}

// Byte index in `s` (one line) closest to x offset.
static int index_at_x(Face f, float size, const char *s, int len, float x) {
    float acc = 0;
    int i = 0;
    while (i < len) {
        int l;
        utf8_decode(s + i, &l);
        char one[8] = {0};
        memcpy(one, s + i, (size_t)l);
        float w = text_width(f, size, 0, one);
        if (acc + w / 2 > x) return i;
        acc += w;
        i += l;
    }
    return len;
}

static float prefix_width(Face f, float size, const char *s, int n) {
    char tmp[2048];
    if (n > (int)sizeof tmp - 1) n = sizeof tmp - 1;
    memcpy(tmp, s, (size_t)n);
    tmp[n] = 0;
    return text_width(f, size, 0, tmp);
}

bool ui_field(unsigned id, Rectangle r, char *buf, int cap, const char *placeholder, bool *changed) {
    bool focused = UI.focus == id;
    bool hot = ui_hover(r);
    if (hot) UI.cursor = MOUSE_CURSOR_IBEAM;
    float fs = T_BODY;
    float pad = 14;
    if (hot && UI.pressed) {
        UI.clicked_any = true;
        ui_focus(id);
        focused = true;
        ED.cursor = index_at_x(FACE_BODY, fs, buf, (int)strlen(buf), UI.mouse.x - r.x - pad);
        ED.select_all = false;
    }
    int res = 0;
    if (focused) {
        char *b = buf;
        int c = cap;
        res = ed_keys(&b, &c, false, true);
        if (res == 1 && changed) *changed = true;
        ED.blink += UI.dt;
    }
    float hotk = ui_anim(id ^ 0x5a5a, (hot || focused) ? 1 : 0, 22);
    ui_rrect(r, 10, TH.dark ? TH.surface2 : TH.surface);
    ui_rrect_lines(r, 10, 1, focused ? ui_alpha(TH.text, 0.7f) : ui_alpha(TH.text, 0.12f + 0.12f * hotk));
    float ty = r.y + r.height / 2 - fs * 0.6f;
    BeginScissorMode((int)(r.x + pad * 0.5f), (int)r.y, (int)(r.width - pad), (int)r.height);
    float cx = prefix_width(FACE_BODY, fs, buf, focused ? ED.cursor : 0);
    float shift = 0;
    if (focused && cx > r.width - pad * 2.5f) shift = cx - (r.width - pad * 2.5f);
    if (!buf[0] && placeholder) text_draw(FACE_BODY, fs, 0, placeholder, (Vector2){r.x + pad, ty}, TH.text3);
    if (focused && ED.select_all && buf[0]) {
        float w = text_width(FACE_BODY, fs, 0, buf);
        DrawRectangleRec((Rectangle){r.x + pad - shift, ty - 2, w, fs * 1.3f}, ui_alpha(TH.accent, 0.35f));
    }
    text_draw(FACE_BODY, fs, 0, buf, (Vector2){r.x + pad - shift, ty}, TH.text);
    if (focused && fmodf(ED.blink, 1.0f) < 0.55f)
        DrawRectangleRec((Rectangle){r.x + pad + cx - shift, ty - 1, 2, fs * 1.25f}, TH.text);
    EndScissorMode();
    return res == 2;
}

void textarea_set(TextArea *ta, const char *s) {
    size_t n = strlen(s ? s : "");
    if (!ta->text || ta->cap < (int)n + 1) {
        ta->cap = (int)n + 256;
        ta->text = realloc(ta->text, (size_t)ta->cap);
    }
    memcpy(ta->text, s ? s : "", n + 1);
    ta->scroll = 0;
}

void textarea_free(TextArea *ta) { free(ta->text); memset(ta, 0, sizeof *ta); }

bool ui_textarea(unsigned id, Rectangle r, TextArea *ta, const char *placeholder, int highlight_line, const float *times, int ntimes) {
    float gut = times ? 66 : 34;
    if (!ta->text) textarea_set(ta, "");
    bool focused = UI.focus == id;
    bool hot = ui_hover(r);
    float fs = T_BODY, lh = 26, pad = 16;
    if (hot) UI.cursor = MOUSE_CURSOR_IBEAM;
    // content height
    int lines = 1;
    for (const char *p = ta->text; *p; p++) if (*p == '\n') lines++;
    float content = lines * lh + pad * 2;
    float maxs = fmaxf(0, content - r.height);
    if (hot && UI.wheel != 0) ta->scroll -= UI.wheel * lh * 3;
    if (hot && UI.pressed) {
        UI.clicked_any = true;
        ui_focus(id);
        focused = true;
        int line = (int)((UI.mouse.y - r.y - pad + ta->scroll) / lh);
        if (line < 0) line = 0;
        int pos = 0;
        for (int l = 0; l < line && ta->text[pos]; pos++) if (ta->text[pos] == '\n') l++;
        int le = line_end(ta->text, pos);
        ED.cursor = pos + index_at_x(FACE_BODY, fs, ta->text + pos, le - pos, UI.mouse.x - r.x - pad - gut);
        ED.select_all = false;
    }
    bool changed = false;
    if (focused) {
        int res = ed_keys(&ta->text, &ta->cap, true, false);
        changed = res == 1;
        ED.blink += UI.dt;
        // keep the cursor visible
        int cl = 0;
        for (int i = 0; i < ED.cursor && ta->text[i]; i++) if (ta->text[i] == '\n') cl++;
        float cy = cl * lh;
        if (cy - ta->scroll < 0) ta->scroll = cy;
        if (cy + lh - ta->scroll > r.height - pad * 2) ta->scroll = cy + lh - (r.height - pad * 2);
    }
    if (ta->scroll > maxs) ta->scroll = maxs;
    if (ta->scroll < 0) ta->scroll = 0;

    ui_rrect(r, 12, TH.dark ? TH.surface2 : TH.surface);
    ui_rrect_lines(r, 12, 1, focused ? ui_alpha(TH.text, 0.7f) : ui_alpha(TH.text, 0.12f));
    BeginScissorMode((int)r.x + 2, (int)r.y + 2, (int)r.width - 4, (int)r.height - 4);
    if (!ta->text[0] && placeholder)
        text_wrap(FACE_BODY, fs, 0, lh, placeholder, (Rectangle){r.x + pad + gut, r.y + pad, r.width - pad * 2 - gut, r.height}, TH.text3, true, 0);
    const char *p = ta->text;
    int ln = 0;
    float y = r.y + pad - ta->scroll;
    while (1) {
        const char *e = strchr(p, '\n');
        int n = e ? (int)(e - p) : (int)strlen(p);
        if (y > r.y - lh && y < r.y + r.height) {
            char num[16];
            if (times) {
                if (ln < ntimes && times[ln] >= 0) snprintf(num, sizeof num, "%d:%04.1f", (int)times[ln] / 60, fmodf(times[ln], 60));
                else snprintf(num, sizeof num, "--:--");
            } else snprintf(num, sizeof num, "%d", ln + 1);
            if (ln == highlight_line) DrawRectangleRec((Rectangle){r.x + 4, y - 4, r.width - 8, lh}, ui_alpha(TH.accent, 0.18f));
            text_draw(FACE_MONO, 12.5f, 0, num, (Vector2){r.x + pad - 4, y + 1}, TH.text3);
            char line[2048];
            int m = n < (int)sizeof line - 1 ? n : (int)sizeof line - 1;
            memcpy(line, p, (size_t)m);
            line[m] = 0;
            if (focused && ED.select_all && ta->text[0]) DrawRectangleRec((Rectangle){r.x + pad + gut, y - 2, text_width(FACE_BODY, fs, 0, line) + 4, lh - 2}, ui_alpha(TH.accent, 0.35f));
            text_draw(FACE_BODY, fs, 0, line, (Vector2){r.x + pad + gut, y}, TH.text);
            int off = (int)(p - ta->text);
            if (focused && ED.cursor >= off && ED.cursor <= off + n && fmodf(ED.blink, 1.0f) < 0.55f) {
                float cx = prefix_width(FACE_BODY, fs, p, ED.cursor - off);
                DrawRectangleRec((Rectangle){r.x + pad + gut + cx, y - 1, 2, fs * 1.3f}, TH.text);
            }
        }
        y += lh;
        ln++;
        if (!e) break;
        p = e + 1;
    }
    EndScissorMode();
    if (maxs > 0) {
        float bh = r.height * r.height / content;
        float by = r.y + (r.height - bh) * (ta->scroll / maxs);
        ui_rrect((Rectangle){r.x + r.width - 7, by + 6, 3, bh - 12}, 2, ui_alpha(TH.text, 0.25f));
    }
    return changed;
}

