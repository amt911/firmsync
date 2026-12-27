# Fluid while it checks, and menu sounds — design (2026-12-23)

## Intent

The user, 2026-12-23:

> "me gustaria que mejoraras mucho el rendimiento de la app, que ahora mismo no va muy bien que digamos, imagino que en las
> versiones antiguas de las consolas incluso peor. Asimismo, me gustaria que tuviera algo de sonido al moverse por los menus"

Asked when it feels slow: "es al comprobar, va mal, al moverme faltan animaciones tambien". Shown the approaches below, the user
picked B ("Me vale la B"). B replaces the earlier "no threads" decision (2026-12-10, "4A 5A") for waiting work only.

## What the code does today (main at 1331d1e)

Read in the sources and in the container's libraries. **Nothing here has been timed on a console yet.**

- **Input and drawing depend on curl.** During a check the D-pad is read and the screen redrawn once at the start of each item
  (`on_check_step`, `src/main.c`) and otherwise only from curl's progress callback (`on_check_net`). `curl_easy_perform` waits in `curl_multi_poll` with a 1000 ms timeout (checked in the
  container's `libcurl.a`, 8.4.0), so while a server is slow to answer there can be a second between two callbacks. A key pressed
  and released in that gap is lost. The page slide lasts 180 ms and the selection glide 120 ms, so they are not seen.
- **Some steps have no callback at all:** the DNS lookup, the TLS handshake, hashing the installed apps, comparing the SD and
  CTRNAND files, reading the head of a `.cia` (its callback, `cia_head_progress`, only notes a size), parsing Universal-DB (2.3 MB of
  JSON), and all of `fs_app_check_app` (the check after adding an app).
- **A new connection for each request.** `net_perform` calls `curl_easy_init` / `curl_easy_cleanup` every time, so each app costs a
  TLS handshake and a parse of the 113 certificates in `romfs/cacert.pem`, although most go to `api.github.com`.
- ~~SD reads arrive in 1 KiB pieces.~~ **Wrong, measured in Azahar on 2026-12-23:** each `FILE` does get a 1024-byte buffer, but newlib
  reads the bulk of a large `fread` straight into the caller's memory. Hashing 1 MiB makes 33 reads (the largest 64512 bytes), not 1024.
- **New 3DS runs at Old 3DS speed.** `resources/app.rsf` asks for 268 MHz without the L2 cache, and nothing calls
  `osSetSpeedupEnable`.
- **Text is laid out again every frame:** each string is measured and parsed at least twice per frame, more when it does not fit.
- **The Apps list has no key repeat:** one press moves one row.

## Approaches

- **A. No thread.** Drive curl with short waits and redraw between them. Still stops at each handshake and each large hash.
- **B. One worker thread for waiting work (chosen by the user).** Network requests and large hashes run on it; the main thread only
  draws and reads input. Fluid during the whole check, also on Old 3DS. Cost: a small amount of delicate code (cancel, HOME, exit).
- **C. Every operation on a thread, installs included.** Rejected: the app state and the NAND writes would be shared by two threads.

## Goals

