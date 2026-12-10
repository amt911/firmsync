# Milestone 7 — GodMode9 on the SD — implementation plan

> **For agentic workers:** REQUIRED SUB-SKILL: superpowers:executing-plans. Steps use checkbox syntax.

**Goal:** "Download GodMode9" (L) becomes download + install: the payload `GodMode9.firm` goes to
`[godmode9] sd_payload_path` and, when `update_gm9_folder = true`, the release's `gm9/` files go to `gm9_folder_path`
following the spec's conflict policy. One confirmation (a second one for risky cases), every write through `fs_safe_write`.
**This milestone writes the SD only: the CTRNAND copy of the payload is milestone 6.**

**Spec:** `docs/superpowers/specs/2026-12-09-firmsync-design.md` (§ Alcance, § Política para la carpeta `gm9/`,
§ `state.json`, Hito 7); `docs/RESEARCH.md` § 5; milestone 5 plan (the Luma flow this one reuses); `AGENTS.md` § User decisions.

## Decisions (made while planning)

- Same shape as Luma: ready marker `tmp/gm9-<tag>.ready.json`, a pure plan (`core/gm9_install.c`), `app.c` reads the files and
  executes the plan, `main.c` asks. GodMode9 code lives in its own functions and sections.
- The marker now lists every kept file of the release: `FS_MARKER_MAX_FILES` goes from 8 to `FS_PLAN_MAX` (128). A marker is
  37 KB then: it is heap-allocated everywhere (the 3DS stack hung on a 36 KB struct in milestone 5).
- The plan takes hashes for the `gm9/` files, not their bytes (about 3.4 MB unpacked): the app re-reads each file from `tmp/`
  when it writes it, and `fs_safe_write` checks the planned SHA-256 again.
- A marker entry that is not `GodMode9.firm`, its `.sha` or a `gm9/` file (`GodMode9_dev.firm`, `ntrboot/...`) refuses the
  plan: those never reach the SD.
- Write order: `gm9/` files first (release order), the payload LAST.
- Before each write the target is re-checked (existence + SHA-256), as in Luma.
- `state.json`: `gm9.tag`, `gm9.files` (payload + every file FirmSync left under `gm9/`, `.new` included, so extras cannot
  claim them) and `gm9_release` (the RELEASE hash of every file the install handled; entries of files not reached after a
  failure keep their previous hash). Nothing is ever deleted from `gm9/`, and a file that left the release is not in
  `gm9_release` any more but stays on the SD.
- Version rules for the payload as for Luma (the version inside the file wins): older than the SD payload and same version with
  other bytes ask a second question; an unparseable tag or a tag that disagrees with the file asks too. No running-version
  rule (GodMode9 is not resident).
- A payload on the SD that does not carry `GodMode9 v` is refused unless the user confirms (danger confirmation) and then
  confirms the install (two questions).

## Tasks

- [ ] 1. Marker limit to 128 files; heap marker in `fs_app_download`; tests.
- [ ] 2. `core/gm9_install.c`: plan from marker + payload + folder hashes + SD state + `state.json` hashes. Tests: each policy row through the plan, no previous state, removed-from-release is kept, never-delete, order, dev/ntrboot refused, `.sha`, FIRM validation, version rules, not-GM9 refusal, bad destinations, re-check helper, state recording (release hashes, partial).
- [ ] 3. UI texts (core, EN/ES) and `ui_view` builders: confirmation, not-GM9 refusal, result with conflicts.
- [ ] 4. `app.c`: marker for GM9, `fs_app_gm9_prepare/install`; `main.c` flow; fixture define for the emulator.
- [ ] 5. Docs: TESTING, README, ROADMAP 7, FINDINGS, FACTS.
- [ ] 6. Gates: `make test`, `make coverage`, check-writers, sabotage, Azahar flow, clean `make` + `make cia`.
