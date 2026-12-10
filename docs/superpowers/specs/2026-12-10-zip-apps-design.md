# Apps released as a `.zip` (2026-12-10)

Approved by the user on 2026-12-10 ("me parece bien"), after this proposal: support for apps whose release ships only a
`.zip`, so the user's list works in full. The first and motivating case is **Nimbus** (PretendoNetwork/nimbus).

## Why

The user wants every app on their list installed and kept working from FirmSync. Twelve were checked against their latest
releases on 2026-12-10:

- **Ten ship a plain `.cia`, and all ten pass FirmSync's own CIA checks.** They work with `apps.ini` today, from v0.2.2.
- **3ds-hbmenu needs nothing.** Its `boot.3dsx` is byte-identical to the one in Luma3DS v13.5 (same SHA-256), and FirmSync
  already updates it with Luma.
- **Nimbus ships only zips: `3dsx.*.zip`, `cia.*.zip` and `combined.*.zip`.** Pretendo's instructions are "extract to the
  root of your SD card", then install the CIA. `cia.2.2.0.zip` holds:
  - `cias/nimbus.cia`;
  - `3ds/nimbus/update/`, with IPS patches, the `nimbus.3gx` plugin, `juxt-prod.pem` and an empty `update.txt`. Nimbus
    applies these files itself when it runs.

  Pretendo's release notes say every user must update, so updates must really replace these files.

## Goals

- **The new `apps.ini` form:**
  ```ini
  [Nimbus]
  repo = PretendoNetwork/nimbus
  format = zip
  zip_asset = cia.*.zip
  ```
- **Download and open the zip:** FirmSync downloads the zip and checks it like any release asset: GitHub's SHA-256, the size
  caps and TLS. It opens the zip with the existing reader (`src/zip_reader.c`). An entry with `..`, an absolute path or a
  path that leaves the SD root is refused, never "sanitized".
- **The `.cia` inside the zip:**
  - Every entry ending in `.cia`, ignoring case, is validated and installed through the existing CIA path:
    `core/cia.c` checks, then `fs_cia_install` through AM on `MEDIATYPE_SD`, with the same "same or older version" second
    question.
  - **At most one `.cia` per zip.** Two or more is an error that names them: no silent pick.
  - The CIA is not copied to the SD.
- **Every other file entry** is written to the SD at its path in the zip, mirroring the SD root. `3ds/nimbus/update/x.ips`
  goes to `sdmc:/3ds/nimbus/update/x.ips`.
  - **Destination rules and limits are those of the extras.** `fs_extras_dest_check` runs at plan time and again right
    before each write. That means never `boot.firm`, `boot.3dsx`, `luma/config.ini`, `luma/payloads/`, `3ds/firmsync/`,
    `Nintendo 3DS/`, a Luma or GodMode9 file, or another app's install path. Names are ASCII, with no `~digit` and no
    leading space. The limits are 64 files, 4 MiB per file and 16 MiB per app.
  - **The writer:** every file goes through `fs_safe_write`. Directory entries are skipped.
  - **Which file is replaced is decided by the `gm9/` policy** (`fs_gm9_decide`), keyed on hashes kept in `state.json` for
    the files this app's zip wrote:

    | File on the SD | Action |
    | --- | --- |
    | missing | copy |
    | identical to the new file | skip |
    | unchanged since FirmSync wrote it | overwrite, keeping a `.bak` |
    | changed by the user, or there before FirmSync and different | write `<file>.new` and list it as a conflict |
- **Confirmation:** one screen per app, before anything is written. It shows the CIA (title ID, version, SHA-256), the
  number of files, their destinations and hashes, and the conflicts.
- **Dry run:** with `dry_run = true`, everything runs except the writes and the AM install. The log says what would happen. The several-files picker is the exception: it saves `apps.ini` even in a dry run, like the Universal-DB browser does, because dry run covers installs, not the user's explicit `apps.ini` edits.
- **Status:**
  - The installed version comes from the CIA record, by title ID, when the zip has a CIA.
  - Otherwise it comes from the recorded tag, while the recorded files still have their hashes.
  - "Update available" works like the other apps.
- **Universal-DB entries** whose download is a zip use the same mode (`repo = https://db.universal-team.net/3ds/<name>`,
  `format = zip`).

