#include "art.h"
#include "imaging.h"
#include "ui.h"

#include "rlgl.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

// ------------------------------------------------------------ cover shader
//
// Rounded-rectangle mask computed from texture coordinates. fwidth() gives a
// one-pixel anti-aliased edge at any scale, also on cards drawn in perspective.

static const char *COVER_FS =
    "#version 330\n"
    "in vec2 fragTexCoord; in vec4 fragColor; out vec4 finalColor;\n"
    "uniform sampler2D texture0; uniform vec4 colDiffuse;\n"
    "uniform vec2 size; uniform float radius;\n"
    "void main(){\n"
    "  vec2 local = fragTexCoord * size;\n"
    "  vec2 q = abs(local - size*0.5) - (size*0.5 - vec2(radius));\n"
    "  float d = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - radius;\n"
    "  float w = max(fwidth(d), 1e-5);\n"
    "  float aa = clamp(0.5 - d / w, 0.0, 1.0);\n"
    "  vec4 c = texture(texture0, fragTexCoord);\n"
    "  finalColor = vec4(c.rgb, c.a * aa) * fragColor * colDiffuse;\n"
    "}\n";

static Shader g_shader;
static int u_size, u_radius;
static Texture2D g_white;
static Texture2D g_shadow_rect, g_shadow_disc, g_glow;

// Pre-blurred shadow masks, generated once.
static Texture2D make_shadow_rect(void) {
    const int S = 129, E = 32; // rect edge at 32 px from the border, falloff ±32 px
    Image img = GenImageColor(S, S, BLANK);
    Color *px = img.data;
    for (int y = 0; y < S; y++)
        for (int x = 0; x < S; x++) {
            float qx = fabsf(x - 64.0f) - (64.0f - E), qy = fabsf(y - 64.0f) - (64.0f - E);
            float d = sqrtf(fmaxf(qx, 0) * fmaxf(qx, 0) + fmaxf(qy, 0) * fmaxf(qy, 0)) + fminf(fmaxf(qx, qy), 0);
            float t = fminf(fmaxf((d + E) / (2.0f * E), 0), 1);
            float a = 1 - t * t * (3 - 2 * t);
            px[y * S + x] = (Color){0, 0, 0, (unsigned char)(a * a * 255)};
        }
    Texture2D t = LoadTextureFromImage(img);
    SetTextureFilter(t, TEXTURE_FILTER_BILINEAR);
    SetTextureWrap(t, TEXTURE_WRAP_CLAMP);
    UnloadImage(img);
    return t;
}

// White radial falloff, tinted at draw time: glows and spotlights.
static Texture2D make_glow(void) {
    const int S = 128;
    Image img = GenImageColor(S, S, BLANK);
    Color *px = img.data;
    for (int y = 0; y < S; y++)
        for (int x = 0; x < S; x++) {
            float r = sqrtf((x - 63.5f) * (x - 63.5f) + (y - 63.5f) * (y - 63.5f)) / 64.0f;
            float a = fmaxf(0, 1 - r);
            px[y * S + x] = (Color){255, 255, 255, (unsigned char)(a * a * (3 - 2 * a) * 255)};
        }
    Texture2D t = LoadTextureFromImage(img);
    SetTextureFilter(t, TEXTURE_FILTER_BILINEAR);
    UnloadImage(img);
    return t;
}

static Texture2D make_shadow_disc(void) {
    const int S = 128;
    Image img = GenImageColor(S, S, BLANK);
    Color *px = img.data;
    for (int y = 0; y < S; y++)
        for (int x = 0; x < S; x++) {
            float r = sqrtf((x - 63.5f) * (x - 63.5f) + (y - 63.5f) * (y - 63.5f)) / 64.0f;
            float t = fminf(fmaxf((r - 0.45f) / 0.55f, 0), 1);
            float a = 1 - t * t * (3 - 2 * t);
            px[y * S + x] = (Color){0, 0, 0, (unsigned char)(a * a * 255)};
        }
    Texture2D t = LoadTextureFromImage(img);
    SetTextureFilter(t, TEXTURE_FILTER_BILINEAR);
    UnloadImage(img);
    return t;
}

