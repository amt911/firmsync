# Milestone 6 — Sync Luma `boot.firm` and the GodMode9 payload to CTRNAND — implementation plan

> **For agentic workers:** REQUIRED SUB-SKILL: superpowers:executing-plans. Steps use checkbox syntax.

**Goal:** the **Y: Sync SD to CTRNAND** action becomes real. Every check reads (read-only) CTRNAND `/boot.firm` and the
GodMode9 payload and compares them with the SD; a mismatch is offered, confirmed on screen and written through the one
safe-write function. **This milestone writes the console's NAND** (user's explicit go, 2026-12-10).

**Architecture:** a pure core module `core/ctrnand.c` decides per component (path rules, compare, sync decision,
re-check right before the write); `src/fsutil.c` is the only code that touches CTRNAND (`ARCHIVE_NAND_CTR_FS` through
`FSUSER_*`), executing the steps of milestone 5's `core/writeplan.c` (no second copy of the step order).

**Spec:** `docs/superpowers/specs/2026-12-09-firmsync-design.md` (§ Reglas de escritura segura, § Comprobación extra
antes de sincronizar Luma a CTRNAND, Hito 6, § Pruebas); `docs/RESEARCH.md` §§ 1, 2, 3, A, B, C, D, G; `AGENTS.md`
*Console safety* and *User decisions* (mismatch check that writes; opt-out file; GodMode9 payload on CTRNAND).

## Global constraints

- Writes to CTRNAND only for `/boot.firm` and files inside `/rw/luma/`; the whitelist is checked at config load AND inside
  the safe-write function; only `ARCHIVE_NAND_CTR_FS` is ever opened; only `src/fsutil.c` opens anything.
- Read-only first: a write is offered only after a successful read of that CTRNAND file in the same check.
- Every on-screen and log string in EN and ES (`FS_TR` / `core/ui_text.c`). C99, `-Wall -Wextra -Werror`.
- No second copy of the rename step order: milestone 5's `fs_writeplan_*`. Merge origin/main, never rebase.
- No emulator claim about CTRNAND; no hardware claim at all.

## Decisions made in review (2026-12-10)

- **Running Luma vs the SD `boot.firm`:** a plain offer needs `running == SD` version. Older, **newer** (the SD file is not
  what booted) or a version that cannot be compared (SD or running) is **needs-force** with its own reason, EN/ES; never a
  plain offer. Applies to Luma's `boot.firm` only. Opt-out file: needs-force as before. Several reasons may combine.
- **PTM band fallback** (MCU read failed, not on the charger): passes only when the band's lower bound (4 = 31 %, 5 = 61 %)
  is at least `min_battery_percent` and the band is at least 4. The charger exempts the level, only when its state was read.
- **RSF:** least-privilege subset (`CtrNandRo`, `CtrNandRw`, `FsMountNand`); that `CtrNandRw` alone suffices is unproven until
  the read-only hardware test.
- **NAND paths:** every path the IO layer uses comes from `fs_cn_dest_check` / `fs_cn_sibling` / `fs_cn_parent_dir`.
  Names are ASCII. Only FS "not found" is "absent".

## Review Focus

- CTRNAND read fails or Luma is not detected: never offered (test per input).
- Destination changed between the check and the write (hash differs, file vanished): refused at write time.
- Partial failure over two files: "N of M written", failing file named, log lists both.
- Battery unknown, MCU fails with a low PTM band, charger flag: each a separate test.
- Free space unknown or too small: refused.
- Dry run on NAND still writes and deletes `.tmp`; the confirmation says so.

## Tasks

- [ ] 1. `core/ctrnand.c` path rules: `fs_cn_dest_check(comp, path)` (Luma: exactly `/boot.firm`; GM9: `.firm` inside `/rw/luma/`),
  derived `.tmp/.bak/.bak.old` names with length cap; config.c uses it. Tests: each rule rejected; sabotage each.
- [ ] 2. `core/ctrnand.c` compare (`fs_cn_compare`: same / differs / missing / unreadable) and decision (`fs_cn_decide`):
  noop / offer / refused(reason) / needs-force(mask). Tests: one per rule, precedence, never-forceable refusals.
- [ ] 3. `core/ctrnand.c` write-time re-check (`fs_cn_recheck`) and battery/space helpers; messages EN/ES.
- [ ] 4. `check-writers` bans (only `ARCHIVE_NAND_CTR_FS`; no other NAND/FIRM archive; no `OpenFileDirectly` on NAND) with a
  self-test that sabotages each ban; RSF permissions (only what RESEARCH § 1 justifies), noted in FACTS.
- [ ] 5. Merge origin/main (milestone 5). `fsutil.c`: CTRNAND read (`fs_nand_stat_hash`, chunked), free space, and
  `fs_nand_safe_write` on the planner; archive closed on every path; every Result logged with its code.
- [ ] 6. 3DS side: CTRNAND lines on the Luma and GodMode9 cards (every A check), Y confirmation (per file, second
  confirmation when forced), per-file results ("N of M written"), `state.json` records what was synced.
- [ ] 7. Docs: TESTING (NAND section: backup reminder, read-only check, dry run, real sync, rollback, risk window),
  README, ROADMAP 6, FACTS, FINDINGS.
- [ ] 8. Gates: `make test`, `make coverage`, check-writers (source + symbols), sabotage table, clean `make` and `make cia`,
  Azahar UI captures (EN + ES) via `tools/azahar/`.
