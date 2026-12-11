# Kept settings: apps.ini names each app's settings files, FirmSync keeps them in step — design (2026-12-11)

## Intent

The user (2026-12-11) wants their apps' settings to follow them from console to console "con 0 problemas". A written guide
of files to copy by hand into `sdmc:/3ds/firmsync/extras/` was not what they wanted: "quiero que implementes que cuando se
pone eso, lo pille el solo de la consola… hay que poner en apps.ini qué rutas quieres que se guarden". They want it before
anything else (the UI polish work pauses after its Task 6). Nimbus stays out of it: each console keeps its own ("que sean
consolas distintas").

What exists today (main at 228cc5b):

- **Extras** (`src/core/extras.c`, `docs/superpowers/specs/2026-12-09-apps-sources-cia-extras-design.md` § 3): the folder
  `sdmc:/3ds/firmsync/extras/<section>/` mirrors the SD root. They only go from that folder to the SD.
  - **Install** writes every extra and replaces a different file, keeping its `.bak`.
  - **Update** writes only missing extras; a different file stays, and the extra goes next to it as `<file>.new`.
  - **Rules:** `fs_extras_dest_check` for every destination, at plan time and again right before each write.
  - **Limits:** 64 files, 4 MiB per file, 16 MiB and 8 folder levels per app.
  - **Listing:** a file whose `.tmp`/`.bak`/`.new` sits next to it in the folder refuses the plan
    (`FS_EXTRAS_COLLISION`).
- **The app does not copy from the SD into the extras folder.** The user would do that by hand from a PC.
- The settings files of the user's apps, read from their source (2026-12-11):
  - Checkpoint: `3ds/Checkpoint/config.json`.
  - Universal-Updater: `3ds/Universal-Updater/Config.json`.
  - ftpd: `config/ftpd/ftpd.cfg`.
  - cloudpoint: `3ds/Cloudpoint/user.key` and `settings.ini`.
  - Red-Viper: `config/red-viper/rv_config.ini`, plus per-game files in `red-viper/configs/`.
  - NetPass: per-console state; not to be kept.

## Approaches

1. **Kept paths synced both ways (chosen).** `apps.ini` lists each app's settings paths. FirmSync records, per console,
   the SHA-256 it last saw for each kept file, and on each sync compares three things: the SD file, the saved copy in
   `extras/`, and that record.
   - Only one side changed: the change goes to the other side, and the replaced file is kept as a backup.
   - Both changed, or first contact with both present and different: FirmSync asks.
   - This is the "0 problemas" the user asked for, with no silent overwrite.
2. **One-way save (SD → extras) only.** It is simpler, but bringing settings to a console that already has the app would
   still land as `.new` files to sort out by hand. That falls short of the request.
3. **A "save settings" button.** Explicit, but the user asked that FirmSync pick the files up by itself.

**Conflict policy** (asked, the user chose A: "Venga, con la a"):

- **A (chosen):** ask once per app on screen: "use the saved settings" or "keep this console's".
- **B (rejected):** the saved copy always wins.
- **C (rejected):** the console always wins.

## Goals

1. **New key.** A new optional `apps.ini` key, `keep`, with a comma-separated list of paths relative to the SD root.
   - A path ending in `/` is a folder: every file below it, within the extras limits.
   - Example: `keep = 3ds/Cloudpoint/user.key, 3ds/Cloudpoint/settings.ini`.
2. **When it syncs.** On every check (A), and right after FirmSync installs or updates an app, for each app it knows is
   installed. The kept files of each such app are synced as follows. **S** is the SD file, **E** the saved copy
   (`extras/<section>/<path>`), **B** this console's record.

   | Case | Action |
   |---|---|
   | S = E | record B = S; nothing written |
   | S only | save S → E |
   | E only | write E → S (a missing settings file: what an update's extras do today) |
   | S ≠ E, E = B | the console changed it: save S → E (the old saved copy kept as a backup) |
   | S ≠ E, S = B | the saved copy changed, e.g. brought from another console: write E → S (the console's file kept as `.bak`) |
   | S ≠ E, no B or both ≠ B | **conflict**: ask, once per app, listing the files |

   - "Use the saved ones" writes E → S for those files.
   - "Keep this console's" saves S → E.
   - Either way B is recorded, so the question does not come back.
3. **Install and update.** The extras plans of install and update leave kept paths to the sync (agent's call, so option A
   holds on install too). Right after the install or update, the sync runs on that app.
   - With no file on the SD, the saved copy is written: the "E only" case.
   - When the console already has a different file, for example an app installed by another tool before FirmSync knew it,
     that is a conflict, and FirmSync asks.
   - The install confirmation still lists the kept files as "settings kept".
4. **Which apps sync** (agent's call): an app counts when the Apps page shows it as installed, at any version. That is
   the local status: the `.3dsx` record, the CIA title in AM, or the zip files recorded. So the sync does not need the
   network. `enabled = false` apps are skipped, because the user asked FirmSync to leave them alone.
5. **Where the result shows.**
   - Each action is one line in `log.txt`, for example `keep cloudpoint: saved 3ds/Cloudpoint/user.key`, `applied …`,
     `asked: used the saved settings`.
   - The status line after a check says how many files were saved and applied.
6. **dry_run** logs what the sync would do and writes nothing.

## Non-goals

- **Deletions are not synced.** A kept file deleted on one side is restored from the other. To stop keeping a file, take
  it out of `keep`.
- **No sync without a check or an install.** That rules out start-up and background sync, and also syncing an app that
  FirmSync does not see as installed: that app's settings arrive with its install.
- No new screens or settings beyond the conflict question. No merging inside a file.
- Luma3DS and GodMode9 have no `keep`. The paths already forbidden for extras stay forbidden.

## Anti-goals (failure even if it works)

- A settings file overwritten on either side without a backup, or without the user's choice in a conflict.
- A kept path that can be saved but not written back, or written somewhere extras may not go.
- The saved copy's backup becoming an extra, which would make `FS_EXTRAS_COLLISION` refuse the app's extras plan or
  copy a `.bak` onto the SD.
- Any write outside `fs_safe_write` (`tools/check-writers.sh`), or any NAND write.
- A sync that blocks the check when the network is down: the sync is local and runs regardless.

## Decisions

- **Paths.** `keep` paths are checked when `apps.ini` loads, and each one is an error that refuses the load:
  - it fails `fs_extras_dest_check` when given as `sdmc:/<path>`;
  - it is absolute, empty, or contains `..`, `\` or `:`;
  - it repeats within the list or in another section (no silent "last one wins");
  - a component starts with a space or contains a comma.

  `fs_extras_dest_check` runs again right before each write to the SD.
- **Writes into `extras/`** (agent's call) use a separate pure check, not `fs_extras_dest_check`, which forbids
  `3ds/firmsync/`. The target must be exactly `sdmc:/3ds/firmsync/extras/<section>/<kept path>`, for a section and path
  that passed the load checks. It is checked when the sync is planned and again right before each write.
  `fs_safe_write` already accepts SD paths under `3ds/firmsync/` (`state.json` and `apps.ini` are written there), so its
  own checks stay as they are.
- **Limits** (agent's call): one budget per app folder, for plain extras and kept files together (64 files, 4 MiB each,
  16 MiB, 8 levels), as today's listing of `extras/<section>/` counts it. Over a limit, neither that app's extras plan
  nor its sync runs, and the reason is logged and shown, as today.
- **Zip apps** (agent's call): a kept path that the app's zip also ships belongs to the sync.
  - When the SD already has the file, the zip plan skips it and logs why.
  - When the SD has no file and there is no saved copy, the zip writes it as today. Its default settings still arrive.
- **Records.** B lives in `state.json` as a new array `kept`: absolute SD path plus SHA-256, with a fixed maximum
  (builder: size it, for example 256). It is per console, because `state.json` is per console. Copying `extras/` and
  `apps.ini` between consoles is the user's whole action.
  - Each sync drops the records of paths no longer kept (agent's call). Otherwise a stale B would return if the path
    were added back later.
  - A full array refuses that app's sync with a message, like the other limits.
- **Pure decision logic** goes in `src/core/keep.c` (`include/core/keep.h`), host-tested (TDD, coverage and mutation
  gates). It covers parsing a `keep` list, expanding folders from two listings (SD and extras) into file pairs, and the
  table above. IO (listing, hashing, reading, `fs_safe_write`) stays on the 3DS side, through callbacks like
  `fs_extras_disk_fn`.
- **Backups.**
  - SD side: the safe write's usual `<file>.bak`.
  - Extras side: the backup must not stay inside `extras/<section>/` as a plain extra. The builder chooses between the
    listing ignoring the safe write's side files of kept paths, and a backup location outside `extras/`, then records
    the choice.
- **The conflict question** is one dialog per app, built on the existing confirmation dialog, with three answers (agent's
  call: a stray B must never choose for the user).
  - **A: "Use the saved settings"** writes E → S for the conflicting files.
  - **X: "Keep this console's"** saves S → E.
  - **B: "Later"** writes nothing, records nothing, and asks again at the next check.
  - The title names the app. The lines list the conflicting files: the first few, then "+N more". The full list goes to
    the log.
  - The A answer keeps the dialog's guard (half a second plus a full key release, `fs_ui_confirm_step`). New strings come
    in English and Spanish.
- **Release.** This ships as `v0.4.0`, under the standing grants (PR with the verdict comment, merge, release). The UI
  polish work, planned as `v0.4.0`, becomes `v0.5.0`.

## Left to the builder

- The extras-side backup method (see *Decisions*).
- The `kept` array size and its JSON shape. Keep it compatible with `state.json` files that lack it.
- Where in `src/app.c` / `src/main.c` the sync runs within the check flow. Its result message must fit the status line.
- The emulator scenario through `tools/azahar/`. For example, a fake-release build with a seeded SD holding an "installed"
  app, a kept file on each side, and a recorded B, to show save, apply and the conflict dialog.
- The *User decisions* line in `AGENTS.md` (32 727 of 32 768 bytes: shorten another line if needed). Also these docs:
  - `docs/apps.ini`: the `keep` key. Replace the Anemone3DS `config.json` example, a file that app does not have, with
    Checkpoint's.
  - `docs/TESTING.md`: the console steps, in Spanish.
  - `README.md`.
