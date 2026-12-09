# Extra homebrew apps (Anemone3DS and similar) — design

Status: requested by the user on 2026-12-09 ("He pensado que se puedan meter más repos, como
anemone3ds o similar y que se guarden en un archivo de configuración. Para este caso solo es
actualizador, hazlo"). "Hazlo" is taken, as "venga, dale a todo" was, as the go-ahead to design and
build without a separate approval round; the calls marked *agent's call* below are open to the
user's correction.

## Intent

Besides Luma3DS and GodMode9, FirmSync keeps other homebrew apps up to date: the user lists GitHub
repos in the configuration file and FirmSync updates the app's `.3dsx` on the SD from each repo's
latest release. For these apps FirmSync is **only an updater**: no CTRNAND copy, no folders, no
CIA install, nothing beyond replacing one `.3dsx` file on the SD.

## Goals

- Any number of apps up to a fixed limit, each one a section of `config.ini`.
- Per app: the repo, the release asset to take, and the `.3dsx` path on the SD.
- Check shows, per app, the installed version (when FirmSync knows it) and the latest release.
- Update replaces the `.3dsx` through the safe-write function (`.tmp`, re-read, SHA-256, `.bak`).

## Non-goals

- Installing a CIA (it writes the system's title database — not SD-only; a separate decision).
- Installing an app that is not on the SD yet (*agent's call*, from "solo es actualizador": a
  missing file shows "Not installed" and nothing is offered; easy to lift later).
- Release archives (`.zip`) for apps: every app checked (Anemone3DS, FBI, Checkpoint, ftpd,
  Universal-Updater) publishes the `.3dsx` as a release asset of its own.
- `.firm` payloads or any file kind other than `.3dsx`.

## Anti-goals (a failure even if it works)

- An app entry able to write anything Luma or GodMode9 own, FirmSync's own files, or outside the SD.
- A broken or unexpected download replacing a working app (every write is validated first).
- Burning the GitHub rate limit: still one API request per enabled app per check, never in a loop.

## Configuration (`config.ini`)

One section per app; the name after `app:` is what the screen shows.

```ini
[app:Anemone3DS]
enabled = true
repo = astronautlevel2/Anemone3DS
asset = Anemone3DS.3dsx
path = sdmc:/3ds/Anemone3DS.3dsx
```

- `repo` (required): `owner/name` as on GitHub — owner 1–39 of `A-Z a-z 0-9 -`, name 1–100 of
  `A-Z a-z 0-9 . _ -`, name not `.` or `..`. It goes into the API URL, so nothing else is accepted.
- `asset` (required): the asset name, `*` wildcards allowed (same matcher as Luma/GM9), printable
  ASCII without `/ \ : " < > | ?`, ending in `.3dsx`. More than one matching asset is refused
  (existing behaviour), so `*.3dsx` on ftpd (two `.3dsx`) gives a clear error.
- `path` (required): an SD file (`fs_path_check_sd`) ending in `.3dsx`.
- `enabled` (optional, default `true`).
- App name: 1–24 bytes of `A-Z a-z 0-9 space . _ + -`, unique (case-insensitive); at most
  **16 apps** (*agent's call*: 16 + Luma + GM9 = 18 requests per check, under the 60/hour limit
  three times over).
- Load errors, never "last one wins": unknown or repeated key, missing required key, repeated app
  name, two apps with the same `path`, an app `path` equal to any Luma/GM9 file, inside
  `gm9_folder_path`, or inside `sdmc:/3ds/firmsync/`.
- The default `config.ini` gets a commented-out Anemone3DS example (*agent's call*: an enabled
  default would cost one request per check for people who do not use it).

## Knowing the installed version

A `.3dsx` carries no version number, so:

1. `state.json` gets an `apps` object keyed by path:
   `"apps": {"sdmc:/3ds/Anemone3DS.3dsx": {"repo": "astronautlevel2/Anemone3DS", "tag": "v3.0.1", "sha256": "<hex>"}}`
   written after each update FirmSync makes.
2. Status, from the file on the SD, the record and the latest release (pure function, host-tested):
   - file missing → **Not installed** (nothing offered);
   - the latest asset has a GitHub digest equal to the file's SHA-256 → **Up to date**;
   - a record for this path and repo whose hash equals the file's: its tag is the installed
     version → **Up to date** when the latest is not newer (equal tag, or both parse and the latest
     is not greater), **Update available** otherwise;
   - anything else (no record, file changed since, other repo) → **Version unknown**, update
     offered (the user decides).

## Update

Download the asset into memory (size cap `FS_ASSET_MAX_SIZE`), then check: exact size from the
API, SHA-256 against the GitHub digest when there is one, `fs_check_3dsx`. Only then the
safe-write function writes `path` (with `dry_run` honoured), and `state.json` records the new tag
and hash. Every update asks for confirmation on screen showing app, tag, path and SHA-256.

## Screen

An **Apps** page next to the firmware page (D-pad ←/→ or a tab touch): one row per app with its
name, installed and latest version and a status pill; up/down selects, X updates the selected
app, A checks everything. Same style "A · Noche"; labels in English and Spanish.

## Delivery

1. `feat/apps` (now, in parallel with the UI wiring): pure core — config sections and checks,
   repo/asset validation, `state.json` `apps`, the status function; tests, coverage, mutation,
   sabotage of every new check. The 3DS side only gets what keeps it safe (the bigger
   `fs_config_t` moved off the 3DS stack).
2. After the UI wiring and the milestone 5 safe-write fixes (`.bak` order): check, download and
   update in `src/app.c`, the Apps page, the console fallback, `docs/TESTING.md` steps.
