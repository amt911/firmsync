# Kept settings (apps.ini `keep`, synced both ways) — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** an app's settings files, listed in `apps.ini` as `keep = …`, are kept in step between the console and
`sdmc:/3ds/firmsync/extras/<section>/`. A change on one side goes to the other with a backup. When both sides changed,
FirmSync asks once per app.

**Architecture:**
- **Pure core** (`src/core/keep.c`, host-tested):
  - the path rules and the three-way decision table;
  - the plan built from two listings (the extras folder and the SD's kept paths);
  - the filter that hides kept files and their backups from the plain-extras and zip plans;
  - the extras-side target check and the record pruning.
- **`state.json`** gains a `kept` array, the per-console record B.
- **`src/fsutil.c`** (the only writer) lists SD folders and applies a keep plan through `fs_safe_write`.
- **`src/app.c`** runs the sync after a check and after an install or update.
- **`src/main.c`** asks the conflict question with a new three-answer dialog.

**Tech Stack:** C99, libctru 2.7.1, citro2d, cJSON (state.json), host tests with `tests/check.h`.

**Spec:** `docs/superpowers/specs/2026-12-11-keep-settings-design.md`

## Global Constraints

- **Key syntax:** `keep = <path>[, <path>…]`, paths relative to the SD root. A trailing `/` means a folder (every file
  below it). At most `FS_KEEP_MAX_PATHS` = 8 paths per section.
- **Load errors**, each refusing the whole `apps.ini` with section and key named:
  - an empty path;
  - an absolute path (`/…` or `sdmc:`);
  - `..` as a component, `\`, `:` or a comma inside a name;
  - a component starting with a space, `~` followed by a digit, or a non-ASCII byte;
  - `sdmc:/<path>` failing `fs_extras_dest_check`;
  - the same path twice anywhere in `apps.ini`, case-insensitive, or one kept path inside another's kept folder.
- **Decision table** (S = SD file, E = `extras/<section>/<path>`, B = `state.json` record):

  | Condition | Result |
  |---|---|
  | neither exists | none |
  | S only | SAVE |
  | E only | APPLY |
  | S = E | SAME (record B) |
  | E = B | SAVE |
  | S = B | APPLY |
  | otherwise (B missing, or both differ from B) | CONFLICT |
- **Conflict dialog**, one per app with the title naming the app:
  - **A "Use the saved settings":** E → S.
  - **X "Keep this console's":** S → E.
  - **B "Later":** nothing written, nothing recorded.
  - A and X need the confirm guard: `FS_UI_CONFIRM_ARM_FRAMES` 30 plus a full key release. The lines show at most 4
    files, then "+N more".
- **When it syncs:** on every check (A), and right after FirmSync installs or updates the app. Only apps that are
  installed locally and `enabled`. It never needs the network.
- **Writes** go only through `fs_safe_write`, each target checked when planned and again right before writing:
  - **SD side:** `fs_extras_dest_check`.
  - **Extras side:** `fs_keep_extras_target_ok`, which allows exactly `sdmc:/3ds/firmsync/extras/<section>/<kept path>`.

  Before each write, the source bytes must still have the planned SHA-256, and the target must still be as the plan saw
  it. B is recorded only after a write succeeds.
- **Budget:** one per app folder, kept and plain extras together: 64 files, 4 MiB per file, 16 MiB, 8 levels. It is
  checked on the unfiltered listing. Over it, neither the app's extras nor its sync runs.
- **Hidden from the plain-extras plan:** kept files and their safe-write side files (`.tmp`, `.bak`, `.bak.old`).
- **Zip apps:** the zip plan skips a kept path unless both S and E are absent.
- **Logging and status:** each sync action is one line in `log.txt`: `keep <section>: saved|applied|same|asked … <path>`.
  The status line after a check reads `Settings: N saved, M applied`. `dry_run`: plan and log only.
- **Records:** `state.json` `"kept": [{"path": "sdmc:/…", "sha256": "<hex>"}]`, at most `FS_STATE_MAX_KEPT` = 256. A file
  without the array loads. Each sync drops records no longer covered by any `keep`.
- **Project rules:** C99, `-Wall -Wextra -Werror`, no mutable globals except the app state struct, TDD for `src/core/`,
  coverage ≥ 80 %, mutation ≥ 0.60.
- **Language:** every on-screen string in English and Spanish (`FS_TR`, `src/core/ui_text.c`).
- **Commits:** Conventional Commits in English, scopes `core`, `fs`, `ui`, `build`, `tools`, `docs`.

## Review Focus

- **Case on FAT:** `keep = 3ds/cloudpoint/user.key`, with the real folder named `3ds/Cloudpoint/`. The pairing of S with
  E, the B lookup and the duplicate check are all case-insensitive. The test is in Task 3, `test_plan_case`.
- **The same file edited on both consoles before a sync:** a conflict, never a silent winner. Task 1,
  `test_decide_both_changed`.
- **A kept folder that grows past 64 files or 16 MiB:** that app's sync and extras stop with the reason shown; other
  apps go on. Task 3, `test_plan_over_budget`.
- **A path taken out of `keep` and added back later:** the old record is pruned, so it counts as first contact and asks
  if the two sides differ. Task 1, `test_prune_records`.
- **The saved copy's `.bak` left inside `extras/<section>/` after a SAVE:** it never becomes an extra and never makes
  `FS_EXTRAS_COLLISION` refuse the app. Task 3, `test_filter_hides_side_files`.

---

### Task 1: Core decisions, path rules and records (`core/keep`, `state.json` `kept`)

**Files:**
- Create: `include/core/keep.h`, `src/core/keep.c`, `tests/test_keep.c`
- Modify: `include/core/state.h`, `src/core/state.c`, `tests/test_state.c`

**Interfaces — produces:**
- `#define FS_KEEP_MAX_PATHS 8`
- `typedef enum { FS_KEEP_NONE = 0, FS_KEEP_SAME, FS_KEEP_SAVE, FS_KEEP_APPLY, FS_KEEP_CONFLICT } fs_keep_action;`
- `fs_keep_action fs_keep_decide(bool s_exists, const uint8_t s_sha[32], bool e_exists, const uint8_t e_sha[32], const uint8_t *base);`
  `base` NULL means no record.
- `bool fs_keep_path_ok(const char *rel);` checks the syntax rules of *Global Constraints*. A trailing `/` is allowed and
  means a folder.
- `bool fs_keep_covers(const fs_app_entry_t *a, const char *rel);` is true when `rel` equals a kept file or lies under a
  kept folder. Case-insensitive.
- `bool fs_keep_extras_target_ok(const fs_config_t *cfg, size_t app, const char *target);`
- `size_t fs_keep_prune_records(fs_state_t *st, const fs_config_t *cfg);` returns how many records it dropped.
- In `state.h`:
  - `#define FS_STATE_MAX_KEPT 256`;
  - fields `size_t nkept; fs_file_hash_t kept[FS_STATE_MAX_KEPT];`;
  - `const uint8_t *fs_state_kept_hash(const fs_state_t *st, const char *path);` (case-insensitive);
  - `bool fs_state_set_kept(fs_state_t *st, const char *path, const uint8_t sha[32]);` (false when full);
  - `bool fs_state_drop_kept(fs_state_t *st, const char *path);`.
- `fs_app_entry_t` gains `size_t nkeep; char keep[FS_KEEP_MAX_PATHS][FS_PATH_MAX];`. Task 2 fills these; tests here
  set them by hand.

- [ ] **Step 1: write the failing tests.** In `tests/test_keep.c`, build hashes as `memset(h, 0x11, 32)` and so on:
  - `test_decide_table` covers each row of the table in *Global Constraints*: S only → SAVE, E only → APPLY,
    S = E → SAME, neither → NONE, E = B ≠ S → SAVE, S = B ≠ E → APPLY.
  - `test_decide_both_changed`: S, E and B all differ → CONFLICT; S ≠ E with no B → CONFLICT.
  - `test_path_ok`:
    - accepted: `3ds/Cloudpoint/user.key`, `red-viper/configs/`, `config/ftpd/ftpd.cfg`;
    - refused: `""`, `/3ds/a`, `sdmc:/a`, `3ds/../a`, `a\b`, `a:b`, `a,b`, `3ds/ a`, `3ds/x~1`, a path with byte
      `0xC3`, `a//b`.
  - `test_covers`: with keep `{3ds/Cloudpoint/user.key, red-viper/configs/}`:
    - covered: `3DS/cloudpoint/USER.KEY`, `red-viper/configs/game.ini`, `red-viper/configs/sub/x.ini`;
    - not covered: `red-viper/configs.ini`, `3ds/Cloudpoint/settings.ini`.
  - `test_extras_target`: for section `cloudpoint`:
    - allowed: `sdmc:/3ds/firmsync/extras/cloudpoint/3ds/Cloudpoint/user.key`;
    - refused: the same path under another section, `…/extras/cloudpoint/3ds/Cloudpoint/other`,
      `…/extras/cloudpoint/../x`, and `sdmc:/3ds/Cloudpoint/user.key`.
  - `test_prune_records`: records `sdmc:/3ds/Cloudpoint/user.key` and `sdmc:/old/gone.cfg`, keep the first only → returns
    1, and the first stays.

  In `tests/test_state.c`:
  - `test_state_kept_roundtrip`: set 2 records, serialize, parse, read both back (case-insensitive lookup).
  - `test_state_without_kept_loads`: an existing fixture without the array parses, and `nkept` is 0.
  - `test_state_kept_full`: the 257th set returns false.
  - a malformed `kept` entry, such as a bad hex hash, is a parse error naming `kept`.
- [ ] **Step 2:** run `make test-keep test-state`. Expected: they do not link or compile (undefined `fs_keep_*`).
- [ ] **Step 3:** implement. JSON follows the `gm9_aux` pattern in `state.c`. Prune the `kept` records here, not in a
  caller.
- [ ] **Step 4:** run `make test`. Expected: `0 failed` everywhere.
- [ ] **Step 5:** add `tools/sabotage.py` rows. Run `python3 -I tools/sabotage.py keep-conflict keep-target`. Expected:
  both are caught and `git status` is clean afterwards.
  - `keep-conflict`: in `fs_keep_decide`, make the final `return FS_KEEP_CONFLICT;` `return FS_KEEP_SAVE;`. Goal
    `test-keep`.
  - `keep-target`: make `fs_keep_extras_target_ok` return true at its top. Goal `test-keep`.
- [ ] **Step 6:** run mutation over `src/core/keep.c` in the cgroup, after `git add -N` of the new files, with
  `systemd-run --user --scope --quiet -p MemoryHigh=5G -p MemoryMax=6G -p MemorySwapMax=0 -- tools/mutation.sh src/core/keep.c`.
  Expected: ≥ 0.60.
- [ ] **Step 7:** commit `feat(core): kept settings — decision table, path rules, records in state.json`.

### Task 2: `keep` in apps.ini (`core/config`)

**Files:**
- Modify: `src/core/config.c`, `tests/test_config.c`, `docs/apps.ini`

**Interfaces:**
- Consumes `fs_keep_path_ok`, `fs_keep_covers` and `FS_KEEP_MAX_PATHS` (Task 1), and `fs_extras_dest_check`.
- Produces `fs_app_entry_t.keep` / `nkeep`, filled in file order, trimmed, with the trailing `/` kept.

- [ ] **Step 1: write the failing tests** in `tests/test_config.c`. Each error test checks that the message names the
  section and `keep`.
  - `test_keep_parsed`: `keep = 3ds/Cloudpoint/user.key , red-viper/configs/` gives `nkeep` 2 and both strings exact.
  - `test_keep_errors`, one `apps.ini` each, every one refused:
    - `keep =` (empty);
    - `keep = /3ds/a`;
    - `keep = boot.firm` (fails `fs_extras_dest_check`);
    - `keep = 3ds/firmsync/x`;
    - `keep = luma/config.ini`;
    - `keep = a, a`;
    - 9 paths;
    - `keep = 3ds/A/x` in one section and `3DS/a/X` in another;
    - `keep = red-viper/configs/` in one section and `red-viper/configs/g.ini` in another;
    - `keep` together with an app path equal to it (`path = sdmc:/3ds/x.3dsx` with `keep = 3ds/x.3dsx`).
  - `test_keep_absent`: no `keep` gives `nkeep` 0, and every existing test still passes.
- [ ] **Step 2:** run `make test-config`. Expected: the new tests FAIL (unknown key `keep`).
- [ ] **Step 3:** implement. `keep` is a new key type in the key table of `config.c`. It is allowed with every `format`.
  The cross-section checks run where the other whole-file checks run (`fs_config_parse_apps`).
- [ ] **Step 4:** run `make test`. Expected: `0 failed`.
- [ ] **Step 5:** add a `tools/sabotage.py` row `keep-dest`: skip the `fs_extras_dest_check` call for `keep` paths.
  Goal `test-config`. Expected: caught.
- [ ] **Step 6:** in `docs/apps.ini`, document `keep` in the header, in the file's style: syntax, both directions, the
  question, `.bak` on both sides, limits shared with extras, deletions not synced. Replace the Anemone3DS
  `config.json` examples with Checkpoint's `3ds/Checkpoint/config.json`: Anemone3DS v3.0.1 has no settings file.
  Add a `keep =` line to one example section.
- [ ] **Step 7:** commit `feat(core): apps.ini keep key (paths checked at load)`.

### Task 3: The keep plan and the extras filter (`core/keep`)

**Files:**
- Modify: `include/core/keep.h`, `src/core/keep.c`, `tests/test_keep.c`

**Interfaces — produces:**
- `fs_keep_item`: `{ char rel[FS_EXTRAS_REL_MAX]; fs_keep_action action; bool s_exists, e_exists; uint64_t s_size, e_size; uint8_t s_sha[32], e_sha[32]; }`
- `fs_keep_plan`: `{ fs_keep_item items[FS_EXTRAS_MAX_FILES]; size_t n; unsigned saves, applies, conflicts, same; char error[120]; char detail[360]; }`
- `typedef enum { FS_KEEP_PLAN_OK = 0, FS_KEEP_PLAN_TOO_MANY, FS_KEEP_PLAN_TOO_BIG, FS_KEEP_PLAN_TOO_DEEP, FS_KEEP_PLAN_BAD_PATH, FS_KEEP_PLAN_FORBIDDEN, FS_KEEP_PLAN_ODD_ENTRY, FS_KEEP_PLAN_RECORDS_FULL } fs_keep_plan_result;`
- `fs_keep_plan_result fs_keep_plan_build(const fs_config_t *cfg, const fs_state_t *st, size_t app, const fs_extras_scan *extras, const fs_extras_scan *sd, fs_lang lang, fs_keep_plan *plan);`
  - `extras` is the unfiltered listing of `extras/<section>/`; the budget is checked on it.
  - `sd` lists the SD files under the app's kept paths (`rel` = path below the SD root).
  - Items are the union of covered paths from both scans, paired case-insensitively, sorted by `rel`.
  - Side files are ignored.
  - `fs_extras_dest_check` runs on every `sdmc:/<rel>`.
  - The plan is refused when applying it could not record every B: the records in use, minus the ones it would reuse,
    plus the new ones, would exceed `FS_STATE_MAX_KEPT`.
- `size_t fs_keep_filter_scan(const fs_app_entry_t *a, fs_extras_scan *scan);` removes from `scan` the kept files and
  the `.tmp`, `.bak` and `.bak.old` of each kept file. Returns how many it removed.
- `bool fs_keep_zip_skips(const fs_app_entry_t *a, const char *rel, bool s_exists, bool e_exists);` is true when `rel`
  is kept and S or E exists.

- [ ] **Step 1: write the failing tests**, building scans by hand:
  - `test_plan_pairs`: kept file `3ds/C/user.key` with S and E equal → 1 item SAME.
  - `test_plan_folder`: kept `red-viper/configs/` with `a.ini` only on the SD, `b.ini` only in extras, and `c.ini` on both
    sides and different, with no B → items `a` SAVE, `b` APPLY, `c` CONFLICT. Counts saves 1, applies 1, conflicts 1.
  - `test_plan_case`: `keep = 3ds/cloudpoint/user.key`, SD rel `3ds/Cloudpoint/user.key`, extras rel
    `3DS/CLOUDPOINT/USER.KEY`, same hash → one item SAME.
  - `test_plan_over_budget`: the extras scan has 65 files (`truncated`) → `FS_KEEP_PLAN_TOO_MANY`, with no items and the
    reason in `error`. A file of 4 MiB + 1 → `TOO_BIG`.
  - `test_plan_forbidden`: an SD rel under a kept folder that `fs_extras_dest_check` refuses → `FORBIDDEN`.
  - `test_plan_records_full`: `st->nkept` = 256, a plan that needs 1 new record → `RECORDS_FULL`. With 255 → OK.
  - `test_filter_hides_side_files`: a scan of `3ds/C/user.key`, `3ds/C/user.key.bak`, `3ds/C/user.key.tmp`, `other.txt`,
    with keep `3ds/C/user.key` → removes 3, and only `other.txt` is left.
  - `test_zip_skips`: kept rel with S → true; with E only → true; with neither → false; a rel that is not kept → false.
- [ ] **Step 2:** run `make test-keep`. Expected: it does not compile (undefined plan functions).
- [ ] **Step 3:** implement.
- [ ] **Step 4:** run `make test`, then the mutation run over `src/core/keep.c` in the cgroup (as in Task 1). Expected:
  `0 failed`, score ≥ 0.60.
- [ ] **Step 5:** commit `feat(core): keep plan from the SD and extras listings; kept files hidden from extras and zip plans`.

### Task 4: Listing SD folders and applying a keep plan (`src/fsutil.c`)

**Files:**
- Modify: `include/fsutil.h`, `src/fsutil.c`, `tools/check-writers.sh` (only if its list of writer functions needs the
  new name)

**Interfaces:**
- Consumes Tasks 1 and 3.
- Produces:
  - `fs_extras_list_result fs_keep_list_sd(const fs_app_entry_t *a, fs_extras_scan *scan, fs_lang lang, char *err, size_t errlen);`
    It lists every kept file and kept folder on the SD (lstat, bounded and hashed exactly like `fs_extras_list`, `rel`
    below the SD root). Share the walker with `fs_extras_list`; do not copy it.
  - `typedef enum { FS_KEEP_CHOICE_NONE = 0, FS_KEEP_CHOICE_SAVED, FS_KEEP_CHOICE_CONSOLE } fs_keep_choice;`
  - `typedef struct { unsigned saved, applied, failed; char failed_file[FS_PATH_MAX]; } fs_keep_apply_result;`
  - `bool fs_keep_apply(const fs_config_t *cfg, const fs_state_t *st, size_t app, const fs_keep_plan *plan, fs_keep_choice choice, bool dry_run, fs_lang lang, fs_keep_apply_result *res, bool done[FS_EXTRAS_MAX_FILES], char *err, size_t errlen);`
    - Applies SAVE and APPLY. CONFLICT items are applied as APPLY when `choice` is SAVED, as SAVE when CONSOLE, and
      skipped when NONE.
    - Before each write: the target check (`fs_extras_dest_check` for an SD target, `fs_keep_extras_target_ok` for an
      extras target); both sides re-read and still as planned; source bytes read (at most 4 MiB) with the planned
      SHA-256.
    - Then `fs_safe_write` with that expected SHA-256, creating parent folders as the extras apply does.
    - `done[k]` marks each item written. The function stops at the first failure.
    - Every item is logged as `keep <section>: saved|applied <rel>`.
    - `dry_run` logs "would" lines and writes nothing.

- [ ] **Step 1:** implement both functions next to `fs_extras_list` / `fs_extras_apply_from`, reusing their helpers
  (lstat walk, streamed hashing, parent-folder creation, the SD re-read).
- [ ] **Step 2:** run the container build `tools/dkp.sh make clean && tools/dkp.sh make` (zero warnings), then
  `make check-writers` and `make test`. Expected: all OK.
- [ ] **Step 3:** run `tools/dkp.sh bash -c 'NM=$DEVKITARM/bin/arm-none-eabi-nm tools/check-writers.sh --objects build'`.
  Expected: OK, and only `fsutil.o` links the write calls.
- [ ] **Step 4:** commit `feat(fs): list kept SD paths and apply a keep plan through the safe write`.

### Task 5: Sync in the check and after installs, the three-answer dialog

**Files:**
- Modify: `include/core/ui_layout.h`, `src/core/ui_layout.c`, `tests/test_ui_layout.c`, `include/ui/ui.h`, `src/ui.c`,
  `src/core/ui_text.c` (labels), `include/app.h`, `src/app.c`, `src/main.c`

**Interfaces:**
- Consumes Tasks 1-4.
- Produces:
  - In `ui_layout.h`:
    - `typedef enum { FS_UI_CHOICE_NONE = 0, FS_UI_CHOICE_FIRST, FS_UI_CHOICE_SECOND, FS_UI_CHOICE_LATER } fs_ui_choice_result;`
    - `fs_ui_rect fs_ui_choice_button_rect(int which);` (0 first, 1 second, 2 later);
    - `fs_ui_choice_result fs_ui_choice_step(fs_ui_confirm_state *s, uint32_t keys_down, uint32_t keys_held, bool touching, int tx, int ty);`
      It works like `fs_ui_confirm_step`: A and touch-first need the arm guard; X and touch-second need it too; B and
      touch-later are accepted at once. Read `fs_ui_confirm_step`'s exact parameters and mirror them.
  - In `ui.h`: `fs_ui_choice_result fs_ui_ask_keep(fs_ui *ui, const fs_ui_model *m, const char *title, const char *const *lines, int n);`,
    with buttons "Use saved (A)", "Keep this console's (X)" and "Later (B)", in EN and ES.
  - In `app.h`:
    - `void fs_app_keep_sync(fs_app *app, int i);` (`i` = -1 means every app) runs the sync for installed, enabled apps
      and applies the non-conflict items.
    - `int fs_app_keep_conflicts(const fs_app *app, int *apps, int max);` lists the apps waiting for an answer.
    - `void fs_app_keep_lines(const fs_app *app, int i, const char **lines, int max, int *n);` gives at most 4 files plus
      "+N more".
    - `void fs_app_keep_resolve(fs_app *app, int i, fs_keep_choice c);`.
    - Fields `unsigned keep_saved, keep_applied;` hold the last sync's totals, for the status line.

- [ ] **Step 1: write the failing tests** in `tests/test_ui_layout.c`:
  - `test_choice_guard`: before 30 frames, A gives NONE and B gives LATER at once. After 30 frames and a full release, A
    gives FIRST and X gives SECOND.
  - `test_choice_rects`: the three rects lie inside the panel and do not overlap.
  - `test_choice_touch`: a touch that starts in "first" and ends in "later" gives NONE.
- [ ] **Step 2:** run `make test-ui_layout`. Expected: FAIL. Then implement the core part. Run `make test`. Expected:
  `0 failed`.
- [ ] **Step 3:** in `src/app.c`, implement the sync per app:
  - Skip the app unless it is installed locally (`.3dsx` present at its path, CIA title in AM, or zip files recorded)
    and enabled.
  - List with `fs_extras_list` (unfiltered) and `fs_keep_list_sd`.
  - Build with `fs_keep_plan_build`, then apply with `fs_keep_apply(choice NONE)`.
  - Record B (`fs_state_set_kept`) for every SAME item and every written item, using the hash now on both sides.
  - Prune (`fs_keep_prune_records`), save `state.json` once, and remember the conflicts.
  - A plan error goes to the log and to the app's notice.
- [ ] **Step 4:** wire the sync:
  - In the plain-extras planning (`plan_extras_for`), call `fs_keep_filter_scan` after the listing.
  - In the zip plan, skip kept paths with `fs_keep_zip_skips`, logging `keep <section>: zip file left to the settings
    sync <rel>`.
  - The install confirmation adds a line "Settings kept: N files" when the app has `keep`.
- [ ] **Step 5:** in `src/main.c`:
  - Run `fs_app_keep_sync(app, -1)` after every check.
  - Run `fs_app_keep_sync(app, i)` after each successful install or update.
  - Then, for each app in `fs_app_keep_conflicts`, show `fs_ui_ask_keep`, titled `<section>: settings differ` /
    `<section>: los ajustes no coinciden`, and call `fs_app_keep_resolve`.
  - The status line shows `Settings: N saved, M applied` / `Ajustes: N guardados, M aplicados` when N + M > 0.
  - The sync runs even when the check's network part failed: it reads only the SD (spec anti-goal).
  - Under `dry_run`: no question is shown (each conflict is logged as `keep <section>: would ask <rel>`), no B is
    recorded, and `state.json` is not written.
- [ ] **Step 6:** verify:
  - the container build `tools/dkp.sh make clean && tools/dkp.sh make` with zero warnings;
  - `make test`, `make check-writers`;
  - `python3 -I tools/sabotage.py`, all rows.
- [ ] **Step 7:** commit `feat(ui): settings sync after checks and installs; three-answer settings question`.

### Task 6: Emulator scenario, docs, gates

**Files:**
- Create: `tools/azahar/keep-scenarios.sh`
- Modify: `tools/azahar/README.md`, `docs/TESTING.md` (Spanish § «Ajustes guardados (keep)»), `README.md`,
  `docs/FACTS.md`, `docs/FINDINGS.md`, `docs/ROADMAP.md`, `AGENTS.md`

- [ ] **Step 1: write `tools/azahar/keep-scenarios.sh`.** It follows `luma-scenarios.sh`: a build with
  `-DFIRMSYNC_FAKE_LUMA_RELEASE`, so no request is made. The seeded SD holds `apps.ini` with
  `[Demo] repo = demo/demo, format = 3dsx, keep = 3ds/Demo/settings.ini`, the file `3ds/Demo.3dsx`, and the two
  `settings.ini` copies. Three runs:
  - **(a)** only the SD copy differs from the recorded B (seed a `state.json` with B = the extras hash). After A, the
    extras copy equals the SD copy, and the log has `keep Demo: saved`.
  - **(b)** only the extras copy differs from B. After A, the SD copy equals the extras copy, and a `.bak` exists.
  - **(c)** there is no B and the copies differ. The dialog shows; touch "Use saved". The SD copy equals the extras copy.
    Take a screenshot of the dialog in EN and ES.

  The emulator has no network: the scenario must pass with the Demo release check failing, which also proves the sync is
  local. Check each result with `sha256sum` on `OUT/sd`. Run it; expected: 3 PASS.
- [ ] **Step 2: write the docs.**
  - `docs/TESTING.md` gets the console steps:
    1. dry_run first;
    2. a cloudpoint/Checkpoint example;
    3. move `extras/` and `apps.ini` to a second console;
    4. the question, with "Later";
    5. where the `.bak` files are.
  - `README.md` gets one paragraph.
  - `FACTS` and `FINDINGS` get what was learned.
  - `ROADMAP` gets the item as done for `v0.4.0`, with UI polish moved to `v0.5.0`.
  - `AGENTS.md`:
    - extend the *Console safety* extras bullet with "kept settings (`keep`) sync both ways through the same rules plus
      `fs_keep_extras_target_ok`";
    - add a *User decisions* line, "2026-12-11 kept settings, option A";
    - stay ≤ 32768 bytes (`wc -c`); shorten an older line if needed.
- [ ] **Step 3: run the final gates.**
  - `tools/dkp.sh make clean && tools/dkp.sh make && tools/dkp.sh make cia`;
  - the `check-writers --objects` command;
  - `make test`, `make check-writers`;
  - `python3 -I tools/sabotage.py`;
  - `make coverage`;
  - `python3 -I -B tools/audit-strings.py --check`;
  - mutation over `src/core/keep.c` in the cgroup (≥ 0.60).
- [ ] **Step 4:** commit `docs: kept settings — testing steps, apps.ini, roadmap` (and `build(tools): azahar keep scenarios`
  for the script).
