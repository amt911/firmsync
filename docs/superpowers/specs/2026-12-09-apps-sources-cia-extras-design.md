# Apps: more sources, CIA installs and per-app extra files — design

Follows `2026-12-09-extra-apps-design.md` (apps.ini, `.3dsx` from GitHub). User requests, all
2026-12-09: "me gustaría el .cia, ambos"; "dominios de universal-db, aparte de los de repos como
github o gitlab o similar"; "programas que requieren ajustes especiales o archivos especiales ...
en un archivo aparte, para que cuando se instale dicho programa, vaya con su config" (agent's
proposal accepted with "me parece bien, sigue", then: `gm9/` and `3ds/` allowed as destinations).
Facts behind every choice: `docs/RESEARCH.md` § Apps (CIA install, GitLab, Codeberg, Universal-DB),
written from the research of the same day (sources pinned there).

Three PRs, in this order: sources, CIA, extras. Each one keeps the earlier behaviour unchanged.

## 1. Sources

`repo` in `apps.ini` takes, besides `owner/name` (GitHub), the address of the project page:

| value | source | latest release |
| --- | --- | --- |
| `owner/name`, `https://github.com/owner/name` | GitHub | as today |
| `https://codeberg.org/owner/name` | Codeberg (Forgejo API v1) | `GET /api/v1/repos/o/n/releases?limit=5`; drafts skipped, prereleases only with `include_prereleases`; newest tag that parses wins, as GitHub |
| `https://gitlab.com/group[/subgroup…]/name` | GitLab | `GET /api/v4/projects/<url-encoded path>/releases?per_page=5`; `upcoming_release` skipped; files are `assets.links[]` (`name`, `direct_asset_url`) |
| `https://db.universal-team.net/3ds/<slug>` | Universal-DB | `GET https://db.universal-team.net/data/full.json` **once per check** for all Universal-DB apps (gzip, ~0.5 MB; ~2.3 MB + ~3.2 MB of cJSON on a 32-bit build, measured); entry by `slug`, `systems` must contain 3DS (case-insensitive); `version`, `updated`, `downloads{name: {url, size}}` |

- Any other host, `http://`, a query string, or a path that does not fit the table is a load error
  that lists the supported forms. Self-hosted GitLab/Forgejo: not now.
- Download URL rules (checked before downloading): GitHub as today; Codeberg
  `https://codeberg.org/<o>/<n>/releases/download/`; GitLab `https://gitlab.com/`; Universal-DB any
  `https://` URL (the DB is curated; 95 % are github.com, the rest codeberg/gitlab/a few sites).
  TLS verification always on, redirects only to `https://`.
- Path rules, for every source (review of d171f60): a download URL with `\` or `#` anywhere, with `..`
  as a path segment (only the part before `?` counts, GitLab raw links end in `?inline=false`), or with a
  percent-encoded `.`, `/` or `\` (`%2e`, `%2f`, `%5c`, any case) anywhere is refused, so a release link
  cannot walk out of its folder. Also refused: spaces, control or non-ASCII bytes, a port of more than
  5 digits or with junk after it, and URLs of 512 bytes or more.
- **Decision: GitHub and GitLab download URLs are bound to the host only** (`https://github.com/`,
  `https://gitlab.com/`), not to `owner/name`. The maintainer of a repo controls what its release links
  to anyway (they can attach any file), and GitHub renames and transfers would break an owner/name
  binding for apps that still work. Codeberg is bound to the repo path because its releases live under
  `/<o>/<n>/releases/download/`, which is stable.
- **Decision: Universal-DB download hosts stay "any https host"**, but not an address: a host made only of
  digits and dots, or containing `[` (an IP literal), and a host without a dot (`localhost`, `nas`) are
  refused, so a DB entry cannot point FirmSync at the user's own network. Ports stay allowed (a real entry
  uses `:7777`).
