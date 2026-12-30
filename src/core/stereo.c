#include "core/stereo.h"

#include "core/shape.h"

#define SLIDER_ON 0.06f
#define SLIDER_OFF 0.03f
#define FOLLOW_MS 250u

bool fs_stereo_ok(bool known, int model)
{
    return known && (model == 0 || model == 1 || model == 2 || model == 4); /* 3 = Old 2DS, 5 = New 2DS XL */
}

bool fs_stereo_next(bool on, float slider)
{
    return slider >= (on ? SLIDER_OFF : SLIDER_ON);
}

float fs_stereo_follow(float depth, float slider, unsigned dt_ms)
{
    float step = dt_ms >= FOLLOW_MS ? 1.0f : (float)dt_ms / (float)FOLLOW_MS;
    if (slider > depth)
        return depth + step < slider ? depth + step : slider;
    return depth - step > slider ? depth - step : slider;
}

bool fs_stereo_step(bool on, float *depth, float slider, unsigned dt_ms)
{
    *depth = on ? fs_stereo_follow(*depth, slider, dt_ms) : 0.0f;
    bool next = fs_stereo_next(on, *depth > slider ? *depth : slider);
    if (!next)
        *depth = 0.0f;
    return next;
}

float fs_stereo_dx(float level, float slider, fs_eye eye)
{
    float s = slider < 0.0f ? 0.0f : slider > 1.0f ? 1.0f : slider;
    float parallax = fs_shape_snap(level * s);
    float left = fs_shape_snap(parallax / 2.0f);
    return eye == FS_EYE_LEFT ? left : left - parallax;
}

float fs_stereo_row_lift(float sel_px, float row_px, float pitch)
{
    float d = sel_px > row_px ? sel_px - row_px : row_px - sel_px;
    return d >= pitch ? 0.0f : 1.0f - d / pitch;
}
