// Vector icons drawn with raylib primitives (no image assets).
#include "ui.h"

#include <math.h>

static void tri(Vector2 a, Vector2 b, Vector2 c, Color col) {
    float cross = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
    if (cross < 0) DrawTriangle(a, b, c, col);
    else DrawTriangle(a, c, b, col);
}

static void line(float x0, float y0, float x1, float y1, float th, Color c) {
    DrawLineEx((Vector2){x0, y0}, (Vector2){x1, y1}, th, c);
    DrawCircleV((Vector2){x0, y0}, th / 2, c); // round caps
    DrawCircleV((Vector2){x1, y1}, th / 2, c);
}

static void arrow_head(Vector2 tip, float ang, float s, float th, Color col) {
    line(tip.x, tip.y, tip.x - cosf(ang - 0.7f) * s, tip.y - sinf(ang - 0.7f) * s, th, col);
    line(tip.x, tip.y, tip.x - cosf(ang + 0.7f) * s, tip.y - sinf(ang + 0.7f) * s, th, col);
}

static void heart(Vector2 c, float s, Color col, bool fill, float th) {
    Vector2 pts[48];
    for (int i = 0; i < 48; i++) {
        float t = (float)i / 48 * 2 * PI;
        float x = 16 * powf(sinf(t), 3);
        float y = -(13 * cosf(t) - 5 * cosf(2 * t) - 2 * cosf(3 * t) - cosf(4 * t));
        pts[i] = (Vector2){c.x + x * s / 34, c.y + y * s / 34 - s * 0.02f};
    }
    if (fill) for (int i = 0; i < 48; i++) tri(c, pts[i], pts[(i + 1) % 48], col);
    else for (int i = 0; i < 48; i++) DrawLineEx(pts[i], pts[(i + 1) % 48], th, col);
}

