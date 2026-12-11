# Navigate while busy, FirmSync's own check at launch — design

The user asked for this on 2026-12-11, after testing v0.5.2:

> "me gustaría que mientras se actualiza todo se pueda mover por los menus. asimismo, me gustaría que el actualizador
> propio para firmsync vaya aparte, que se compruebe cada vez que se abre"

The user approved the agent's proposal with "me vale". That includes the agent's pick: ask at launch rather than only show the chip.

## 1. Navigate while an operation runs (no threads)

**Approaches:**
- **Input read in the progress callbacks (chosen).** The callbacks already redraw the screen during a check, a download or an install. This keeps the 2026-12-10 "no threads" decision.
- **A worker thread (rejected).** Fully fluid, but the network, AM and the app state would be shared between two threads, and the user chose "no threads" before.

**Design:**
- While an operation runs, every progress callback reads the keys and the touch screen.
- **Allowed:**
  - D-pad left/right and the two tabs switch the page;
  - D-pad up/down moves the Apps selection.
- **Ignored:** everything else — START, SELECT (the log), R and the EN/ES chip, A/X/Y/L, the chips and the buttons. Nothing new starts until the operation ends.
- **Cancel:** B keeps cancelling where it did before (the check).
- **Pure seam:** `fs_ui_pick_busy(keys_down, touched, x, y)` in `core/ui_layout.c`, host-tested.
- **Redraw:**
  - after a navigation step, at once, then every 33 ms for 300 ms so the slide and glide animations show;
  - otherwise at the old bounded rate of 100 ms.
- **Selection:** an operation never reads `s->selected` after it starts. It works on the index it was given. Install-all moves the selection to the app it is working on, as before.
- **Rulings** (agent's calls, open to correction):
  - **The log is not available while busy.** Its viewer is a modal loop, so it would stall a download mid-transfer, and a long stall can make the server drop it. It stays on SELECT when idle. Cost if wrong: a non-modal log viewer later.
  - **The language does not switch while busy.** The switch writes `config.ini` (a safe write), and that must not happen in the middle of another write. Cost if wrong: an R pressed while busy is ignored.
- **Known pause:** the screen freezes for a moment wherever no callback runs, for example while connecting (TLS handshake) or when AM finishes an install.

## 2. FirmSync's own update: checked at launch, separately

- **At start-up:** after the first frame and any config error, FirmSync makes one request for its own latest release, with progress, and B cancels it. It is skipped when the network did not start or self-update has no repo. This is one request per launch, a user action, so the network rule holds.
- **A newer published release** (`FS_SELF_AVAILABLE`, self-update on): the usual self-update confirmation opens at once, showing the version, file and SHA-256. B means "later": the `Update FirmSync` chip stays on the Firmware page.
- **No Wi-Fi or an error:** only the status line says so (`FirmSync: could not check (…)`), with no dialog. The other states keep their pill and line as today. B during the request counts as "not asked": no error is shown.
- **The A check no longer queries FirmSync.** Its progress steps and its summary are about Luma, GodMode9 and the apps only. Install-all never touched FirmSync and still does not.
- **Unchanged:** dev builds still never update. Every rule of *Console safety* for self-update is unchanged: own repo, newer, published, GitHub SHA-256, CIA via AM never delete-first.

## Left to the builder

The exact labels ("Checking FirmSync…" / "Comprobando FirmSync…") and where the launch call sits in `run_ui`.
