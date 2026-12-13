#include "imaging.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#include "stb_image_write.h"
#pragma GCC diagnostic pop

Color color_hsv(float h, float s, float v) { return ColorFromHSV(fmodf(h + 360.0f, 360.0f), s, v); }

void color_to_hsv(Color c, float *h, float *s, float *v) {
    Vector3 r = ColorToHSV(c);
    *h = r.x;
    *s = r.y;
    *v = r.z;
}

unsigned str_hash(const char *s) {
    unsigned h = 2166136261u;
    for (; s && *s; s++) h = (h ^ (unsigned char)*s) * 16777619u;
    return h;
}

Image img_square(Image src, int max_size) {
    Image img = ImageCopy(src);
    ImageFormat(&img, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    int side = img.width < img.height ? img.width : img.height;
    ImageCrop(&img, (Rectangle){(float)(img.width - side) / 2, (float)(img.height - side) / 2, (float)side, (float)side});
    if (side > max_size) ImageResize(&img, max_size, max_size);
    return img;
}

Color img_accent(Image img, const char *seed) {
    Image small = ImageCopy(img);
    ImageFormat(&small, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    ImageResize(&small, 32, 32);
    Color *px = (Color *)small.data;
    float bw[12] = {0}, br[12] = {0}, bg[12] = {0}, bb[12] = {0};
    for (int i = 0; i < 32 * 32; i++) {
        float h, s, v;
        color_to_hsv(px[i], &h, &s, &v);
        if (v < 0.18f || s < 0.18f) continue;
        float w = s * s * v;
        int b = ((int)(h / 30.0f)) % 12;
        bw[b] += w;
        br[b] += px[i].r * w;
        bg[b] += px[i].g * w;
        bb[b] += px[i].b * w;
    }
    UnloadImage(small);
    int best = 0;
    for (int b = 1; b < 12; b++) if (bw[b] > bw[best]) best = b;
    if (bw[best] < 2.0f) return color_hsv((float)(str_hash(seed) % 360), 0.45f, 0.85f);
    float w = bw[best];
    Color c = {(unsigned char)(br[best] / w), (unsigned char)(bg[best] / w), (unsigned char)(bb[best] / w), 255};
    float h, s, v;
    color_to_hsv(c, &h, &s, &v);
    // keep accents readable on a dark background without shouting
    s = fminf(fmaxf(s, 0.45f), 0.8f);
    v = fminf(fmaxf(v, 0.7f), 0.95f);
    return color_hsv(h, s, v);
}

typedef struct { unsigned char *p; size_t n, cap; } MemOut;
static void mem_write(void *ctx, void *data, int size) {
    MemOut *m = ctx;
    if (m->n + (size_t)size > m->cap) {
        m->cap = (m->n + (size_t)size) * 2;
        m->p = realloc(m->p, m->cap);
    }
    memcpy(m->p + m->n, data, (size_t)size);
    m->n += (size_t)size;
}

unsigned char *img_encode_jpg(Image img, int quality, size_t *size) {
    Image rgb = ImageCopy(img);
    ImageFormat(&rgb, PIXELFORMAT_UNCOMPRESSED_R8G8B8);
    MemOut m = {0};
    int ok = stbi_write_jpg_to_func(mem_write, &m, rgb.width, rgb.height, 3, rgb.data, quality);
    UnloadImage(rgb);
    if (!ok) { free(m.p); return NULL; }
    *size = m.n;
    return m.p;
}

// Quiet generated cover: one hue, a soft gradient and a single shape.
Image img_generate_cover(const char *title, const char *artist) {
    unsigned h = str_hash(title) ^ (str_hash(artist) * 31u);
    float hue = (float)(h % 360);
    Color top = color_hsv(hue, 0.35f, 0.32f), bottom = color_hsv(hue + 18, 0.55f, 0.16f);
    Color shape = color_hsv(hue - 12, 0.4f, 0.78f);
    const int S = 1000;
    Image img = GenImageGradientLinear(S, S, 0, top, bottom);
    int style = (int)((h / 360) % 3);
    if (style == 0) {
        ImageDrawCircle(&img, S / 2, S / 2, S / 4, shape);
    } else if (style == 1) {
        for (int r = S / 3; r > 30; r -= 46) ImageDrawCircleLines(&img, S / 2, (int)(S * 0.58f), r, ColorAlpha(shape, 0.85f));
    } else {
        ImageDrawRectangle(&img, S / 4, S / 4, S / 2, S / 2, shape);
        ImageDrawCircle(&img, S / 2, S / 2, S / 6, bottom);
    }
    return img;
}
