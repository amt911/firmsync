/* Pure helpers behind the bundled bitmap fonts of src/ui.c: which baked size a "mockup px" maps to, which of several
 * sizes of one string fits, how a too-wide string is cut with "…", and whether a font has every glyph of a string.
 * No libctru: host-tested. src/ui.c supplies the measuring and glyph-lookup callbacks. */
#ifndef FIRMSYNC_CORE_UI_FONT_H
#define FIRMSYNC_CORE_UI_FONT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* The baked fonts come in two sets. The normal one is drawn one texel per pixel. The wide one is for the top screen in its
 * 800x240 mode: each font is baked at twice the size it is drawn at, so every column of texels is one of the half-width pixels
 * and every two rows are averaged into one (linear filter, exact halves). Files: romfs:/fonts/{regular,bold}-<file px>.bcfnt;
 * FONT_PX in the Makefile lists them, and tests/test_ui_font.c fails when it and the tables differ. */
#define FS_UI_FONT_SLOTS 8 /* the larger set */

int fs_ui_font_nslots(bool wide);
/* Em size, in screen pixels (the 400 px kind), slot `slot` is drawn at; 0 for a slot the set lacks. */
int fs_ui_font_slot_px(bool wide, int slot);
/* Em size the slot's file is baked at. */
int fs_ui_font_file_px(bool wide, int slot);

/* The slot a "mockup px" (the size numbers src/ui.c draws with) is drawn at: the nearest baked size, a tie going to the
 * smaller one. Sizes outside the table clamp to the first or last slot. */
int fs_ui_font_slot(bool wide, int px);

/* Can this console show the 800 px mode? Every model but the Old 2DS (libctru gfx.h). `model` is CFGU_GetSystemModel's
 * (CFG_SystemModel, 0..5); not `known`, or a number not in that list: no. */
bool fs_ui_wide_ok(bool known, int model);

/* Top of a text line `h` high centred on `y` and lifted by `lift`, such that its baseline, `base` px below the top, falls on a
 * whole pixel: the feet of the letters stay sharp also when the baseline is an odd row of a doubled font. */
float fs_ui_font_top(float y, float h, float lift, float base);

/* `widths[i]` is the width of one string at candidate i (candidates ordered from the preferred size down). Returns the
 * first i with widths[i] <= maxw, or -1 when none fits. maxw <= 0 means no limit: returns 0 (n > 0). */
int fs_ui_font_fit(const float *widths, int n, float maxw);

/* Reads the code point at `s`. Returns its length in bytes (0 at the end of the string) and stores it in *cp. A byte that is
 * not valid UTF-8 comes back as U+FFFD with length 1. */
size_t fs_ui_utf8_next(const char *s, uint32_t *cp);

/* True when has(ctx, cp) holds for every code point of `s` (an empty string: true). */
bool fs_ui_font_has_all(const char *s, bool (*has)(void *ctx, uint32_t cp), void *ctx);

/* Whether the font has a real glyph for `cp`, given `index` = what its glyph lookup returned and `alter` = the font's
 * alternate glyph index. The lookup gives `alter` for a code point the font lacks, so index != alter means present. But
 * mkbcfnt makes the alternate glyph the one of '?' (measured: index 31 in every baked font, FACTS.md), so '?' itself
 * comes back as `alter` too and is present; and a space needs no glyph. */
bool fs_ui_glyph_present(uint32_t cp, uint32_t index, uint32_t alter);

/* Width of a NUL-terminated string, in the caller's units. */
typedef float (*fs_ui_width_fn)(void *ctx, const char *s);

/* Writes into `out` (capacity `cap`) the longest prefix of `s`, cut on a UTF-8 boundary, followed by "…" (U+2026), whose
 * width is <= maxw; just "…" when no prefix fits. Returns the bytes written, not counting the NUL. `s` must be valid UTF-8
 * (fs_ui_sanitize). Needs cap >= 4. Costs about log2(characters) width calls. */
size_t fs_ui_font_ellipsize(const char *s, char *out, size_t cap, float maxw, fs_ui_width_fn width, void *ctx);

#endif
