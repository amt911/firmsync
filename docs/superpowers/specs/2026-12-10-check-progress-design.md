# A check that does not look frozen — design

Date: 2026-12-10. Roadmap item 5 (user, 2026-12-10: "al final de todo eso"). Approach chosen by the user ("5A") among two
the agent laid out.

## Intent

Today, pressing A (check for updates) draws a "Checking…" screen once (`ui_check` in `src/main.c`). The screen then stays
still until every release has been queried, which with a long `apps.ini` can take a while. The app looks frozen. The user
wants to see that it is working, and to be able to stop it.

## Goals

- **The screen says what is being checked, and how far along it is:** "Comprobando Luma3DS (1/14)…", with a bar at
  `done / total`.
  - The steps, in order: Luma3DS, GodMode9, each enabled app in `apps.ini`, and FirmSync itself.
  - Disabled items are not counted.
- **Something moves while a request is slow:**
  - The indicator is drawn from the time (`osGetTime`), so every redraw shows the right phase.
  - The release queries pass a network progress callback, which today is NULL (`fetch_releases`, `src/app.c`), so the
    screen redraws during a request.
  - libcurl calls that callback often while data moves, and about once a second while it waits
    (`CURLOPT_XFERINFOFUNCTION`). The screen therefore updates at least about once a second.
- **B cancels:**
  - The check stops before the next step. A request in flight is aborted: its progress callback returns false, as
    downloads already do.
  - Steps already done keep their results. The rest show as not checked: no error and no "update available".
  - The message reads "Check cancelled: 5 of 14 checked." (EN and ES).
  - HOME and power behave as they do today: `aptMainLoop()` false also cancels.
- **The pure part is host-tested in `src/core/`:**
  - counting the steps;
  - the step label;
  - the cancel summary;
  - what a cancelled item shows.

  Only the hook and the drawing live on the 3DS side.

## Constraints

- **No threads.** Everything runs on the main thread, as today. That is approach A's point: nothing else touches `fs_app`
  while a check runs.
- **The same requests as today.**
  - The number of queries per press does not change ("one GitHub API query per component per user action").
  - The rate-limit handling is unchanged.
- **A check writes nothing new.**
  - The `cia_heads` cache is still saved once at the end, after a cancel too, for the heads already read.
  - Nothing else is written.

## Approaches (the user chose A)

- **A — progress and cancel on the main thread (chosen).** Small and safe. While a request waits on DNS or TLS, the
  animation may tick only about once a second.
- **B — the check in a background thread.** The UI would stay fully usable and results would appear as they come in, but
  two threads would share `fs_app` and the network state, which needs locking throughout. Rejected: bigger and riskier for
  the same visible gain.

## Non-goals

- Using the UI during the check.
- Smooth 60 fps animation while a request waits.
- Changing what a check does or how many requests it makes.

## Left to the builder

- The look of the indicator and of the bar, within the "A · Noche" style and the existing busy screen.
- Whether the per-step label also shows the source ("GitHub", "Universal-DB").
