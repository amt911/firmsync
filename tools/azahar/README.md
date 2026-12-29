# tools/azahar — the emulator harness

Runs a `.3dsx` in Azahar (flatpak) under `xvfb-run`, drives the touch screen from a steps file, and leaves the evidence in
a folder. Use it for what host tests cannot show: the UI and the real SD file flow. Never for the real console's
behaviour (battery, Wi-Fi, NAND).

```sh
tools/azahar/run.sh --3dsx FirmSync.3dsx --out /tmp/run1 --seed seed-dir --steps steps.txt   # --renderer opengl|software
```

- **Isolated.** The run uses a throwaway `HOME`, so Azahar's config and data (including the emulated SD) live in the
  output folder and `~/.var/app/org.azahar_emu.Azahar` is never read or written. (Flatpak ignores `--env=XDG_*`;
  its per-app folders follow `$HOME`.) The emulated SD root is `--seed`'s content over an empty one; the result is copied to
  `OUT/sd`, FirmSync's log to `OUT/log.txt`.
- **Waits by polling**, never a fixed sleep: `until TEXT [@SECONDS]` (a line of `log.txt`), `untilframe`, `untilfile`.
  A timeout writes `OUT/FAILED`; success writes `OUT/DONE`.
- **Kills only its own emulator** (found by this run's private SD path in its command line) and its own Xvfb
  (`xvfb-run -a` picks a free display), so two runs, or the user's Azahar, can be up at once. `WAYLAND_DISPLAY` is unset.
- **Top screen:** build with `CFLAGS_EXTRA=-DFIRMSYNC_NO_WIDE`; Azahar shows only half of the 800 px mode (`docs/FINDINGS.md`).
- **Side by side:** start runs about 5 s apart, or `xvfb-run -a` may give two of them one display.
- **Renderer:** OpenGL (Mesa llvmpipe under Xvfb) is the default; software is 6-7 times slower (numbers in
  `docs/FINDINGS.md`).
- **Input:** touch coordinates are screen pixels of the 1280x960 virtual display (keyboard events do not reach the
  emulator without a window manager). With the default layout the Check button is at `563 552`, Install Luma3DS at
  `716 552`, the confirmation's buttons are on the bottom screen too (see `drive.py` for the step list).
- **No release data from the network** in these scenarios: build with `CFLAGS_EXTRA=-DFIRMSYNC_FAKE_LUMA_RELEASE` (test-only,
  `make cia` refuses it, the screen says TEST BUILD) and seed `3ds/firmsync/fake-luma/release.json` and the zip. That build
  makes no request at all, not even the self-update check. At most one real-network run per PR.
- **CTRNAND screens (milestone 6):** `ctrnand-scenarios.sh` needs a build with `CFLAGS_EXTRA=-DFIRMSYNC_FAKE_CTRNAND_ENV`
  (fixed battery and running Luma; Azahar cannot open the CTRNAND archive, so an unreadable file is shown as "missing"). It
  is an **emulator-only build: it must never go on a console** (it draws TEST BUILD, `make cia` refuses it, CI never builds it).
  The emulator proves the screens and the failure path at the archive open, nothing about the real NAND.

- **Kept settings (`keep`):** `keep-scenarios.sh --3dsx FAKE.3dsx --out DIR [a b c-en c-es]` (a build with
  `-DFIRMSYNC_FAKE_LUMA_RELEASE`, so the self-update check makes no request) seeds a Demo app (`3ds/Demo.3dsx`, `keep = 3ds/Demo/settings.ini`)
  with the two copies and, for a and b, the record B in `state.json`, and checks every result with `sha256sum` on `OUT/sd`. The
  Demo app's release check is a real request that answers HTTP 404 (the emulator reaches GitHub); the sync runs either way, which shows that it is local. The buttons of the
  three-answer question are touched at `543 691` (A), `641 691` (X), `739 691` (B) on the 1280x960 display.

- **Azahar's crash dialog** ("Unfortunately, Azahar seems to have crashed") appears in most runs while the emulated app keeps
  running (cause not found; `azahar.log` only shows the abort at shutdown, when Xvfb dies before the emulator). It covers the
  screens, so `drive.py` clicks its OK button (`1069 577`, outside both emulated screens) before every `shot`; `dismiss` does it
  on its own.
- **Recording:** the step `record NAME SECONDS` (see `drive.py`) grabs the two emulated screens with `ffmpeg -f x11grab` (cropped to
  400x480, 30 fps) while the next steps go on, and leaves `NAME.mp4` and `NAME.gif` in the run's folder when the steps end. It
  is evidence for a motion change (extract frames with `ffmpeg -ss T -i NAME.mp4 -frames:v 1 f.png`); never commit a video or a GIF.
