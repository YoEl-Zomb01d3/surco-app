// Text rendering with lazily built glyph atlases per (face, pixel size) and a
// CJK fallback font. New characters are added on first sight (one frame late).
#ifndef SURCO_TEXT_H
#define SURCO_TEXT_H

#include "raylib.h"
#include <stdbool.h>

typedef enum {
    FACE_DISPLAY, // Inter Display SemiBold: titles (tight, large)
    FACE_BODY,    // Inter Regular: running text
    FACE_MEDIUM,  // Inter Medium: list titles, buttons
    FACE_BOLD,    // Inter SemiBold: emphasis
    FACE_MONO,    // JetBrains Mono Medium: times, small technical labels
    FACE_HEAVY,   // Noto Sans ExtraCondensed ExtraBold: big uppercase headlines
    FACE_COUNT
} Face;

bool text_init(void);
void text_shutdown(void);
void text_end_frame(void);
// New characters were seen this frame: the next frame rebuilds atlases to show them.
bool text_pending(void); // rebuilds atlases when new characters appeared

float text_width(Face f, float size, float spacing, const char *s);
// Draws at the top-left corner. Returns the width drawn.
float text_draw(Face f, float size, float spacing, const char *s, Vector2 pos, Color c);
// Clips with "…" when wider than max_w.
float text_draw_fit(Face f, float size, float spacing, const char *s, Vector2 pos, float max_w, Color c);
void text_draw_centered(Face f, float size, float spacing, const char *s, Vector2 center, Color c);
// Word wrap. Returns the total height; draws only when `draw`.
float text_wrap(Face f, float size, float spacing, float line_h, const char *s, Rectangle box, Color c, bool draw, int align);
// Rotated text (degrees) around its top-left corner, for vertical labels.
void text_draw_rotated(Face f, float size, float spacing, const char *s, Vector2 pos, float deg, Color c);

// Uppercase copy for headlines: Latin (incl. accents), Greek and Cyrillic; other scripts unchanged.
const char *text_upper(const char *s, char *out, int cap);
// Draws `s` in uppercase.
float text_draw_upper(Face f, float size, float spacing, const char *s, Vector2 pos, float max_w, Color c);
float text_width_upper(Face f, float size, float spacing, const char *s);

int utf8_decode(const char *s, int *len); // returns codepoint, len = bytes
int utf8_encode(int cp, char out[4]);
int utf8_prev(const char *s, int pos);    // byte index of previous char
int utf8_count(const char *s);

#endif
