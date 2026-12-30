# Update all, and release notes — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan
> task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** L updates every app that has an update, and the question before an update can show the release notes.

**Architecture:** Decisions and texts in `src/core/` (host-tested); `src/main.c` runs the existing "install all" loop over another list; notes are taken from
the check's answer in `src/app.c` and drawn by the log viewer's code in `src/ui.c`.

**Tech Stack:** C99, cJSON, citro2d. **Spec:** `docs/superpowers/specs/2026-12-30-update-all-notes-design.md`

## Global Constraints

- Every on-screen string in English and Spanish. No new file writer, no new request, no AM call.
- Notes: at most `FS_NOTES_MAX` = 8192 bytes per app, cut on a UTF-8 boundary, never logged.
- `AGENTS.md` has 40 bytes left: do not add to it.
- Two PRs, the second branched from `main` after the first is merged (no stacked PRs).

## Review Focus

1. An app whose update fails stays "Update available": the run must not try it twice. (Task 1)
2. Notes that are one very long paragraph, or hundreds of short lines: the start is shown and the cut is said. (Tasks 2, 3)
3. X, or the B that closes the notes, still held when the question comes back: never a yes or a no by itself. (Task 3)
4. The newest tag and the first list entry differ: the notes belong to the release that would be installed. (Task 2)
5. A new check, or an app removed from the list, while notes are kept: no stale text on another app, no leak. (Task 4)

---

## PR 1 — `feat/update-all`

### Task 1: Update all

**Files:** `src/core/apps.c`, `include/core/apps.h`, `src/core/ui_view.c`, `include/core/ui_view.h`, `include/ui/model.h`, `src/core/ui_text.c`,
`include/core/ui_text.h`, `src/app.c`, `include/app.h`, `src/main.c`, `src/ui.c`; tests `tests/test_apps.c`, `tests/test_ui_view.c`.

**Interfaces (produces):**
- `size_t fs_apps_with_status(const fs_app_status *status, const bool *eligible, size_t n, fs_app_status want, size_t *out, size_t outmax)`; replaces
  `fs_apps_missing`.
- `size_t fs_app_updates(const fs_app *app, size_t *out, size_t outmax)`, next to `fs_app_missing`, same eligibility.
- `fs_ui_view.nupdates`, `fs_ui_model.nupdates`; a trailing `bool update` in `fs_ui_build_install_all_confirm` and `fs_ui_build_install_all_result`.
- `ui_install_all(session *s)` takes the update list when it is not empty, else the missing one.

- [ ] **Step 1: failing tests**
  - `test_with_status`: statuses `{NOT_INSTALLED, UPDATE, UNKNOWN_VERSION, UPDATE, UP_TO_DATE}`, all eligible: `UPDATE` gives 2, indexes 1 and 3; with index 3 not
    eligible, 1; the existing `test_missing` cases with `FS_APP_NOT_INSTALLED`.
  - Model: `nupdates = 3, nmissing = 0` enables L; `nupdates = 0, nmissing = 0` disables it; `nupdates = -5` reads 0; busy disables it.
  - Texts: `"Update 1 app?"`, `"Update 5 apps?"`, `"¿Actualizar 1 app?"`, `"¿Actualizar 5 apps?"`, `"2 of 3 updated."`, `"2 de 3 actualizadas."`; every existing
    install text unchanged with `update = false`.
- [ ] **Step 2:** `make test-apps test-ui_view`: fails to compile on the new names.
- [ ] **Step 3: implement.** Button strings `FS_STR_BTN_UPD_ALL_1` `{"Update all", "Actualizar todo"}`, `FS_STR_BTN_UPD_ALL_2` `{"installed apps", "lo instalado"}`,
  drawn when `m->nupdates > 0`. Log prefix `"Update all"` / `"Actualizar todo"`. The list is taken once, before the loop, so a failed app is not tried again.
  The "needs a file chosen" log line stays for both.
- [ ] **Step 4:** `make test` passes; sabotage: dropping the `eligible` test, and matching `UNKNOWN_VERSION`, each turn a test red.
- [ ] **Step 5:** docs (README Apps section, `docs/TESTING.md` § Apps — update all, ROADMAP 27), commit `feat(ui): L updates every app with an update`.
- [ ] **Step 6: gates.** `make coverage`; `make check-writers`, also on the objects; mutation of `apps.c` and `ui_view.c`; clean `.3dsx` + `.cia`; screenshot of the
  button and the question in both languages in the emulator; independent review; PR with a manual test plan and a verdict comment.

---

## PR 2 — `feat/release-notes`

### Task 2: Notes as plain text

**Files:** create `src/core/notes.c`, `include/core/notes.h`, `tests/test_notes.c`; modify `src/core/github.c`, `include/core/github.h`, `tests/test_github.c`.

