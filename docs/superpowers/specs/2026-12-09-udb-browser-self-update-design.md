# Universal-DB browser and FirmSync self-update — design

User requests, 2026-12-09, after the apps PRs: "Un auto actualizador, para cuando haya versión nueva"
— clarified as "que se actualice la propia app" (FirmSync updates itself); and "una opción para
activar universal-db, de forma que se pueda mediante un buscador, buscar aplicaciones, como universal
updater. La diferencia con este es que se puede guardar en un archivo los programas que quieres
instalados, de cara a futuras reinstalaciones ... Manteniendo lo de luma y godmode9". Agent's design
approved ("Me parece bien"), amended: "lo de activar universal db quiero que se pueda hacer desde la
app y que modifique el archivo, lo mismo si se elige una app dentro de firmsync, que se pueda poner en
el archivo de cara al futuro".

Builds after the CIA (4d) and extras (4e) PRs. Two PRs: browser first, self-update last.

## 1. Universal-DB browser (milestone 4f)

- **Switch:** `[apps] universal_db_browser = true|false` in `config.ini`, default false. It can be
  turned on and off **from the app** (a toggle on the Apps page); the toggle rewrites `config.ini`
  through the safe-write function, the same way the EN/ES choice is saved, keeping every other line
  and comment of the file as it was.
- **Search:** with the switch on, the Apps page gains **Y: Search**. The libctru software keyboard
  takes the text; matching is case-insensitive over title, author and slug of the Universal-DB
  entries for 3DS that have a `.3dsx` or a `.cia` download (the `full.json` parsed once, as in 4c).
  Results list: title, author, version, formats; ↑/↓ and A to open one.
- **Entry screen:** description (first lines), version, formats, size; **A: Add and install**.
- **Add = write to `apps.ini`:** a new section is appended at the end of `sdmc:/3ds/firmsync/apps.ini`
  (created if missing, with the usual header comment), through the safe-write function (`.bak` kept),
  without touching the user's other lines or comments:
  `[<title>]` / `repo = https://db.universal-team.net/3ds/<slug>` (+ `format = …` when needed).
  The section name is the title reduced to the allowed characters, made unique. The new file is
  parsed before it is written: if the result would not load (duplicate path, limit reached, …),
  nothing is written and the reason is shown. Then the normal install confirmation follows.
- **Remove from the list:** on an app row, a confirmation, then the app's section is removed from
  `apps.ini` (its exact lines, located by the parser; `.bak` kept). The installed app stays on the
  console; nothing is uninstalled.
- **Install everything missing:** one action with one confirmation listing the apps of `apps.ini` that
  are not on the console; installs them one by one, each with its own result. This is the
  "reinstall on a new console" path: copy `apps.ini` to the SD, press it.
  The question marks each app that installs a CIA ("(CIA, asks again)") or has extras ("+extras"):
  a CIA writes a ticket to NAND, so each CIA app asks its own confirmation (title ID, version,
  checksum) before it installs, and **B skips that app**. A `.3dsx`-only app asks nothing more. The run
  stops when every later app would fail the same way (network, rate limit, SD write, low battery,
  out of memory, HOME); a failure that only concerns one app goes on to the next. The last message
  reads "N of M installed; failed: A, B" or "...; stopped at X: reason", and the log has every app.
- **Limit:** `FS_APPS_MAX` goes from 16 to 64.
- Luma3DS and GodMode9 stay on the Firmware page as they are.

## 2. FirmSync self-update (milestone 4g)

- **Source fixed at build time:** the GitHub releases of `amt911/firmsync` (a Makefile variable for
  forks), never a `config.ini` key, so nobody can point the updater at another repository.
- **When:** the same A press that checks Luma and GodMode9 checks FirmSync too (a row "FirmSync"),
  one API request; no network at start-up (polite-network rule).
- **What qualifies:** a published, non-draft, non-prerelease release whose tag is a version greater
  than the running one, with the asset's SHA-256 digest from GitHub (required: no digest, no update).
  Development builds (no version tag) never update themselves; they show the latest release only.
- **Running as `.3dsx`:** the new `FirmSync.3dsx` (3DSX checks + digest) replaces the running file at
  `argv[0]` through the safe-write function (`.bak` kept) — the single exception to the "never write
  over the running binary" rule, and only for this asset of this repository; then "Restart FirmSync".
- **Running as CIA:** `FirmSync.cia` installed over itself through the CIA path of 4d (its own title
  ID is the one allowed here); then "Restart FirmSync".
- Always behind a confirmation showing the current and new version and the digest. `dry_run`
  honoured. Publishing a release stays the user's call, so FirmSync never updates to anything the
  user did not publish.
