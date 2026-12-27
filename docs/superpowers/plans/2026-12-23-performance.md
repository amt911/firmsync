# Fluid check (performance) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** the menus stay fluid while FirmSync checks and downloads, and the check itself is shorter.

**Architecture:** `src/work.c` runs one blocking job at a time on a worker thread while the main thread draws and reads input. `src/net.c`
puts every request on it with one reused curl handle; `src/app.c` and `src/app_ctrnand.c` put their large reads and hashes on it. The app
state is only touched by the main thread.

**Tech Stack:** C99, libctru 2.7.1 (`threadCreate`, `LightEvent`, `LightLock`), libcurl 8.4.0 + mbedTLS 2.28.8, citro2d, host tests with gcc.

**Spec:** `docs/superpowers/specs/2026-12-23-performance-sound-design.md` (sections 1-4 and 6). Sounds: `2026-12-23-menu-sounds.md`.

## Global Constraints

- Branch `feat/perf-sound`, worktree `/home/andres/repos/worktrees/firmsync-perf-sound`. One PR. No merge, no release.
- Never on the worker: `fs_safe_write`, `fs_nand_sync`, AM installs, and the hashing they do.
- `fs_sha256`, `fs_file_sha256`, `fs_read_file` never call the worker themselves; their callers in the check do.
- `CURLOPT_SSL_VERIFYPEER` 1 and `SSL_VERIFYHOST` 2 are set on every request.
- Target: no gap between frames over 100 ms in a check, the launch check or a transfer. File writes are outside the target.
- Redraw while busy: every frame for 300 ms after a move, otherwise every 33 ms. Input: every frame.
- C99, `-Wall -Wextra -Werror`; every on-screen string in EN and ES through `FS_TR`; log and comments in English.
- `tools/check-writers.sh` is not edited and stays green, on the source and with `--objects build`.
- Ruling: the spec's "debug check" on writes from the worker becomes a refusal present in every build. It costs one comparison and protects
  the released app too.

## Review Focus

1. **B during the TLS handshake:** the label says "Cancelling…", the menus stay alive, no `ERROR` line, and the next A works. (Task 5)
2. **Closing the app from HOME during a request:** it leaves within the time of that request, without an error screen. (Task 5)
3. **The kept connection died** (sleep, Wi-Fi off and on, minutes idle): the next check opens a new one and does not fail. (Task 5)
4. **A request ends before the first frame:** the progress callback still gets the final size. (Task 4)
5. **No memory for the thread:** everything works on the main thread as today, with one log line. (Task 4)

---

### Task 1: Timing line in the log, and the "before" build

**Files:** Create `include/core/perf.h`, `src/core/perf.c`, `tests/test_perf.c`. Modify `include/net.h`, `src/net.c`, `src/main.c`
(`session`, `present`, `on_check_step`, `ui_check`, `ui_self_launch`).

**Interfaces — produces:**

```c
typedef struct { uint64_t start_ms, last_ms; uint32_t frames, max_gap_ms; char step[48], at[48]; } fs_perf;
void fs_perf_begin(fs_perf *p, uint64_t now_ms, const char *step);
void fs_perf_step(fs_perf *p, const char *step);      /* names what runs from now on */
void fs_perf_frame(fs_perf *p, uint64_t now_ms);      /* a frame was drawn */
void fs_perf_line(fs_perf *p, uint64_t now_ms, const char *what, uint32_t requests, uint32_t connections, uint32_t connect_ms,
                  char *out, size_t n);               /* the end counts as the last gap */
typedef struct { uint32_t requests, connections, connect_ms; } fs_net_stats;   /* net.h */
void fs_net_stats_take(fs_net_stats *out);            /* returns the totals since the last call and zeroes them */
```

- [ ] **Step 1: failing tests** in `tests/test_perf.c`:
  - begin at 1000 ("start"), step "Luma3DS", frames at 1016 and 1350, step "GodMode9", frame at 1366, line at 1400 with `what` "check",
    14, 2, 1900 → exactly
    `perf check: 400 ms, 14 requests, 2 connections (1900 ms connecting), 3 frames, longest gap 334 ms at Luma3DS`;
  - begin at 0, line at 500 without frames → `0 frames, longest gap 500 ms at start`;
  - a clock that goes back (begin 1000, frame 900) gives no gap; a 100-character step name is cut, never overflows; `n` = 10 stays terminated.