// ------------------------------------------------------------ disc cache

// Size of the surface the frame is drawn to, in pixels, and pixels per UI unit.
static int g_tw = 1, g_th = 1;
static float g_ts = 1;

// Two sizes: big records (Now Playing, Studio, album page) and small ones
// (shelves, mini player). A small disc costs 1/16 of the memory and render time.
#define DISC_CACHE 30
#define DISC_TEX_BIG 1024
#define DISC_TEX_SMALL 256
#define DISC_BIG_SLOTS 6
#define DISC_PENDING 12

typedef struct {
    const Track *owner;
    unsigned key;
    RenderTexture2D rt;
    bool ready, allocated, big;
    unsigned last_used;
} DiscEntry;

typedef struct { Track *t; DiscLook look; unsigned key; bool big; } DiscJob;

static DiscEntry g_disc[DISC_CACHE]; // [0, DISC_BIG_SLOTS) big, the rest small
static DiscJob g_jobs[DISC_PENDING];
static int g_njobs;
static unsigned g_tick;

bool art_init(void) {
    g_shader = LoadShaderFromMemory(NULL, COVER_FS);
    u_size = GetShaderLocation(g_shader, "size");
    u_radius = GetShaderLocation(g_shader, "radius");
    g_white = (Texture2D){rlGetTextureIdDefault(), 1, 1, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
    g_shadow_rect = make_shadow_rect();
    g_shadow_disc = make_shadow_disc();
    g_glow = make_glow();
    return IsShaderValid(g_shader);
}

void art_shutdown(void) {
    for (int i = 0; i < DISC_CACHE; i++) if (g_disc[i].allocated) UnloadRenderTexture(g_disc[i].rt);
    UnloadTexture(g_shadow_rect);
    UnloadTexture(g_shadow_disc);
    UnloadTexture(g_glow);
    UnloadShader(g_shader);
}

// ------------------------------------------------------------ covers

static void shader_rect(float w, float h, float radius) {
    float size[2] = {w, h};
    SetShaderValue(g_shader, u_size, size, SHADER_UNIFORM_VEC2);
    SetShaderValue(g_shader, u_radius, &radius, SHADER_UNIFORM_FLOAT);
}

void art_cover(Texture2D *tex, Rectangle r, float radius, Color placeholder, float alpha) {
    if (r.width <= 0 || r.height <= 0 || alpha <= 0) return;
    bool ok = tex && tex->id;
    Texture2D t = ok ? *tex : g_white;
    Color tint = ok ? ui_alpha(WHITE, alpha) : ui_alpha(placeholder, alpha);
    Rectangle src = {0, 0, (float)t.width, (float)t.height};
    if (radius >= fminf(r.width, r.height) / 2 - 0.5f) {
        // round portraits (artists) need the anti-aliased mask
        BeginShaderMode(g_shader);
        shader_rect(r.width, r.height, fminf(r.width, r.height) / 2);
        DrawTexturePro(t, src, r, (Vector2){0, 0}, 0, tint);
        EndShaderMode();
    } else {
        // sleeves are square, like real records. No shader: covers batch into
        // a handful of draw calls instead of one each.
        DrawTexturePro(t, src, r, (Vector2){0, 0}, 0, tint);
    }
    if (!ok) {
        // a quiet record glyph so empty covers still read as music
        Vector2 c = {r.x + r.width / 2, r.y + r.height / 2};
        float s = fminf(r.width, r.height) * 0.18f;
        Color ink = ui_alpha(ui_on(placeholder), 0.25f * alpha);
        DrawRing(c, s * 0.32f, s, 0, 360, 48, ink);
    }
}

void art_cover_rot(Texture2D *tex, Vector2 c, float size, float deg, Color placeholder, float alpha) {
    if (size <= 0 || alpha <= 0) return;
    bool ok = tex && tex->id;
    Texture2D t = ok ? *tex : g_white;
    DrawTexturePro(t, (Rectangle){0, 0, (float)t.width, (float)t.height}, (Rectangle){c.x, c.y, size, size},
                   (Vector2){size / 2, size / 2}, deg, ok ? ui_alpha(WHITE, alpha) : ui_alpha(placeholder, alpha));
}

void art_track_cover(Track *t, Rectangle r, float radius, float alpha) {
    Color ph = t ? ui_mix(t->accent, TH.surface2, 0.7f) : TH.surface2;
    art_cover(t ? lib_thumb(t) : NULL, r, radius, ph, alpha);
}

void art_blur_bg(Track *t, Rectangle r, float alpha) {
    if (!t) return;
    lib_thumb(t);
    if (t->thumb_state != 1) return;
    // crop the 16 px blur texture to the target's aspect, hiding edge texels
    Rectangle src = {1.5f, 1.5f, (float)t->blur.width - 3, (float)t->blur.height - 3};
    float aspect = r.width / r.height;
    if (aspect > 1) { float hh = src.height / aspect; src.y += (src.height - hh) / 2; src.height = hh; }
    else { float ww = src.width * aspect; src.x += (src.width - ww) / 2; src.width = ww; }
    DrawTexturePro(t->blur, src, r, (Vector2){0, 0}, 0, ui_alpha(WHITE, alpha));
}

// ------------------------------------------------------------ shadows

void art_shadow(Rectangle r, float radius, float blur, float alpha) {
    (void)radius;
    float b = fmaxf(1, blur);
    Rectangle o = {r.x - b, r.y - b, r.width + 2 * b, r.height + 2 * b};
    float cw = fminf(2 * b, o.width / 2), ch = fminf(2 * b, o.height / 2);
    Color tint = ui_alpha(WHITE, alpha);
    // nine slices: corners scale with the blur, edges and center stretch
    float sx[4] = {0, 64, 65, 129}, dx[4] = {o.x, o.x + cw, o.x + o.width - cw, o.x + o.width};
    float sy[4] = {0, 64, 65, 129}, dy[4] = {o.y, o.y + ch, o.y + o.height - ch, o.y + o.height};
    for (int j = 0; j < 3; j++)
        for (int i = 0; i < 3; i++) {
            Rectangle s = {sx[i], sy[j], sx[i + 1] - sx[i], sy[j + 1] - sy[j]};
            Rectangle d = {dx[i], dy[j], dx[i + 1] - dx[i], dy[j + 1] - dy[j]};
            if (d.width > 0.01f && d.height > 0.01f) DrawTexturePro(g_shadow_rect, s, d, (Vector2){0, 0}, 0, tint);
        }
}

void art_glow(Rectangle r, Color c) {
    if (c.a == 0) return;
    DrawTexturePro(g_glow, (Rectangle){0, 0, 128, 128}, r, (Vector2){0, 0}, 0, c);
}

void art_shadow_circle(Vector2 c, float radius, float blur, float alpha) {
    float R = radius + blur;
    DrawTexturePro(g_shadow_disc, (Rectangle){0, 0, 128, 128}, (Rectangle){c.x - R, c.y - R, 2 * R, 2 * R}, (Vector2){0, 0}, 0,
                   ui_alpha(WHITE, alpha));
}

// ------------------------------------------------------------ disc drawing

// Annulus filled with a texture, rotated by `angle` degrees.
static void tex_ring(Texture2D tex, Vector2 c, float r_in, float r_out, float uv_r, float angle, Color tint) {
    const int N = 128;
    float rot = angle * DEG2RAD;
    float ki = r_in / uv_r * 0.5f, ko = r_out / uv_r * 0.5f;
    rlSetTexture(tex.id);
    rlBegin(RL_QUADS);
    rlColor4ub(tint.r, tint.g, tint.b, tint.a);
    for (int i = 0; i < N; i++) {
        float a0 = (float)i / N * 2 * PI, a1 = (float)(i + 1) / N * 2 * PI;
        float ca0 = cosf(a0), sa0 = sinf(a0), ca1 = cosf(a1), sa1 = sinf(a1);
        float u0 = cosf(a0 - rot), v0 = sinf(a0 - rot), u1 = cosf(a1 - rot), v1 = sinf(a1 - rot);
        rlTexCoord2f(0.5f + u0 * ki, 0.5f + v0 * ki); rlVertex2f(c.x + ca0 * r_in, c.y + sa0 * r_in);
        rlTexCoord2f(0.5f + u1 * ki, 0.5f + v1 * ki); rlVertex2f(c.x + ca1 * r_in, c.y + sa1 * r_in);
        rlTexCoord2f(0.5f + u1 * ko, 0.5f + v1 * ko); rlVertex2f(c.x + ca1 * r_out, c.y + sa1 * r_out);
        rlTexCoord2f(0.5f + u0 * ko, 0.5f + v0 * ko); rlVertex2f(c.x + ca0 * r_out, c.y + sa0 * r_out);
    }
    rlEnd();
    rlSetTexture(0);
}

static int g_ring_seg = 256;
static void ring(Vector2 c, float r0, float r1, Color col) { DrawRing(c, r0, r1, 0, 360, g_ring_seg, col); }

// Full-detail disc, drawn once into the cache texture.
static void draw_disc_detail(Texture2D *cover, DiscLook L, Vector2 c, float R) {
    bool tex = cover && cover->id;
    g_ring_seg = R > 300 ? 256 : 96;
    float px = fmaxf(R / 180, 1.6f); // groove pitch
    if (L.style == DISC_CD) {
        ring(c, R * 0.075f, R, (Color){206, 209, 215, 255});
        if (tex) tex_ring(*cover, c, R * 0.33f, R * 0.975f, R * 0.975f, 0, WHITE);
        else ring(c, R * 0.33f, R * 0.975f, L.accent);
        ring(c, R * 0.975f, R, (Color){226, 229, 234, 255});
        ring(c, R * 0.16f, R * 0.33f, (Color){232, 235, 240, 210});
        ring(c, R * 0.255f, R * 0.262f, (Color){255, 255, 255, 150});
        ring(c, R * 0.075f, R * 0.16f, (Color){240, 243, 247, 120});
        return;
    }
    if (L.style == DISC_PICTURE) {
        ring(c, R * 0.94f, R, (Color){255, 255, 255, 46}); // clear PVC rim
        if (tex) tex_ring(*cover, c, R * 0.02f, R * 0.94f, R * 0.94f, 0, WHITE);
        else ring(c, R * 0.02f, R * 0.94f, L.accent);
        for (float r = R * 0.36f; r < R * 0.93f; r += fmaxf(R / 140, 2.0f)) ring(c, r, r + 0.7f, (Color){255, 255, 255, 5});
        return;
    }
    // vinyl
    Color body = L.vinyl;
    if (L.finish == FINISH_CLEAR) body.a = 200;
    ring(c, R * 0.02f, R, body);
    if (L.finish == FINISH_MARBLE) {
        float h, s, v;
        color_to_hsv(L.vinyl, &h, &s, &v);
        Color a = color_hsv(h + 12, s * 0.5f, fminf(1, v + 0.3f)), b = color_hsv(h - 10, s, v * 0.55f);
        for (int i = 0; i < 14; i++) {
            float st = i * 47.0f + (i % 3) * 17.0f;
            float r0 = R * (0.36f + 0.04f * (i % 6)), r1 = R * (0.6f + 0.05f * (i % 7));
            DrawRing(c, r0, fminf(R * 0.99f, r1 + R * 0.2f), st, st + 18 + (i % 4) * 11, 48, ui_alpha(i % 2 ? a : b, 0.28f));
        }
    }
    bool dark = ui_luma(L.vinyl) < 0.5f;
    Color g1 = dark ? (Color){255, 255, 255, 7} : (Color){0, 0, 0, 12};
    Color g2 = dark ? (Color){255, 255, 255, 12} : (Color){0, 0, 0, 20};
    int i = 0;
    for (float r = R * 0.36f; r < R * 0.965f; r += px, i++) ring(c, r, r + 0.8f, (i % 4 == 0) ? g2 : g1);
    // smooth bands between songs
    const float bands[] = {0.5f, 0.63f, 0.77f, 0.89f};
    for (int k = 0; k < 4; k++) ring(c, R * bands[k], R * (bands[k] + 0.008f), ui_alpha(body, 0.85f));
    ring(c, R * 0.985f, R, dark ? (Color){255, 255, 255, 18} : (Color){0, 0, 0, 30});
    // label
    if (tex) tex_ring(*cover, c, R * 0.02f, R * 0.34f, R * 0.34f, 0, WHITE);
    else ring(c, R * 0.02f, R * 0.34f, L.accent);
    ring(c, R * 0.338f, R * 0.348f, (Color){0, 0, 0, 70});
    DrawCircleV(c, R * 0.02f, (Color){24, 24, 26, 255});
}

// Light that stays still while the disc turns.
static void sheen(Vector2 c, float r0, float r1, float strength, bool rainbow) {
    if (strength <= 0) return;
    const float centers[2] = {-48, 132};
    const int N = 20;
    const float half = 24;
    rlBegin(RL_QUADS);
    for (int w = 0; w < 2; w++) {
        for (int i = 0; i < N; i++) {
            float t0 = (float)i / N, t1 = (float)(i + 1) / N;
            float a0 = (centers[w] - half + t0 * 2 * half) * DEG2RAD, a1 = (centers[w] - half + t1 * 2 * half) * DEG2RAD;
            float k0 = 1 - (2 * t0 - 1) * (2 * t0 - 1), k1 = 1 - (2 * t1 - 1) * (2 * t1 - 1);
            k0 *= k0;
            k1 *= k1;
            Color c0 = WHITE, c1 = WHITE;
            if (rainbow) { c0 = color_hsv(200 + t0 * 160, 0.35f, 1); c1 = color_hsv(200 + t1 * 160, 0.35f, 1); }
            unsigned char al0 = (unsigned char)(255 * strength * k0), al1 = (unsigned char)(255 * strength * k1);
            float ca0 = cosf(a0), sa0 = sinf(a0), ca1 = cosf(a1), sa1 = sinf(a1);
            rlColor4ub(c0.r, c0.g, c0.b, al0); rlVertex2f(c.x + ca0 * r0, c.y + sa0 * r0);
            rlColor4ub(c1.r, c1.g, c1.b, al1); rlVertex2f(c.x + ca1 * r0, c.y + sa1 * r0);
            rlColor4ub(c1.r, c1.g, c1.b, al1); rlVertex2f(c.x + ca1 * r1, c.y + sa1 * r1);
            rlColor4ub(c0.r, c0.g, c0.b, al0); rlVertex2f(c.x + ca0 * r1, c.y + sa0 * r1);
        }
    }
    rlEnd();
}

DiscLook art_look_of(const Track *t) {
    if (!t) return (DiscLook){DISC_VINYL, FINISH_GLOSS, (Color){16, 16, 18, 255}, (Color){120, 120, 128, 255}};
    return (DiscLook){t->disc, t->finish, t->vinyl, t->accent};
}

static unsigned look_key(const Track *t, DiscLook L, bool big) {
    unsigned h = 2166136261u;
    unsigned vinyl, accent;
    memcpy(&vinyl, &L.vinyl, 4);
    memcpy(&accent, &L.accent, 4);
    unsigned v[8] = {(unsigned)L.style, (unsigned)L.finish, vinyl, accent,
                     t ? (unsigned)t->thumb_gen : 0, t ? (unsigned)(t->thumb_state == 1) : 0, big, 0};
    for (int i = 0; i < 8; i++) h = (h ^ v[i]) * 16777619u;
    return h;
}

static DiscEntry *disc_find(const Track *t, unsigned key) {
    for (int i = 0; i < DISC_CACHE; i++)
        if (g_disc[i].ready && g_disc[i].owner == t && g_disc[i].key == key) return &g_disc[i];
    return NULL;
}

// The cached render of this look, or this track's previous one while the new
// render is queued (so a change never flashes). NULL only the very first time.
static DiscEntry *disc_get(Track *t, DiscLook L, bool big) {
    lib_thumb(t);
    unsigned key = look_key(t, L, big);
    DiscEntry *e = disc_find(t, key);
    if (e) return e;
    bool queued = false;
    for (int j = 0; j < g_njobs; j++) if (g_jobs[j].t == t && g_jobs[j].key == key) queued = true;
    if (!queued && g_njobs < DISC_PENDING) g_jobs[g_njobs++] = (DiscJob){t, L, key, big};
    for (int i = 0; i < DISC_CACHE; i++)
        if (g_disc[i].ready && g_disc[i].owner == t && g_disc[i].big == big) return &g_disc[i];
    for (int i = 0; i < DISC_CACHE; i++)
        if (g_disc[i].ready && g_disc[i].owner == t) return &g_disc[i];
    return NULL;
}

void art_prepare(void) {
    g_tick++;
    // At most one big and four small renders per frame: no hitch when a page
    // full of records appears, the rest come in over the next frames.
    int big_left = 1, small_left = 4, kept = 0;
    for (int j = 0; j < g_njobs; j++) {
        DiscJob *job = &g_jobs[j];
        if (disc_find(job->t, job->key)) continue;
        int *left = job->big ? &big_left : &small_left;
        if (*left <= 0) { g_jobs[kept++] = *job; continue; }
        (*left)--;
        int lo = job->big ? 0 : DISC_BIG_SLOTS, hi = job->big ? DISC_BIG_SLOTS : DISC_CACHE;
        // reuse this track's old slot of the same size, else a free one, else the least recently used
        DiscEntry *e = NULL;
        for (int i = lo; i < hi && !e; i++) if (g_disc[i].allocated && g_disc[i].owner == job->t) e = &g_disc[i];
        for (int i = lo; i < hi && !e; i++) if (!g_disc[i].allocated) e = &g_disc[i];
        if (!e) {
            e = &g_disc[lo];
            for (int i = lo + 1; i < hi; i++) if (g_disc[i].last_used < e->last_used) e = &g_disc[i];
        }
        int size = job->big ? DISC_TEX_BIG : DISC_TEX_SMALL;
        if (!e->allocated) { e->rt = LoadRenderTexture(size, size); e->allocated = true; }
        Texture2D *cover = job->t ? lib_thumb(job->t) : NULL;
        BeginTextureMode(e->rt);
        ClearBackground(BLANK);
        rlSetBlendFactorsSeparate(RL_SRC_ALPHA, RL_ONE_MINUS_SRC_ALPHA, RL_ONE, RL_ONE_MINUS_SRC_ALPHA, RL_FUNC_ADD, RL_FUNC_ADD);
        BeginBlendMode(BLEND_CUSTOM_SEPARATE);
        draw_disc_detail(cover, job->look, (Vector2){size / 2.0f, size / 2.0f}, size / 2.0f - 2);
        EndBlendMode();
        EndTextureMode();
        GenTextureMipmaps(&e->rt.texture);
        SetTextureFilter(e->rt.texture, TEXTURE_FILTER_TRILINEAR);
        e->owner = job->t;
        e->key = job->key;
        e->big = job->big;
        e->ready = true;
        e->last_used = g_tick;
    }
    g_njobs = kept;
}

void art_disc(Track *t, DiscLook L, Vector2 c, float R, float angle, float alpha) {
    if (R <= 0.5f || alpha <= 0) return;
    DiscEntry *e = disc_get(t, L, R * g_ts > 150);
    art_shadow_circle((Vector2){c.x, c.y + R * 0.04f}, R, R * 0.12f, 0.45f * alpha);
    if (e) {
        e->last_used = g_tick;
        Texture2D tx = e->rt.texture;
        DrawTexturePro(tx, (Rectangle){0, 0, (float)tx.width, -(float)tx.height}, (Rectangle){c.x, c.y, 2 * R, 2 * R}, (Vector2){R, R}, angle,
                       ui_alpha(WHITE, alpha));
    } else {
        // first frame for this look: a flat stand-in while the texture renders
        Color body = L.style == DISC_CD ? (Color){206, 209, 215, 255} : L.style == DISC_PICTURE ? L.accent : L.vinyl;
        DrawCircleV(c, R, ui_alpha(body, alpha));
        if (L.style == DISC_VINYL) DrawCircleV(c, R * 0.34f, ui_alpha(L.accent, alpha));
    }
    if (L.style == DISC_CD) sheen(c, R * 0.17f, R * 0.98f, 0.22f * alpha, true);
    else if (L.style == DISC_PICTURE) sheen(c, R * 0.05f, R * 0.98f, 0.10f * alpha, false);
    else {
        float g = L.finish == FINISH_MATTE ? 0.025f : L.finish == FINISH_CLEAR ? 0.09f : 0.06f;
        sheen(c, R * 0.36f, R * 0.98f, g * alpha, false);
    }
}

// ------------------------------------------------------------ 3D

static Rectangle g_vp;

void art_set_target(int w, int h, float scale) { g_tw = w; g_th = h; g_ts = scale > 0 ? scale : 1; }

void art_begin3d(Camera3D cam, Rectangle vp) {
    g_vp = vp;
    rlDrawRenderBatchActive();
    BeginScissorMode((int)vp.x, (int)vp.y, (int)vp.width, (int)vp.height);
    // render targets are flipped relative to the screen
    rlViewport((int)(vp.x * g_ts), (int)(g_th - (vp.y + vp.height) * g_ts), (int)(vp.width * g_ts), (int)(vp.height * g_ts));
    rlMatrixMode(RL_PROJECTION);
    rlPushMatrix();
    rlLoadIdentity();
    double aspect = vp.width / vp.height;
    double top = 0.05 * tan(cam.fovy * 0.5 * DEG2RAD);
    rlFrustum(-top * aspect, top * aspect, -top, top, 0.05, 100.0);
    rlMatrixMode(RL_MODELVIEW);
    rlLoadIdentity();
    Matrix view = MatrixLookAt(cam.position, cam.target, cam.up);
    rlMultMatrixf(MatrixToFloat(view));
    rlDisableBackfaceCulling();
}

// glClear from the GL loader bundled in raylib (only the depth buffer is cleared).
extern void (*glad_glClear)(unsigned int mask);
#define SURCO_GL_DEPTH_BUFFER_BIT 0x00000100

void art_begin3d_depth(Camera3D cam, Rectangle vp) {
    art_begin3d(cam, vp);
    glad_glClear(SURCO_GL_DEPTH_BUFFER_BIT); // limited to the viewport by the scissor
    rlEnableDepthTest();
}

void art_end3d(void) {
    rlDisableDepthTest();
    rlDrawRenderBatchActive();
    rlEnableBackfaceCulling();
    rlMatrixMode(RL_PROJECTION);
    rlPopMatrix();
    rlMatrixMode(RL_MODELVIEW);
    rlLoadIdentity();
    rlViewport(0, 0, g_tw, g_th);
    EndScissorMode();
}

Vector2 art_project(Vector3 p, Camera3D cam, Rectangle vp) {
    Vector2 s = GetWorldToScreenEx(p, cam, (int)vp.width, (int)vp.height);
    return (Vector2){s.x + vp.x, s.y + vp.y};
}

static void quad3d(unsigned tex, Matrix m, float w, float h, Color c, bool flip_v, Color c_bottom) {
    Vector3 p[4] = {{-w / 2, h / 2, 0}, {-w / 2, -h / 2, 0}, {w / 2, -h / 2, 0}, {w / 2, h / 2, 0}};
    for (int i = 0; i < 4; i++) p[i] = Vector3Transform(p[i], m);
    float v0 = flip_v ? 1 : 0, v1 = flip_v ? 0 : 1;
    rlSetTexture(tex);
    rlBegin(RL_QUADS);
    rlColor4ub(c.r, c.g, c.b, c.a);
    rlTexCoord2f(0, v0); rlVertex3f(p[0].x, p[0].y, p[0].z);
    rlColor4ub(c_bottom.r, c_bottom.g, c_bottom.b, c_bottom.a);
    rlTexCoord2f(0, v1); rlVertex3f(p[1].x, p[1].y, p[1].z);
    rlTexCoord2f(1, v1); rlVertex3f(p[2].x, p[2].y, p[2].z);
    rlColor4ub(c.r, c.g, c.b, c.a);
    rlTexCoord2f(1, v0); rlVertex3f(p[3].x, p[3].y, p[3].z);
    rlEnd();
    rlSetTexture(0);
}

static Color card_color(bool ok, Color placeholder, Color tint) {
    return ok ? tint : (Color){(unsigned char)(placeholder.r * tint.r / 255), (unsigned char)(placeholder.g * tint.g / 255),
                               (unsigned char)(placeholder.b * tint.b / 255), tint.a};
}

void art_card3d(Texture2D *tex, Matrix m, float w, float h, float radius, Color placeholder, Color tint) {
    bool ok = tex && tex->id;
    Texture2D t = ok ? *tex : g_white;
    Color c = card_color(ok, placeholder, tint);
    if (radius > 0.001f) {
        BeginShaderMode(g_shader);
        shader_rect(w, h, radius);
        quad3d(t.id, m, w, h, c, false, c);
        EndShaderMode();
    } else {
        quad3d(t.id, m, w, h, c, false, c); // square: batches with its neighbours
    }
}

void art_card3d_fade(Texture2D *tex, Matrix m, float w, float h, float frac, Color placeholder, Color top, Color bottom) {
    bool ok = tex && tex->id;
    Color ct = card_color(ok, placeholder, top), cb = card_color(ok, placeholder, bottom);
    // only the bottom `frac` of the card: y from -h/2 to -h/2 + h*frac
    float y0 = -h / 2 + h * frac, y1 = -h / 2;
    Vector3 p[4] = {{-w / 2, y0, 0}, {-w / 2, y1, 0}, {w / 2, y1, 0}, {w / 2, y0, 0}};
    for (int i = 0; i < 4; i++) p[i] = Vector3Transform(p[i], m);
    float v0 = 1 - frac;
    rlSetTexture(ok ? tex->id : g_white.id);
    rlBegin(RL_QUADS);
    rlColor4ub(ct.r, ct.g, ct.b, ct.a);
    rlTexCoord2f(0, v0); rlVertex3f(p[0].x, p[0].y, p[0].z);
    rlColor4ub(cb.r, cb.g, cb.b, cb.a);
    rlTexCoord2f(0, 1); rlVertex3f(p[1].x, p[1].y, p[1].z);
    rlTexCoord2f(1, 1); rlVertex3f(p[2].x, p[2].y, p[2].z);
    rlColor4ub(ct.r, ct.g, ct.b, ct.a);
    rlTexCoord2f(1, v0); rlVertex3f(p[3].x, p[3].y, p[3].z);
    rlEnd();
    rlSetTexture(0);
}

void art_disc3d(Track *t, DiscLook L, Matrix m, float size, Color tint) {
    DiscEntry *e = disc_get(t, L, false);
    if (!e) return; // appears next frame
    e->last_used = g_tick;
    // the disc texture is a circle with alpha around it: no mask needed
    quad3d(e->rt.texture.id, m, size, size, tint, true, tint);
}

bool art_busy(void) { return g_njobs > 0; }