**Interfaces (produces):**
- `char *fs_release_notes(const char *json, const fs_source_t *src, bool list, bool include_prereleases)` and
  `char *fs_udb_notes(const fs_udb_t *db, const fs_source_t *src)`: the raw text of the release `choose_release` picks, malloc'd, cut at `FS_NOTES_MAX`; NULL when
  there is none, it is blank, or the JSON is bad.
- `char *fs_notes_plain(const char *md, bool cut, fs_lang lang)`: malloc'd lines separated by `\n`, none over 600 bytes (a longer one is split at a space); with
  `cut`, a last line `"(The text goes on: see the release's page.)"` / `"(El texto sigue: mira la página de la versión.)"`.

- [ ] **Step 1: failing tests**, one per line: `"## Title"` → `"Title"`; `"**a** and `b`"` → `"a and b"`; `"[text](https://x)"` → `"text"`; `"![i](u)"` → nothing;
  `"<!-- c -->"` and `"<br>"` out; `"a < b"` kept; `"* x"` → `"- x"`, indent kept; `"snake_case_name"` unchanged; `"\r\n"` → `"\n"`; three blank lines → one; an
  unclosed `"**"`, `"["` or `"<!--"` ends without reading past the end; a 2000-byte line splits into pieces of 600 at most; a cut never leaves half a UTF-8 character.
  Sources: `body`, `description`, `update_notes_md`; `null`, `""` and missing give NULL; a list with the newest tag second gives the second's notes.
- [ ] **Step 2:** `make test-notes test-github`: fails. **Step 3:** implement. **Step 4:** passes under ASan.
- [ ] **Step 5:** commit `feat(core): release notes as plain text`.

### Task 3: The third button and the viewer

**Files:** `src/core/ui_layout.c`, `include/core/ui_layout.h`, `src/core/logwrap.c`, `include/core/logwrap.h`, `src/core/ui_sound.c`, `src/core/ui_text.c`, `src/ui.c`,
`include/ui/ui.h`; tests `tests/test_ui_layout.c`, `tests/test_logwrap.c`, `tests/test_ui_sound.c`.

**Interfaces (produces):**
- `FS_UI_CONFIRM_NOTES`; `fs_ui_confirm_step_notes(...)`, same arguments as `fs_ui_confirm_step`: A yes, X notes, B no; touch on `fs_ui_choice_button_rect` 0, 1, 2.
- `fs_wrap_cfg.keep_first`: when the rows fill up, the last lines are dropped and the last row is `FS_WRAP_CUT_NEWER`.
- `bool fs_ui_confirm_notes(fs_ui *ui, const fs_ui_model *m, const char *title, const char *const *lines, int n, bool danger, const char *heading, const char *notes)`;
  `notes` NULL shows `"The author wrote no notes for this version."` / `"El autor no escribió novedades para esta versión."`.

- [ ] **Step 1: failing tests**: X before arming gives nothing, after arming `NOTES`; X in `fs_ui_confirm_step` still gives nothing; after `NOTES` and a resume, A held gives
  nothing until released and re-armed; a touch from button 1 to button 0 gives nothing; `keep_first` with 300 one-row lines gives 256 rows, row 0 is line 0, row 255 the marker.
- [ ] **Step 2:** fails. **Step 3:** implement; the log page and the notes page share one viewer that takes its title and its start (log: end; notes: top).
  Button `{"What's new", "Novedades"}`.
- [ ] **Step 4:** passes. **Step 5:** commit `feat(ui): a question can show the release notes`.

### Task 4: Wire it to the check

**Files:** `src/app.c`, `include/app.h`, `src/main.c`, `docs/`.

**Interfaces:** `char *notes` in `fs_comp` and in `fs_app_rt`, owned by them. Freed when a check of it starts, when the list is reloaded or an app removed, and at exit; kept
after a check only for `FS_CS_UPDATE`, `FS_APP_UPDATE` and `FS_APP_UNKNOWN_VERSION`.

- [ ] **Step 1:** `fetch_releases` fills a `char **notes` of `fetch_want` on both paths (answer just received, and the picker's kept answer). First list every place
  that clears, copies or moves `app->apps[]` (`grep -n "memset\|memmove\|app->apps\[" src/app.c`) and free or move the pointer there.
- [ ] **Step 2:** `ui_install_app`, `ui_install_zip`, `ui_luma` and `ui_gm9` use `fs_ui_confirm_notes` for their main question when it is an update; the "not Luma", "are you
  sure", reinstall and "Update all" questions stay as they are.
- [ ] **Step 3:** emulator: Luma3DS (long notes), mGBA (none), one Universal-DB app; scroll to the end, back with B, then no. Free memory in the log before and after three checks.
- [ ] **Step 4:** docs (README, `docs/TESTING.md` § Release notes, ROADMAP 28), commit, and the gates of Task 1 step 6 with mutation of `notes.c`, `github.c`, `logwrap.c`
  and `ui_layout.c`.