- [ ] **Step 2:** `make test-perf` → fails to compile (no `core/perf.h`).
- [ ] **Step 3:** implement `perf.c`; `make test-perf` → 0 failed.
- [ ] **Step 4:** in `net_perform`, after `curl_easy_perform`: `requests++`; add `CURLINFO_NUM_CONNECTS`; when that is above 0 add
  `CURLINFO_APPCONNECT_TIME_T / 1000` to `connect_ms`.
- [ ] **Step 5:** `session` gets an `fs_perf`; `present()` calls `fs_perf_frame`; `on_check_step` calls `fs_perf_step(name)`; `ui_check`
  (what "check", steps "CTRNAND" and "kept settings" for its last two calls) and `ui_self_launch` (what "launch check") begin it and log the line.
- [ ] **Step 6:** `tools/dkp.sh make clean && tools/dkp.sh make` → builds. Commit `feat(core): log how long a check takes and its longest pause`.
- [ ] **Step 7:** copy the result to `/home/andres/repos/worktrees/firmsync-builds/FirmSync-antes.3dsx`.

### Task 2: Full speed on New 3DS

**Files:** Modify `src/main.c` (`main`), `resources/app.rsf`, `tools/check-cia-version.py`.

- [ ] **Step 1: failing check.** `check-cia-version.py` also reads the first content's extended header (content at
  `align(tmd_off + tmd)`, byte at `+0x200 + 0x200 + 0x0C`, bit 0 = L2 cache, bit 1 = 804 MHz) and reports
  `New 3DS speed: L2 cache off` / `CPU at 268 MHz`. Its `--selftest` plants the four combinations; only both bits set passes.
- [ ] **Step 2:** `tools/dkp.sh make cia` → fails with both messages.
- [ ] **Step 3:** RSF: `CpuSpeed : 804MHz`, `EnableL2Cache : true`, `ptm:sysm` in `ServiceAccessControl`. `main()` calls
  `osSetSpeedupEnable(true)` before anything else.
- [ ] **Step 4:** `tools/dkp.sh make cia` → `built ... FirmSync.cia`; `make test` → green. Commit `perf: run at 804 MHz with the L2 cache on New 3DS`.

### Task 3: SD reads in full-size blocks — dropped after step 1

Measured before the change: 33 calls for 1 MiB, the largest 64512 bytes. The premise (1024 calls) was wrong; at most 16 small reads per
MiB could be saved. No code changes.

**Files:** Modify `src/fsutil.c` (`fs_read_file_ex`, `hash_file`, the two CIA readers). Docs: `docs/FINDINGS.md`.

- [ ] **Step 1: measure.** In the scratchpad, a copy of the tree linked with `-Wl,--wrap=FSFILE_Read` that logs the number of calls and the
  largest size while hashing a 1 MiB file, run in Azahar. Expected before the change: about 1024 calls of 1024 bytes.
- [ ] **Step 2:** `static FILE *open_bulk(const char *path)`: `fopen(path, "rb")` then `setvbuf(f, NULL, _IONBF, 0)`; used by the four readers.
  Error codes and messages stay the same.
- [ ] **Step 3:** repeat the measurement → at most 20 calls, the largest 65536 bytes. If not, stop: the premise is wrong; use
  `setvbuf(f, NULL, _IOFBF, 64 * 1024)` and measure again.
- [ ] **Step 4:** `make check-writers`, `tools/dkp.sh make`, the Azahar Luma scenarios (`tools/azahar/luma-scenarios.sh`) → green. Write the
  finding (cause, both numbers). Commit `perf(fs): read the SD in full-size blocks`.

### Task 4: The worker

**Files:** Create `include/work.h`, `src/work.c`. Modify `src/log.c`, `src/fsutil.c` (guards), `src/main.c` (`main`).

**Interfaces — produces:**

```c
typedef void (*fs_work_fn)(void *arg);
void fs_work_run(fs_work_fn job, void *arg, fs_work_fn tick, void *tick_ctx); /* returns when job has ended; tick NULL = just wait */
bool fs_work_on_worker(void);
void fs_work_exit(void);                                                    /* ends and joins the thread */
```

- [ ] **Step 1:** implement. One thread, made on first use: 64 KiB stack, main priority + 1 (lower), core -2, one start and one done
  `LightEvent`. Main loop: `LightEvent_WaitTimeout(&done, what is left of 16.6 ms since the last tick began)`; zero = done, otherwise
  `tick`. So a short job costs no frame and a finished one is noticed at once. Inline when: the thread cannot be created (one log line,
  not tried again), the call is nested, or it comes from the worker.
