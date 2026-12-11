# UI polish: smooth shapes, sharp logo, subtle motion — design (2026-12-11)

## Intent

The user, on a real console (2026-12-10, roadmap item 6, "para el final"): "los iconos y recuadros, así como el logo
dentro de la app, están demasiado pixelados y no tiene animaciones". Asked what kind of motion (2026-12-11): "Me gustaría
algo animado, tampoco over the top, pero que se vea que está cuidada la ux y la ui". Shown the approaches and the motion
list below, the user approved both ("Venga vale está bien") and asked whether a framework exists for it (none fits: see
*Approaches*).

The look of style "A · Noche" stays: same colours, layout, sizes and text. What changes is edge quality and motion.

What the code does today (`src/ui.c`, main at 228cc5b):

- `rrect()` builds rounded rectangles from 3 `C2D_DrawRectSolid` + 4 `C2D_DrawCircleSolid`; `rrect_outline()` draws one
  rrect in the line colour and a smaller one in the fill colour. The PICA200 draws these without anti-aliasing: every
  corner, pill end, button badge (A/X/Y/L circles, r 13), status mark (r 6, with a ✓ made of two `C2D_DrawLine` or a "!"
  made of two rects) and spinner dot (r 1.8) has stair-step edges. Straight edges are pixel-aligned and already clean.
- The header logo is `resources/icon.png` (48×48, made by `tools/gen-resources.py` with Pillow, no anti-aliasing) drawn
  with `C2D_DrawSprite` at scale 22/48: a bilinear shrink of an aliased image.
- Text is already sharp (Noto Sans baked per pixel size, `2026-12-10-crisp-text-design.md`).
- The main loop redraws every frame (`C3D_FRAME_SYNCDRAW`, 60 fps) while idle. Long work runs on the main thread (no
  threads, user decision "4A 5A"): during a check or a download the screen is redrawn only from progress callbacks, about
  10 times a second.

## Approaches

Edges:

1. **Pre-rendered anti-aliased shapes (chosen by the user).** A script draws each shape the UI uses at its exact pixel
   size with smooth edges (supersampled, then reduced), white on transparent. They go into one tex3ds atlas, and the code
   tints each sprite to the colour it needs. The logo is redrawn the same way at exactly 22×22. Best result and less GPU
   work than today; a new size means re-running the script.
2. **Anti-aliased geometry in code.** Each shape gets a 1 px fringe that fades to transparent, built from
   `C2D_DrawTriangle` with per-vertex alpha. Any size, no assets; more code and vertices, weaker on small radii, and the
   logo still needs its own image. Not chosen.
3. **Draw everything at twice the size and let the display transfer halve it.** Smooths every edge at once, but softens
   the text sharpened in v0.3.1 and costs VRAM. Rejected.

Motion — no framework: citro2d itself offers tinting, gradients and whole-screen fades, nothing that tweens. LVGL has a
2021 3DS example (deltabeard/3ds-lvgl), but it is a full widget toolkit that renders in software: adopting it means
rewriting every screen and losing the citro2d text work. Old helper libraries (sf2dlib, m3diaLib) are unmaintained or
C++. The tweening this design needs is a few easing and interpolation functions; they are written here, in pure C,
host-tested like the rest of `src/core/`.

## Goals

1. Every curved edge the UI draws is anti-aliased: card, row, button, tab, chip and pill corners; the progress bar and
   scrollbar ends; the A/X/Y/L badges; the ✓ / "!" marks; the spinner dots.
