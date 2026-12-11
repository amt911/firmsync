# Navigate while busy + self check at launch — plan

**Spec:** `docs/superpowers/specs/2026-12-11-busy-nav-self-launch-design.md`. Executed inline (low-token mode, no subagents), with a separate self-review pass.

- [x] **Task 1: `fs_ui_pick_busy`** (`include/core/ui_layout.h`, `src/core/ui_layout.c`, `tests/test_ui_layout.c`). TDD.
  - It returns `PAGE_FIRMWARE` for D-pad left or a touch on tab 0, and `PAGE_APPS` for D-pad right or tab 1.
  - It returns `SELECT_UP` / `SELECT_DOWN` for D-pad up/down.
  - Anything else gives `NONE`: START, SELECT, R, A, X, Y, L, B, the language chip and the action buttons. Each has its own assertion.
- [x] **Task 2: busy navigation in `src/main.c`.**
  - `busy_nav(session*)` scans once, applies the action and marks the time.
  - It is called by `on_ui_progress`, `check_wants_cancel` (same scan, B still cancels) and `on_check_step`.
  - The redraw interval is 33 ms within 300 ms of a navigation step, otherwise 100 ms.
- [x] **Task 3: self check at launch.**
  - `fs_app_self_check_at_launch` in `src/self.c`: it sets the network hook, treats B as "not asked", and puts a status line on error.
  - `ui_self_launch` in `src/main.c`, called from `run_ui` after `show_long_error`. It asks at once when an update is available.
  - Removed from `fs_app_check` in `src/app.c`: the self request, its step and its share of the summary.
- [x] **Task 4: docs and checks.**
  - TESTING § Autoactualización, and a new § Moverse mientras trabaja.
  - ROADMAP item 11, FACTS, User decisions.
  - Clean container build, `make test`, the emulator UI demo, PR, verification, merge, release `v0.6.0`.