void icon_draw(Icon ic, Vector2 c, float s, Color col) {
    float h = s / 2, th = fmaxf(1.5f, s * 0.085f);
    switch (ic) {
    case IC_PLAY:
        tri((Vector2){c.x - h * 0.5f, c.y - h * 0.72f}, (Vector2){c.x - h * 0.5f, c.y + h * 0.72f}, (Vector2){c.x + h * 0.78f, c.y}, col);
        break;
    case IC_PAUSE:
        DrawRectangleRounded((Rectangle){c.x - h * 0.55f, c.y - h * 0.68f, h * 0.38f, h * 1.36f}, 0.5f, 4, col);
        DrawRectangleRounded((Rectangle){c.x + h * 0.17f, c.y - h * 0.68f, h * 0.38f, h * 1.36f}, 0.5f, 4, col);
        break;
    case IC_NEXT:
    case IC_PREV: {
        float d = ic == IC_NEXT ? 1 : -1;
        tri((Vector2){c.x - d * h * 0.62f, c.y - h * 0.58f}, (Vector2){c.x - d * h * 0.62f, c.y + h * 0.58f}, (Vector2){c.x + d * h * 0.38f, c.y}, col);
        DrawRectangleRounded((Rectangle){d > 0 ? c.x + h * 0.42f : c.x - h * 0.6f, c.y - h * 0.58f, h * 0.18f, h * 1.16f}, 0.5f, 4, col);
        break;
    }
    case IC_SHUFFLE:
        DrawLineBezier((Vector2){c.x - h * 0.8f, c.y - h * 0.45f}, (Vector2){c.x + h * 0.6f, c.y + h * 0.45f}, th, col);
        DrawLineBezier((Vector2){c.x - h * 0.8f, c.y + h * 0.45f}, (Vector2){c.x + h * 0.6f, c.y - h * 0.45f}, th, col);
        arrow_head((Vector2){c.x + h * 0.8f, c.y + h * 0.45f}, 0, h * 0.32f, th, col);
        arrow_head((Vector2){c.x + h * 0.8f, c.y - h * 0.45f}, 0, h * 0.32f, th, col);
        break;
    case IC_REPEAT:
    case IC_REPEAT_ONE:
        DrawRectangleRoundedLinesEx((Rectangle){c.x - h * 0.75f, c.y - h * 0.45f, h * 1.5f, h * 0.9f}, 0.7f, 8, th, col);
        arrow_head((Vector2){c.x + h * 0.2f, c.y - h * 0.45f}, 0, h * 0.3f, th, col);
        if (ic == IC_REPEAT_ONE) DrawCircleV((Vector2){c.x, c.y}, h * 0.2f, col);
        break;
    case IC_HEART: heart(c, s * 0.9f, col, false, th); break;
    case IC_HEART_FILL: heart(c, s * 0.9f, col, true, th); break;
    case IC_SEARCH:
        DrawRing((Vector2){c.x - h * 0.15f, c.y - h * 0.15f}, h * 0.5f - th / 2, h * 0.5f + th / 2, 0, 360, 36, col);
        line(c.x + h * 0.25f, c.y + h * 0.25f, c.x + h * 0.72f, c.y + h * 0.72f, th, col);
        break;
    case IC_PLUS:
        line(c.x - h * 0.65f, c.y, c.x + h * 0.65f, c.y, th, col);
        line(c.x, c.y - h * 0.65f, c.x, c.y + h * 0.65f, th, col);
        break;
    case IC_CLOSE:
        line(c.x - h * 0.5f, c.y - h * 0.5f, c.x + h * 0.5f, c.y + h * 0.5f, th, col);
        line(c.x - h * 0.5f, c.y + h * 0.5f, c.x + h * 0.5f, c.y - h * 0.5f, th, col);
        break;
    case IC_BACK:
        line(c.x - h * 0.65f, c.y, c.x + h * 0.65f, c.y, th, col);
        arrow_head((Vector2){c.x - h * 0.68f, c.y}, PI, h * 0.5f, th, col);
        break;
    case IC_CHEVRON_DOWN:
        line(c.x - h * 0.5f, c.y - h * 0.22f, c.x, c.y + h * 0.28f, th, col);
        line(c.x, c.y + h * 0.28f, c.x + h * 0.5f, c.y - h * 0.22f, th, col);
        break;
    case IC_CHEVRON_LEFT:
        line(c.x + h * 0.22f, c.y - h * 0.5f, c.x - h * 0.28f, c.y, th, col);
        line(c.x - h * 0.28f, c.y, c.x + h * 0.22f, c.y + h * 0.5f, th, col);
        break;
    case IC_CHEVRON_RIGHT:
        line(c.x - h * 0.22f, c.y - h * 0.5f, c.x + h * 0.28f, c.y, th, col);
        line(c.x + h * 0.28f, c.y, c.x - h * 0.22f, c.y + h * 0.5f, th, col);
        break;
    case IC_EXPORT:
        line(c.x, c.y - h * 0.7f, c.x, c.y + h * 0.25f, th, col);
        arrow_head((Vector2){c.x, c.y + h * 0.3f}, PI / 2, h * 0.4f, th, col);
        line(c.x - h * 0.7f, c.y + h * 0.72f, c.x + h * 0.7f, c.y + h * 0.72f, th, col);
        break;
    case IC_VOLUME:
    case IC_MUTE:
        DrawRectangleRec((Rectangle){c.x - h * 0.8f, c.y - h * 0.25f, h * 0.35f, h * 0.5f}, col);
        tri((Vector2){c.x - h * 0.5f, c.y - h * 0.25f}, (Vector2){c.x - h * 0.5f, c.y + h * 0.25f}, (Vector2){c.x - h * 0.05f, c.y - h * 0.65f}, col);
        tri((Vector2){c.x - h * 0.5f, c.y + h * 0.25f}, (Vector2){c.x - h * 0.05f, c.y + h * 0.65f}, (Vector2){c.x - h * 0.05f, c.y - h * 0.65f}, col);
        if (ic == IC_VOLUME) {
            DrawRing(c, h * 0.35f, h * 0.35f + th, -45, 45, 12, col);
            DrawRing(c, h * 0.68f, h * 0.68f + th, -45, 45, 12, col);
        } else {
            line(c.x + h * 0.3f, c.y - h * 0.28f, c.x + h * 0.8f, c.y + h * 0.28f, th, col);
            line(c.x + h * 0.3f, c.y + h * 0.28f, c.x + h * 0.8f, c.y - h * 0.28f, th, col);
        }
        break;
    case IC_LYRICS:
        for (int i = 0; i < 3; i++) line(c.x - h * 0.7f, c.y - h * 0.5f + i * h * 0.5f, c.x + (i == 2 ? h * 0.1f : h * 0.7f), c.y - h * 0.5f + i * h * 0.5f, th, col);
        break;
    case IC_DISC:
        DrawRing(c, h * 0.78f - th / 2, h * 0.78f + th / 2, 0, 360, 36, col);
        DrawCircleV(c, h * 0.2f, col);
        break;
    case IC_CHECK:
        line(c.x - h * 0.6f, c.y, c.x - h * 0.15f, c.y + h * 0.45f, th * 1.1f, col);
        line(c.x - h * 0.15f, c.y + h * 0.45f, c.x + h * 0.65f, c.y - h * 0.45f, th * 1.1f, col);
        break;
    case IC_TRASH:
        DrawRectangleRoundedLinesEx((Rectangle){c.x - h * 0.48f, c.y - h * 0.4f, h * 0.96f, h * 1.15f}, 0.25f, 4, th, col);
        line(c.x - h * 0.72f, c.y - h * 0.55f, c.x + h * 0.72f, c.y - h * 0.55f, th, col);
        line(c.x - h * 0.2f, c.y - h * 0.78f, c.x + h * 0.2f, c.y - h * 0.78f, th, col);
        break;
    case IC_IMAGE:
        DrawRectangleRoundedLinesEx((Rectangle){c.x - h * 0.78f, c.y - h * 0.62f, h * 1.56f, h * 1.24f}, 0.25f, 6, th, col);
        tri((Vector2){c.x - h * 0.55f, c.y + h * 0.42f}, (Vector2){c.x - h * 0.1f, c.y - h * 0.1f}, (Vector2){c.x + h * 0.3f, c.y + h * 0.42f}, col);
        DrawCircleV((Vector2){c.x + h * 0.35f, c.y - h * 0.22f}, h * 0.14f, col);
        break;
    case IC_FOLDER:
        DrawRectangleRoundedLinesEx((Rectangle){c.x - h * 0.78f, c.y - h * 0.45f, h * 1.56f, h * 1.1f}, 0.2f, 6, th, col);
        line(c.x - h * 0.78f, c.y - h * 0.45f, c.x - h * 0.6f, c.y - h * 0.68f, th, col);
        line(c.x - h * 0.6f, c.y - h * 0.68f, c.x - h * 0.15f, c.y - h * 0.68f, th, col);
        break;
    case IC_SETTINGS:
        DrawRing(c, h * 0.46f, h * 0.46f + th, 0, 360, 32, col);
        for (int i = 0; i < 8; i++) {
            float a = i * PI / 4;
            line(c.x + cosf(a) * h * 0.62f, c.y + sinf(a) * h * 0.62f, c.x + cosf(a) * h * 0.82f, c.y + sinf(a) * h * 0.82f, th * 1.3f, col);
        }
        break;
    case IC_EDIT:
        line(c.x - h * 0.55f, c.y + h * 0.55f, c.x + h * 0.5f, c.y - h * 0.5f, th * 1.6f, col);
        line(c.x - h * 0.7f, c.y + h * 0.72f, c.x - h * 0.3f, c.y + h * 0.72f, th, col);
        break;
    case IC_CLOCK:
        DrawRing(c, h * 0.72f - th / 2, h * 0.72f + th / 2, 0, 360, 32, col);
        line(c.x, c.y, c.x, c.y - h * 0.42f, th, col);
        line(c.x, c.y, c.x + h * 0.3f, c.y + h * 0.15f, th, col);
        break;
    case IC_HOME:
        line(c.x - h * 0.75f, c.y - h * 0.05f, c.x, c.y - h * 0.72f, th, col);
        line(c.x, c.y - h * 0.72f, c.x + h * 0.75f, c.y - h * 0.05f, th, col);
        DrawRectangleRoundedLinesEx((Rectangle){c.x - h * 0.52f, c.y - h * 0.2f, h * 1.04f, h * 0.92f}, 0.15f, 4, th, col);
        break;
    case IC_LIBRARY:
        line(c.x - h * 0.6f, c.y - h * 0.65f, c.x - h * 0.6f, c.y + h * 0.65f, th, col);
        line(c.x - h * 0.15f, c.y - h * 0.65f, c.x - h * 0.15f, c.y + h * 0.65f, th, col);
        line(c.x + h * 0.25f, c.y - h * 0.6f, c.x + h * 0.7f, c.y + h * 0.6f, th, col);
        break;
    case IC_PERSON:
        DrawRing((Vector2){c.x, c.y - h * 0.32f}, h * 0.3f - th / 2, h * 0.3f + th / 2, 0, 360, 24, col);
        DrawRing((Vector2){c.x, c.y + h * 0.75f}, h * 0.62f - th / 2, h * 0.62f + th / 2, 200, 340, 24, col);
        break;
    case IC_STUDIO:
        for (int i = 0; i < 3; i++) {
            float x = c.x - h * 0.55f + i * h * 0.55f;
            line(x, c.y - h * 0.7f, x, c.y + h * 0.7f, th, col);
            float y = c.y + (i == 0 ? h * 0.3f : i == 1 ? -h * 0.32f : h * 0.08f);
            DrawCircleV((Vector2){x, y}, h * 0.17f, col);
        }
        break;
    case IC_COPY:
        DrawRectangleRoundedLinesEx((Rectangle){c.x - h * 0.35f, c.y - h * 0.35f, h * 1.05f, h * 1.05f}, 0.25f, 4, th, col);
        DrawRectangleRoundedLinesEx((Rectangle){c.x - h * 0.7f, c.y - h * 0.7f, h * 1.05f, h * 1.05f}, 0.25f, 4, th, col);
        break;
    case IC_QUEUE:
        for (int i = 0; i < 3; i++) line(c.x - h * 0.7f, c.y - h * 0.5f + i * h * 0.5f, c.x + h * 0.2f, c.y - h * 0.5f + i * h * 0.5f, th, col);
        tri((Vector2){c.x + h * 0.4f, c.y + h * 0.1f}, (Vector2){c.x + h * 0.4f, c.y + h * 0.7f}, (Vector2){c.x + h * 0.85f, c.y + h * 0.4f}, col);
        break;
    case IC_ARROW_UR: { // a bold diagonal arrow, like a sign
        float w = th * 2.2f, e = h * 0.78f;
        Vector2 tip = {c.x + e, c.y - e};
        DrawLineEx((Vector2){c.x - e, c.y + e}, (Vector2){tip.x - w * 0.5f, tip.y + w * 0.5f}, w, col);
        DrawRectangleRec((Rectangle){tip.x - e * 1.25f, tip.y, e * 1.25f, w}, col);
        DrawRectangleRec((Rectangle){tip.x - w, tip.y, w, e * 1.25f}, col);
        break;
    }
    }
}
