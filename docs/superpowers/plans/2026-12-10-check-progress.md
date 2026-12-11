# A Check That Does Not Look Frozen — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** While A (check for updates) runs, the screen names the item being checked, shows `done / total`, moves an
indicator, and B cancels.

**Architecture:**
- Pure helpers in `src/core/check_progress.c`: step count, labels, cancel summary, indicator phase.
- `fs_app_check` (`src/app.c`) calls a step hook before each item and passes a network progress callback to the release
  queries.
- `src/main.c` implements both callbacks: redraw, and B or HOME cancels. `src/ui.c` draws the indicator.
- No threads.

**Tech Stack:** C99, libctru 2.7.1, citro2d, host tests with `tests/check.h` (`make test`).

**Spec:** `docs/superpowers/specs/2026-12-10-check-progress-design.md`

## Global Constraints

- **Step order:** Luma3DS, GodMode9, each enabled `apps.ini` app in file order, then FirmSync itself. Disabled items are
  not counted; FirmSync counts only when `app->self.repo_ok`.
- **Strings (EN / ES):**
  - label: `Checking %s (%d/%d)…` / `Comprobando %s (%d/%d)…`;
  - summary: `Check cancelled: %d of %d checked.` / `Comprobación cancelada: %d de %d comprobados.`;
  - hint: `B: cancel` / `B: cancelar`.
- **Requests:** the same queries as today, and the same rate-limit handling.
- **Writes:** the `cia_heads` save at the end still runs after a cancel. Nothing else is written.
- **Cancelled items:** an item not reached, or interrupted, ends with `checked = false`, `failed = false` and an empty
  error. It shows the existing "Not checked" pill (`src/core/ui_view.c:169`).
- **Threads:** none. C99, `-Wall -Wextra -Werror`.

## Review Focus

- **B during a slow request:** the request is aborted. The step must not end as an error: no red row, no "network" message.
- **B pressed between frames:** the hook must catch it with `hidScanInput()` in the callback, not wait for the main loop.
- **Everything disabled:** `total` of 0 must not divide by zero in the bar, and no hook call means no label.
- **A rate limit mid-check:** the later items of that source keep today's rate-limit error. They are not "cancelled",
  and the summary is not shown.
- **HOME pressed:** `aptMainLoop()` false cancels exactly like B, and the app exits normally.

---

### Task 1: Core helpers

**Files:**
- Create: `include/core/check_progress.h`
- Create: `src/core/check_progress.c`
- Test: `tests/test_check_progress.c`

**Interfaces:**
- Produces:
  - `int fs_check_total(int comps_enabled, int apps_enabled, bool self_counted);`
  - `void fs_check_step_label(fs_lang lang, const char *name, int done, int total, char *buf, size_t n);` (`done` is
    1-based here: "1/14" is the first item)
  - `void fs_check_cancel_summary(fs_lang lang, int done, int total, char *buf, size_t n);`
  - `int fs_check_permille(int done, int total);` (0 when `total <= 0`, capped at 1000)
  - `int fs_check_spinner_phase(uint64_t ms, int phases);` (`(ms / 100) % phases`; 0 when `phases <= 0`)

- [ ] **Step 1: Write failing tests** in `tests/test_check_progress.c`:
  - `fs_check_total(2, 12, true) == 15`, `fs_check_total(0, 0, false) == 0`, `fs_check_total(1, 0, true) == 2`;
  - the label for `("Luma3DS", 1, 14)` is `"Checking Luma3DS (1/14)…"` in EN and `"Comprobando Luma3DS (1/14)…"` in ES;
  - a label cut by a small `n` (for example `n = 13`, cutting inside "…") ends on a character boundary: no trailing partial UTF-8 sequence;
  - the summary for `(5, 14)` is `"Check cancelled: 5 of 14 checked."` in EN and
    `"Comprobación cancelada: 5 de 14 comprobados."` in ES;
  - permille: `(0, 0) == 0`, `(7, 14) == 500`, `(14, 14) == 1000`, `(20, 14) == 1000`;
  - spinner: `(0, 8) == 0`, `(150, 8) == 1`, `(800, 8) == 0`, `(5, 0) == 0`.
- [ ] **Step 2:** `make test-check_progress`. Expected: it does not link (undefined references).
- [ ] **Step 3:** Implement the header and `src/core/check_progress.c`. Use `snprintf`. When it truncates, drop the
  trailing partial character: check for a partial sequence, then use `fs_ui_utf8_pop` (`include/core/ui_text.h`), which
  removes one whole character. Do not write a new UTF-8 walker. Strings go through `FS_TR`.
- [ ] **Step 4:** `make test-check_progress`. Expected: `0 failed`. Then `python3 -I -B tools/audit-strings.py` passes.
- [ ] **Step 5:** Commit `feat(core): check progress labels, count and cancel summary`.

### Task 2: The step hook and cancel in `fs_app_check`

**Files:**
- Modify: `include/app.h` (the `fs_app` struct, near `net_ready`)
- Modify: `src/app.c` (`fs_app_check`, `fetch_releases` at the `fs_net_get` with a NULL progress)

**Interfaces:**
- Consumes: Task 1's `fs_check_total` and `fs_check_cancel_summary`.
- Produces, in `include/app.h`:
  - `typedef bool (*fs_check_step_fn)(void *ctx, int done, int total, const char *name);` (false = cancel)
  - fields on `fs_app`: `fs_check_step_fn check_step; fs_net_progress check_net; void *check_ctx; bool check_cancelled;`
  - all four are NULL or false by default, so `fs_app_check_app` (one app, from the browser) and every other caller keep
    today's behaviour.

