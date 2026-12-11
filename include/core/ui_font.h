/* Pure helpers behind the bundled bitmap fonts of src/ui.c: which baked size a "mockup px" maps to, which of several
 * sizes of one string fits, how a too-wide string is cut with "…", and whether a font has every glyph of a string.
 * No libctru: host-tested. src/ui.c supplies the measuring and glyph-lookup callbacks. */
#ifndef FIRMSYNC_CORE_UI_FONT_H
#define FIRMSYNC_CORE_UI_FONT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* The baked sizes (romfs:/fonts/regular-<px>.bcfnt and bold-<px>.bcfnt), from the smallest slot up. Their pixel list
 * is repeated as FONT_PX in the Makefile; tests/test_ui_font.c fails when the two differ. */
#define FS_UI_FONT_SLOTS 6

/* Em size in pixels of baked size `slot` (0..FS_UI_FONT_SLOTS-1); 0 for any other slot. */
int fs_ui_font_slot_px(int slot);

/* The slot a "mockup px" (the size numbers src/ui.c draws with: 8..15) is drawn at: the nearest baked size, a tie going
 * to the smaller one. Sizes outside the table clamp to the first or last slot. */
int fs_ui_font_slot(int px);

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
