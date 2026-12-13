// Drawing of covers, discs, shadows and the small 3D helpers used by carousels.
//
// Discs are rendered once into a cached texture (grooves, label, finish) and then
// drawn as a single rotated quad, so a spinning record costs one draw call.
#ifndef SURCO_ART_H
#define SURCO_ART_H

#include "library.h"
#include "raylib.h"
#include "raymath.h"

bool art_init(void);
void art_shutdown(void);
// Renders pending disc textures. Call once per frame BEFORE any drawing begins
// (it switches render targets).
void art_prepare(void);

// Covers are square, like record sleeves. A radius of half the side or more draws a
// round portrait (artists). A NULL/absent texture draws a neutral placeholder.
void art_cover(Texture2D *tex, Rectangle r, float radius, Color placeholder, float alpha);
void art_track_cover(Track *t, Rectangle r, float radius, float alpha);
// Square cover centered at c, rotated by deg.
void art_cover_rot(Texture2D *tex, Vector2 c, float size, float deg, Color placeholder, float alpha);
// Blurred cover filling r (backgrounds).
void art_blur_bg(Track *t, Rectangle r, float alpha);

// Discs
typedef struct {
    DiscStyle style;
    DiscFinish finish;
    Color vinyl, accent;
} DiscLook;
DiscLook art_look_of(const Track *t);
// `t` provides the cover for the label (may be NULL).
void art_disc(Track *t, DiscLook look, Vector2 c, float radius, float angle_deg, float alpha);

// Soft shadows from pre-blurred textures.
void art_shadow(Rectangle r, float radius, float blur, float alpha);
void art_shadow_circle(Vector2 c, float radius, float blur, float alpha);
// Soft elliptic glow filling r (spotlights, ambient color). One textured quad.
void art_glow(Rectangle r, Color c);

// 3D: a perspective scene inside a screen rectangle.
// The surface being drawn to (screen or a texture) in pixels, and pixels per UI unit.
void art_set_target(int w, int h, float scale);
void art_begin3d(Camera3D cam, Rectangle viewport);
// Same, with depth testing: for scenes where objects cut through each other.
void art_begin3d_depth(Camera3D cam, Rectangle viewport);
void art_end3d(void);
Vector2 art_project(Vector3 p, Camera3D cam, Rectangle viewport);
// Rounded card in 3D: `m` places a w×h quad centered at the origin on the XY plane.
void art_card3d(Texture2D *tex, Matrix m, float w, float h, float radius, Color placeholder, Color tint);
// The bottom `frac` of a square card, tinted from `top` (at the cut) to `bottom`
// (at its lower edge). Mirrored, it is a reflection that fades out.
void art_card3d_fade(Texture2D *tex, Matrix m, float w, float h, float frac, Color placeholder, Color top, Color bottom);
// A disc lying on the plane `m` places (size = diameter), from the disc cache.
void art_disc3d(Track *t, DiscLook look, Matrix m, float size, Color tint);
// True while disc textures are waiting to be rendered.
bool art_busy(void);

#endif
