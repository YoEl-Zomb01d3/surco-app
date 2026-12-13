// Immediate-mode UI: input, layers, animation, theme, icons and widgets.
#ifndef SURCO_UI_H
#define SURCO_UI_H

#include "raylib.h"
#include "text.h"
#include <stdbool.h>

#define C_WHITE (Color){255, 255, 255, 255}
#define C_BLACK (Color){10, 10, 11, 255}

// Near-monochrome theme. The only color comes from the music: `accent` follows
// the cover of the song playing.
typedef struct {
    bool dark;
    Color bg, surface, surface2, line, text, text2, text3, accent, danger;
    Color brand, on_brand; // Surco's own orange (main actions, active states) and the ink on it
    Color key;             // face of a raised neutral block
} Theme;
extern Theme TH;
void theme_set(bool dark);
void theme_accent(Color c); // eases the accent toward c

// Type scale (px). Nothing smaller than T_SMALL is ever drawn.
#define T_DISPLAY 40
#define T_TITLE 26
#define T_LARGE 18
#define T_BODY 15
#define T_SMALL 13

typedef enum {
    IC_PLAY, IC_PAUSE, IC_NEXT, IC_PREV, IC_SHUFFLE, IC_REPEAT, IC_REPEAT_ONE, IC_HEART, IC_HEART_FILL,
    IC_SEARCH, IC_PLUS, IC_CLOSE, IC_BACK, IC_EXPORT, IC_VOLUME, IC_MUTE, IC_LYRICS, IC_DISC, IC_CHECK,
    IC_TRASH, IC_IMAGE, IC_FOLDER, IC_SETTINGS, IC_CHEVRON_DOWN, IC_CHEVRON_RIGHT, IC_EDIT, IC_CLOCK,
    IC_HOME, IC_LIBRARY, IC_PERSON, IC_STUDIO, IC_COPY, IC_QUEUE, IC_ARROW_UR, IC_CHEVRON_LEFT,
} Icon;

typedef struct {
    Vector2 mouse;
    bool down, pressed, released;
    float wheel;
    float dt, time;
    unsigned active;   // widget being dragged
    unsigned focus;    // text widget with keyboard focus
    int layer;         // current drawing layer for hit testing
    int cursor;        // mouse cursor wanted this frame
    bool clicked_any;  // a widget consumed the click
    bool typing;       // keyboard goes to a text widget
    int width, height;
    bool compact;      // < 760 px wide: tablet / phone layout
    bool phone;        // < 520 px wide
    bool reduced;      // simple mode: no decorative motion
    float dt_override; // fixed step for scripted renders
    bool busy;         // something moved this frame: draw the next one too
} Ui;
extern Ui UI;

void ui_begin(void);
void ui_end(void);
unsigned ui_id(const char *s, int n);
unsigned ui_idp(const void *p, int n);

// Hit testing respects overlays pushed by higher layers in the previous frame.
void ui_layer(int layer);
void ui_overlay(Rectangle r);
bool ui_hover(Rectangle r);
bool ui_click(Rectangle r);
// Exponential approach to `target`. `speed` ~ 1/seconds; 18 feels instant but smooth.
float ui_anim(unsigned id, float target, float speed);
// Exponential approach of *v toward target; marks the frame busy until it arrives.
float ui_follow(float *v, float target, float speed, float eps);
// Any motion not driven by ui_anim/ui_follow calls this to keep frames coming.
static inline void ui_keep_alive(void) { UI.busy = true; }
float ease_out(float t);

// Drawing helpers
void ui_rrect(Rectangle r, float radius, Color c);
void ui_rrect_lines(Rectangle r, float radius, float thick, Color c);
// A raised block, like a keycap: a darker skirt under a face with a lit top edge.
// `press` 0..1 pushes the face down. Returns the face rectangle (put content there).
Rectangle ui_key(Rectangle r, float radius, Color face, float press);
// Round version (play buttons). Returns the face center.
Vector2 ui_key_circle(Vector2 c, float radius, Color face, float press);
// A recessed well (tracks of segmented controls, inputs).
void ui_well(Rectangle r, float radius);
Color ui_alpha(Color c, float a);
Color ui_mix(Color a, Color b, float t);
Color ui_on(Color bg);
float ui_luma(Color c);
Rectangle ui_inset(Rectangle r, float d);
void icon_draw(Icon ic, Vector2 c, float size, Color col);

// Widgets
typedef enum { BTN_PRIMARY, BTN_SECONDARY, BTN_GHOST, BTN_BRACKET, BTN_DANGER } ButtonStyle;
float ui_button_width(const char *label, bool icon);
bool ui_button(const char *label, Rectangle r, ButtonStyle st);
bool ui_button_icon(Icon ic, const char *label, Rectangle r, ButtonStyle st);
bool ui_icon_button(Icon ic, Vector2 c, float radius, ButtonStyle st);
// Text link (top navigation). Returns clicked.
bool ui_link(const char *label, Vector2 pos, bool active, Face f, float size);
// Segmented control with a sliding thumb. Returns true when the selection changed.
bool ui_segmented(unsigned id, Rectangle r, const char *const *labels, int n, int *sel);
// Underlined tabs. Returns true when changed.
bool ui_tabs(unsigned id, Rectangle r, const char *const *labels, int n, int *sel);
bool ui_chip(const char *label, Rectangle r, bool on);
bool ui_toggle(unsigned id, Rectangle r, bool *on);
bool ui_slider(unsigned id, Rectangle r, float *v, Color fill);
bool ui_swatch(Rectangle r, Color c, bool on);
void ui_section(const char *label, Vector2 pos); // small heading above a group
void ui_divider(float x0, float x1, float y);

// Text input. ui_field returns true on Enter; `changed` is set when the text changed.
bool ui_field(unsigned id, Rectangle r, char *buf, int cap, const char *placeholder, bool *changed);
typedef struct { char *text; int cap; float scroll; } TextArea;
void textarea_set(TextArea *ta, const char *s);
void textarea_free(TextArea *ta);
// `times` (optional) shows a timestamp per line in the gutter.
bool ui_textarea(unsigned id, Rectangle r, TextArea *ta, const char *placeholder, int highlight_line, const float *times, int ntimes);
void ui_focus(unsigned id);
void ui_unfocus(void);

// Smooth scroll region; returns the offset to apply to content.
typedef struct { float target, cur; } Scroll;
float ui_scroll(unsigned id, Rectangle r, float content_h, Scroll *s);

void ui_toast(const char *msg);
void ui_draw_toast(float bottom);
// Hover label for a control (shown after a short rest); drawn by ui_draw_tip at the end of the frame.
void ui_tip(unsigned id, Rectangle r, const char *label);
void ui_draw_tip(void);
// Default hover label of an icon button (translated), or NULL.
const char *ui_icon_label(Icon ic);

#endif
