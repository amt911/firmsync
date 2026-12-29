# Sharper text: the 800 px top screen — design (2026-12-29)

## Intent

The user, on `v0.7.1`: "me gustaría que el texto fuera mucho más nítido, no sé por qué se sigue viendo tan pixelado". It replaces
the "wide mode rejected" and "contrast curve" parts of `2026-12-10-crisp-text-design.md`; the rest of that design stands.

**Cause.** The text already was one texel per pixel on whole pixels, so nothing was being resampled any more: a 9 px letter
simply has 9 rows, and stems land on whole columns. `v0.5.1` then cut the grey edge of every glyph (`tools/sharpen-fonts.py`)
against the blur, which made the steps of curves and diagonals more visible. More real pixels are the only fix left.

## What the user chose (2026-12-29)

"800 px + letra mayor". The user has and uses every model, the Old 2DS included.

- **Top screen: the 800x240 mode** (`gfxSetWide`), twice the columns. citro2d keeps its 400x240 coordinates for an 800 px
  target, so no layout changes. Fonts for it are baked at twice the size and drawn at half scale: every column of texels is one
  real pixel, every two rows are averaged (linear filter, exactly midway). x snaps to half pixels; the baseline to whole ones.
- **Old 2DS:** it has no such mode (libctru `gfx.h`), so the model is read (`CFGU_GetSystemModel`) and that console, an unknown
  model or a failed read keeps 400 px. Same screens, same layout.
- **Touch screen:** it has no such mode on any console. Its text is asked for 2 px larger; a string that does not fit takes the
  largest size that does, as before, so nothing is cut earlier than it was.
- **The contrast curve is gone**: full anti-aliasing on both screens.

## Cost

26 baked fonts instead of 12. mkbcfnt's 1024x1024 sheets are nearly empty at these sizes, so `tools/crop-fonts.py` halves their
height while the glyphs fit: the release `.3dsx` goes from 8.2 to 10.2 MB. It has to stay under `FS_ASSET_MAX_SIZE` (16 MiB), or installed versions
could not update themselves to it; without the cut it would have been about 15 MB.

## Not verified

Azahar does not show the 800 px mode (`docs/FINDINGS.md`): each half was captured in turn. The look on a real screen, the
Old 2DS and the return to the Homebrew Launcher are the user's checks (`docs/TESTING.md` § Texto nítido, steps 7-9).