2. The header logo is sharp at 22×22: drawn 1 texel per pixel at an integer position.
3. Motion, all 120-200 ms with an ease-out curve unless stated:
   - **Page switch** (Firmware ↔ Apps, D-pad or tabs): the top content below the header slides 16 px in the direction
     of travel and fades in from the background (180 ms); the green highlight on the bottom tabs slides to the new tab.
   - **Lists** (Apps page, Universal-DB results / pick list): the green selection frame glides to the new row (120 ms);
     scrolling moves the rows smoothly instead of jumping by a row.
   - **Progress bar**: the fill follows the real value smoothly (time-based, about 150 ms to catch up); it never moves
     backwards except when a new operation starts at 0.
   - **Status pills**: a status change cross-fades the colour and eases the width (150 ms). A "Checking" pill pulses
     gently (brightness 85-100 %, 1.2 s period).
   - **Touch buttons and key presses**: the A/X/Y/L button that fires (by touch or by its key) shows a pressed state —
     fill a little darker, content 1 px lower — for about 100 ms; the tabs and chips do the same.
   - **Confirmation dialogs** (and the two pickers, same entrance for consistency — agent's call): the panel fades in
     and rises 8 px (150 ms).
   - **Start-up**, once per launch: the logo fades in and the cards rise 12 px and fade in, staggered 60 ms, 300 ms in
     total.

## Non-goals

- The HOME menu icon and banner (`resources/`, SMDH): unchanged. Making them smooth too is a possible follow-up.
- Universal-DB icons: third-party art, drawn as today.
- Text rendering, layout, colours, strings: unchanged. No new screens, no settings, no sound.
- Motion while long work runs beyond what is redrawn today (progress label, bar, spinner, pills): no threads.

## Anti-goals (failure even if it works)

- **An animation that delays an action or reading.** Input during an animation acts at once; the animation jumps to
  its end or re-targets from where it is. The pressed state may delay an action by at most one frame.
- **"Yes" armed before the dialog is fully shown.** The confirm guard (`fs_ui_confirm_step`, armed after
  `FS_UI_CONFIRM_ARM_FRAMES` = 30 frames and a full key release) stays exactly as it is; the entrance must finish well
  inside that window (150 ms < 500 ms), checked by a host test that fails when it does not.
- Bounces, overshoot, particles, confetti, idle loops other than the spinner and the "Checking" pulse.
- A frame rate below 60 fps while idle on an Old 3DS; a frame that shows half-drawn state.
- Blur on anything that is static: at rest every sprite and every text sits on whole pixels.

## Decisions

- **Shapes atlas.** `tools/gen-ui-sprites.py` (Python standard library only, so `make test` can check the committed
  PNGs on any machine without Pillow; each pixel's coverage supersampled 8×8) writes `gfx/ui/*.png` and `gfx/ui.t3s`; the PNGs are committed, the script is the source. White shapes on
  transparent, tinted at draw time (`C2D_PlainImageTint`, its alpha used for fades). Shapes: a filled disc per radius
  the code uses (corners are its four quarters, via sub-texture coordinates), rings where a frame must move on its own
  (the selection frame), the ✓ and "!" glyph marks, the spinner dot. Sprite names carry their size (for example
  `disc_r8`), so a size the code asks for and the atlas lacks is a compile error, not a silent fallback.
- **Outlines** keep today's method: the outer shape in the line colour, the inner one in the fill colour, each with
  smooth corners. The selection frame becomes its own layer (a ring) so it can move between rows.
- **Logo.** The square and the sync arrows redrawn by the script from vectors at exactly 22×22 (today's icon geometry
  scaled by 22/48), drawn at scale 1 at an integer position; "FS" drawn on it at run time in the bundled Noto Sans Bold
  8 px, so the letters are as sharp as the rest of the text. Same design as today's icon.
- **Pure motion logic in `src/core/anim.c`** (`include/core/anim.h`), host-tested, coverage and mutation gates as usual:
  ease-out curve, a tween that re-targets from its current value, colour interpolation, the time-based follow used by
  the progress bar, the pulse, the start-up stagger, and every duration as a named constant. Time is `uint64_t`
  milliseconds passed in by the caller (`osGetTime()` on the 3DS side); a clock that went backwards counts as "done".
- **Animation state** lives in `struct fs_ui` (the UI's own state), never in the app state; the screen model
  (`fs_ui_build_model`) is unchanged — the UI detects changes (page, selection, status, progress) by comparing with what
  it drew last.
- **Moving rows are clipped** to the list area while they scroll (scissor), so nothing draws over the header or footer.
- Evidence: Azahar screenshots of each screen before and after (edges zoomed), and a short Azahar recording of the
  motion for the user (`ffmpeg` on the Xvfb display, through `tools/azahar/`). The emulator proves looks and
  navigation only; smoothness on the console is the user's report.
- **Every motion offset is rounded to whole pixels** (agent's call): slides and glides move 8-16 px over 120-200 ms,
  1-2 px a frame, so whole-pixel steps look smooth and text and sprites stay sharp even mid-motion. Only alpha and
  colour change continuously.
- **Fades blend toward the background** (agent's call): a fade draws a `C_BG` rectangle over the area with falling
  alpha, never alpha on each shape — an outline is two stacked shapes, and per-shape alpha would let the line colour
  show through the fill. Every faded area (top content below the header, dialog and picker panels, cards at start-up)
  sits on the flat `C_BG`.
- **During long work the redraw rate stays as today** (agent's call, from the non-goals): about 10 frames a second from
  the progress callbacks. The "Checking" pulse and the progress-bar catch-up are drawn at that rate; a 1.2 s pulse in
  15 % of brightness has steps too small to see.
- **Frame budget** (agent's call): the plan counts the citro2d objects drawn on the busiest screen and keeps them under
  half of `C2D_DEFAULT_MAX_OBJECTS`; no low-detail fallback is built (YAGNI). If the user reports stutter on the
  console, the fix ships in the next release.
- **Delivery**: PR with the verdict comment, merge and release `v0.4.0`, under the user's standing grants (unattended
  mode with push, PR and merge; "en cada paso genera versión" — *User decisions* in `AGENTS.md`).

## Left to the builder

- The exact radius list (from the code), how corners address quarters of a disc, and the atlas layout.
- How the pressed state reaches the screen before the action runs (one extra frame in the main loop is the expected
  shape).
- Scissor details on the rotated 3DS screens, and the citro2d object budget per frame (measure; note it in
  `docs/FINDINGS.md`).
- Whether a demo flag freezes motion at a given time for screenshots.
- `AGENTS.md` is at 32727 of 32768 bytes: the decision line for this work must fit (shorten another line if needed).