## Several matching files: ask (user, 2026-12-10)

The user asked for this ("hay releases con muchos cias… que pregunte o algo, por si quiere el usuario más de uno"). Today
a pattern that matches more than one file (`FS_GH_MANY_ASSETS`) is an error. Two examples:

- **ftpd** publishes `ftpd.cia` and `ftpd-classic.cia`.
- **Nimbus** publishes three zips.

What changes:

- **Pick from a list.** When the release has several files for the format being installed (`.3dsx`, `.cia` or `.zip`) and
  the section names no exact one, the install shows a list of them with their names and sizes. The user marks one or
  more; B cancels.
- **The choice goes into `apps.ini`, so it is asked only once.**
  - The first file marked sets the section's `asset`, `cia_asset` or `zip_asset` to its exact name.
  - Each further file marked becomes a new section, named after the file without its extension: `[ftpd-classic]` with the
    same `repo` and its own exact name.
  - Writing `apps.ini` goes through the safe write. That is the same path the Universal-DB browser uses to add an app.
- **The same-repo rule changes.**
  - **Today:** "two sections with the same `repo`, one of them installing a CIA, is a load error".
  - **New rule:** two such sections must name different exact files.
  - **Install-time check:** a CIA whose title ID another section already installed is refused before AM is called, naming
    both sections. This matters for ftpd: `ftpd.cia` and `ftpd-classic.cia` are the same title, `000400000BEEF500` (v3105,
    checked 2026-12-10), so only one of them can be installed. The other would replace it.
- **No silent pick.** With no exact name and no screen to ask on (for example the L "install all" pass), the app is skipped
  and listed as "choose a file first", never installed with a guess.

## Non-goals and anti-goals

- **Never touch Luma's configuration.** Nimbus needs these turned on by the user, once:
  - "Enable loading external FIRMs and modules" and "Enable game patching", by booting while holding SELECT;
  - "Plugin Loader", in the Rosalina menu.

  FirmSync may say so in the confirmation text for an app it knows. It never writes `luma/config.ini`.
- **No `boot.3dsx` from an app zip.** That file is Luma's (see above), and the destination rule refuses it.
- **No deletes.** A file a newer release drops stays on the SD.
- **No running of anything from the zip.** No scripts, no Universal-Updater-style install scripts.
- **No `.3dsx` special case.** A `.3dsx` in the zip is a mirrored file like any other: in the `3dsx.*.zip` variant,
  `3ds/nimbus.3dsx` goes to `sdmc:/3ds/nimbus.3dsx`.

## Constraints

- All of *Console safety* in `AGENTS.md`: one writer, AM only from `src/fsutil.c`, `check-writers` in CI, and every
  safety check seen failing once (sabotage rows).
- **Pure logic goes in `src/core/`, with host tests (TDD).** That covers:
  - the zip entry list → plan: CIA picked, destinations checked, policy per file, limits;
  - the new `apps.ini` keys and their errors;
  - the `state.json` records.
- **`apps.ini` errors are load errors, never ignored:**
  - `asset`, `path` or `cia_asset` together with `format = zip`;
  - `zip_asset` with another format;
  - a `zip_asset` that does not end in `.zip`.
- **Memory:** a 3DS has little of it. Read entries one at a time from the downloaded zip. Do not hold every file at once.
- **`state.json`:** the new per-file records are bounded, with a fixed cap and a clear error when it is reached. An older
  `state.json` without them still loads.

## Approaches

1. **Reuse the extras + `gm9/` policy machinery inside a new `format = zip` (chosen).** It is the smallest addition. It
   reuses checks that were already sabotage-tested and the same user-facing rules ("a file you changed is never
   overwritten").
2. *Generic "install script" support, as in Universal-Updater's unistore.* Rejected: it runs instructions from a
   download, and is a much larger attack surface.
3. *Unpack the zip into `extras/<app>/` and let the extras code copy it.* Rejected: the extras' update rule, where "a
   different file becomes `.new`", would stop Nimbus's patches from ever being replaced, and the zip's CIA has no place there.

## Left to the builder

- Struct and function names.
- Where the per-file hashes live in `state.json` (one list per app, or one list with an owner).
- How the confirmation lists many files on the bottom screen (scrolling or a summary plus the log).
- The exact EN and ES messages.
