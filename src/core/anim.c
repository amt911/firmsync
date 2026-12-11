#include "core/anim.h"

static float clamp01(float t)
{
    return t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
}

float fs_anim_ease_out(float t)
{
    float u = 1.0f - clamp01(t);
    return 1.0f - u * u * u;
}

void fs_tween_jump(fs_tween *tw, float v)
{
    tw->from = v;
    tw->to = v;
    tw->start_ms = 0;
    tw->dur_ms = 0;
}

float fs_tween_value(const fs_tween *tw, uint64_t now_ms)
{
    if (tw->dur_ms == 0 || now_ms < tw->start_ms || now_ms - tw->start_ms >= tw->dur_ms) {
        return tw->to;
    }
    float t = (float)(now_ms - tw->start_ms) / (float)tw->dur_ms;
    return tw->from + (tw->to - tw->from) * fs_anim_ease_out(t);
}

bool fs_tween_done(const fs_tween *tw, uint64_t now_ms)
{
    return tw->dur_ms == 0 || now_ms < tw->start_ms || now_ms - tw->start_ms >= tw->dur_ms;
}

void fs_tween_to(fs_tween *tw, float to, uint64_t now_ms, uint32_t dur_ms)
{
    if (to == tw->to) {
        return;
    }
    tw->from = fs_tween_value(tw, now_ms);
    tw->to = to;
    tw->start_ms = now_ms;
    tw->dur_ms = dur_ms;
}

uint32_t fs_anim_mix(uint32_t a, uint32_t b, float t)
{
    t = clamp01(t);
    uint32_t out = 0;
    for (int shift = 0; shift < 32; shift += 8) {
        float ca = (float)((a >> shift) & 0xFFu);
        float cb = (float)((b >> shift) & 0xFFu);
        out |= (uint32_t)(ca + (cb - ca) * t + 0.5f) << shift;
    }
    return out;
}

float fs_anim_follow(float shown, float target, uint32_t dt_ms)
{
    if (target < 0.0f) {
        return 0.0f;
    }
    if (target > 1000.0f) {
        target = 1000.0f;
    }
    if (target < shown) {
        return target;
    }
    float step = dt_ms >= FS_ANIM_PROGRESS_MS ? 1.0f : (float)dt_ms / (float)FS_ANIM_PROGRESS_MS;
    float v = shown + (target - shown) * step;
    return target - v < 1.0f ? target : v;
}

float fs_anim_pulse(uint64_t now_ms)
{
    uint32_t p = (uint32_t)(now_ms % FS_ANIM_PULSE_MS);
    uint32_t half = FS_ANIM_PULSE_MS / 2;
    return (float)(p < half ? p : FS_ANIM_PULSE_MS - p) / (float)half;
}

float fs_anim_startup(uint64_t elapsed_ms, int item)
{
    uint64_t start = (uint64_t)(item < 0 ? 0 : item) * FS_ANIM_STARTUP_STAGGER_MS;
    if (elapsed_ms <= start) {
        return 0.0f;
    }
    return fs_anim_ease_out((float)(elapsed_ms - start) / (float)FS_ANIM_STARTUP_ITEM_MS);
}