- [ ] **Step 2:** `fs_log` holds a `LightLock` from open to close.
- [ ] **Step 3: guards.** `fs_safe_write`, `fs_nand_sync` and the CIA install return failure at once when `fs_work_on_worker()`, with the
  message "internal error: a write was asked for outside the main thread" / "error interno: se pidió escribir fuera del hilo principal".
- [ ] **Step 4: see them work.** One-off build in the scratchpad, in Azahar: `fs_safe_write` as a job → refused, no file, the message in the log;
  a job of 2 s with a counting tick → 110 to 125 ticks; a forced `threadCreate` failure → the job runs and one line is logged.
- [ ] **Step 5:** `make check-writers`, `make audit-strings`, `tools/dkp.sh make` → green. Commit `feat: run one blocking job on a worker thread`.

### Task 5: Requests on the worker, one connection per server

**Files:** Modify `src/net.c`, `include/net.h`, `src/main.c` (`on_check_net`, `on_ui_progress`, `check_wants_cancel`, `busy_redraw_due`),
`src/app.c` (`cia_head_of`, `fs_app_check_app`), `include/app.h`, `docs/FACTS.md`.

**Interfaces — consumes:** `fs_work_run`. **Produces:** the `fs_net_progress` contract in `net.h`: called on the main thread about once per
frame; false cancels (sticky, and calls go on until the request has ended); always one last call with the final numbers. The `fs_net_chunk`
contract: called on the worker; it may touch only its own context.

- [ ] **Step 1:** `net_perform` gathers its arguments in a struct and runs `curl_easy_perform` and `curl_easy_getinfo` as the job. curl's
  `XFERINFOFUNCTION` only copies `done`, `total` and `cancel` under a `LightLock`. The tick reads them and calls `progress`.
- [ ] **Step 2:** one `CURL *` for the app: created on first use, `curl_easy_reset` **after** each request (no pointer to a dead stack frame
  stays), all options set again on each one, `CURLOPT_MAXCONNECTS` 3, cleaned up in `fs_net_exit`.
- [ ] **Step 3:** in `main.c`: after a cancel the label becomes "Cancelling…" / "Cancelando…" and `on_check_net` keeps drawing.
  `busy_redraw_due`: every call for 300 ms after a move, else 33 ms.
- [ ] **Step 4:** `cia_head_of` passes a callback that keeps the largest `total` **and** calls `check_net` when a check is active.
  `fs_app_check_app` sets `check_active` around its work; its caller in `ui_udb_entry` sets the same hooks as `ui_check`.
- [ ] **Step 5: check** in Azahar, one run with the real network (an AUTORUN build, `apps.ini` with four GitHub apps, one of them CIA only
  and one from Universal-DB): the `perf check` line shows fewer connections than requests, the CIA app shows its version, and the recording
  shows the page slide during the check. A build with an empty `cacert.pem` → every request refused with curl 60 or 77.
- [ ] **Step 6: Review Focus 1-3,** driven with `tools/azahar/drive.py` where the emulator allows, else written as console steps (Task 8):
  B during the first request; closing during a request; a second check after the emulated Wi-Fi was off.
- [ ] **Step 7:** `make test`, `make check-writers`, `make audit-strings` → green. Commit
  `perf(net): requests on the worker, one connection per server`.

### Task 6: Large reads and hashes on the worker

**Files:** Modify `src/app.c` (`refresh_app_file`, `fetch_udb`, the archive hash in `fs_app_download`, `fs_app_install_app` and
`fs_app_prepare_zip`), `src/self.c` (the same hash), `src/app_ctrnand.c` (`cn_check_one`), `include/app.h`, `src/main.c` (`run_ui`, `ui_check`).

**Interfaces — consumes:** `fs_work_run`. **Produces:** in `fs_app`: `fs_work_fn busy_tick; void *busy_ctx;` (set once by `run_ui`), and

```c
/* Runs `job` on the worker and keeps the screen alive: with the check's callback while a check is active (B cancels), else with busy_tick.
 * Without either (text console) it runs inline. `job` must not touch `app`. */
void fs_app_work(fs_app *app, fs_work_fn job, void *arg);
```

- [ ] **Step 1:** jobs with their own argument struct, results copied by the caller: file hash (`fs_file_sha256`), memory hash (`fs_sha256`),
  `fs_cn_read_sd`, `fs_nand_read`, `fs_udb_parse`. The `cn_check_one` used by a sync only reads; `fs_nand_sync` still re-reads and hashes
  everything itself on the main thread.
- [ ] **Step 2:** `run_ui` draws a first frame with the label "Reading the SD and CTRNAND…" / "Leyendo la SD y la CTRNAND…" before
  `fs_app_cn_check`, which today runs before any frame.
