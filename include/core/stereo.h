#ifndef FS_CORE_STEREO_H
#define FS_CORE_STEREO_H

#include <stdbool.h>

/* Stereoscopic top screen: what stands out, by how much, and when. Design: docs/superpowers/specs/2026-12-30-menu-3d-design.md. */

/* Pixels between the two eyes' images at full slider; negative = behind the screen. Header, footer and scroll bar stay at 0. */
#define FS_STEREO_ROW (-6.0f)
#define FS_STEREO_SELECTED 2.0f
#define FS_STEREO_CARD (-4.0f)
#define FS_STEREO_PILL 0.0f

/* Something that comes nearer without growing looks smaller. The selected row's card is this many pixels larger on each side (its contents
 * are not: scaled text blurs), and lighter. There is no more room across: the rows go from x 8 to 392 and the scroll bar follows. */
#define FS_STEREO_GROW_X 1.0f
#define FS_STEREO_GROW_Y 2.0f

typedef enum { FS_EYE_LEFT, FS_EYE_RIGHT } fs_eye;

/* Whether the console has a 3D screen. `model` is CFGU_GetSystemModel's; false when it is unknown or could not be read. */
bool fs_stereo_ok(bool known, int model);

/* Whether 3D should be on now, given whether it is and the slider (0..1). Two thresholds, so that a slider at rest between them flips nothing. */
bool fs_stereo_next(bool on, float slider);

/* The depth shown (0..1) `dt_ms` after it was `depth`: it goes to the slider's value, 250 ms for the whole way, so nothing jumps. */
float fs_stereo_follow(float depth, float slider, unsigned dt_ms);

/* One frame: moves *depth and says whether 3D is on now. It turns on flat, and off only once everything is flat again. */
bool fs_stereo_step(bool on, float *depth, float slider, unsigned dt_ms);

/* Whole pixels to move something for one eye so that it stands `level` out of the screen at full slider (negative: into it). */
float fs_stereo_dx(float level, float slider, fs_eye eye);

/* How far out (0..1) the row at `row_px` is while the selection is at `sel_px`: 1 on it, 0 a `pitch` or more away. */
float fs_stereo_row_lift(float sel_px, float row_px, float pitch);

#endif
