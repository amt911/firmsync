# Milestone 4 — Network: check and download updates — implementation plan

> **For agentic workers:** REQUIRED SUB-SKILL: superpowers:executing-plans. Steps use checkbox syntax.

**Goal:** From the console, check the latest Luma3DS and GodMode9 releases on GitHub (TLS verified)
and, at the user's request, download their archives, verify them, unpack them and validate every
file into `sdmc:/3ds/firmsync/tmp/` — nothing is installed (milestones 5 and 7).

**Architecture:** Pure logic in `src/core/` (host-tested): GitHub JSON → release, asset choice,
digest, rate-limit wait from HTTP headers, the archive "plan" (which entries, zip-slip refusal,
required files) and content checks (FIRM, 3DSX, PEM, GodMode9 `.sha`). 3DS side in `src/`: `net.c`
(soc + libcurl, memory buffers, CA bundle from romfs), `archive.c` (libarchive from memory),
`fsutil.c` (the one safe-write function, SD only for now), `log.c`, `app.c` (the two flows) and a
text-console `main.c` until the citro2d UI (branch `feat/ui-citro2d`) is wired in.

**Spec:** `docs/superpowers/specs/2026-12-09-firmsync-design.md` § Red, § Reglas de escritura
segura; `docs/RESEARCH.md` § 5, 6, H; `AGENTS.md` § User decisions (2026-12-09: downloads in M4,
UI style A moved up).

## Global constraints

- TLS: `CURLOPT_SSL_VERIFYPEER`/`VERIFYHOST` never disabled; CA bundle `romfs:/cacert.pem` = curl.se
  `cacert-2026-12-03.pem`, SHA-256 `e356a5219f234da64b8589947e3a6f1ed9fc0906358c8d354d804bf3c0ff2f12`.
- Headers on API calls: `User-Agent: FirmSync/<version>`, `Accept: application/vnd.github+json`.
  One query per component per user action; `403`/`429` → message with the reset time.
- Downloads: `CURLOPT_FOLLOWLOCATION` (max 5 redirects), size cap 16 MiB, digest from the API
  (`sha256:<hex>`) must match when present.
- Archives: every entry passes `fs_path_check_relative` or the whole archive is refused; at most
  512 entries and 32 MiB unpacked; required files must be present.
- Writes: only through `fs_safe_write`, only to `sdmc:/` in this milestone (CTRNAND refused until
  milestone 6); the one exception is `log.c` appending to `sdmc:/3ds/firmsync/log.txt`.

## Tasks

1. **`src/core/github.c`** — `fs_github_parse_release` (one release object), `fs_github_pick`
   (list: newest parseable tag, drafts skipped, prereleases only if asked), asset choice by pattern
   (`Luma3DSv*.zip`, `GodMode9-*.zip`, exactly one match), `fs_digest_parse("sha256:…")`. Tests on
   trimmed real responses (fixtures) + broken inputs.
2. **Rate limit** — `fs_http_parse_date` (IMF-fixdate), `fs_rate_limit_wait(reset, date)`,
   `fs_rate_limit_message(wait_s, local_h, local_m)` (Spanish, "en N min (hacia las HH:MM)").
3. **`src/core/release_plan.c`** — from the archive's entry list to the files to keep, per
   component and config flags: Luma `boot.firm` (+ `boot.3dsx`, `config/ssl/cacert.pem`), GM9
   `GodMode9.firm`, `GodMode9.firm.sha`, `gm9/**`; refuse zip slip, duplicates, oversize, missing
   files; ignore the rest (`ntrboot/`, `*_dev.firm`, `elf/`…).
4. **`src/core/content.c`** — `fs_check_3dsx`, `fs_check_pem_bundle`, `fs_check_gm9_sha`.
5. **3DS side** — Makefile (portlibs, romfs), `romfs/cacert.pem`, `net.c`, `archive.c`,
   `fsutil.c` (safe write for SD), `log.c`, `luma.c` (running version, SD versions), `app.c`,
   `main.c` (text console: A check, B download, SELECT log, START exit). Version header regenerated
   when VERSION changes (stale-version fix).
6. **Verify** — host gates; container build; Azahar smoke (UI only; network if the emulator allows);
   `docs/TESTING.md` first hardware checklist (read-only + downloads to tmp/); docs; PR.