1. **Fluid while busy.** During a check, the launch check and the transfer of a download, input is read every frame and every
   existing animation plays: page slide, selection glide, smooth scroll, pressed state, spinner, progress bar, pills.
   Target (agent's call): no gap between frames over 100 ms on either console.
   **Outside the target:** writing files. After a transfer, FirmSync saves and unpacks the archive through the safe write, and a check
   may end by saving `state.json` or kept settings. Those writes stay on the main thread, so the screen can still stop briefly there.
2. **A shorter check.** One connection per server, reused by all its requests.
3. **Full speed on New 3DS:** 804 MHz and L2 cache, for the `.3dsx` and the CIA.
4. **Holding up or down** moves through the Apps list, idle or busy.
5. **Menu sounds** for moving, accepting, going back and errors, with a switch to turn them off.
6. **Numbers in `log.txt`** so the user can compare before and after on their own console.

**Non-goals:** new animations with the app idle; starting anything while busy; the log viewer or the language switch while busy;
music; a sound when an operation ends well; faster installs as such (they gain only from the shared parts).

**Would make this a failure:** a NAND or safe-write rule weakened; a cancel or HOME press that hangs the app; sounds that annoy.

## Design

### 1. The worker (`src/work.c`)

One function, synchronous for its caller:

`fs_work_run(job, arg, tick, tick_ctx)` runs `job(arg)` on the worker and, until it ends, calls `tick(tick_ctx)` on the main thread once
per frame. It returns only when the job has finished.

- **Ownership.** While it runs, `arg` belongs to the job. The job never touches `fs_app`, `session` or the UI. The caller copies
  results into the app state after the return, on the main thread. So the app state stays single-threaded.
- **Never on the worker:** `fs_safe_write`, `fs_nand_sync`, AM installs and everything they call, hashing included. They stay on the
  main thread exactly as they are. The worker may read CTRNAND and may append a download to `3ds/firmsync/tmp/` through the
  existing writer in `src/fsutil.c`, which is what the download callbacks already do.
- **Priority** just below the main thread's, on the same core. The main thread sleeps until the next frame, and the worker
  gets that time.
- **No thread available:** the job runs on the main thread, as today, with one log line.
- **One job at a time.** A nested call runs inline.
- **`fs_log`** takes a lock, because both threads may log.

### 2. What uses it

- **`net_perform`:** all requests. The caller's progress callback runs from the tick, on the main thread every frame, not when curl
  decides. Received and total bytes pass between threads under a lock. When the job ends, the callback always gets one last call with
  the final numbers: `on_ui_progress` waits for `done >= total`, and `cia_head_of` needs the total size even if the request ended
  before the first frame.
- **The `.cia` head request** keeps its own callback for the size and also gets the check's one, so it draws and B cancels it.
- **Reading and hashing during the check.** Only the inner steps are jobs: read a file and hash it (inside `refresh_app_file`),
  `fs_cn_read_sd` and `fs_nand_read` (inside `cn_check_one`). The functions around them read and write the app state, so they stay on
  the main thread and copy the result in afterwards.
- **The callers in the check ask for the worker, the shared helpers never do.** `fs_sha256`, `fs_file_sha256` and `fs_read_file` are
  also used by installs and safe writes; a hook inside them would move those to the worker.
- **The SHA-256 of a downloaded archive** (already in memory), before anything is written.
- **Parsing Universal-DB.**
- **`fs_app_check_app`** gets the same callbacks as the A check; today it has none.
- Any other step of the check that takes over 50 ms on the console, and only turns inputs into outputs, goes the same way.

**Cancel, HOME and closing**
- **B** marks the job as cancelled and the label changes to "Cancelling…" / "Cancelando…". Menus stay alive until curl returns. The
  worker is never killed. The same operations as today can be cancelled with B, no more.
- **HOME and sleep** work as today: `aptMainLoop` runs on the main thread in the tick. A transfer the console drops while suspended is
  a normal network error.
- **Closing the app** cancels, waits for the worker, then exits. A DNS lookup or a handshake in progress has to finish first.

**Redraw rate while busy:** every frame for 300 ms after a move, otherwise every 33 ms, so drawing leaves the processor to the worker
on Old 3DS. Input is read every frame in both cases.

### 3. Network

One curl handle for the app's lifetime, cleared with `curl_easy_reset` between requests: this keeps open connections and TLS sessions
and drops every option. Each request then sets all its options again, `SSL_VERIFYPEER` and `SSL_VERIFYHOST` included. At most 3 idle
connections. One API query per component per user action, as now.

### 4. SD, processor, text, list

- **SD:** no change. Reads already reach the system in large blocks (see *What the code does today*); dropped after measuring.
- **Processor:** `osSetSpeedupEnable(true)` at start; `CpuSpeed: 804MHz` and `EnableL2Cache: true` in the RSF, with `ptm:sysm` in its
  service list. No effect on Old 3DS.
- **Text:** the result of laying out a string (font, cut, glyphs) is kept and reused while string, size, weight and width are the same.
  The pixels must not change.
- **Apps list:** D-pad up/down repeats while held, with the repeat times the Universal-DB list already uses. No other key repeats.

### 5. Sounds

| Cue | When | Character |
| --- | --- | --- |
| Move | the page or the selected row changes | very short, soft tick |
| Accept | a button, chip or "Yes" is accepted | two rising notes |
| Back | B, "No", "Later", cancel | two falling notes |
| Error | an operation ends with an error message | low, double, not harsh |

- Nothing sounds at the end of a list, on a disabled button or for an ignored key. While a key is held, moves do not pile up.
- **Made by a script** in `tools/` from plain waveforms: no Nintendo sounds, no third-party samples. Built into the program, not opened
  as files (`check-writers` forbids that outside `src/fsutil.c`). The script also writes `.wav` previews to hear on a PC.
- **Output** through NDSP, which needs `sdmc:/3ds/dspfirm.cdc` (Luma: Rosalina, Miscellaneous options, Dump DSP firmware). Without it
  the app is silent, with one log line; README explains the step. `dsp::DSP` goes in the RSF service list.
- **Switch:** `[general] sound = true | false` in `config.ini`, on by default, and a touch chip in the bottom bar:

```text
 before:  SELECT: log      [ EN | ES ]             START: exit
 after:   SELECT: log      [ EN | ES ] [ ♪ ]       START: exit      green = on, grey = off
```

  It saves like the Universal-DB switch does (parsed first, then the safe write) and, like the language, does not react while busy.
  Known cost: a FirmSync older than this one refuses a `config.ini` with the `sound` key ("unknown key"), as with earlier new keys.
- Which event gives which cue is a pure function in `src/core/`, host-tested.

### 6. Numbers in the log

One line per launch check and per A check: total time, requests, connections opened, time spent connecting, frames drawn, longest gap
between frames and the step where it happened. No personal data, no URLs.

This is the first commit, on its own, so a build of it gives the "before" numbers and the finished branch gives the "after" ones.

## Verification

- **Single-thread rule, seen failing:** a debug check stops the program if a safe write, a NAND write or an AM install starts on the
  worker; it is sabotaged once.
- **Host tests** (TDD, `src/core/`): cue choice, key repeat, `sound` key, the timing summary, the text cache's bookkeeping.
- **Emulator:** screens unchanged pixel by pixel at rest, navigation during a check, cancel, exit during a request, the fallback without a
  thread, no `dspfirm.cdc`. It says nothing about real speed, Wi-Fi or how the sound comes out.
- **Console (the user):** both builds, the two log lines compared, moving during a check, B, HOME and closing during a check, sounds on and
  off. An Old 3DS too, if one is at hand; otherwise its result stays unknown and is reported so.
- **Safety:** `check-writers` unchanged and green; the sabotage list of `docs/agents/pr-verification.md` for whatever is touched in
  `src/fsutil.c` and `src/net.c`.

## Delivery

Two PRs, each from `main`: **performance** (sections 1-4 and 6) and then **sounds** (section 5). Merging and releases are the user's.
`AGENTS.md` records the decision; it is 3 bytes under its 32 KiB budget, so an old entry moves to `docs/` in the same change.

## Left to the builder

File and function names, the worker's stack size, how the text cache evicts, the exact notes and volume, the "♪" drawing and its place to
within a few pixels, the wording of labels and log lines.