- Universal-DB `full.json` is parsed once per check, and a slug that appears twice in it, even once as a
  non-3DS entry, is an error for that app (no silent first-wins). cJSON is built with
  `-DCJSON_NESTING_LIMIT=64` (a compile flag; `lib/` is untouched); the raw file is capped at 6 MiB.
- Integrity: GitHub has a SHA-256 digest per asset; Codeberg and Universal-DB give only a size;
  GitLab gives nothing (size from `Content-Length`, the size cap still applies). The confirmation
  screen says which checks the file passed ("SHA-256 from GitHub" / "size only" / "TLS only"), and
  every file is still validated (`fs_check_3dsx`, the CIA checks below).
- Versions: tags compare as today. Universal-DB `version` is free text (`git`, `nightly-2.1`), so a
  Universal-DB app is up to date only when the entry's `updated` and the record's `updated` are both
  non-empty and equal AND the version is the same; an entry without `updated` is "Version unknown" (the
  install is still offered). The record keeps `updated` next to the tag.
- Rate limits: GitHub 60/h (unchanged), GitLab 500 per window, Codeberg 2000/600 s, Universal-DB is
  a static file. Still one request per app per check (one in total for Universal-DB).

## 2. CIA installs

`format = 3dsx | cia | both` per app, **default `both`** (agent's reading of "ambos"): each format
the release has is installed; a release with neither is an error. The default asset patterns
become `*.3dsx` and `*.cia`; `asset` keeps working for the `.3dsx`, and `cia_asset` names the CIA.

What a CIA install does (research § A): the system installer (AM, `am:net`, available to a `.3dsx`
under Luma) writes the title under `sdmc:/Nintendo 3DS/<id0>/<id1>/title/…`, entries in the SD
title database, and **the ticket in NAND `ticket.db`**. The user accepted that ("me gustaría el
.cia"); it is the one NAND write outside the CTRNAND whitelist, and it only ever happens through AM.
Luma patches signature checks unconditionally, so homebrew CIAs install.

Safety rules (FBI and Universal-Updater install anything; FirmSync does not):
- **Validated before AM sees a byte** (pure, host-tested, synthetic CIAs built in the test): header
  size, every section inside the file with 64-byte alignment, known signature types, TMD title ID
  equal to the ticket title ID, content size consistent with the file size.
- **Only normal applications**: title ID high word exactly `0x00040000`, unique ID ≥ `0x300`
  (below is the system range). System apps, applets, modules, firmware (`0x00040138`), data
  archives, DLC, patches, DSi/TWL titles: refused with a message. Never `AM_InstallFirm`, never
  NAND media — always `MEDIATYPE_SD`.
- **Dropped: "New-3DS-only title on an Old 3DS is refused".** Nothing in the CIA says it reliably: the
  TMD has no "needs New 3DS" flag, and the CIA meta block's icon/SMDH flags are optional and unreliable.
  Without a reliable signal a rule would either block good CIAs or pretend to protect. AM and the
  system refuse such a title at launch. Recorded here and in `docs/FINDINGS.md`.
- **Encrypted contents are refused.** A content whose TMD type has bit 0 set cannot be hashed without
  the title key; FirmSync does not decrypt. All four real homebrew CIAs checked (Checkpoint,
  CtrAlarmo and two more) are unencrypted and their contents match the TMD SHA-256, so nothing real is lost.
- **Own title ID** (unique ID `0xF5D17`) is refused unless the caller passes `allow_self`: a code parameter of `fs_cia_title_allowed`, not an apps.ini option. Only the future self-update will pass true; the apps list never does. Other
  homebrew such as FBI-NH (`0xF8001`) is allowed. Unique ID `>= 0x300`.
- **A CIA downloads to `sdmc:/3ds/firmsync/tmp/` through the chunked writer in `src/fsutil.c`** (cap 64 MiB;
  never more than one chunk in RAM), is validated from that file (parse, then each content's SHA-256
  against the TMD), installed from it, and removed. `dry_run` stops after validation.
- FirmSync's own title (when it runs as a CIA) is never reinstalled from the list.
- Install: `AM_InitializeExternalTitleDatabase(false)` → `AM_StartCiaInstall(MEDIATYPE_SD)` →
  chunked `FSFILE_Write` (every result and byte count checked) → `AM_FinishCiaInstall`;
  `AM_CancelCIAInstall` on any failure. **No delete first on a normal update** (FBI/UU delete the old title, which also
  deletes its save data). If AM refuses because the version is the same or older (3dbrew codes
  `0xC8E083FC` / `0xD8E08027`), FirmSync asks a second time — "reinstalling needs removing the
  installed copy first; data the app keeps in the system save would be lost" — and only then
  `AM_DeleteTitle(MEDIATYPE_SD, id)` + install. Tickets are never deleted.
- `dry_run`: the CIA is still downloaded to `sdmc:/3ds/firmsync/tmp/` and validated; only the AM install is skipped, and the message says so.
- Confirmation shows: name, tag, title ID, title version, size, the integrity line. With `both`, one
  confirmation covers the .3dsx and the CIA, installed in that order with separate results.
- Status: `state.json` records title ID + title version + tag (+ `updated`) per CIA; installed =
  `AM_GetTitleInfo(MEDIATYPE_SD, id)` succeeds; its version equal to the record → the recorded tag
  is installed; title gone → Not installed; no record → Universal-DB `unique_ids` give the title ID
  when present, otherwise "Version unknown". One CIA record per repo. `state.json` stays schema 1 with an
  optional `cias` object keyed by the 16-digit lower-case title ID.
- Verified in Azahar (it emulates AM installs from homebrew) and by the user on the console;
  `docs/TESTING.md` gets the steps, with the reminder that CIAs land in the HOME menu.

## 3. Per-app extra files

`sdmc:/3ds/firmsync/extras/<app name>/` mirrors the SD root:
`extras/Anemone3DS/3ds/Anemone3DS/config.json` → `sdmc:/3ds/Anemone3DS/config.json`.

- On **install** every extra is written (an existing file is replaced, its old version kept as
  `.bak` by the safe-write function). On **update** only missing extras are written; an existing
  one that differs is left alone and the extra goes next to it as `<file>.new`, listed on screen.
  Identical files are skipped.
- Allowed anywhere on the SD (including `3ds/` and `gm9/`) except: `boot.firm`, `boot.3dsx`,
  `luma/config.ini`, `luma/payloads/`, `3ds/firmsync/`, `Nintendo 3DS/`, and the files Luma, GodMode9
  or another app own (same rules as an app path). Relative paths go through the archive-entry
  checks (no `..`, no absolute, no odd characters).
- Limits: 64 files, 16 MiB in total and 8 folder levels per app; over any of them, or with any bad
  path, nothing is copied for that app and the reason is shown (the app itself is still installed).
  The listing is bounded while it walks (65 files, no folder past depth 8, 4096 entries, hashing only
  inside the byte limit), so it never reads more than the limits allow.
- **Install vs update:** install = the app's status was Not installed before this install; update =
  anything else. Install replaces a different file (the safe write keeps its `.bak`); update writes
  only the missing ones and puts a different one next to it as `<file>.new`.
- Two extras for one destination (case-insensitive), or one that is another's `.tmp`, `.bak`,
  `.bak.old` or `.new`, are refused: the safe write would trample the neighbour.
- The destination rules are one pure function (`fs_extras_dest_check`), used when the plan is made and
  again right before each write; the bytes must still have the planned SHA-256 when they are written.
  `docs/FINDINGS.md` has the rest.
- The confirmation adds `Extras: N files (M conflicts)` (or the one-line refusal); the result message
  lists the first conflicts and `log.txt` every file. `dry_run` logs the plan and writes nothing.
  Extras are copied only after the app's install finished (not when a CIA reinstall question is
  declined), and an app without an extras folder behaves as before. The folder is read with a
  read-only directory listing in `src/fsutil.c`; the writes go through `fs_safe_write`.
