# FACTS — FirmSync

This is the repo's **shared working memory between agents**. `AGENTS.md` § *Rules by topic*
(agent orchestration) makes it the file every agent reads when it starts and appends to when it
finishes, so the next one doesn't re-derive what this one already checked.

## What goes here

A fact earns its place if **all** of these hold:

- It was **verified against the repo or the running system** — read in the code, printed by the
  command, seen on the console. Not remembered, not inferred, not planned.
- A fresh agent starting cold would otherwise spend real time rediscovering it.
- It is a *fact*, not a decision. Decisions go in the spec or in `AGENTS.md` § *User decisions*.

Not here: gotchas that aren't deducible from the code (`docs/FINDINGS.md`), and the researched
answers about Luma3DS, GodMode9, libctru and 3dbrew (`docs/RESEARCH.md`, with sources). **This file
is allowed to go stale**; nothing should depend on it being complete.

## Format

Grouped by area, one line per fact, newest first inside its group. `verified:` says **how you
know** — `read <file>:<line>`, `ran <command>`, `sha256sum`. A line without it is a rumor.

---

## Toolchain & pinned inputs

- `devkitpro/devkitarm` image — digest
  `sha256:15b79ce75822c289538d8153da5fa7aafe5e6adc32ad8a575a197beca0f0761b`, created 2026-06-10.
  *(verified: `podman image inspect`, 2026-12-09)*
- makerom — built from `3DSGuy/Project_CTR` tag `makerom-v0.19.0` source tarball
  (`https://github.com/3DSGuy/Project_CTR/archive/refs/tags/makerom-v0.19.0.tar.gz`), SHA-256
  `446bd23919b7e9fa10540a784202d388a0b93ef4d7165f3990481edd2aa2f946`; `make deps && make` in the
  container prints `CTR MAKEROM v0.19.0`. *(verified: `sha256sum`, ran it, 2026-12-09)* Built with
  `tools/makerom-title-version.patch` (minor part of the title version; FINDINGS); `make cia VERSION=0.5.2` gives
  title version 82 in the TMD and the ticket. *(verified: `tools/check-cia-version.py`, 2026-12-11)*
- bannertool — `diasurgical/bannertool` release `1.2.0`, `bannertool.zip`, SHA-256
  `69768596f836acb3e3aeaa66e47c6ba560dde813c6dfcd33c8afc25fe29b7524`, `linux-x86_64/bannertool` runs
  in the container. *(verified: `sha256sum`, ran it, 2026-12-09)*
- The pinned image ships devkitARM r68, libctru 2.7.0, 3dstools 1.3.1, and portlibs `3ds-curl 8.4.0`,
  `3ds-mbedtls 2.28.8`, `3ds-libarchive 3.7.4`, `3ds-zlib 1.3.1`, `3ds-liblzma 5.8.2`,
  `3ds-bzip2 1.0.8`, `3ds-libzstd 1.5.5`, `3ds-jansson 2.13`, `3ds-libjson-c 0.16` (group
  `3ds-portlibs`), plus host `gcc`, `git`, `curl`, `python3` (Debian 12). *(verified:
  `dkp-pacman -Q` in the container, 2026-12-09)*
- libctru pin — `libctru-2.7.1-1-any.pkg.tar.zst`, SHA-256
  `cb47403414c9b1c4f6655d142d424f281b01694b10eb1265a435ef5ae51f9fb3`, installed over the image's
  2.7.0 by `tools/dkp-setup.sh` (local image `localhost/firmsync-dkp:<hash>` via `tools/dkp.sh`; a
  CI step in the `build` job). A wrong hash or a repo that moved past 2.7.1-1 stops the build.
  *(verified: ran it and both sabotages, 2026-12-09)*
- cJSON — `lib/cJSON/` = `cJSON.c`, `cJSON.h`, `LICENSE` (MIT) from tag `v1.7.19`, tarball SHA-256
  `7fa616e3046edfa7a28a32d5f9eacfd23f92900fe1f8ccd988c1662f30454562` (`lib/cJSON/VERSION`); compiles
  clean under the 3DS `-Werror` flags. *(verified: sha256sum, tools/dkp.sh make, 2026-12-09)*
