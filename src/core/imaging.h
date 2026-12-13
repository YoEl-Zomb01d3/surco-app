// CPU image processing for covers: crop, accent color, JPEG encoding and
// generated covers. No GPU work here, so it is safe on worker threads.
#ifndef SURCO_IMAGING_H
#define SURCO_IMAGING_H

#include "raylib.h"
#include <stddef.h>

Image img_square(Image src, int max_size);                   // center crop + downscale (new image)
Color img_accent(Image img, const char *seed);                // dominant vivid color
unsigned char *img_encode_jpg(Image img, int quality, size_t *size); // malloc'd
Image img_generate_cover(const char *title, const char *artist);

Color color_hsv(float h, float s, float v);
void color_to_hsv(Color c, float *h, float *s, float *v);
unsigned str_hash(const char *s);

#endif
