#include "core/shape.h"

const int fs_shape_radii2[FS_SHAPE_NRADII] = { 3, 6, 8, 12, 14, 16, 18, 20, 24, 26 };

float fs_shape_snap(float v)
{
    /* floorf(v + 0.5f) without libm (the host link has no -lm and -O0 does not inline floorf). Screen coordinates
     * are far inside the range of int. */
    float t = v + 0.5f;
    float f = (float)(int)t; /* truncates toward zero */
    return f > t ? f - 1.0f : f;
}

int fs_shape_radius2(float want_r, float w, float h)
{
    int best = 0;
    for (int i = 0; i < FS_SHAPE_NRADII; i++) {
        int r2 = fs_shape_radii2[i];
        /* in half pixels the limits are 2 * want_r, and w and h themselves (w / 2 px) */
        if ((float)r2 <= want_r * 2.0f && (float)r2 <= w && (float)r2 <= h)
            best = r2;
    }
    return best;
}