- [ ] **Step 3: check** in Azahar: `ctrnand-scenarios.sh`, `luma-scenarios.sh`, `gm9-scenarios.sh`, `keep-scenarios.sh` → same results as on `main`.
- [ ] **Step 4:** read the diff for one thing: no job body names `app`, `session` or `ui`. Commit `perf: hash and parse on the worker during a check`.

### Task 7: Text layout cache and held D-pad

**Files:** Create `include/core/textcache.h`, `src/core/textcache.c`, `tests/test_textcache.c`. Modify `src/ui.c` (`text`, `text_width`,
`frame_begin`), `include/core/ui_layout.h`, `src/core/ui_layout.c`, `tests/test_ui_layout.c`, `src/main.c` (main loop, `busy_nav`).

**Interfaces — produces:**

```c
#define FS_TC_SLOTS 160
int  fs_tc_find(const fs_textcache *c, const char *s, float px, bool bold, float maxw); /* slot or -1 */
int  fs_tc_add(fs_textcache *c, const char *s, float px, bool bold, float maxw, int glyphs, int max_glyphs); /* slot, or -1 when full */
void fs_tc_clear(fs_textcache *c);
uint32_t fs_ui_nav_keys(uint32_t down, uint32_t repeat); /* down, plus D-pad up/down from repeat */
```

- [ ] **Step 1: failing tests.** Cache: a miss, then a hit after add; each of the four keys alone makes a different entry; two strings with
  the same hash are told apart (the test forces it through the exposed `fs_tc_hash`); slot 161 → -1; glyph budget reached → -1; clear → all
  misses; a string of 191 bytes is kept whole, a longer one is refused. Keys: up and down come from `repeat`; A, B, X, Y, L, R, START,
  SELECT, left, right and touch in `repeat` never do.
- [ ] **Step 2:** `make test-textcache test-ui_layout` → fail to compile. Implement → 0 failed.
- [ ] **Step 3:** `ui.c`: a second `C2D_TextBuf` (4096 glyphs) and per slot the parsed `C2D_Text`, `face` and width. Full → draw through the old
  path this frame and clear both at the next `frame_begin`, never mid-frame. `log_measure` does not use it.
- [ ] **Step 4:** `main.c`: the main loop and `busy_nav` pass `fs_ui_nav_keys(hidKeysDown(), hidKeysDownRepeat())`.
- [ ] **Step 5: same pixels.** The UI demo screens 0-4, EN and ES, on `main` and on the branch, software renderer: `compare -metric AE` → 0 each.
- [ ] **Step 6:** commit `perf(ui): keep laid-out text between frames; hold up/down in the Apps list`.

### Task 8: Docs, gates and PR

**Files:** `docs/TESTING.md` (new section in Spanish; § Moverse mientras trabaja step 4), `docs/ROADMAP.md`, `docs/FACTS.md`, `docs/FINDINGS.md`,
`docs/RESEARCH.md` (curl's 1000 ms wait, the block size), `AGENTS.md`.

- [ ] **Step 1:** `AGENTS.md`: a line for this decision ("2026-12-23: one worker thread for waiting work"), "4A 5A" points to it, `work.c` in the
  layout. The oldest *User decisions* detail moves to `docs/` to make room: `wc -c AGENTS.md` ≤ 32768.
- [ ] **Step 2:** console steps: install both `.3dsx`; A on each with the same `apps.ini`; send the two `perf check` lines; move while it checks;
  B at once after A; HOME and back; close during a check; sleep, wake and check again; hold down in Apps. A line for Old 3DS.
- [ ] **Step 3: gates.** `make test`, `make coverage`, `make mutation` (inside the memory cgroup), `make check-writers`,
  `make check-writers-selftest`, `make audit-strings`; `tools/dkp.sh make clean`, `make`, `make cia`; `check-writers.sh --objects build`.
- [ ] **Step 4: sabotage,** each seen red and put back: a guard of Task 4 removed (the write job then goes through); one bit of the speed
  check. TLS has no sabotage: a build that skips verification is forbidden, so its evidence is the refused empty-CA run of Task 5.
- [ ] **Step 5:** copy the build to `/home/andres/repos/worktrees/firmsync-builds/FirmSync-despues.3dsx`.
- [ ] **Step 6:** independent read-only review of the whole branch against *Console safety*; fix what it finds. Push and open the PR only with the
  user's word, or in "modo desatendido". The PR says that nothing was timed on a console yet.
