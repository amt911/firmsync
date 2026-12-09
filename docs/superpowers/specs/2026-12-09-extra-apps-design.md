# Homebrew apps from a list (Anemone3DS and similar) — design

Requested by the user on 2026-12-09: "He pensado que se puedan meter más repos, como anemone3ds o
similar y que se guarden en un archivo de configuración. Para este caso solo es actualizador,
hazlo", then, the same day: "la idea es que yo le pase el archivo con los repos que quiero, y los
instale en la máquina, hazlo porfa". Both "hazlo" are taken, as "venga, dale a todo" was, as the
go-ahead to design and build without a separate approval round; the calls marked *agent's call*
are open to the user's correction.

## Intent

The user writes a file listing the GitHub repos of the homebrew apps they want, copies it to the
SD, and FirmSync **installs** each app on the console and **keeps it up to date** from the repo's
latest release. For these apps FirmSync is only an installer/updater of one `.3dsx` on the SD: no
CTRNAND copy, no folders, no extra files.

## Goals

- One file, `sdmc:/3ds/firmsync/apps.ini`, written by the user; up to 16 apps.
- The least an app needs is a name and its repo; everything else has a default.
- Check shows, per app, the installed version (when known), the latest release and a status.
- Install (file missing) and update (file there) through the safe-write function, after an
  on-screen confirmation.

## Non-goals

- **CIA install** (a HOME-menu icon): it goes through the system's title installer, which writes
  the ticket and title database outside the SD — beyond the writes `AGENTS.md` allows today. Asked
  to the user as a separate decision; `.3dsx` (Homebrew Launcher) is what ships first.
- Release archives (`.zip`) for apps: every app checked (Anemone3DS, FBI, Checkpoint, ftpd,
  Universal-Updater) publishes its `.3dsx` as a release asset of its own.
- Any file kind other than `.3dsx`; removing apps.

## Anti-goals (a failure even if it works)

- An app entry able to write anything Luma or GodMode9 own, FirmSync's own files, or outside the SD.
- A broken or unexpected download replacing a working app (every write is validated first).
- A broken `apps.ini` stopping Luma/GodMode9 updates (apps are dropped, the rest works).
- Burning the GitHub rate limit: one API request per enabled app per check, never in a loop.

## `apps.ini`

```ini
[Anemone3DS]
repo = astronautlevel2/Anemone3DS

[ftpd classic]
repo = mtheall/ftpd
asset = ftpd-classic.3dsx
path = sdmc:/3ds/ftpd-classic.3dsx
enabled = true
```

- Section name = the app's name on screen: 1–24 bytes of `A-Z a-z 0-9 space . _ + -`, not starting
  with `.`, unique without case. At most 16 sections (*agent's call*: 16 + Luma + GM9 = 18 requests
  per check, a third of the hourly limit).
- `repo` (required): `owner/name` — owner 1–39 of `A-Z a-z 0-9 -`, name 1–100 of
  `A-Z a-z 0-9 . _ -`, not `.`/`..`. It goes into the API URL, nothing else passes.
- `asset` (default `*.3dsx`): the release file, `*` wildcards; `A-Z a-z 0-9 . _ - *`, ends in
  `.3dsx`. Several matches is an error that says to set `asset` (ftpd ships two `.3dsx`).
- `path` (default `sdmc:/3ds/<name>.3dsx`, where the Homebrew Launcher looks): an SD file ending in
  `.3dsx`.
- `enabled` (default `true`).
- Load errors, never "last one wins": unknown or repeated key, missing `repo`, repeated name, two
  apps with the same path, a path equal to a Luma/GM9 file (from the loaded `config.ini`), inside
  `gm9_folder_path`, or inside `sdmc:/3ds/firmsync/`. On error: no apps, the message shown, Luma and
  GodMode9 unaffected. No `apps.ini`: no apps, and the Apps page says how to add one.
- `docs/apps.ini` is the example the README points to; a host test loads it.
- `config.ini` no longer carries apps; it has one comment pointing at `apps.ini`.

## Knowing the installed version

A `.3dsx` carries no version number, so `state.json` gets an `apps` object keyed by path,
`{"sdmc:/3ds/Anemone3DS.3dsx": {"repo": "...", "tag": "v3.0.1", "sha256": "<hex>"}}`, written after
every install/update FirmSync makes (records of paths no longer in `apps.ini` are pruned first).
Status (`fs_app_status_of`, pure, host-tested):

- file missing → **Not installed** → *Install* offered;
- the latest asset's GitHub digest equals the file's SHA-256 → **Up to date**;
- a record for this path and repo whose hash equals the file's: its tag is the installed version →
  **Up to date** when the latest is not newer (same tag without a changed digest, or both parse and
  the latest is not greater), **Update available** otherwise (tags that cannot be ordered included);
- anything else (no record, file changed since, other repo) → **Version unknown** → *Update* offered.

## Install / update

Confirmation on screen (app, tag, path, the asset's SHA-256 when GitHub gives one) → download the
asset into memory (cap `FS_ASSET_MAX_SIZE`, exact size from the API, GitHub digest when present) →
`fs_check_3dsx` → safe-write function to `path` (`dry_run` honoured; the folder is created if
needed) → record in `state.json` (also through the safe-write function). Safe-write fix that comes
with it: the previous `.bak` is removed only once the new backup exists.

## Screen

An **Apps** page beside the firmware page: D-pad ←/→ (or a tap on the page tabs) switches pages.
Top screen: one row per app — name, installed → latest, status pill — with the selected row
highlighted and scrolling past what fits; up/down select. Bottom screen: A checks everything, X
installs/updates the selected app ("Install / Anemone3DS", "Update / Anemone3DS"), the others off.
Same style "A · Noche"; every label in English and Spanish. The text-console fallback lists the
apps and their status (no install there).

## Delivery

One PR, `feat/apps`: the pure core (config/apps.ini parser, repo/asset checks, `state.json` apps,
the status function) with tests, coverage, mutation and sabotage of every new check; the safe-write
`.bak` fix; the 3DS side (load, check, install/update, Apps page, fallback, autorun smoke); README
and `docs/TESTING.md` steps. Verified in Azahar with the real network (an app installed into the
emulated SD, bytes equal to the release asset).
