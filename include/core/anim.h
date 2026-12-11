/* Pure motion logic of the UI: easing, tweens, colour mixing, progress follow, pulse and startup
 * stagger. No libctru: host-tested. src/ui.c turns these 0..1 values into positions and colours.
 * Times are milliseconds on one monotonic clock; a clock that goes back never leaves a tween
 * half-way. */
#ifndef FIRMSYNC_CORE_ANIM_H
#define FIRMSYNC_CORE_ANIM_H

#include <stdbool.h>
#include <stdint.h>

#define FS_ANIM_PAGE_MS            180
#define FS_ANIM_PAGE_SLIDE_PX      16
#define FS_ANIM_SELECT_MS          120
#define FS_ANIM_PILL_MS            150
#define FS_ANIM_PRESS_MS           100
/* Shorter than the confirm guard (FS_UI_CONFIRM_ARM_FRAMES), so a dialog is fully drawn before it can be confirmed. */
#define FS_ANIM_DIALOG_MS 150
#define FS_ANIM_DIALOG_RISE_PX     8
#define FS_ANIM_STARTUP_STAGGER_MS 60
#define FS_ANIM_STARTUP_ITEM_MS    180 /* 3 items: 2 * 60 + 180 = 300 ms */
#define FS_ANIM_STARTUP_RISE_PX    12
#define FS_ANIM_PULSE_MS           1200
#define FS_ANIM_PROGRESS_MS        150

/* 1 - (1 - t)^3, t clamped to [0, 1]. */
float fs_anim_ease_out(float t);

typedef struct {
    float from, to;
    uint64_t start_ms;
    uint32_t dur_ms;
} fs_tween;

/* At rest on v. */
void fs_tween_jump(fs_tween *tw, float v);
/* Glide to `to`. Same target as now: no restart. Otherwise starts from the current value. */
void fs_tween_to(fs_tween *tw, float to, uint64_t now_ms, uint32_t dur_ms);
/* `to` when dur_ms == 0, when the clock went back or when the time is up. */
float fs_tween_value(const fs_tween *tw, uint64_t now_ms);
bool fs_tween_done(const fs_tween *tw, uint64_t now_ms);

/* Each of the 4 bytes: floor(a + (b - a) * t + 0.5), t clamped to [0, 1]. */
uint32_t fs_anim_mix(uint32_t a, uint32_t b, float t);

/* Progress bar (0..1000 permille): moves `shown` toward `target` over FS_ANIM_PROGRESS_MS; a target
 * below `shown` (a new operation) jumps; above 1000 is capped; negative (not busy) gives 0. */
float fs_anim_follow(float shown, float target, uint32_t dt_ms);

/* Triangle wave 0 -> 1 -> 0 over FS_ANIM_PULSE_MS. */
float fs_anim_pulse(uint64_t now_ms);

/* Eased progress of startup item `item` (0 logo, 1 first card, 2 second card). */
float fs_anim_startup(uint64_t elapsed_ms, int item);

#endif
