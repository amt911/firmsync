# FINDINGS — FirmSync

This is the repo's **non-obvious gotchas log**. `AGENTS.md` § *Start here* makes it mandatory
reading before debugging or touching the build, and mandatory writing whenever you discover
something that cost you time and **is not deducible from the code**.

## What goes here

An entry earns its place only if **all** of these hold:

- It cost real time to discover (a wrong path taken, a silent failure, a misleading error).
- It is **not** deducible by reading the code or the tests — a reader of the source would not
  infer it.
- It will bite again: it's a property of the stack, the environment or the tooling, not a
  one-off typo you already fixed.

Not here: how the architecture works (that's `AGENTS.md`), what the product does (that's the spec),
verified answers about Luma/GM9/libctru (that's `docs/RESEARCH.md`), or a bug you fixed in the same
change (that's the commit + its regression test).

## Format

One `###` entry per finding, newest first. Keep each to a few lines — a long entry means it
belongs in `AGENTS.md` instead.

```markdown
### Short symptom, as you'd search for it

**Symptom.** What you actually saw — the error string, the wrong output, the hang.
**Cause.** The real mechanism, once known.
**Fix / workaround.** The command, flag or code change that resolves it.
**Why it isn't obvious.** Why the code doesn't tell you this.

Found: YYYY-MM-DD · area: build | tests | ci | console | emulator
```

---

## Findings

### universalmutator: `--cmd` with `MUTANT` crashes; unpruned mutants inflate the score

**Symptom.** `mutate f.c c --cmd "gcc -c MUTANT ..."` dies with `TypeError: remove: path should be
string, bytes or os.PathLike, not NoneType`. Without `--cmd`, every mutant is "valid", and the ones
that do not compile then count as **killed** (a toy file scored 0.92 instead of 0.87).
**Cause.** universalmutator 1.14.1 `genmutants.py:cmdHandler` calls `os.remove(backupName)` with
`backupName = None` when the command contains `MUTANT`. A test command that fails to build exits
non-zero, which `analyze_mutants` reads as a kill. A timeout is also counted as a kill.
**Fix / workaround.** `tools/mutation.sh` passes a `--cmd` **without** `MUTANT` (the tool then copies
each mutant into place and compiles the real file), and scores `(killed - timeouts) / valid`.
**Why it isn't obvious.** The crash looks like a path bug in the caller; the inflated score looks
like a good score.

Found: 2026-12-09 · area: tests

### universalmutator: `{-1` in C opens a Haskell comment and hides the rest of the file

**Symptom.** `tools/mutation.sh` with `MUTATION_BASE`: "no valid mutant was analysed" for lines that clearly have mutants. A run over the whole file
gives a score without saying that it stopped halfway.
**Cause.** `mutator.py` takes `{-` as the start of a block comment in every language and skips all lines up to a `-}`.
**Fix / workaround.** Write `{ -1, ...}` with a space in `src/core/`.

Found: 2026-12-30 · area: tests

### gcovr `--fail-under-*` gates the total of the filter, not each file

**Symptom.** A filter over `firm|paths|gm9_policy` passed the 90 % branch gate while
`gm9_policy.c` alone was at 78 %.
**Cause.** gcovr compares the TOTAL row with the threshold. Also, ASan/UBSan instrumentation adds
branches that gcov counts.
**Fix / workaround.** `make coverage` builds without sanitizers at `-O0` and runs one gcovr call
per critical file.
**Why it isn't obvious.** The per-file table is printed right above the passing total.

Found: 2026-12-09 · area: tests

### UBSan only prints by default: a test with undefined behaviour still passes

**Symptom.** `make test` printed `lib/sha256/sha256.c:49:19: runtime error: left shift of 128 by 24
places cannot be represented in type 'int'` and then `0 failed`, exit 0.
**Cause.** `-fsanitize=undefined` recovers and continues unless told otherwise; and B-Con's SHA-256
shifts a promoted `unsigned char` (an `int`) into the sign bit.
**Fix / workaround.** Host flags carry `-fno-sanitize-recover=all` (UB aborts the test). B-Con was
dropped; `src/core/hash.c` is an own FIPS 180-4 implementation on `uint32_t`.
**Why it isn't obvious.** The digests were right and the suite was green.

Found: 2026-12-09 · area: tests

### devkitpro.org answers 403 to curl and to agent web fetches

**Symptom.** `curl https://devkitpro.org/wiki/...`, `https://pkg.devkitpro.org/...` and
`https://apt.devkitpro.org/...` all return `HTTP/2 403`; agent fetch tools get the same.
**Cause.** The site blocks automated clients (it serves browsers).
**Fix / workaround.** Verify devkitPro facts from the official Dockerfiles in
`github.com/devkitPro/docker` and from the pinned image itself (`dkp-pacman -Q`, `-Sg`,
`/opt/devkitpro/pacman/etc/pacman.conf`). What can't be verified that way is written as "see the
official guide", without a command.
**Why it isn't obvious.** The URLs are right; the 403 looks like a wrong path.

Found: 2026-12-09 · area: env

### `make cia` built makerom for ARM (`cannot find -lmbedtls`)

**Symptom.** The first `make cia` failed inside `tools/setup-cia-tools.sh` with
`arm-none-eabi/bin/ld: cannot find -lmbedtls` while building makerom.
**Cause.** devkitARM's `3ds_rules` export `CC`, `CFLAGS`, `LDFLAGS`… for the ARM target, and a
script called from make inherits them, so makerom's own makefile picked the cross compiler.
**Fix / workaround.** The script builds makerom under `env -i PATH=... HOME=...`.
**Why it isn't obvious.** Run by hand the script works; it only breaks when make calls it.

Found: 2026-12-09 · area: build

### Prebuilt makerom v0.19.0 doesn't run in the devkitARM container

**Symptom.** `tools/bin/makerom: ... version 'GLIBC_2.38' not found`.
**Cause.** The release's `ubuntu_x86_64` binary was linked against glibc 2.38; the pinned
`devkitpro/devkitarm` image is Debian 12 (glibc 2.36).
**Fix / workaround.** `tools/setup-cia-tools.sh` builds makerom from the `makerom-v0.19.0` source
tarball (pinned SHA-256); it takes ~2 s. bannertool's prebuilt 1.2.0 runs fine.
**Why it isn't obvious.** The asset is just labelled `ubuntu_x86_64`; nothing says which glibc it needs.

Found: 2026-12-09 · area: build

### A `systemd-run` scope does not cap a rootless podman container

**Symptom.** `systemd-run --user --scope -p MemoryMax=1G -- podman run ...` reports the scope, but
the container's process sits in `.../user.slice/libpod-<id>.scope`, outside it.
**Cause.** Rootless podman (systemd cgroup manager) creates its own scope per container.
**Fix / workaround.** `tools/dkp.sh` passes `--memory` to podman; inside the container
`/sys/fs/cgroup/memory.max` then reads the limit (checked: `--memory=1g` → `1073741824`).
**Why it isn't obvious.** The wrapper succeeds and prints nothing wrong.

Found: 2026-12-09 · area: env

## Translated printf formats: a macro, not a function

`FS_TR(lang, "…%s…", "…%s…")` is a macro (`(lang) == FS_LANG_ES ? es : en`) on purpose: gcc's
`format` checking follows both literals of a conditional expression, so a wrong argument in either
language is still a `-Werror` build failure. An inline function returning `const char *` hides the
literals and the check silently stops. *(verified with gcc 16 `-Wall -Wextra -Werror`, 2026-12-09: `printf(tr(l, "%d", "%d"), "x")` through an inline function compiles clean; through the macro it fails once per language)*

## Re-downloading fills `tmp/` with `.bak` files

`tmp/` goes through the safe-write function like every other write, so downloading the same release
twice keeps one `<file>.bak` per file there (33 for Luma + GodMode9). Harmless; the install step
(milestone 5) is the place to clear `tmp/` once its files are in place.

## Mutation runs used to read the working tree mid-run

`tools/mutation.sh` copies the repository once per chunk, and chunks start whenever a job slot frees
up — minutes into the run. It used to copy the live working tree each time, so an edit made during a
run silently mixed two versions of the code into one score. It now snapshots the tracked files once
at the start. Untracked files are still not in the snapshot: commit (or `git add`) a new file before
a run, or its tests fail in the copies ("the unmutated tests for … fail").

### `C2D_FontLoadSystem()` fails in Azahar; the default font works

**Symptom.** `fs_ui_init` returned NULL under Azahar (the app fell back to the text console).
**Cause.** `C2D_FontLoadSystem(CFG_REGION_USA)` needs the console's shared-font archive, which an
emulator without dumped system files does not have; `C2D_TextFontParse(..., NULL, ...)` (the default
font) renders fine there and on hardware.
**Fix / workaround.** `src/ui.c` keeps `font = NULL` (system font, Latin set with all Spanish accents).
**Why it isn't obvious.** Both calls are documented as "the system font".

Found: 2026-12-09 · area: ui

### tex3ds `.t3s` files take no comments; `C2D_Color32` is not a constant

**Symptom.** A `#` comment line in `gfx/icon.t3s` -> `Magick: UnableToOpenBlob '/src/gfx/#'` (it is read
as an image path). Separately, `static const` tables initialised with `C2D_Color32(...)` failed with
"initializer element is not constant"-style errors / `-Werror=missing-field-initializers`.
**Fix / workaround.** Document the t3s in the Makefile header instead; `src/ui.c` builds colours with its
own constant `COL(r,g,b)` macro (same bit layout). Also: `-lcitro2d -lcitro3d` must precede `-lctru` in `LIBS`.
**Why it isn't obvious.** `C2D_Color32` is `static inline`, and the t3s format has no comment syntax.

Found: 2026-12-09 · area: ui

### Confirm dialogs must ignore input that predates them

**Symptom (review).** A held A, or a touch already down, when `fs_ui_confirm` opened could accept the
write at once; the Yes/No buttons also overlapped the Y/L action buttons.
**Fix.** `fs_ui_confirm_step` (src/core/ui_layout.c, host-tested): armed only after 30 frames with all
keys released once; touch acts on release if it began inside Yes; the guard restarts after HOME/sleep
(`aptHook`). Circle-pad tilt is excluded from "all keys released" so a drifting stick cannot block it.
**Why it isn't obvious.** `hidKeysDown()` alone looks safe, but KEY_TOUCH and held keys carry over.

Found: 2026-12-09 · area: ui

### "All keys released" must ignore sticks, C-stick and ZL/ZR

**Symptom (review).** `hidKeysHeld()` reports analog-stick tilt as key bits (`KEY_CPAD_*`, and on the
New 3DS `KEY_CSTICK_*`, `KEY_ZL`, `KEY_ZR`). A drifting stick would keep the confirm dialog's guard from
ever arming.
**Fix.** `fs_ui_confirm` masks those bits (`CONFIRM_IGNORED_KEYS` in `src/ui.c`); none can confirm.
Related: `fs_ui_sanitize` now validates UTF-8 continuation bytes, so a lead byte can no longer smuggle a
control character (e.g. `"\xC3\n"`) past the "control characters become spaces" rule.

Found: 2026-12-09 · area: ui

### Long status messages end up tiny on the bottom line

**Symptom.** After a download the bottom message ("GodMode9 v2.2.3: 28 files downloaded and verified in
sdmc:/3ds/firmsync/tmp/gm9-v2.2.3") was drawn at the 60 % shrink floor and still ellipsized (Azahar capture).
**Cause.** `fs_app_download` put the full tmp path in `app->message`; the UI's one message line is 296 px.
**Fix.** The on-screen message is now "<name> <tag>: N files downloaded and verified."; the full `tmp/`
path goes only to the log line. Rule of thumb: messages for the bottom line stay under ~50 characters.
**Why it isn't obvious.** The text-console version had room for it.

Found: 2026-12-09 · area: ui

### Input pressed during a blocking call replays afterwards

**Symptom (review).** A check or download blocks the loop; keys pressed meanwhile appear as fresh "down"
on the next `hidScanInput`, so a mashed A started a second check and START could exit right after a download.
**Fix.** `run_ui` scans once after every blocking call (check, download, language save, log) and drops it.

Found: 2026-12-09 · area: ui

## Apps from apps.ini (feat/apps)

- GCC `-Werror=restrict` rejects `snprintf(rt->x, ..., "%s", rt->latest.tag)` inside a function that also takes `app`; copy the source to a local buffer first.
- Anemone3DS releases carry no GitHub SHA-256 digest: the install confirmation says so and the download is checked by size and TLS only. FBI and similar apps may ship no `.3dsx` asset; the check then reports it as an error row.
- `-DFIRMSYNC_START_PAGE=1` opens the Apps page for emulator screenshots; the "→" between versions renders as a dash in Azahar's default font.
- `-DFIRMSYNC_AUTORUN` installs the first offered app WITHOUT the confirmation dialog (the emulator cannot press buttons). Never ship an autorun build; CI builds without it. `-DFIRMSYNC_AUTORUN_CONFIRM` stops at the dialog for screenshots.
- A state.json that cannot be read, parsed or fits no schema sets `state_ok` false: it is never rewritten (it may hold the Luma and GodMode9 records). An install then still writes the .3dsx but reports that it could not be recorded, and the app shows "Version unknown".
- Only a 429, or a 403 with `X-RateLimit-Remaining: 0` or `Retry-After`, stops the check as rate limited; any other 403 is an error for that app only.

## Apps from other sources (feat/app-sources)

- Universal-DB's `updated` carries milliseconds in some entries (`2026-11-08T13:42:24.847Z`): a 24-byte field rejected NetPass until the tests ran on the real data; the limit is `FS_UPDATED_MAX` (32).
- GitLab release links carry no size and no digest, and Codeberg none either: only GitHub can be checked by SHA-256; the others by `Content-Length` (curl's `MAXFILESIZE_LARGE` refuses an over-cap download before the transfer) and TLS. The confirmation says which.
- Universal-DB has 7 entries with `version: null` and 6 without `updated`: the tag becomes "?" and the status falls back to the tag logic when there is no date. FBI is `fbi-nh` there, not `fbi`.
- Codeberg's rate limit uses the IETF draft header (`ratelimit: "baseline";r=1999;t=600`), GitLab's `ratelimit-remaining` / `ratelimit-reset` (an epoch), GitHub's `x-ratelimit-*`; a limit only stops the apps of that site.
- The data file is downloaded once per check (raw cap 6 MiB) and parsed once per check (`fs_udb_parse`; cJSON, about 3 MB on a 32-bit build); the tree is shared by every Universal-DB app and freed at the end of the check.

## CI: pkg.devkitpro.org may refuse the runner

- On 2026-12-09 `dkp-pacman -Sy` in the CI container got `403` from `pkg.devkitpro.org` for both
  databases on several retries, while the same request from a workstation answered 200 (plain `curl`
  without a pacman User-Agent also gets 403 there). An hour later it answered again, then refused
  again: it is intermittent. `tools/dkp-setup.sh` now tries three times, 30 s apart, and CI keeps the
  pinned libctru package in `actions/cache` (`.dkp-pkg-cache`, key `libctru-<version>-<sha256>` read
  from the script), which the script uses when `DKP_PKG_CACHE` is set, after the same SHA-256 check.
- A cache entry is only saved by a successful run, so the first run after a pin change still needs
  the server; a twice-weekly scheduled run keeps the entry from being evicted (7 days unused).
- A cached copy that fails the check is dropped and downloaded again. An entry that was hit is never
  re-saved, so delete a bad one with `gh cache delete` to let the next good run store a clean copy.

## CIA installs (feat/app-cia)

- A New-3DS-only rule cannot be built reliably: the TMD has no such flag, so the check was dropped (design § 2).
- All four real homebrew CIAs checked (Checkpoint, CtrAlarmo, two more) are unencrypted, padded to 16 bytes, file length equal to header-computed total, and every content matches its TMD SHA-256. Encrypted contents are still refused.
- Azahar's AM reinstalls the same version without complaint, so the second-confirmation path is exercised with `-DFIRMSYNC_FAKE_AM_REFUSAL` (first Start returns `0xC8E083FC`; the retry after the second question is a real delete and install). That flag is for emulator captures only.
- A press-key helper (python-xlib XTest) is enough to answer a confirmation in Azahar under xvfb.
- GCC `-Werror=restrict` again: copy `rt->latest.tag` to a local before writing `rt->installed_tag`.
- TMD and ticket signatures are not verified by FirmSync. It relies on its own check of each content's SHA-256 against the TMD (and of the head against what was validated, on the very bytes streamed to AM) plus Luma's signature patch for AM. A forged but self-consistent CIA from a source you trust is therefore installed, as FBI and Universal-Updater would.
- If anything fails after `AM_DeleteTitle` succeeded in a reinstall, the old copy is gone: FirmSync keeps the validated CIA in tmp, says in the message that the old copy was removed and the install failed, and pressing X again installs from the kept file without downloading (only while the latest release is still the same tag).
- Test-only flags never make a shippable file: `make cia` refuses `FIRMSYNC_AUTORUN`, `FIRMSYNC_FAKE_AM_REFUSAL` and `FIRMSYNC_TEST_QUERY` in `CFLAGS_EXTRA`, such builds draw "TEST BUILD" on the top screen, and CI fails when `CFLAGS_EXTRA` is set in the workflow env.
- `tools/check-writers.sh` must not use `grep -v MEDIATYPE_SD` for the media rule: it excuses a whole line, so `AM_DeleteTitle(x ? MEDIATYPE_NAND : MEDIATYPE_SD, id)` passed. The rule now takes tokens apart and demands `AM_...(MEDIATYPE_SD,` literally.
- Two `apps.ini` sections on one repo are an error when one installs a CIA (the CIA record is keyed by repo); `format = cia` with `asset` or `path`, or `format = 3dsx` with `cia_asset`, is an error too.

## Per-app extras (feat/app-extras)

- The extras plan is rebuilt after the app's install (from what is on the SD then), not reused from the confirmation: the confirmation only shows counts. A file that appears between plan and write during an update is left alone (the write is refused), a changed source file is refused by its planned SHA-256.
- The refusal text has two forms on purpose: a one-line version for the dialog (a long sentence is shrunk to unreadable) and a detailed one in `log.txt`.
- The confirmation dialog now holds seven lines (`.3dsx` + CIA + extras); the layout has room for eight at 11 pt.
- Declining the CIA reinstall question after a `both` install leaves the `.3dsx` installed without its extras; they are copied when an install completes.
- `fs_safe_write` makes `<file>.tmp`, `.bak` and `.bak.old` next to the destination, so an extra whose name is one of those (or `.new`) beside another extra is refused as a collision, and a relative path longer than 241 characters is refused (237 for a conflict, whose target is `<file>.new` and needs `.new.bak.old`). The work files of a `.new` target are `x.new.tmp/.bak/.bak.old`: an extra with such a name next to `x` is refused as well, whether or not it would itself be skipped.
- Memory per extra: the apply reads the extra whole (at most 4 MiB, the per-file cap) and `fs_safe_write` reads the temporary file back whole to compare it (another 4 MiB, freed before the backup step), so the peak is **about 8 MiB plus a 64 KiB hash buffer**; the whole folder (16 MiB) is never in memory at once, files are done one by one. `fs_safe_write` used to read the old destination whole (up to 64 MiB) just to log its hash; it now hashes it in 64 KiB chunks, so an old file of any size costs no memory. Before this the per-file cap did not exist and one 16 MiB extra meant a 32 MiB peak.
- FAT quirks the name rules answer: non-ASCII letters are folded by FAT in ways the core cannot predict (two names, one file), `NINTEN~1` can be the short alias of another file, and a leading space is dropped. A name that cannot be what it says is refused rather than guessed.
- The listing uses `lstat`; a folder deeper than 8 refuses the plan even when empty (the message names the folder), and an entry that is not a regular file or a folder refuses it too. Nothing is silently dropped.
- `fs_extras_apply` re-reads each destination (and the `.new` target) right before the write and compares it with what the plan saw; a change stops the run with the file named. `extras_fresh` is no longer read by the apply: the install passes `fresh` as a parameter, and the struct field only carries it to the CIA reinstall question and is cleared when that ends or is declined.

## Universal-DB browser (feat/udb-browser)

- `FS_APPS_MAX` 16 to 64 grows every struct that holds the apps: `fs_config_t` 66080 bytes, `fs_state_t` 171112 (its `apps` records), `fs_ui_model` 9.3 KiB (`FS_UI_MAX_APPS` 64), `fs_ui_view` 4.9 KiB, the search result 16 KiB. Anything that was a local is now too big for the 3DS stack: the parse-before-write copies in `src/app.c` and `src/core/appslist.c` are `malloc`ed, the UI `session` and the search results are `static`, and the runtime-state shuffle on a remove is on the heap. A test that builds a text with one entry more than the limit needs a buffer sized for it (`tests/test_state.c` overflowed a 4 KiB one under ASan).
- The browser's three edits (config switch, apps.ini add and remove) are explicit user actions and are written even under `dry_run`; the install they lead to honours it. Each is a pure rewrite in `src/core` (other bytes kept, comments and line endings included) whose result must parse before `fs_safe_write` sees it, so a file the parser would reject is never saved.
- An added app gets no `format` line: the default `both` copes with a release that has one format. An entry with more than one `.3dsx` or `.cia` is flagged on the entry screen, because the default patterns would refuse it and the user has to name `asset` / `cia_asset` by hand.
- `-DFIRMSYNC_TEST_QUERY="text"` (emulator tests only; escape the quotes: `CFLAGS_EXTRA='-DFIRMSYNC_TEST_QUERY=\"anemone\"'`) answers the keyboard with that text, because swkbd cannot be driven under xvfb. `make cia` refuses it like the other test flags and a build with it draws "TEST BUILD".
- An Azahar mouse click on the bottom screen (python-xlib XTest, root coordinates: the 320x240 bottom screen sits at x 480, y 472 in a 1280x900 Xvfb) taps the touch chip; keys use the Qt codes of `qt-config.ini` (Y = x, B = s, A = a, X = z, L = q).
- `dry_run` does not stop the `config.ini` / `apps.ini` edits of the browser: they are explicit user actions (same precedent as the language switch); only the install they lead to is simulated.
- Universal-DB search ignores case for ASCII letters only (`lower()` on bytes); a non-ASCII letter must match exactly. The query is cut at 63 bytes on a character boundary.
- Self-update (4g): Azahar starts a `.3dsx` with `argc == 0` and no Homebrew Launcher service list (`envIsHomebrew()` is false), exactly like a CIA started from HOME. A real build therefore takes a CIA run only on positive proof (`APT_GetProgramID` equal to FirmSync's own title ID); otherwise an `argv[0]` ending in `.3dsx` makes it a `.3dsx` run, and with neither self-update is off with the reason shown (never AM self-install on a fallback). The `FIRMSYNC_FAKE_SELF_RELEASE` test build supplies `sdmc:/3ds/FirmSync.3dsx` itself. Azahar's AM reinstalls the same CIA version without refusing, so the "already installed" path needs `-DFIRMSYNC_FAKE_AM_REFUSAL` as well.
- `VERSION` comes from `git describe` in `tools/dkp.sh`, so a development build's version is a hash or `X.Y.Z-N-gHASH`: neither parses as a plain release version, which is what makes it a development build. A release build passes the bare tag.
- The self-update asks `GET /releases/latest`; GitHub answers 404 when nothing is published (`amt911/firmsync` today), which is "no release", not an error.
- Self-update, replacing the running `.3dsx` (4g review): romfs keeps the running `.3dsx` open, so `src/self.c` calls `romfsExit()` right before the safe write over argv[0] and `romfsInit()` right after it (success or the `.bak` restore); the download is finished first because TLS reads `cacert.pem` from romfs. If the re-init fails the message says to restart FirmSync. **Replacing the file that romfs has open is not proven on hardware yet**: Azahar does not hold the file, so only a console run (docs/TESTING.md, step 4) settles it.
- A GitHub asset address answers with a redirect to another https host (`objects.githubusercontent.com`), and the redirect target is not checked: after the first hop the bytes are bound only by the listed size (the download is cut at it) and GitHub's SHA-256. That is why a release without a digest is never offered, and why the first hop (`https://github.com/<repo>/releases/download/<tag>/<asset>`, one tag segment, no `..`, `%`, `?`, `#`, `\`) is checked strictly.
- A newer release is published first and CI attaches `FirmSync.3dsx` / `FirmSync.cia` a few minutes later: the check says "being published, try again in a few minutes" (neutral), not a refusal. The Makefile strips one leading `v`/`V` from `VERSION` like CI does (a local build at an exact tag is a release build); a tag part above 65535 is not a version, so such a tag is refused (`why = tag`) and a build with it is a development build.
- Emulator harness (milestone 5, `tools/azahar/`): Flatpak ignores `--env=XDG_CONFIG_HOME`/`XDG_DATA_HOME`; Azahar's config and data follow `$HOME/.var/app/org.azahar_emu.Azahar`, so the harness runs `flatpak` with a throwaway `HOME` (and `FLATPAK_USER_DIR` pointing at the real installation). The user's own config is never touched. Renderer, same scenario (check for updates on the fixture build, 1280x960 Xvfb, Mesa llvmpipe): **software 15 % speed, 9 FPS (frame 108 ms); OpenGL 100 % speed, 60 FPS (frame 4.6 ms)**, read from the status bar of the captures. OpenGL works under Xvfb, so it is the default; the whole fixture scenario (boot, check, download, confirmation, install) then takes 15-20 s instead of minutes. A click made less than ~3 s after the first frame is lost, and a click can also be dropped under load: `drive.py` waits for the frame plus 3 s and `clickuntil` repeats a click until the log line shows (never use it for a confirmation's Yes). Keyboard events were not needed: touch clicks on the bottom screen are enough.
- A `fs_component_state_t` is 36 KB (128 files of 288 bytes): building one on the 3DS stack hangs the program with no message (found by the first emulator run of the Luma install, after the third file was written). Fill `state.json`'s structs in place, never on the stack; host tests do not see this (a PC stack is 8 MB).
- The Luma install needs the version rules to be reachable from the UI: "same version, other bytes" cannot be offered because the Install button is only enabled for an update (a newer or unparsed tag), so the emulator scenario for the second confirmation uses a tag that is not a version (`nightly-1`); the other second-confirmation reasons are host-tested.
- GodMode9 install (milestone 7): a ready marker for the real v2.2.3 release lists 28 files (`GodMode9.firm`, its `.sha`, 26 under `gm9/`), so `FS_MARKER_MAX_FILES` went from 8 to 128 and the marker (37 KB) is heap-allocated like the other big structs (the 3DS stack hung on a 36 KB struct in milestone 5). The plan is about 75 KB and lives in the heap job; its builder keeps the destinations in `steps[i].dest` while it checks them instead of a local `[126][256]` table, which would have been 32 KB of stack.
- The policy keys on the RELEASE hash of each file: `state.json` `godmode9.gm9_release` records, per file the install handled, the hash the release had (also for a conflict, where the SD keeps the user's file and a `.new` holds the release's), never the hash of what is on the SD. After a failure partway the files not reached keep their previous entry; a file that left the release is dropped from the list but never from the SD. `godmode9.files` holds the payload and every file left under `gm9/` (the `.new` of a conflict by its own path), which is what makes `fs_extras_dest_check` refuse those paths.
- The plan refuses a marker that lists anything but `GodMode9.firm`, its `.sha` and `gm9/` paths (`GodMode9_dev.firm`, `ntrboot/`, `README.md`): the marker is what the unpack wrote, so this is a second line behind `fs_release_plan_build`, which already ignores those entries.
- A zero-byte release file (`gm9/support/seeddb.bin.here`) goes through `fs_safe_write` like any file (empty `.tmp`, same SHA-256 `e3b0c442...`); the user's real `seeddb.bin` is not in the release, so it is never in the plan.
- Emulator scenarios for GodMode9 must not wait for the log text `would write`: every dry-run line of `fs_safe_write` says `would write sha256 ...`, so the first file already matches; wait for the result sentence instead (`would write 27 files`).


## Azahar cannot open the CTRNAND archive (milestone 6, 2026-12-10)

`FSUSER_OpenArchive(ARCHIVE_NAND_CTR_FS)` fails in Azahar with `0xC8804478` (the same value FS uses for "file not found").
The code is returned by the ARCHIVE open, not by a file open, so `fs_nand_read` treats it as "could not read" and never as
"absent": only a file open that fails with that code counts as absent. In the emulator the cards therefore say `CTRNAND: could
not read (0xC8804478)` and Y stays disabled, which is the safe behaviour. Nothing about the real console follows from this:
whether a homebrew can open that archive on hardware is the open question of RESEARCH §1 (read-only first).

## Fake-env builds are for the emulator only (milestone 6, 2026-12-10)

`-DFIRMSYNC_FAKE_CTRNAND_ENV` makes the app lie about the battery, the running Luma and an unreadable CTRNAND (shown as
"missing") so Azahar can reach the confirmation screens. The same goes for the other `FIRMSYNC_FAKE_*` and `FIRMSYNC_AUTORUN`
defines: such a build is never copied to a console, never packaged (`make cia` refuses it), and never run by CI.
- GodMode9 on the SD, review round: `fs_safe_write` rotates and deletes `<target>.tmp`, `.bak` and `.bak.old`, so a user's file with one of those names in `gm9/` would have been demoted or deleted. `state.json` `godmode9.gm9_aux` now records the hash of every `.bak` and `.new` FirmSync made; the plan (pure, `fs_gm9_check_target`) skips and lists as a conflict any step whose target has an unrecorded one, and the install repeats the same check right before each write. `dests_clash` also covers the derived names; destinations reserve 12 bytes for `.new.bak.old`.
- `make coverage` needs `--gcov-suspicious-hits-threshold`: with the plan tests SHA-256's `rotr` runs over 10^8 times and gcovr mistook the real count for gcov bug 68080.


## Milestone 8 (polish)

- A one-line message over about 64 characters is drawn by the renderer so small it cannot be read (Azahar capture of a config.ini error, 2026-12-10). `show_long_error` (src/main.c) now also shows such an error wrapped on the log screen, once per message, at start-up and after each action.
- Helpers that can fail with no system call failing (`fs_make_parents`: path rules; `fs_read_file`: size over the cap, short read, malloc) return a reason (`fs_io_fail`, `core/ioreason.c`) and a code only when a system call set one; messages print `errno N` only then, never a stale value. `write_all` clears `errno` first. Rename failures keep theirs in `rename_ctx.err` and log `ERROR rename A -> B: errno N`.
- The Azahar scenario `P` found nothing wrong: the three files land at the configured paths and none at a default path.

- citro2d text scale 1.0 is **not** the font's pixel size for a custom font, whatever its header says ("native size"): citro2d normalises a font to a 30 px cell, so a BCFNT whose `tglp->cellHeight` is H draws at scale `H / 30` for one texel per pixel (at 1.0 the first attempt came out about 2x too big, 12 px text looked like 25 px). With that scale the measured widths are whole numbers; the cell height, not the line feed, is the divisor (line feed 12 with cell height 13 gave 43.38, not 47). *(Azahar, 2026-12-10)*
- `romfs:` is not mounted yet when `fs_ui_init` runs (`src/main.c` calls `romfsInit()` after it): fonts loaded inside `fs_ui_init` all failed (`fopen` of `romfs:/cacert.pem` returned NULL too) and every string silently fell back to the system font, so the AFTER screenshot looked identical to BEFORE. Fonts are loaded by `fs_ui_load_fonts` after `romfsInit` succeeds. The fallback log line is the clue (the log directory must exist on the emulated SD to see it: seed `3ds/firmsync/`).
- `C3D_FrameEnd` only queues the frame: the GPU may still read the font and sprite sheets after it returns, so freeing
  them right after the last frame can free textures in use. `fs_ui_exit` first runs an empty `C3D_FrameBegin(0)` /
  `C3D_FrameEnd(0)`: without `C3D_FRAME_NONBLOCK`, `C3D_FrameBegin` calls `C3Di_WaitAndClearQueue(-1)`, which waits
  until the GPU queue is idle, and `C3D_FrameEnd` skips render targets nothing drew on (citro3d v1.7.1, the container's
  `citro3d 1.7.1-2`: `source/renderqueue.c:170` and `:224`; `c3d/renderqueue.h:24`). Azahar exits cleanly to its game
  list; that says nothing about the hardware's timing.
- `tools/mutation.sh` snapshots `git ls-files`: a new file that is not at least added is missing from the snapshot, and the run stops with "the unmutated tests ... fail". `tests/test_ui_font.c` reads the Makefile from the repo root, which the snapshot has.

## CIA installs: the SD title database already exists (v0.2.1, 2026-12-10)

On the user's console every CIA install (FirmSync's self-update included) stopped at
`AM_InitializeExternalTitleDatabase(false)` with `0xC8A0802D`: that call *creates* the SD `title.db`/`import.db` and fails when
they exist, which is the normal case (FBI never calls it). Azahar returns success, so the emulator smoke never saw it. Nothing
was written (the call comes before `AM_StartCiaInstall`). `fs_cia_install` now asks `AM_QueryAvailableExternalTitleDatabase`
first and creates the database only when AM says it is not available; never with overwrite. Sources in `docs/RESEARCH.md` § A1.

## A .7z with an ARM filter fails its CRC in libarchive (feat/payload-apps, 2026-12-29)

- `open_agb_firm.firm` came out of the portlib libarchive (3.7.4) with "7-Zip bad CRC", while `bsdtar` on the PC (3.8.12) read it well. For
  LZMA + ARM, `init_decompression` gives liblzma the ARM filter **and** `arm_Convert` runs on the result: the branch offsets are converted
  twice (the error grows with the position in the file). Built on the PC, 3.7.4 and 3.8.1 fail alike; the code is the same up to 3.8.8.
  So a `.7z` goes through `core/sevenz.c` (LZMA SDK) and only zips through libarchive.
- Found by the emulator run with the real release, not by the host tests: test an archive format with the library the console has.
- `make host-clean` after changing flags in `tests/host.mk`: deleting objects alone does not relink a test (they are `.SECONDARY`).

## Zip apps and the several-files picker (feat/zip-apps, 2026-12-10)

- `fs_state_set_cia` used to drop every other record of the same repo with a different title ID ("one record per repo"). With two sections of one repo (the point of the picker) that made the second install erase the first's record. `fs_state_set_cia_for` drops only records of the same file or with no recorded file; each CIA record also remembers the release file it came from (`asset`), and a record without it means "owner unknown" (never a reason to refuse).
- Two files of one release can share a title ID (`ftpd.cia` and `ftpd-classic.cia`): AM would replace the first app with the second. The check is by the record's `asset` against the other sections' pinned file, made when the CIA is validated and again right before AM; it names both sections.
- The "dest check and the SD is as planned" rule that runs before each write now lives in core (`fs_extras_prewrite`) so it can be seen failing on the host; `fs_extras_apply` and the zip apply share it (`fs_extras_apply_from` takes a callback for the bytes).
- Memory of a zip install: the zip (at most 16 MiB) stays in memory for the whole install; a read cursor goes through its entries once for the plan and once for the writes; each file is unpacked, hashed and freed in turn (at most 4 MiB, plus the 4 MiB the safe write reads back); the CIA is streamed to `tmp/` in libarchive's blocks through the chunk writer, never held whole, then AM streams it from the SD. Every entry is capped by the bytes that actually inflate, not by the size its header claims. A zip is downloaded again for each install attempt.
- A CIA kept after a failed reinstall is not kept for a zip app: the next X downloads the zip again (the plan has to be made from the SD as it is then).
- Files that were identical on the SD are recorded in `zip_files` too, so a later update can replace them (with `.bak`) when the release changes; files that went to `.new` are not recorded (the user's file stays theirs).
- The L pass cannot ask: apps that wait for a choice are not "missing" (they are failed checks), and the pass logs each one it skips.
- Not done: no note about Nimbus's Luma settings (Plugin Loader) is shown in the confirmation; the design left it optional.
- The `.cia` head cache (`cia_heads`, from fix/app-status) keeps one entry per repo: with two CIA sections of one repo (ftpd and ftpd-classic) each check replaces the other's entry, so each of them reads its 64 KiB head again on every check. Correct, only slower; such sections share a title ID anyway, so only one of them can be installed.

## A new optional key in state.json locks out older FirmSync versions (2026-12-10)

- The state.json reader refuses unknown keys (no silent "last one wins"), so a FirmSync older than the one that added a key reads
  a newer file as unreadable: `state_ok` false, the file is never rewritten, installs work but are not recorded. The first such
  key after the first release is `cia_heads` (v0.2.4; `cias` was already in v0.1.0). Going back to an older version is the user's choice (self-update
  only installs newer ones); deleting `sdmc:/3ds/firmsync/state.json` then starts the records again. Each such key is written
  only when it has entries, so files that never needed it stay readable by old versions.

## Universal-DB icons: an LZ11 back-reference can reach before the buffer, and the sheet is copied (2026-12-10)

- libctru v2.7.1 `libctru/source/util/decompress/decompress.c` (called from citro3d `source/tex3ds.c:144`/`:189`) caps what it writes at the output size and stops reading at the input's end, but an LZ11 back-reference's distance is only asserted in `iov_sub` (`:257-274`, used for the back-reference at `:401`). *(source: libctru v2.7.1 `libctru/source/util/decompress/decompress.c:257-274` and `:401`, citro3d v1.7.1 `source/tex3ds.c:144` and `:189`, read 2026-12-10 and re-checked 2026-12-11)* A crafted `.t3x` can therefore crash the app or copy memory from before the buffer into the texture. *(inference, from the assert in the source; not reproduced)* `fs_t3x_check` (`src/core/t3x.c`) walks the whole stream first (type `0x11`, header size equal to the texture's, every back-reference within the bytes produced so far, never reading past the end, output exactly the texture's size), and the bytes it checked are the bytes that are loaded. *(code: `udb_sd_copy` and `fs_app_udb_sheets` in `src/app.c` call `fs_t3x_check` on the buffer, `ui_search` in `src/main.c` hands that same buffer to `fs_ui_icons_load` in `src/ui.c`, which passes `s[i].data` to `C2D_SpriteSheetLoadFromMem`)*
- The input buffer is not kept after loading: `C2D_SpriteSheetLoadFromMem` calls `Tex3DS_TextureImport(data, size, &sheet->tex, NULL, false)` *(source: citro2d v1.7.0 `source/spritesheet.c:42-47`, read 2026-12-10)*; citro3d mallocs the header and sub-texture table (:82), initialises the texture (:118) and decompresses into it (:135-189) *(source: citro3d v1.7.1 `source/tex3ds.c`, read 2026-12-10)*. FirmSync therefore frees the downloaded sheet right after loading it.
- Known limit: when `universal-db-info.json` fails to download but `sheets.json` exists, the SD record is trusted. If it is older than the `full.json` just downloaded, the icon indexes may not match (wrong icons, not a crash); `full.json` carries no revision to compare. *(code: `fs_app_udb_sheets` in `src/app.c`, the `have_info` and `current` paths)*

## Strings with "?" drew in the system font: mkbcfnt's alternate glyph is the "?" (fix/font-fallback, 2026-12-11)

- `layout()` in `src/ui.c` uses a bundled font only when every character has a glyph, judged as "the glyph lookup did not return
  the font's `alterCharIndex`". In every baked font `alterCharIndex` is 31, and glyph 31 **is the real `?`** (CMAP: U+003F -> 31;
  mkbcfnt makes the alternate glyph the one of "?", not index 0 / the space as first assumed). So `?` always looked "missing"
  and every string containing one fell back to the wide, letter-spaced system font (with the fake-bold double pass): "Write to
  the SD card?", "Add Checkpoint?", every `¿...?` of the ES texts, "Install anyway?", "Is Wi-Fi on?" ... No other code point of
  `build/font-chars.txt` was affected (checked for all 12 fonts).
- Fix: `fs_ui_glyph_present()` (`src/core/ui_font.c`, host-tested, sabotage rows `font-qmark` and `font-missing`) counts `?` and
  space as present; a character that was never baked (Japanese) still gets the alternate index and still falls back.
  `tools/check-fonts.py` (run by the font rules of the Makefile, self-test in `make test`) reads each baked BCFNT and fails the build
  when the alternate glyph is not `?`, when a code point of the list below U+0180 is not baked, or when U+3042 is.
- Lesson: "index == alternate" means "missing" only if the alternate glyph is not a character you also draw.

## citro2d object count of the busiest screen (ui-polish, 2026-12-11)

- `C2D_DefaultMaxObjects` is 4096 (`C2D_DEFAULT_MAX_OBJECTS`); the budget for `src/ui.c` is half, 2048. One object per
  `C2D_DrawRectSolid`, per sprite/image and per glyph; `rrect` = 3 rects + 4 corner discs = 7, `rrect_outline` = 14, `ring` = 8.
- Measured in Azahar (demo build, Apps page, 5 rows, the first selected, names of 22 characters, pill "Update available", a 40
  character version line, source "GitHub"; Firmware/Apps tabs, the Universal-DB chip and the four action buttons below):
  **top 618, bottom 246, total 864 objects**, under the 2048 budget. Method: a temporary counter (removed before the commit) that
  macro-wrapped `C2D_DrawRectSolid`, `C2D_DrawImageAt`, `C2D_DrawCircleSolid` and `C2D_DrawLine` (+1 per call) and added the byte
  length of every string `text()` drew (an upper bound of its glyphs: spaces are counted), logged once per run with `fs_log` through
  `tools/azahar/run.sh`. The Firmware page has fewer objects (two cards, no rows).

## Scissor on the rotated top screen (ui-polish, 2026-12-11)

- The 3DS screens are rotated in the framebuffer: the top one is 240 wide and 400 high (screen x runs along the framebuffer's y,
  screen y along its x, flipped). `C3D_SetScissor(GPU_SCISSOR_NORMAL, left, top, right, bottom)` takes framebuffer coordinates, so
  to clip a list to the screen rectangle y 36..222 (any x) the call that worked (seen in Azahar, rows cut exactly at both edges while
  gliding) is `C3D_SetScissor(GPU_SCISSOR_NORMAL, 240 - 222, 0, 240 - 36, 400)`. Clear it with `GPU_SCISSOR_DISABLE`.
- citro2d batches draws: call `C2D_Flush()` before setting the scissor and before clearing it, or the queued shapes are clipped
  with the wrong rectangle. The scissor ignores `C2D_ViewTranslate` (the page slide and start-up rise move the rows, not the clip).

## Text still read as blurred after the bundled fonts: the anti-aliasing fringe (fix/text-blur, 2026-12-11)

- The text was already drawn one texel per pixel, at whole-pixel positions, with a `GPU_NEAREST` font filter (`src/ui.c`), so the
  softness was in the glyphs themselves. mkbcfnt (tex3ds 2.3.0, `source/bcfnt.cpp`) renders each glyph with
  `FT_Load_Glyph(..., FT_LOAD_RENDER)`, FreeType's grey anti-aliasing, and stores it as 4-bit alpha. At 8-14 px a 1 px stem often
  comes out as a lit column plus a faint one beside it: in an Azahar shot of the main screen 78 % of the top screen's text pixels
  were mid-tones. The 3DS screens show that fringe as blur.
- `FREETYPE_PROPERTIES=truetype:interpreter-version=35` does reach mkbcfnt (statically linked FreeType; the fonts changed) but the
  result is nearly the same (mid-tone share 0.776 -> 0.778), and once the sheets are sharpened it is identical: not used.
- `tools/sharpen-fonts.py` (run by the font rules, self-test in `make test`) maps every 4-bit alpha value through a contrast
  curve: <= 3 transparent, >= 12 opaque, the rest stretched. It works on each value alone, so the sheets' tile order does not
  matter. Measured on the same shot: 1261 -> 1467 fully lit pixels, 4356 -> 4101 mid-tones; the stems look harder, curves stay
  smooth. *(Azahar; the console look is the user's check, `docs/TESTING.md` § Texto nítido step 7)*

## UI demo in Azahar: which button opens a dialog (ui-polish, 2026-12-11)

- In the demo's screen 0 the X button (Install Luma3DS) is disabled (Luma is up to date there): a click does nothing. L
  (Install GodMode9, at `716 631` on the 1280x960 display) opens the same confirmation; its "No" is at `714 691`.
- The autoplay demo logs `autoplay: <index> <label>` (for example `autoplay: 20 card 0 update`): wait on the label with its
  index, or on the label alone, never on `autoplay: <label>`.
- Merging `main` into this branch compiled on the host and failed on the 3DS: the three-answer dialog from `main` called
  `rrect`/`rrect_outline` without the `fs_ui` argument this branch added. `make test` does not build `src/ui.c`: after a merge,
  run the container build too.

## Kept settings: the three-answer buttons and the emulator run (2026-12-11)

- The choice dialog's buttons are 90 x 40 px with two label rows ("row 1|row 2", `draw_two_row_label`, 11 px, shrunk to fit 84 px).
  "Keep this console's|(X)" did not fit on one row and was shrunk to about 7 px (everything was drawn but hard to read on the
  console); the Spanish "Los de la consola|(X)" was shrunk a little. Seen in the Azahar screenshot, fixed by splitting the label
  over the two rows ("Keep this|console's (X)", "Los de la|consola (X)"): both now draw at 11 px. A label with a long word and the key on its own row needs a
  look in the emulator, not only the layout test. *(measured: Azahar shots, 2026-12-11)*
- In `tools/azahar/` a click on Check can be dropped right after the first frame (seen once in scenario b: no check ran, no log line).
  The `keep` steps use `clickuntil`, which repeats the click until the log line shows; a check is safe to repeat.
- The emulator did reach GitHub: the Demo app's `demo/demo` answered HTTP 404, so the release check failed and the sync still ran,
  which is what the scenarios need (the sync reads the SD only).


## `fs_keep_conflicts_match`: its first name loop is redundant (chore/followups, 2026-12-11)

- When every conflict was listed (at most 4), the function checks three things: each conflict of the fresh plan is among the
  listed names, the count is equal, and each listed name is still a conflict. With distinct names, the last two already imply
  the first. A sabotage of the first loop (`found = true`) survives `test-keep`: that is an equivalent mutant, not a test gap.
  The sabotage row `keep-conflicts-match` therefore breaks the last loop, the only name check when more than 4 were asked.
  The first loop stays as a cheap guard for names that share their first 95 bytes.

## Every CIA up to v0.5.1 carried only the micro number as its title version (fix/cia-title-version, 2026-12-11)

- Symptom (user, on the console): from the v0.3.4 CIA, `Update FirmSync` to v0.5.1 ended with `that version, or a newer
  one, is already installed`. The release CIAs had title version 4 (v0.3.4) and 1 (v0.5.1), so AM saw a downgrade
  (0xC8E083FC).
- Cause: makerom 0.19.0's `version.h` defines `VER_MINOR` as 19, its own version, and `user_settings.c` includes it after
  `lib.h`, so the macro shadows the `title_ver_index` enum. `-minor`, `-ver` and `-dver` write `titleVersion[19]`, past the
  3-element array, and the CIA keeps minor 0. `-major` survives (both are 0), and `-micro` uses the enum. Upstream master
  still has it.
- Fix: `tools/makerom-title-version.patch` renames the macros, applied by `tools/setup-cia-tools.sh`. A stale `tools/bin/makerom`
  is rebuilt, because the patch's SHA-256 is kept next to it. `make cia` runs `tools/check-cia-version.py` and deletes a CIA
  whose TMD or ticket version is not `(major << 10) | (minor << 4) | micro`. v0.5.2 is 82, above any earlier CIA (at most 15).

## `LightEvent_WaitTimeout` reports "timed out" for signaled waits in Azahar (feat/perf-sound, 2026-12-23)

- 1000 short jobs gave 1000 extra ticks when the wait's result decided whether the job had ended. A flag set by the worker decides now
  (`w.ended`); the event only wakes the main thread. Right on a console too, where a signal can be left over from the last job.

## Several `xvfb-run -a` started at once pick the same display (2026-12-23)

- The clicks then land in another run's window and scenarios time out. Give each run its own number: `FS_AZ_INNER=1 xvfb-run -n N …
  tools/azahar/run.sh …`. Too many emulators at once also make a scenario time out: run 3 or 4.

## `keep` did nothing for a CIA installed by another tool (fix/keep-adopted-cia, 2026-12-29)

- Symptom (user's `log.txt`, v0.7.0): `cloudpoint: latest 0.9.2, Up to date (.cia)`, but no `keep` line, no error and no `extras/`.
- Cause: two answers to "is it installed?". The Apps page asks AM about the title ID in the release's `.cia` head; the settings sync
  only knew the CIA record, which exists only for a CIA that FirmSync installed itself. No record: skipped, in silence.
- Fix: `fs_apps_installed_title` (record, else the ID the last check used, else the head cached in `state.json`: one per
  repo, so not enough for ftpd and ftpd-classic). A skipped app now has a log line.
- Same gap in zip apps: one whose zip holds only a CIA has no file records. Its CIA record counts now.

## Text still pixelated: the 800 px mode, and what Azahar shows of it (feat/wide-text, 2026-12-29)

- Cutting the anti-aliasing fringe (fix/text-blur above) traded blur for visible steps. `tools/sharpen-fonts.py` is gone; the top
  screen uses `gfxSetWide(true)` with fonts baked at twice the size. Call it before `C2D_CreateScreenTarget`; citro2d keeps
  400x240 coordinates, but `C3D_SetScissor` takes framebuffer ones: the long side is 800.
- **Azahar (2127.1) shows only the left half of the 800 px mode, stretched to the whole screen** (its settings.h lists the mode as
  future work). Not a bug of the app. Build with `-DFIRMSYNC_NO_WIDE` for emulator work; that is also what an Old 2DS shows.
- A doubled font's baseline can be an odd row (it is not at the baked sizes today): `fs_ui_font_top` puts the baseline, not the line's top, on a whole pixel.
- A BCFNT's CWDH and CMAP blocks come **after** the sheets, and FINF and the block chains hold absolute file offsets: shrinking a
  sheet must lower them (`tools/crop-fonts.py`).
- Several `tools/azahar/run.sh` started in the same instant can get the same Xvfb display (`xvfb-run -a` races) and then
  photograph each other's window. Start them about 5 s apart.

## A zip app installed by another tool said "Not installed" (fix/zip-installed-elsewhere, 2026-12-29)

- User report: Nimbus said "Not installed", installing it said "that version is already installed", and it stayed "Not installed".
  A zip app's status came only from FirmSync's own records in `state.json`; with none, AM was never asked, because nothing said which
  title the CIA inside the zip is. Declining the reinstall left no record either.
- A check now reads the head of that CIA: the zip is downloaded to memory (only up to `FS_ZIP_HEAD_MAX`, 2 MiB since 2026-12-30, of a stated size),
  checked against GitHub's digest and listed with the install's own rules, and the title goes to `cia_heads` under the zip's name, so
  it happens once per release. A bigger zip, or one of two sections on one repo, is learnt when the user presses install.
- Reproduced and checked in Azahar with the real Nimbus 2.2.0: installed, `state.json` removed, `v0.8.0` says "No instalada", this one "Al día".
- Downloading a release asset does not count against GitHub's API limit (measured: 20 used before and after).
- Not changed: files on the SD that FirmSync did not write are never replaced, so an update of such an app leaves its files as `<file>.new`.

## Downloads were slow: the drawing went first, and the SD got 1 KiB writes (2026-12-29)

- The user saw FirmSync download much slower than Universal-Updater. Differences found by reading its `source/utils/download.cpp` and
  `queueSystem.cpp` (5ae9a32): its download thread has a **higher** priority than the drawing (ours had a lower one), and it writes the SD
  in 384 KiB blocks from a second thread.
- libctru's devoptab gives no `st_blksize`, so stdio's buffer is 1 KiB: a 16 KiB piece from curl became a write of up to 1 KiB plus one of about
  15 KiB. `fs_chunk_open` now sets a 256 KiB buffer. A full card can therefore show up at `fs_chunk_close`: its callers check it.
- `fs_work_ahead`: the worker goes before the main thread once a body passes 64 KiB, until the job ends. Not from the start: the TLS
  handshake only computes and would stop the screen.
- Azahar (2.4 MiB CIA, real network): 2348 and 2283 KiB/s before, 2399 and 2413 after; turns of the main thread meanwhile 91-101 -> 44-62. Small,
  because **the emulator's SD and Wi-Fi are nearly free**: how much a console gains is only known from its log.
- `log.txt` now has a line per body of 256 KiB or more: `perf download: ... KiB in ... ms (... KiB/s), ... ms storing it`. SHA-256 is about
  200 ms per MiB of the "storing" (measured in Azahar); the rest is the SD.
- Tried and dropped: an unrolled SHA-256, 5 % faster in Azahar (200 -> 189 ms per MiB), not worth new code in a checked function. Raising
  `CURLOPT_BUFFERSIZE` was not tried: a TLS record is 16 KiB at most.

## Downloads were slow, the real cause: an 8 KiB receive buffer (2026-12-29)

- The user's console with v0.9.1: five downloads at 311-449 KiB/s, storing 0.4-11 % of the time, `socket buffer 8192`. So neither the SD nor the
  processor: the server may send only 8 KiB per round trip, and 8 KiB each 25 ms is about 330 KiB/s. v0.9.1's two changes were not the cause.
- `on_socket` (`src/net.c`) raises `SO_RCVBUF` to 64 KiB, or 32 KiB if that is refused, before the connection opens. ftpd uses 32 KiB on the 3DS
  (`include/ftpSession.h`). Azahar cannot show the gain (its sockets are the PC's); the log's `socket buffer` says what the console took.

## A plan of hundreds of files: count the trips to the card (2026-12-29)

- Vapecord's zip (364 files) took 33 s to plan in Azahar: 1550 looks at the SD at about 12 ms each, most of them at the folders of each path and
  at files inside folders that did not exist. `fs_extras_plan_build_ex` now keeps what it knows of the last folder, and skips everything
  inside a missing one: 9 s. Writing is about 0.2 s per file (safe write: temporary file, re-read, rename, log), and stays so.
- The check of an installed Vapecord stopped the screen for 12 s even without hashes: one `lstat` per file is about 33 ms. Listing each folder
  once (`fs_files_in_folder`) takes 0.2 s for the 364 files.
- The fake SDs of the tests had files whose folders did not "exist", which no card has: they now report the folders too.
- A UTF-8 name (`Pavé`) reaches the SD intact through libarchive and newlib in Azahar.
- An install that stops half-way (closing the app does it now, between two files) used to leave records with the new tag: the next check
  said "Up to date". Those records have an empty tag now, and the app shows as an unknown version until an install ends.

## Leaving during a download hung the console; error 28; still slow (2026-12-30)

- User reports on consoles with v0.10.0. Only the cause of error 28 is backed by a console's log; the others are read from the code (Azahar has no HOME Menu to close from).
- **Hang.** Closing an app from the HOME Menu wakes it with `APTCMD_WAKEUP_CANCEL`, and libctru then does not take the GPU back
  (`aptWaitForWakeUp`). The check's callback did not draw after that, but the download's did, once more per frame until curl let go, and
  so did the main loop after the action. `fs_ui_draw` now returns when `aptShouldClose()`. HOME and sleep are refused during a request, as Universal-Updater
  does; a refused HOME cancels it and goes to the menu once the operation has ended. B cancels downloads too.
- **Error 28: v0.10.0's 64 KiB receive buffer.** The user's New 2DS XL connected in 1.9 s with v0.9.0, and one minute later, same Wi-Fi, every request of
  v0.10.0 ran out of its 20 s with TCP open and the TLS handshake never done. The buffer was the only network change. Likely reason: 65536 is 0 in TCP's
  16-bit window, so the server may send nothing. Now 32 KiB, as ftpd asks for; and if the first connection times out it is made again
  with the console's own buffer. The emulator could not show this: its sockets are the PC's. **A socket option needs a console before a release.**
- The drawing also has priority over the handshake. `fs_perf_redraw_due` leaves the work at least as long as the last frame took, and connecting has
  45 s after the first try. `perf request failed:` in the log says which step did not end.
- **Speed.** Universal-Updater never touches the receive buffer, so the 8 KiB one cannot be the whole story of "The real cause" above. What it does and we
  did not: `NDMU_EnterExclusiveState` (`exclusiveMode.cpp`), which stops StreetPass and the background downloads from sharing the Wi-Fi.
- **Every check downloaded Vapecord's whole zip** (7 MB) while it was not installed, to look for a CIA it does not have. Seen with a download slowed to
  250 KiB/s: 29 s per check. `FS_ZIP_HEAD_MAX` is 2 MiB now.
## Marking a half-done install after it failed is too late (2026-12-30)

- The empty tag above is written when the install fails, so it missed whatever leaves no time for it (the power, a crash, a full card) and an
  install that stopped after the CIA and before the first file: AM and the CIA record then said "Up to date". Now `zip_mark` saves the
  section's name in `zip_pending` (state.json) **before** the CIA and the files, and only a whole install takes it off. If the mark cannot be
  saved, nothing is installed. The key is absent when empty, so v0.10.0 can read the file except while an install is half-done.
- `files_tag` is the tag of an app's first record, and a record of a file the new release dropped kept its old tag: a successful update was
  offered again for ever. A whole install now drops those records (the file stays on the SD) and gives one tag to the rest.

## 3D and the 800 px mode are switched between frames (2026-12-30)

- They exclude each other (libctru has one `gfxTopMode`), and citro3d links one target per screen side. `stereo_update` (`src/ui.c`) waits for the GPU, sets the
  mode and links the left side's target again. The right eye's target stays linked: one that was not drawn is neither copied nor shown.
- **Each new screen target takes its side over**, so the eyes' targets are made before the 800 px one.
- The top screen is drawn twice: everything it animates has to use `ui->frame_ms`, not `osGetTime()`, or the eyes show two moments.
- citro2d drops shapes over its object limit without a word; the limit is 1.5 times the default for the second picture.
- A flat background cannot be "sunk": without detail there is nothing for the eyes to compare.
- **Something that comes nearer without growing looks smaller** (the user saw it on a console): the row has to grow by about parallax / distance between the eyes
  (a pixel is 0.19 mm on a 3DS and 0.27 mm on an XL: the same pixels give 38 % more depth there). Compare with its size without 3D too.
- The 800 px fonts serve 3D as they are: at half scale and on half pixels, the linear filter averages whole texels. With the 400 px set every
  letter changed when the slider moved, and the log had to be wrapped again.
- Azahar: `render_3d` and `factor_3d` go in `[Layout]`, not `[Renderer]` (`tools/azahar/run.sh --3d N`). Side by side halves each picture across, so
  one pixel of the picture is two of the screen.