- `romfs/cacert.pem` — curl.se `cacert-2026-12-03.pem` ("Certificate data from Mozilla as of: Thu Dec
  3 04:12:02 2026 GMT"), 113 certificates, SHA-256
  `e356a5219f234da64b8589947e3a6f1ed9fc0906358c8d354d804bf3c0ff2f12` (= curl.se's own `cacert.pem.sha256`).
  Holds the roots GitHub needs: USERTrust ECC + Sectigo Public Server Authentication Root E46
  (api.github.com, github.com) and ISRG Root X1 (release-assets.githubusercontent.com, whose `Root YR`
  is cross-signed by X1). *(verified: sha256sum, grep, openssl s_client chains, 2026-12-09)*
- Link order for the 3DS build: `-lcurl -lmbedtls -lmbedx509 -lmbedcrypto -larchive -lbz2 -llzma -llz4
  -lzstd -lz -lctru -lm` (from the portlibs' `libcurl.pc` and `libarchive.pc`). *(verified: links)*
- libctru 2.7.1 + `-std=c99`: `curl/multi.h` needs `fd_set` → `src/net.c` defines `_DEFAULT_SOURCE`;
  `strdup` and `gmtime_r` are not declared (POSIX) → plain C99 replacements. *(verified: build errors, 2026-12-09)*
- libctru headers compile under `-std=c99 -Wall -Wextra -Werror`. *(verified: `tools/dkp.sh make`,
  2026-12-09)*
- `LICENSE` — canonical GPLv3 text from <https://www.gnu.org/licenses/gpl-3.0.txt>, SHA-256
  `3972dc9744f6499f0f9b2dbf76696f2ae7ad8af9b23dde66d6af86c9dfb36986`. *(verified: `sha256sum`,
  2026-12-09)*

## CIA format and AM

- CIA header `0x2020`; signature block sizes 0x240/0x140/0x80 by type; TMD title ID at +0x4C, version at +0x9C, content count at +0x9E, chunk records of 0x30 bytes. *(verified: parsed 4 real CIAs, 2026-12-09)*
- AM same/older version codes `0xC8E083FC` / `0xD8E08027`; Luma signature failure `0xD8E0806A`. *(source: 3dbrew error codes; the first seen live only through the emulator flag)*
- FBI (MIT) and Universal-Updater (GPLv3) were read for the install order only; no code was copied, so no license text is carried. *(provenance: read, not copied)*

## Extras

- Azahar: an app with extras installed (`extras: 2 written`), updated (`1 written, 1 kept as .new`; the edited file kept its SHA-256) and dry-run (nothing written) as in `docs/TESTING.md` § extras. *(verified: autorun builds on the emulated SD, 2026-12-10)*
- Under `gm9/` an extra never replaces a different file: it goes to `<file>.new` even on install; a file GodMode9's release tracks in `state.json` is refused. Extras names: ASCII only, no `~` + digit, no leading space; at most 4 MiB per file; peak memory about 8 MiB per extra (`docs/FINDINGS.md`).

## Zip apps and several matching files

- Nimbus v2.2.0 has `cia.2.2.0.zip` (entries `cias/nimbus.cia` and files under `3ds/nimbus/update/`) and `3dsx.*.zip`; ftpd v3.2.1 has `ftpd.cia` and `ftpd-classic.cia`, both title `000400000BEEF500`. *(source: the orchestrator's check of the real release assets, 2026-12-10; not re-downloaded by the implementer, and no real zip is in the repo: the tests build synthetic ones)*
- The host tests cover the zip list rules (`tests/test_zipapp.c`), the plan policy (`tests/test_zip_plan_policy.c`), the state records (`tests/test_state_zip.c`), the picker's state machine and its apps.ini rewrite (`tests/test_pick.c`, `tests/test_appslist_picks.c`). *(verified: `make test`, 2026-12-10)*
- Limits on the SD: CIA inside a zip 16 MiB (`FS_ZIPAPP_MAX_CIA`), the zip itself 16 MiB (`FS_ASSET_MAX_SIZE`), files 64 / 4 MiB / 16 MiB, `zip_files` in state.json 256. *(read `include/core/zipapp.h`, `include/core/state.h`)*
- open_agb_firm `beta_2024-12-24` (`open_agb_firm_beta_20241224.7z`, 142 457 bytes, SHA-256 `d8105ed0ac877bac99618b2664a656f19ab7ce67a55a696e5598ceeae6fa0cd9`, no digest in GitHub's API): `open_agb_firm.firm` (LZMA + ARM filter, SHA-256 `640c00a7...edcf5`, passes `firmcheck`), `3ds/open_agb_firm/gba_db.bin` (`08c92403...3856b`), texts in PPMd. *(downloaded and unpacked with 7-Zip, 2026-12-29)*
- Azahar, real download, 2026-12-29: both files installed with those SHA-256, a different `.firm` already there kept as `.bak`, no loose file in the SD's root. *(`log.txt` and `sha256sum` of the emulated SD; not a console result)*
- LZMA SDK: `lib/lzma-sdk/` = the 7z decoder files of 7-Zip 26.06's `C/`, unchanged (`VERSION` has the tarball's SHA-256). Reads whole words only where the CPU allows it; off for 32-bit ARM (`CpuArch.h`).

## GodMode9 on the SD

- Release v2.2.3 (`GodMode9-v2.2.3-20260331144941.zip`, SHA-256 `3673b862...beca`, 5 310 686 bytes unpacked, 50 entries): the plan keeps `GodMode9.firm` (SHA-256 `596a3d5a...c9cc`), its 32-byte `.sha` and 26 files under `gm9/` (`languages/` 23, `scripts/` 2, `support/` 2 zero-byte `.here` files), 28 in all; `GodMode9_dev.firm`, `ntrboot/`, `elf/`, `sample/`, `README.md` and `lua-doc.md` are not unpacked. *(verified: Azahar scenario B on the real zip, 2026-12-10)*
- Writing that release to an empty emulated SD: 27 writes (26 + the payload last), `state.json` `godmode9.gm9_release` has the 26 release hashes. *(verified: Azahar, 2026-12-10)*

## Universal-DB browser

- `data/full.json` has 473 entries (2026-12-10), 2.3 MB raw; `anemone3ds` and `checkpoint` each have a `.3dsx` and a `.cia` under `downloads`; `ftpd` has four files (two `.3dsx`, two `.cia`): the "ambiguous" case. *(verified: parsed it, 2026-12-10)*
- Search over title, author and slug, 3DS entries with a `.3dsx` or `.cia`; the list is ordered title-prefix matches first, then by title, at most 50 plus an "N more" count. *(verified: `tests/test_udb_search.c`, and Azahar with real network, `docs/TESTING.md` § Universal-DB)*

## Commands that work here

- `tools/dkp.sh make` / `tools/dkp.sh make cia` — `.3dsx` (122 KB) and `.cia` (header size `0x2020`)
  from a clean tree; an unused variable fails the build (`-Werror` seen red).
  *(verified: ran them, 2026-12-09)*
- `python3 -I tools/gen-resources.py` — regenerates `resources/icon.png`, `banner.png`, `audio.wav`
  (needs Pillow on the host). *(verified: ran it, 2026-12-09)*
- Self-update (4g, 2026-12-10): `fs_self_decide` (src/core/selfupdate.c) is the only place that says a FirmSync release may be installed; `src/self.c` is the only caller allowed to write the running binary, through `fs_safe_write` (.3dsx) or `fs_cia_install` with `self_update` (own title ID `0x00040000 << 32 | 0xF5D17 << 8` only, never delete-first). `fs_cia_title_check(…, self_update=false)` is what the apps path uses and still refuses FirmSync's own title. Emulator run verified: a 0.0.1 `.3dsx` replaced itself with a 0.0.2 one (hash = the asset's, `.bak` = the old), a wrong digest wrote nothing, a dry run wrote nothing, and a CIA self-install went through Azahar's AM. *(verified: ran them in Azahar, 2026-12-10)*
- Self-update start-up decisions (4g review): `fs_self_plan_make` (src/core/selfupdate.c) is the one place that decides the mode: a CIA run needs `APT_GetProgramID` equal to FirmSync's own title ID (`0x000400000F5D1700`), otherwise a `.3dsx` needs a normalised argv[0] (`fs_self_normalize_argv0`: `sdmc:/` any case, written back lower case) ending in `.3dsx`, otherwise it is off and `self.off` is the reason. `fs_self_verify_*` / `fs_self_download_cap` / `fs_self_url_ok` are the host-tested size, digest, cap and address rules `src/self.c` calls. `fs_cia_install_req.expected_sha256` is the whole-file digest hashed in the AM streaming pass (apps set it when their source gave one). `tools/check-makefile-vars.sh` checks the Makefile's `VERSION` (one leading v/V stripped) and `SELF_REPO` rules. *(verified: host tests and sabotage, 2026-12-10)*

## CTRNAND sync (milestone 6)

- Pure rules live in `src/core/ctrnand.c` (paths, compare, decision, write-time re-check) and `ctrnand_text.c` (confirmation, force confirmation, results); the NAND IO will be in `src/fsutil.c` only and takes every NAND path from `fs_cn_dest_check` / `fs_cn_sibling` / `fs_cn_parent_dir`. `tools/sabotage.py` removes each rule once and requires a named test to fail (`python3 -I tools/sabotage.py`). *(verified: host tests, 2026-12-10)*
- CTRNAND names are ASCII only (bytes >= 0x80 refused, unlike the SD); `/boot.firm` and `/rw/luma/...firm` exactly, case-sensitive; siblings are only `<dest>.tmp`, `.bak`, `.bak.old`.
- Luma sync: a plain offer needs running Luma == SD `boot.firm` version; older, newer or not comparable needs a force (two confirmations). See `docs/RESEARCH.md` § A.
- CIA permissions (`resources/app.rsf`): `CtrNandRo`, `CtrNandRw`, `IoAccessControl: FsMountNand` only. Dropped from KunoichiZ's list: `CtrNandRoWrite`, `FsMountNandRoWrite`, `FsMountTwln`, `FsMountWnand`, `FsMountCardSpi`, `Core` (least privilege). **Unproven:** that `CtrNandRw` alone is enough for `ARCHIVE_NAND_CTR_FS` from the CIA; the read-only hardware test decides. `make cia` accepts the RSF. *(verified: `tools/dkp.sh make cia`, 2026-12-10; the exheader was not inspected)*
- Only FS "not found" (`0xC8804478`) means a CTRNAND file is absent; every other read failure blocks the write.
- `fs_nand_sync` (src/fsutil.c) order: dest and siblings from `core/ctrnand.c` -> SD file read (4 MiB cap) -> HOME/sleep off -> archive open -> `fs_cn_recheck` (SD, CTRNAND, battery, space, running Luma) -> `<dest>.tmp` created at full size and written in 64 KiB chunks with `FS_WRITE_FLUSH` -> read back, hash = SD hash -> dry run stops here (tmp deleted) -> SD read again and a second `fs_cn_recheck` -> `fs_writeplan_run` with the CTRNAND exec (rename/delete) -> the file in place is hashed once more -> archive closed, HOME/sleep restored. `FS_WS_STRANDED` is `FS_CN_O_FAILED_RESTORE_FAILED` (loud text with the `1:` path).
- The app side is `src/app_ctrnand.c` (checks on every A press and at start-up, read-only; the Y flow). `-DFIRMSYNC_FAKE_CTRNAND_ENV` is a test-only build for the emulator: fixed battery and running Luma, an unreadable archive shown as "missing"; `make cia` refuses it and the screen says TEST BUILD.

- Luma on the SD (milestone 5, 2026-12-10): `core/luma_install.c` decides (`fs_luma_plan_build`: marker, SHA-256 of each file against the marker, FIRM/3DSX/PEM checks, destinations, write order 3DSX, cacert, boot.firm LAST, identical files skipped, not offered when the SD boot.firm already equals the release's, a non-Luma SD boot.firm refused unless forced, second-confirmation reasons); `src/app.c` (`fs_app_luma_prepare/install`) reads, re-checks each destination right before its write and calls `fs_safe_write` with the planned SHA-256. The unpack ends by writing `tmp/luma-<tag>.ready.json` (`core/marker.c`); the next download deletes it first. `fs_safe_write`'s `.bak` rotation follows `core/writeplan.c` (old `.bak` moved to `.bak.old`, dropped only after the new file is in place). `log.txt` rotates to `log.old.txt` at 256 KiB (`fs_log_rotate`, called at start). Emulator run on the real Luma v13.5 archive: the three SD files have the archive's SHA-256 (boot.firm `0d563fcb…7ed9`, boot.3dsx `ee075970…efb`, cacert.pem `796f1389…cbe`), the old boot.3dsx is `.bak`, `state.json` has the tag and the hashes. *(verified: Azahar, 2026-12-10)*

## Universal-DB entry (milestone 9 prep, 2026-12-10)

- Entry format: one JSON in `source/apps/` with `github` (user/repo), `systems`, `categories`, `image`, `icon` required; the rest comes from the GitHub API through their `generate.py`. *(source: https://github.com/Universal-Team/db README.md "The JSON files in `source/apps`..."; https://github.com/Universal-Team/db/blob/master/generate.py, `title`/`author`/`description`/`license` read from the API at lines ~263-295)*
- Rules: hardware test required ("testing only on emulators such as Azahar is insufficient"); LLM content must be declared, "minor" only with no LLM-attributed commits and text-only content; LLM-written PR or issue text and LLM-generated assets for Universal-DB itself are prohibited. *(source: https://github.com/Universal-Team/db/blob/master/CONTRIBUTING.md, "Rules" 6-7, "What is minor", "LLM/AI Agent Policy")*
- FirmSync values: `unique_ids` 1006871 = `APP_UNIQUE_ID 0xF5D17` (Makefile); icon 48x48 and banner 256x128 under `resources/`. The entry is in `docs/universal-db/`; **not submitted**. The field `llm_generation` with values `"no"`, `"minor"` and `"yes"` was read on 2026-12-10 in current entries of https://github.com/Universal-Team/db (master): `source/apps/universal-updater.json:14` (`"no"`, with `unique_ids` at lines 11-13, `github` at 15), `source/apps/3dbbs.json:9` and `source/apps/3ds-alarming-clock.json:12` (`"yes"`); among the first 120 entries 22+1 are `"yes"`, 6 `"minor"`, 12 `"no"`. `generate.py` does not read it.

## UI fonts (crisp text, 2026-12-10)

- Font source: Noto Sans v2.015, hinted static `NotoSans-Regular.ttf` and `NotoSans-Bold.ttf` and `OFL.txt` from `https://github.com/notofonts/latin-greek-cyrillic/releases/download/NotoSans-v2.015/NotoSans-v2.015.zip` (release tag `NotoSans-v2.015`, commit `c4a321e123e4d4ff315f57f4e0adf294fe3a95be`, 2024-11-20). SHA-256: zip `0c34df07...b958f5`, Regular `478c558e...3f2823`, Bold `1df075a3...a817a913`, OFL `cee9892f...5c061a`; the full values are in `lib/noto-sans/VERSION`. The release repository holds no built TTFs in git (only sources), so the zip (117 MB) is the official source; google/fonts has only the variable font. *(source: `gh api repos/notofonts/latin-greek-cyrillic/releases`; sha256sum of the download, 2026-12-10)*
- `mkbcfnt` (devkitPro, in the pinned container `/opt/devkitpro/tools/bin`; no source read, measured): `-s` is a size in **points at 96 dpi**, a fractional value is accepted, and the em in pixels is `s * 4/3`. Measured on Noto Sans Regular: `-s 6` gives line feed 11 and advance of "A" 5; `-s 12` line feed 22 and "A" 10 (0.639 em), i.e. em 8 and 16 px, line feed about 1.362 em. FirmSync therefore bakes N px with `-s N*0.75`. *(verified: linefeed and widths read back from the generated BCFNT, 2026-12-10)*
- Every `mkbcfnt` output is a single 1024x1024 sheet, 513-525 KB, with 9, 95, 194 or 322 glyphs alike: twelve fonts take the `.3dsx` from 386 KB to 7.7 MB (the `.cia` is 7.3 MB). `-w` takes decimal code points (also read from a list with one per line). The header's alternate glyph index (`alterCharIndex`) is 31, and glyph 31 is the real `?` (CMAP U+003F -> 31), not index 0 as first written here: so `?` is present even though its lookup equals the alternate index. *(corrected: BCFNT CMAP parsed with tools/check-fonts.py, 2026-12-11)*
- With `tools/crop-fonts.py` (2026-12-29) the 26 baked fonts take 66 KB to 1 MB each (28 px needs two sheets, left as they are) and the
  release `.3dsx` is 10.2 MB. The baseline row of every baked font is the bottom of its "H" (measured on the sheets).
- citro2d: `C2D_FontGlyphIndexFromCodePoint(font, cp)` returns the font's `alterCharIndex` for a code point it has no glyph for; `C2D_FontGetInfo(font)->alterCharIndex` is that value. Used for the "has every glyph" test in `src/ui.c`, through `fs_ui_glyph_present()` (`?` and space count as present).

## CIA head for the status (2026-12-10)

- A CIA's title ID and version are in its head: the 0x2020 header, the certificate chain, the ticket and the TMD, all before the
  contents. The CIAs of the user's apps.ini (Anemone3DS, Checkpoint, FBI-NH, ftpd, Universal-Updater, netpass and the rest) have heads
  of 14 580 bytes each (header, certificate, ticket and TMD sizes, aligned to 64), so FirmSync reads the first 64 KiB of the release
  `.cia` and stops the download there (`cia_head_of` in `src/app.c`, `fs_cia_head_from_bytes` in `src/core/apps.c`). *(measured on the
  11 CIAs of the latest releases, downloaded 2026-12-10; `fs_cia_head_from_bytes` on their first 64 KiB gives the title IDs and versions
  in the zip-apps design)*
- `fs_cia_parse_head` needs the whole file length (the header's section sizes must add up to it): GitHub gives the asset size;
  for GitLab, which gives none, the Content-Length curl reports through the progress callback is used.

## Universal-DB icon sheets (2026-12-10)

- `fs_t3x_check` (`src/core/t3x.c`) on the real sheets from https://db.universal-team.net/unistore/ (`universal-db-0.t3x`, `universal-db-1.t3x`): sheet 0 gives `nsub` 400, 1024x1024, `tex_bytes` 4194304, `trailing` 0; sheet 1 gives `nsub` 65, 512x512, `tex_bytes` 1048576, `trailing` 2 (two bytes after the LZ11 stream, allowed). *(measured: host program on the downloaded files, 2026-12-10)*
- Sheet 0's sub-image 0 is the 400x214 top-screen background, not an icon; every other sub-image of both sheets is 48x48. So a sub-image side is limited to the texture's own side, not to 64, and `full.json`'s `icon_index` starts at 1. *(measured: sub-image tables of both sheets, 2026-12-10)*
- Where they live: the info file lists `sheetURL` (two sheets) and a `revision`; FirmSync keeps `sdmc:/3ds/firmsync/udb/universal-db-<n>.t3x` and `sdmc:/3ds/firmsync/udb/sheets.json` (revision, size and SHA-256 per sheet), all through `fs_safe_write`, which keeps the previous file as `<path>.bak` (`src/fsutil.c`), so an update leaves the old sheet and old `sheets.json` as `.bak` (sheets 1,303,189 + 167,429 bytes, so about 3 MB with the `.bak`; *measured: files in the emulator run, 2026-12-11*). Under `dry_run` the sheets are downloaded on every search and never saved (`src/app.c`, `fs_app_udb_sheets`). The sheets are downloaded only when the revision differs or a sheet is missing or invalid; `sheets.json` is written last, only when every sheet is ready. *(design: `docs/superpowers/specs/2026-12-10-udb-icons-design.md`; code: `fs_app_udb_sheets` in `src/app.c`)*
- libctru v2.7.1 `libctru/source/util/decompress/decompress.c`: writes are capped at the output size and reads stop at the input's end, but an LZ11 back-reference's distance is only asserted (`iov_sub`, :257-274), so `fs_t3x_check` walks the whole stream first (see `docs/FINDINGS.md`). *(source: libctru v2.7.1, read 2026-12-10)*

## UI sprite atlas (2026-12-11)

- `gfx/ui.t3s` (made by `tools/gen-ui-sprites.py`) builds to `build/ui.h` + `ui_t3x`, embedded like the old icon and loaded by
  `fs_ui_init` (`src/ui.c`). tex3ds sprite indices (`ui.h`, alphabetical, not the order of the .t3s): `ui_disc_r10_idx` 0,
  `ui_disc_r12_idx` 1, `ui_disc_r13_idx` 2, `ui_disc_r1_5_idx` 3, `ui_disc_r3_idx` 4, `ui_disc_r4_idx` 5, `ui_disc_r6_idx` 6,
  `ui_disc_r7_idx` 7, `ui_disc_r8_idx` 8, `ui_disc_r9_idx` 9, `ui_dot_idx` 10, `ui_logo_idx` 11, `ui_mark_ok_idx` 12,
  `ui_mark_warn_idx` 13, `ui_ring_r8_w2_idx` 14. `src/ui_sprites.inc` maps radius (half pixels) to the disc index; use the names.
- Discs, marks, ring and dot are white on transparent and tinted at draw time: `C2D_PlainImageTint(&tint, color, 1.0f)` (blend 1) =
  the tint's colour with the texture's alpha. The logo is full colour: drawn with a NULL tint. *(code: `sprite()` in `src/ui.c`)*
- The atlas is packed by tex3ds **without padding** and its texture is set to `GPU_NEAREST` (`C3D_TexSetFilter` in `fs_ui_init`):
  every sprite is drawn at scale 1 on a whole pixel, so nearest gives the same pixels and nothing bleeds in from the neighbour.
  The ring is drawn as four 8 px quarter sub-textures (`Tex3DS_SubTexture` copy with half the u/v range) plus four edge rects.
- No atlas at run time = the old geometric shapes, logged once ("UI sprite atlas could not be loaded").

## UI motion (2026-12-11)

- Every motion value is a function of `osGetTime()` (`include/core/anim.h`, host-tested); nothing runs by itself, so a
  frame that is not drawn costs nothing. Constants: `FS_ANIM_*` in `anim.h`.
- `fs_ui_press(ui, act)` (`src/ui.c`) records the pressed control; `main.c` and the demo draw one frame before running the
  action. Controls: the four action buttons, both tabs, EN/ES, the Universal-DB chip and the FirmSync update chip.
- Dialogs (Yes/No, three-answer) and pickers (list, files) rise `FS_ANIM_DIALOG_RISE_PX` under a fading `C_BG` cover over
  `FS_ANIM_DIALOG_MS`; the hit rectangles never move and `FS_ANIM_DIALOG_MS` stays below the confirm guard (sabotage row
  `dialog-guard`).

## Kept settings (2026-12-11)

- A kept file's state is three hashes: S (the SD file), E (`extras/<app>/<path>`) and B (the hash both sides had when FirmSync last synced it,
  `state.json` `"kept"`). The decision is in `src/core/keep.c`: S only saves, E only applies, S = E records B, E = B saves, S = B applies,
  anything else (no B, or both changed) is a conflict and is asked. B is written only after a write succeeded. *(code: `fs_keep_decide`; host tests)*
- The sync reads only the SD, so it runs after a check even when every release request failed. In Azahar the Demo app's release check is a real
  request that answers HTTP 404 (the emulator reaches GitHub), and `keep Demo: saved|applied …` still appears: the sync is local either way. *(measured: `tools/azahar/keep-scenarios.sh`, 2026-12-11)*
- A write goes through `fs_safe_write`, so the replaced file stays as `<file>.bak` next to it: beside the SD file for an apply, beside
  `extras/<app>/<file>` for a save. Deleting a file on one side is not a change: the other copy restores it.
- The three-answer question's buttons are 90 px wide (`fs_ui_choice_button_rect`); label fit: see `docs/FINDINGS.md`.

## Busy navigation and the launch self-check (2026-12-11)

- While an operation runs, `busy_nav` (`src/main.c`) is the only input path: `on_ui_progress`, `on_check_step` (through
  `check_wants_cancel`) and `on_check_net` scan once per call and apply `fs_ui_pick_busy` (pages, Apps selection). Redraws:
  every 33 ms, every frame for 300 ms after a move (since 2026-12-23). Writes without a progress callback (Luma/GM9 files, keep sync) still freeze the screen.
- `fs_app_self_check` runs only from `fs_app_self_check_at_launch` (`ui_self_launch`, after `show_long_error`); `fs_app_check`
  passes `self_counted = false` to `fs_check_total` and its summary no longer mentions FirmSync.

## The worker thread and the check's speed (2026-12-23)

- `fs_work_run` (`src/work.c`) runs one job on one worker (64 KiB stack, priority just below the main thread, same core) and calls a tick on
  the main thread about 60 times a second. Without a thread, or from the worker itself, the job runs in place. Jobs: `curl_easy_perform`,
  the hashes of large files, the Universal-DB parse, the CTRNAND reads. **Writes never run there**: `fs_safe_write` and the other
  functions that change something refuse when `fs_work_on_worker()`. *(seen in Azahar: refused, no file; with the guard removed it writes)*
- `fs_net_progress` runs on the main thread, `fs_net_chunk` on the worker: a chunk callback touches only its own context.
- One `CURL *` for the whole app, reset after each request; an idle connection older than 20 s is not reused. Azahar, real network, five
  apps: first check 10 requests over 5 connections, the next checks 0 new connections. *(measured 2026-12-27; an emulator on a PC, not a console)*
- SD reads were not the problem: hashing takes 33 `FSFILE_Read` calls per MiB (largest 64512 bytes). *(measured in Azahar)*
- `src/core/textcache.c` keeps up to 160 laid-out strings; when it is full the UI clears it and its text buffer at the next frame's start.

- Since 2026-12-29 a download's body raises the worker above the main thread until the job ends (`fs_work_ahead`), and the chunk writer has a
  256 KiB buffer; see `docs/FINDINGS.md`.

## Menu sounds (2026-12-27)

- `src/core/ui_sound.c` says which cue an event gives; `src/sound.c` plays it through NDSP on two channels in turn. A move less than 80 ms
  after the last one that sounded is silent. Main thread only.
- The samples are made by `tools/gen-sounds.py` (sine waves, 16-bit mono, 22050 Hz) into `data/cue_*.pcm`, linked with bin2s and copied to
  linear memory. `make test` checks that they match the script.
- NDSP needs `sdmc:/3ds/dspfirm.cdc`. Without it `ndspInit` gives 0xD880A7FA and the app stays silent. Azahar accepts any 4 KiB file with
  that name and plays the buffers to the end (status 3, done). *(measured 2026-12-27; an emulator, not a console)*
- A CIA needs `dsp::DSP` in `resources/app.rsf`. *(not tried on a console)*
