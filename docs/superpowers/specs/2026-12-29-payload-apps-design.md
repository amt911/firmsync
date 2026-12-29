# Payload apps: open_agb_firm from `apps.ini`

User, 2026-12-29: "me gustaría que incluyeras en el apps.ini el agb_firm" (<https://github.com/profi200/open_agb_firm>), and on where
its `.firm` may go: "la idea es que SOLO vayan a ctrnand luma y gm9, el resto claro que se pueden instalar solo en la sd".

## What the release is

One asset, `open_agb_firm_beta_20241224.7z` (142 457 bytes, no SHA-256 from GitHub: only its size can be checked). At its top:
`open_agb_firm.firm`, a readme and four licences; and `3ds/open_agb_firm/gba_db.bin`. Its README: the `.firm` goes to `/luma/payloads`, the `3ds`
folder is merged into the SD. The program writes its own `3ds/open_agb_firm/config.ini`.

## Decisions

1. **It is a zip app** (`format = zip`): same download, name checks, limits, plan, records and safe write. `zip_asset` may end in `.7z`.
2. **`payload = <file>.firm`** is the permission to write one file into `sdmc:/luma/payloads/`. An exact name (no `*`, at most 52
   characters: Luma's menu skips longer ones), only with `format = zip`, never GodMode9's payload, one section per name. Without the
   key `luma/payloads/` stays closed, for extras and zips alike.
3. **SD only.** The destination is built from a constant (`FS_PAYLOADS_DIR`); nothing here reaches the CTRNAND code.
4. **Checked four times:** the name when `apps.ini` loads; the file at the top of the archive, a whole valid FIRM before the question is
   asked; the destination when the plan is made and again right before the write (`fs_extras_payload_check`); and the FIRM again inside
   `fs_safe_write` (`FS_KIND_FIRM`).
5. **A different file there is replaced, with its `.bak`**, also one copied by hand. A `.new` would never be started, and it is a program,
   not settings.
6. **With `payload`, the loose files at the top of the archive are not installed** (they would litter the SD's root); folders are.
7. **The question** has the line `FIRM (valid): SD luma/payloads/…` and ends with "Hold START at boot to choose a payload": Luma starts a lone payload at
   once and shows a menu when there is more than one.
8. **7z is unpacked by the LZMA SDK's decoder** (`lib/lzma-sdk`, public domain, `core/sevenz.c`), not by libarchive, which gets this very file
   wrong (`docs/FINDINGS.md`). At most 16 MiB per block and per allocation; a file without a checksum, or a name that is not plain ASCII, is refused.