- [ ] **Step 1:** In `fs_app_check`:
  - Compute `total` with `fs_check_total`, and set `check_cancelled = false`.
  - Before each item, call `check_step(ctx, done + 1, total, name)` when set. The names are `"Luma3DS"`, `"GodMode9"`,
    the app's section name, and `"FirmSync"`.
  - A false return sets `check_cancelled`. Every later item, and the self-check, is then skipped.
- [ ] **Step 2:** In `fetch_releases`, pass `app->check_net` / `app->check_ctx` instead of NULL. The callback returning
  false aborts the request; `src/main.c` sets `app->check_cancelled` before returning false.
- [ ] **Step 3:** After each item, when `check_cancelled` is set, undo that item's failure:
  - for an app: `rt->checked = false; rt->failed = false; rt->error[0] = '\0';`
  - for a component: its `checked = false`, status back to "not checked", error cleared (use the component's existing
    reset, as `check_one` does at its start).

  Items never reached are reset the same way. The rate-limit bookkeeping (`limited[]`) only runs when not cancelled.
- [ ] **Step 4:** At the end, after the `cia_heads` save (unchanged), when cancelled:
  `say(app, false, "%s", summary)` with `fs_check_cancel_summary(app->lang, done_before_cancel, total)`, then return
  before the usual "N updates" summary.
- [ ] **Step 5:** Verify:
  - `tools/dkp.sh make` builds with no warnings;
  - `make test` shows `0 failed`;
  - `make check-writers` passes.
- [ ] **Step 6:** Commit `feat(app): check step hook, progress on release queries, cancel keeps what was checked`.

### Task 3: Drawing it, and B or HOME cancels

**Files:**
- Modify: `include/ui/model.h` (two fields next to `progress_label`)
- Modify: `src/core/ui_view.c` (copy the two fields)
- Modify: `src/ui.c` (`draw_bottom_main`, the busy branch)
- Modify: `src/main.c` (`ui_check`, plus two new static callbacks)
- Modify: `src/ui_demo.c` (screen 3, "progress", shows the check label, spinner and hint)
- Test: `tests/test_ui_view.c`

**Interfaces:**
- Consumes: Task 1's `fs_check_step_label`, `fs_check_permille` and `fs_check_spinner_phase`; Task 2's hook fields.
- Produces, in `fs_ui_model`: `bool progress_spinner;` and `char progress_hint[24];` (`""` = none). They are filled from
  the view input the same way `progress_label` is.

- [ ] **Step 1: Failing test** in `tests/test_ui_view.c`: a view with `progress_spinner = true` and hint `"B: cancel"`
  gives a model with the same two values; a view without them gives `false` and `""`.
- [ ] **Step 2:** Implement the model fields and the copy. Run `make test-ui_view`. Expected: `0 failed`.
- [ ] **Step 3:** In `src/ui.c`, when busy and `progress_spinner` is set:
  - draw 8 dots in a circle of radius 7 px at (300, 11);
  - the dot at `fs_check_spinner_phase(osGetTime(), 8)` is `C_OK`, the others `C_CARD_LINE`;
  - shorten the label's max width to leave room;
  - draw `progress_hint` at the bottom bar's left, 9 px, `C_MUTED`.
- [ ] **Step 4:** In `src/main.c`:
  - `ui_check` sets `app->check_step`, `check_net` and `check_ctx` (the session) and clears them after the check.
  - The step callback writes the label (`fs_check_step_label`), sets `s->permille` (`fs_check_permille(done - 1, total)`),
    the spinner and the hint, and calls `present(s)`.
  - Both callbacks run `hidScanInput()`. On `KEY_B`, or when `aptMainLoop()` is false, they set
    `app->check_cancelled = true` and return false.
  - The net callback redraws at most every 100 ms, like `on_ui_progress`.
- [ ] **Step 5:** UI demo screen 3 shows `"Comprobando Checkpoint (5/14)…"`, bar at 285 ‰, spinner and hint, in EN and
  ES. Capture it in Azahar (`tools/azahar/run.sh` with a `shot` step). Expected: the label, the bar, 8 dots and the hint,
  with nothing overlapping.
- [ ] **Step 6:** Verify:
  - `tools/dkp.sh make clean && tools/dkp.sh make && tools/dkp.sh make cia` builds with no warnings;
  - `make test` shows `0 failed`;
  - `make check-writers` passes.
- [ ] **Step 7:** Commit `feat(ui): check progress with item, bar and spinner; B cancels`.

### Task 4: Docs and gates

**Files:**
- Modify: `docs/TESTING.md` (new section «Comprobar sin que parezca colgada», in Spanish)
- Modify: `docs/ROADMAP.md` (item 5: done, on the branch)
- Modify: `docs/FINDINGS.md` (only if something cost time)

- [ ] **Step 1:** TESTING steps, run on the console:
  1. A with several apps: the label changes per item, and the bar and dots move.
  2. B halfway: the message reads `Comprobación cancelada: N de M comprobados.`, the rows already checked keep their
     status, the rest read "Sin comprobar", and there are no red rows.
  3. A again: everything is checked normally.
  4. Wi-Fi off: today's network message, with no cancel summary.
- [ ] **Step 2:** Run `make coverage`, then the mutation gate on `src/core/check_progress.c` inside the cgroup
  (`tools/mutation.sh src/core/check_progress.c`). Expected: score ≥ 0.60.
- [ ] **Step 3:** Commit `docs: check progress test steps and roadmap`.
