# Milestone 5 — Install Luma3DS on the SD — implementation plan

> **For agentic workers:** REQUIRED SUB-SKILL: superpowers:executing-plans. Steps use checkbox syntax.

**Goal:** "Download Luma3DS" becomes download + install: the files validated in `tmp/` are written to the SD
(`boot.firm`, `boot.3dsx`, `config/ssl/cacert.pem`) through `fs_safe_write`, after one confirmation (a second one for
risky cases). **This milestone writes the SD only; no CTRNAND write is enabled** (milestone 6).

**Spec:** `docs/superpowers/specs/2026-12-09-firmsync-design.md` (§ Alcance, § Reglas de escritura segura, Hito 5, § Pruebas);
`docs/RESEARCH.md` § 4, § 5, § A; `AGENTS.md` § User decisions; ROADMAP row 5 (milestone 4 review notes).

## Decisions (made while planning)

- `fs_safe_write` already renames the old `.bak` out of the way before making the new one and removes it afterwards; that
  order is now produced by a pure step planner (`core/writeplan.c`) that `fsutil.c` executes, host-tested, and the old `.bak`
  is dropped only after the new file is in place (so a failed final rename restores both).
- The ready marker lives next to the unpacked folder as `tmp/<component>-<tag>.ready.json` (directly inside `tmp/`, so
  `fs_remove_tmp_file` can drop it before a new download starts).
- Order of writes: `boot.3dsx`, `cacert.pem`, then `boot.firm` last.
- "Not offered" when the SD `boot.firm` already has the release's hash (nothing is written, nothing asked).
- Baseline for the version rules: the SD `boot.firm` version when it is Luma, else the running Luma, else none (fresh).
- The new `boot.firm` must itself carry a `Luma3DS vX` string, or it is refused (a bad archive is never written as Luma).

## Tasks

- [ ] 1. `core/marker.c`: ready marker (tag + per-file SHA-256): build, parse, lookup. Tests: round trip, every malformed field, duplicates.
- [ ] 2. `core/luma_install.c`: install plan from archive files + SD state + versions + config paths. Tests: each validation, write order, skip identical, nothing-to-do, version rules, second confirmation reasons, not-Luma refusal and force, missing SD `boot.firm`, marker missing/mismatch, bad destinations.
- [ ] 3. `core/writeplan.c`: step planner for the rename dance of `fs_safe_write` (commit order and recovery) + use it in `fsutil.c`.
- [ ] 4. `core/logrot.c` (cap decision) + `fs_log_rotate()` in `fsutil.c` (`log.txt` -> `log.old.txt`, one generation), called at start.
- [ ] 5. Marker written as the last step of the milestone-4 unpack (and dropped before a new download); `fs_app_luma_prepare/install` in `app.c`; `state.json` records tag and hashes.
- [ ] 6. UI: confirmation texts (core, EN/ES) and flow in `main.c` (listing, second confirmation, refusal, result).
- [ ] 7. Docs: TESTING, README, ROADMAP 5, FINDINGS, FACTS, AGENTS.md *User decisions*.
- [ ] 8. Gates: `make test`, `make coverage`, check-writers (source + symbols), sabotage, Azahar flow, clean `make` + `make cia`.
