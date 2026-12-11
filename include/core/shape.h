/* Which corner radius src/ui.c draws a rounded shape with. The shapes are white anti-aliased sprites (gfx/ui/disc_rN.png,
 * made by tools/gen-ui-sprites.py) tinted at draw time, so only a fixed set of radii exists. No libctru: host-tested. */
#ifndef FIRMSYNC_CORE_SHAPE_H
#define FIRMSYNC_CORE_SHAPE_H

/* Number of baked radii. tests/test_shape.c fails when this table and the atlas gfx/ui.t3s differ. */
#define FS_SHAPE_NRADII 10

/* The baked radii in half pixels (3 = 1.5 px), strictly ascending. */
extern const int fs_shape_radii2[FS_SHAPE_NRADII];

/* v rounded to the nearest whole pixel (halves go up): shapes drawn from sprites start on a pixel boundary. */
float fs_shape_snap(float v);

/* The radius, in half pixels, a w x h shape wanting corner radius want_r (px) is drawn with: the largest baked radius
 * that is <= want_r, <= w / 2 and <= h / 2. 0 = square corners (no baked radius fits). Never a missing sprite. */
int fs_shape_radius2(float want_r, float w, float h);

#endif
