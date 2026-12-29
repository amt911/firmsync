# Crisp text — design (2026-12-10)

**Amended 2026-12-29:** wide mode and font sizes are now those of `2026-12-29-wide-text-design.md`.

## Intent

The user, on a real console (2026-12-10): "El texto se ve algo borroso, habría que mejorarlo mucho." Until now `src/ui.c`
drew every string with the console's system font (`ui->font = NULL`) at scale `PX(n) = n * 0.043`, which puts each size at
39-65 % of the font's native size, sampled bilinearly at non-integer ratios. Positions were not snapped (centred and
right-aligned text lands on fractions), "bold" drew the text twice 0.6 px apart, and a too-wide string was first shrunk to
60 % and then cut. All of it blurs a bitmap font. The goal: sharp text with the look of style "A · Noche" unchanged.

## Approaches considered

1. **System font at integer scales plus pixel snapping only.** No new bytes, but the system font's native height (30 px)
   has no integer scale near the sizes the layout needs (8-15 px): the only integer choices are 1x (30 px) or 1/2 (15 px).
   Snapping positions alone does not remove the bilinear resampling. Rejected.
2. **A bundled bitmap font baked at the exact pixel sizes (chosen).** Each size is a real raster at 1 texel per pixel,
   drawn at integer positions with nearest filtering: nothing is resampled. Costs romfs space and a build step.
3. **A top-screen 800 px wide mode (3D off).** Doubles the horizontal resolution of the top screen only; the bottom screen
   (touch, the buttons, most small text) stays 320 px, the layout would need a second geometry, and the mode is lost with
   the 3D slider. Does not fix the bottom screen. Rejected.

## Decisions

- **Noto Sans** Regular and Bold (SIL OFL 1.1): the font the user's chosen mockup was drawn in. Vendored in `lib/noto-sans/`
  with `OFL.txt` and a `VERSION` file that pins the release (`NotoSans-v2.015`), the upstream URL and the SHA-256 of the zip
  and of each file. The hinted static instances are used (the variable font of google/fonts is not static).
- **Built at build time, never committed.** The Makefile runs `mkbcfnt` (devkitPro) on each TTF for each size and writes
  `romfs/fonts/{regular,bold}-<px>.bcfnt` (gitignored); `romfs/OFL-NotoSans.txt` is a copy of the licence. `mkbcfnt -s` is in
  points at 96 dpi, so N px is `-s N*0.75` (`docs/FACTS.md`). A conversion that fails or makes an empty font fails the build.
- **Glyph set** (`tools/gen-font-chars.py`, deterministic, with a self-test in `make test`): ASCII, Latin-1, Latin Extended-A
  and every non-ASCII character inside a C string literal under `src/` and `include/` (comments skipped; `\xHH` runs and
  `\u` escapes decoded). A new string with a new symbol gets its glyph at the next build; a character the font lacks is not
  an error (see the fallback).
- **Six real sizes: 8, 9, 10, 11, 12 and 14 px** (the layout asks for 8-15; each ask goes to the nearest baked size, a tie
  to the smaller one: 8->8, 9->9, 10->10, 11->11, 12->12, 13->12, 14->14, 15->14). That is one more than the 3-5 expected: the
  Spanish page hint ("Cruceta: página / elegir", asked at 8) did not fit its 90 px slot at 9 px. Regular and Bold exist for
  every size (12 files); Bold at 8 px is not used today.
- **Pure logic in `src/core/ui_font.c`** (host-tested, mutation-scored): the slot table, picking the size that fits, the
  UTF-8 cut with "…", a code-point decoder, "has every glyph". `tests/test_ui_font.c` also fails when the Makefile's `FONT_PX`
  differs from the table.
- **Drawing** (`src/ui.c`): the bundled font at its own size (citro2d scale = cell height / 30, see `docs/FINDINGS.md`),
  x and y rounded to whole pixels, nearest filtering, real Bold from the Bold font. Measuring uses the same font and size as
  drawing (`layout()` is the one place that decides). A too-wide string takes the next smaller baked size that fits; if none
  does, it is cut with "…" on a UTF-8 boundary at the size it asked for (consistent look). A bitmap font is never scaled by a
  fraction.
- **Fallback to the system font**: a string with a character the bundled font lacks (a Japanese name from Universal-DB) is
  drawn with the system font as before (scaled, with the old shrink-then-cut and the faked bold), so nothing is a box. The
  test is `C2D_FontGlyphIndexFromCodePoint` against the font's `alterCharIndex`; mkbcfnt gives the space glyph index 0, so the
  space is special-cased. If romfs is not mounted, every string uses the system font. A font that fails to load (amended
  2026-12-10, review) is marked and logged once, and only the strings of that size and weight use the system font; a font
  loaded once stays until exit, so a string keeps the face it was measured with. A font never stops the app from starting.
- **Fonts load after `romfsInit`**: `fs_ui_init` runs before romfs is mounted, so `fs_ui_load_fonts` is a second call
  (`src/main.c`, `src/ui_demo.c`). It only enables them: each font is loaded the first time a string needs it (amended
  2026-12-10), so only the sizes the screens use take memory, and a string too wide for its size loads smaller sizes
  only until one fits. At exit the fonts are freed after the GPU has finished the last frame.
- **Vertical position**: the line box of Noto Sans (ascent 1.069, descent 0.293) puts lower-case letters about 0.08 em below
  its middle, so the line is lifted by 0.1 em, rounded to a whole pixel, to look centred in pills and chips (chosen by eye in
  Azahar).

## Licence handling

SIL OFL 1.1 allows bundling and redistribution with software. `lib/noto-sans/OFL.txt` is the upstream text (copyright
"The Noto Project Authors"; it declares no Reserved Font Name). The TTFs are unmodified; the BCFNT files are a conversion
(a different file format of the same outlines, rasterised and hinted by FreeType inside mkbcfnt). The licence ships inside the
app (`romfs:/OFL-NotoSans.txt`) next to the fonts and stays in the repository next to the TTFs. FirmSync itself stays GPLv3;
the fonts are not sold on their own.

## Cost

Every BCFNT from mkbcfnt is one 1024x1024 sheet, about 513 KB whatever the size or the glyph count (measured with 95, 194 and
322 glyphs), so twelve files take the `.3dsx` from 386 KB to 7.7 MB and the `.cia` to 7.3 MB (measured, clean container builds). romfs is not
compressed. If that matters, drop Bold sizes that are not used (8 px, and 10 px if its Bold is never drawn) or compress the
files and inflate at load; not done.

## Not verified

- **Not seen on a real console.** The emulator's system font is a replacement, not the console's, so the BEFORE captures only
  approximate the console. The AFTER fonts are the same bytes everywhere, so Azahar is a faithful picture of them, but their
  look on the real LCD (pixel grid, 3D slider off) is for the user (`docs/TESTING.md`).
- The Apps page and the Universal-DB result list are not in the UI demo; they were checked by reading the layout code only
  (the fit and cut logic is shared by every string).
- The fallback with the real console font (the Japanese glyphs of the system font) was seen only with Azahar's font.
- Load time and memory of the fonts were not measured on hardware (about 0.5 MB of linear memory each for the texture);
  a first use loads its font during that frame.
