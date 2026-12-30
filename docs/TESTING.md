# TESTING — tests on the console

Whatever no test on the PC can check is tested here, on your 3DS. Each step says what to do and what
you should see; if something does not match, stop at that step and send me a photo of the screen and the
file `sdmc:/3ds/firmsync/log.txt`.

> The emulator (Azahar) is only good for looking at the interface. The network, the battery and any write are
> tested on the real console.

## Before anything else

- Luma3DS installed and booting properly from the SD.
- Wi-Fi configured on the console.
- About 10 MB free on the SD.
- Up to milestone 5, FirmSync does not write to the NAND. **Milestone 6 does (Y = Sync SD to CTRNAND): before testing it you need a
  NAND backup made with GodMode9 and an SD with a Luma that boots** (see § Milestone 6).

## Milestone 4 — check and download (installs nothing)

This version only reads the console and writes inside `sdmc:/3ds/firmsync/`. It touches neither `boot.firm`, nor
`luma/payloads`, nor `gm9/`, nor the NAND.

**Install:** copy `FirmSync.3dsx` (from the release or from the PR's *artifacts*) to `sdmc:/3ds/` and
open it from the Homebrew Launcher; or install `FirmSync.cia` with FBI and open it from the HOME Menu.

The interface is graphical: **top** the status (header with Wi-Fi and battery, one card per
component and, at the very bottom, when it was checked and how many GitHub requests are left); **bottom** the
buttons, pressed with the D-Pad/buttons or by tapping them with the stylus. The app starts **in English**; **R**
(or tapping the `EN | ES` selector on the bottom bar) switches it to Spanish and back, and saves that in
`config.ini`. The texts below are the ones on the screen in English, with the Spanish in parentheses.

1. **Startup.** The top shows `FirmSync v…`, the battery and the Wi-Fi signal, and two cards
   (`Luma3DS`, `GodMode9`) with the state `Not checked` (`Sin comprobar`). In Luma3DS, `Running` is the
   version that is running and `On the SD` the one in the file on the SD; in GodMode9, `On the SD`. What is
   not known shows as `—`. On the bottom, `Actions`: only the **A** button (`Check for updates`) is active; the
   others are greyed out. At the very bottom: `Not checked yet` (`Aún sin comprobar`).
   - PASS: `sdmc:/3ds/firmsync/config.ini` is created with the default values (`language = en`) and
     `log.txt` starts with `FirmSync v…`.
2. **Check (A, or tap the button).** `Checking…` (`Comprobando…`) appears and then, on each card, `Latest`
   (today `v13.5` and `v2.2.3`) and the state: `Update available` (orange) or `Up to date` (green). At the very
   bottom: `Checked just now — GitHub: N requests left`. The **X** (`Download Luma3DS`) and **L**
   (`Download GodMode9`) buttons light up only for the component with `Update available`; **Y**
   (`Sync SD to CTRNAND`) stays off (it will arrive with milestone 6).
   - PASS: correct versions; in the log, one line per component.
   - If a network or certificate error appears, the text shows in red on the bottom and on the card with an
     orange triangle: write down the exact text, it is what I am most interested in.
3. **Download (X for Luma3DS, L for GodMode9).** A progress bar appears on the bottom with
   `Downloading GodMode9… 1.2 / 3.4 MB`; while it lasts, all four buttons are greyed out. At the end the
   card changes to `Downloaded` (blue) with `Downloaded and verified in tmp/` and a green mark, and the bottom shows
   `GodMode9 v2.2.3: 28 files downloaded and verified.` (the full path goes to the log).
   - PASS, looking on the PC:
     - `tmp/Luma3DSv13.5.zip` with SHA-256 `c2b701143beaf4efd30794839d0802b58ea3d06355580485485bfe6806a0e2a3`
     - `tmp/luma-v13.5/boot.firm`, `boot.3dsx`, `config/ssl/cacert.pem`
     - `tmp/GodMode9-v2.2.3-20260331144941.zip` with SHA-256 `3673b86240efa4b47769d2d22e1c9e234a906c40163ed54c821164143501beca`
     - `tmp/gm9-v2.2.3/GodMode9.firm`, `GodMode9.firm.sha` and the `gm9/` folder (26 files)
   - If a component is already up to date, its download button is greyed out.
   - If GitHub publishes a version with a tag the app does not understand, the card says
     `Unknown version` (`Versión desconocida`) and the download button stays active: it only downloads to
     `tmp/`; asking before installing such a version belongs to milestone 5.
4. **Log (SELECT).** The last lines of the log are shown on the top screen; D-Pad or stylus
   scroll and B goes back.
5. **Language (R or tap `EN | ES`).** The whole screen switches to Spanish and the bottom shows «Idioma: español.».
   Exit with START and open the app again: it is still in Spanish, and `config.ini` has `language = es` (the
   rest of the file unchanged; a `config.ini.bak` with the previous one remains). R again goes back to English.
6. **Nothing outside its folder.** On the PC: `boot.firm`, `luma/payloads/` and `gm9/` on the SD are still
   the same as before (same size and date).
7. **No network.** Turn on airplane mode (or switch off the router) and press A: a clear network error must
   appear, without hanging. START exits the app.
8. **If the graphical interface does not start** (it should not happen), the app falls back to the earlier text
   screen (A check, B download, R language) and the log says `graphical interface did not start`.

What you send me: the result of each step (PASS or what you saw), a photo of both screens in
steps 2 and 3, and `sdmc:/3ds/firmsync/log.txt`.

## Milestone 5 — install Luma3DS on the SD

From this version, **X** (`Install Luma3DS`, previously `Download`) downloads the release and, if everything validates,
installs it **on the SD**: `boot.3dsx`, `config/ssl/cacert.pem` and, last, `boot.firm`. **It writes nothing to the
NAND** (that is milestone 6): Luma 12 or later copies itself to CTRNAND on its first boot.

Before: have a way to roll back at hand, with the PC or with GodMode9 (an SD with a Luma that boots, or the
`boot.firm.bak` copy FirmSync leaves beside it), and **do the first test with `dry_run = true`** in `config.ini`.

1. **Rehearsal (`dry_run = true`).** Press **A** and then **X**. A question appears with the versions (`On the SD`,
   `Running`, `New`), one line per file with its destination and `old hash -> new hash` (or `new`, or `same file,
   skipped`) and `Dry run: checked, nothing is written`. Yes. On the bottom: `Dry run: Luma3DS v13.5 would install 3 files;
   nothing was written.` (`Simulacro: Luma3DS v13.5 instalaría 3 archivos; no se escribió nada.`).
   - PASS: `boot.firm`, `boot.3dsx` and `cacert.pem` on the SD do not change (same SHA-256); the log lists all three.
     A dry run writes and verifies the `.tmp` before stopping, so it may **create empty folders** (e.g. `config/ssl/`)
     but no final file.
2. **Real install (`dry_run = false`).** The same; after Yes, on the bottom: `Luma3DS v13.5 installed on the SD. Reboot: ...`.
   - The version that counts is the one `boot.firm` carries inside (it is the one that boots). A **second** question
     (`Are you sure?`) appears if it is older than the one on the SD or than the running one, if it is the same version with a different file,
     if the release tag says a different version from the file (the question names both) or if the tag is not a
     version number. If there is no `boot.firm` on the SD, the comparison is with the running Luma.
   - If the SD `boot.firm` is already the release's but `boot.3dsx` or `cacert.pem` are outdated, it offers to
     write only those (normal confirmation). If all three match: `nothing to install`.
   - If the SD `boot.firm` **is not Luma** (another FIRM that someone boots), it is **refused** with the reason; it can
     only be forced by answering Yes to `boot.firm is not Luma3DS` (shows the destination, the old and new hashes and the
     detected version) and again to the confirmation (two questions).
   - If it stops halfway: `N of M files written; stopped at <file>`; `state.json` and the log record what was already written. If
     on top of that putting a file back fails, the message says `STOPPED: <path> is MISSING` and where the new one (`.tmp`) and the
     original (`.bak`) are: rename one to the path with GodMode9 or a PC.
   - PASS on the PC: the three files on the SD have the SHA-256 of those in `tmp/luma-v13.5/` (and in the release zip);
     the previous ones remain as `.bak`; `state.json` stores the tag and the hashes; the log has one line per file.
3. **Reboot.** Boot Luma. To see its version: hold **SELECT** while powering on (Luma's menu) or look at `Running`
   in FirmSync after another `Check`.
4. **Roll back.** With GodMode9 (or on the PC) rename `boot.firm.bak` to `boot.firm` (and `boot.3dsx.bak`, `cacert.pem.bak`).
5. **Corrupt `tmp/`.** If you change a file in `tmp/luma-v13.5/` by hand and press **X** again without downloading, FirmSync
   downloads again (it deletes the `luma-v13.5.ready.json` marker when it starts); if the download does not finish there is no marker and it does not install.

`log.txt` becomes `log.old.txt` at startup once it reaches 256 KiB (a single generation).

### Emulator (Azahar)

`tools/azahar/` runs the `.3dsx` in Azahar with **isolated** configuration and data (it does not touch `~/.var/app/org.azahar_emu.Azahar`).
`make CFLAGS_EXTRA=-DFIRMSYNC_FAKE_LUMA_RELEASE` reads the Luma release (`release.json` and the zip) from
`sdmc:/3ds/firmsync/fake-luma/` instead of the network, draws `TEST BUILD`, and `make cia` refuses it.

## Milestone 7 — install GodMode9 on the SD

From this version, **L** (`Install GodMode9`, previously `Download`) downloads the release and, if everything validates, installs it **on the
SD**: first the files of `gm9/` (if `update_gm9_folder = true`), and last the payload (`GodMode9.firm`, at
`sd_payload_path`; `start_GodMode9.firm`, `x_GodMode9.firm`... are fine). **It writes nothing to the NAND**: copying the payload to
CTRNAND is milestone 6. `GodMode9_dev.firm` (development consoles) and `ntrboot/` are never installed.

Before: **do the first test with `dry_run = true`**. If you already have your own scripts in `gm9/`, make a copy of that folder.

1. **Rehearsal (`dry_run = true`).** **A** and then **L**. A question appears with the SD version and the new one, the payload
   as `old hash -> new hash  path`, `gm9/: copied N, overwritten M.`, `Conflicts (kept as .new): K. Identical: S.` and
   `Dry run: ...`. Yes. On the bottom: `Dry run: GodMode9 v2.2.3 would write N files; nothing was written.`
   - PASS: no final file changes (same SHA-256); there may be new empty folders (`gm9/scripts/`...).
2. **Real install.** The same with `dry_run = false`. On the bottom: `GodMode9 v2.2.3 installed.` and, if there are conflicts,
   `Conflicts (K): <files> (see log.txt).`
   - The `gm9/` policy (for each file of the release): not on the SD, it is copied; it is there and is the same as in the previous
     release recorded in `state.json` (you did not touch it), it is overwritten (a `.bak` remains); it is there but differs (you edited it) or
     **there is no previous state**, it is not touched: the new version goes to `<file>.new` and is listed as a conflict in `log.txt`
     (`CONFLICT: gm9/...`); it is already identical, nothing. **Nothing in `gm9/` is ever deleted**, not even what the new release no longer ships.
   - The `*.here` files of `gm9/support/` (0 bytes) are installed like any file; your `seeddb.bin` and `decTitleKeys.bin`
     are not touched.
   - Second question (`Are you sure?`) if the payload is older than the one on the SD, the same version with a different file, the
     tag is not a version or says a different one from the file. An SD payload that **is not GodMode9** is refused unless
     you answer Yes to `Payload is not GodMode9` (and again to the confirmation).
   - **Your auxiliary files are not touched.** The safe write rotates `<file>.tmp`, `.bak` and `.bak.old`; in `gm9/` a
     file of yours with one of those names would be lost. `state.json` (`godmode9.gm9_aux`) records the hash of each `.bak` and `.new`
     that FirmSync made. If next to the destination there is a `.tmp` or `.bak.old`, a `.bak` that is not the recorded one or (on a conflict) a
     `.new` different from the recorded one (you edited it), that file is **not written**, counts as a conflict and the log says
     `not written: <path> is not a backup FirmSync made. Rename or move it...`. Test: create `gm9/scripts/X.gm9.bak` by hand and
     update; it stays intact. Names with `~` and a digit (FAT short aliases) are refused.
   - If everything is identical (`GodMode9 ... nothing to install`), the tag and the hashes are recorded anyway (not in a dry run),
     so that it is not offered again and the next version overwrites what you did not touch.
   - An SD payload only counts as GodMode9 if it is a valid FIRM **and** says `GodMode9 v`; any file with that
     text is "not GodMode9" (double question to force).
   - If it stops halfway: `GodMode9: N of M files written; stopped at <file>`; `state.json` and the log record what was done
     (also the conflicts of the steps already done).
   - The result names the first 3 conflicts and `and K more (see log.txt)`.
   - PASS on the PC: the payload has the SHA-256 of `GodMode9.firm` in the zip; each file of `gm9/` its own (or its `.new` is there);
     `state.json` (`godmode9`) stores the tag, the payload and, in `gm9_release`, the hash **from the release** of each file.
3. **Open GodMode9.** Reboot holding the Luma chainloader button (by default **START**; if you renamed the payload,
   the button of its name) and look at the version on the start screen.
4. **Conflict.** Edit a script in `gm9/scripts/`, lower the `godmode9` tag in `state.json` to an earlier one (and
   leave the file edited) and press **L** again (with a newer version available or the same one: it asks you).
   `<script>.new` must appear, yours stays as you left it and the log says `CONFLICT`.
5. **Roll back.** With GodMode9 or on the PC, rename `GodMode9.firm.bak` to `GodMode9.firm` (each overwritten file of
   `gm9/` also has its `.bak`).

### Emulator: GodMode9

`tools/azahar/gm9-scenarios.sh` (A rehearsal, B install, C update with a conflict in Spanish, D refusal of a
payload that is not GodMode9, E stop halfway because `gm9/scripts` is a file) with the real release zip and a `-DFIRMSYNC_FAKE_LUMA_RELEASE` build, which reads the
GodMode9 release from `sdmc:/3ds/firmsync/fake-gm9/` if `release.json` exists there.

## Milestone 6 — sync the SD with CTRNAND (writes to the NAND)

**This writes to your console's NAND.** The user's go-ahead to write to NAND is dated 2026-12-10. None of this has
been tested on a console yet: the emulator (Azahar) does not open the CTRNAND archive (it returns `0xC8804478` when opening it), so
only the interface has been seen.

**Before the first test (mandatory):**

1. A **NAND backup** made with GodMode9 (its NAND backup menu), stored off the console.
2. An **SD with a Luma that boots** (boot9strap boots the SD `boot.firm` first and only if it is missing or broken the
   CTRNAND one; with the SD inserted, a bad copy in CTRNAND does not leave you without a console).
3. Battery above `min_battery_percent` or charger connected, and the lid open.
4. `config.ini`: `[luma] ctrnand_sync = true` (and `[godmode9] ctrnand_payload_sync = true` for the payload; it is already the default).

**Steps:**

1. **Read only.** Open FirmSync (without pressing anything else). The Luma3DS and GodMode9 cards show `CTRNAND: same as
   SD` / `differs from SD` / `missing` / `could not read (0x........)`. Each **A** reads it again. This writes nothing.
   - PASS: with GodMode9, compute the SHA-256 of `1:/boot.firm` (and of `1:/rw/luma/payloads/GodMode9.firm`) and of those on the SD: the
     card says `same as SD` if and only if they match. `could not read (code)` with a file that exists is a finding: **stop
     here**, write down the code from the log and do not go on (if it cannot be read, it is not written).
   - **Y lit (since v0.2.1).** If any card says `differs from SD`, `missing` or `could not read`, the
     **Y** button is lit even if the copy is not allowed. Pressing it brings up the copy question or, if something prevents it, the
     full reason (for example low battery without charger, Luma not detected or unknown free space) and nothing is
     written. In `log.txt` the line `CTRNAND …: …, decision 3 (reason N): <reason>` says the same. With `same as SD` on
     both cards, Y stays off.
2. **Rehearsal (`dry_run = true`).** Press **Y** (`Sync SD to CTRNAND`). For each file a question appears: source, destination
   (`nand:/boot.firm`, `nand:/rw/luma/payloads/GodMode9.firm`), SD hash, current CTRNAND hash, battery, the line saying that
   **a dry run still writes a temporary `.tmp` file to CTRNAND and deletes it**, and the NAND backup reminder.
   If the running Luma is not the SD version (older, newer, not comparable) or the file
   `sdmc:/luma/.i_am_fine_with_outdated_luma_on_nand` exists, a **second** question appears with the reason.
   - A dry run **never creates folders** in CTRNAND: if `/rw/luma/payloads` is missing it finishes fine and says the real copy would create it.
   - PASS: on the bottom `Dry run: 2 of 2 checked, nothing was replaced.`; with GodMode9 the SHA-256 of `1:/boot.firm` and of the
     payload are still the same as before; no new `.tmp` or `.bak` is left.
3. **Real copy (`dry_run = false`).** The same; after Yes, on the bottom `CTRNAND: 2 of 2 written.`
   - PASS with GodMode9: `1:/boot.firm` and `1:/rw/luma/payloads/GodMode9.firm` have **the same SHA-256 as those on the SD**; the
     previous one remains as `1:/boot.firm.bak` (and the payload's `.bak`); no `.tmp` or `.bak.old` is left; `state.json` stores the
     path and the hash; `log.txt` has one line per file with the old and the new hash.
4. **Reboot** with the SD inserted and then **without the SD** (powered off): Luma must boot in both tests.
5. **Roll back** (with GodMode9, or with the PC from an SD): copy `1:/boot.firm.bak` over `1:/boot.firm` (or rename it if
   `boot.firm` is missing). The same with the payload's `.bak`.

**If something fails halfway.** The message and `log.txt` say which file failed (`N of M written`) and which were not attempted.
If it failed and the previous one was **restored**, there is nothing to do. If it **could not be restored**, the message is large and says
`RESTORE FAILED`: `1:/boot.firm` is missing; the previous one is at `1:/boot.firm.bak` and the new, already verified one at
`1:/boot.firm.tmp`: with GodMode9 rename `boot.firm.bak` (or `.tmp`) to `boot.firm`. If a `boot.firm.bak.old` remains, it is the
copy from before the last one.

**Risk window.** Between "rename `boot.firm` to `.bak`" and "rename `.tmp` to `boot.firm`" there is no `boot.firm` in
CTRNAND for the duration of two filesystem operations. With the SD inserted it does not matter (boot9strap boots the SD one).
**Holding POWER down turns the console off all the same**: no program can prevent it; FirmSync only disables HOME and sleep
while it writes. Do not press it during the copy.

Azahar (UI only): `tools/azahar/ctrnand-scenarios.sh` (see the script itself) uses `make CFLAGS_EXTRA=-DFIRMSYNC_FAKE_CTRNAND_ENV`
(tests only: fixed battery and running Luma, the archive looks like "missing"; draws `TEST BUILD`, `make cia` refuses it)
to show the cards, the questions and the real failure to open CTRNAND, which cannot be opened in the emulator.

## Apps — install and update the apps in `apps.ini`

It writes only inside `sdmc:/3ds/` (each app's `.3dsx`) and `sdmc:/3ds/firmsync/` (`state.json`,
`log.txt`). It does not touch Luma, GodMode9, the NAND or `boot.firm`.

1. **Prepare.** Copy [`docs/apps.ini`](apps.ini) to `sdmc:/3ds/firmsync/apps.ini`. To test the
   installation from scratch, first delete `sdmc:/3ds/Anemone3DS.3dsx` if it exists.
2. **Apps page.** Open FirmSync and press **right** on the D-Pad (or tap the `Apps` tab at the bottom).
   The top shows the apps from the file, one row per app, with `Not checked` (`Sin comprobar`; the files are not read until you check); the selected
   row has the green border and **up/down** changes it (with more than 5 apps the list scrolls).
   - PASS: the names are those in `apps.ini`; **A** is active and **X** off (nothing has been checked yet).
3. **Check (A).** One GitHub request per app (plus Luma and GodMode9). Each row changes to
   `Not installed` / `Up to date` / `Update available` / `Version unknown` with `Installed v1  Latest v2` (`Instalada …  Última …`; only `Latest …` if it is not installed).
   - PASS: an app that is not on the SD shows `Not installed`; **X** says `Install <app>`. An app
     already installed by some other means shows `Version unknown` and **X** says `Update <app>`.
4. **Install (X).** The confirmation appears with the app, the tag, the path and the SHA-256 (or "GitHub: size only,
   no checksum"). **B** or `No` cancels and writes nothing; `Yes (A)` becomes active after half a second.
   Then the progress bar appears and at the end `<app> <tag> installed.` (`instalada.`); the row changes to `Up to date`.
   - PASS on the PC: `sdmc:/3ds/<App>.3dsx` exists and its SHA-256 is that of the release file on
     GitHub; `sdmc:/3ds/firmsync/state.json` has in `apps` a record with the path, the repo, the
     tag and that same SHA-256; `log.txt` has the lines `wrote …`, `installed in …`.
5. **Update.** With an earlier `.3dsx` on the SD, A → `Update available` or `Version unknown` and X replaces
   it. The previous version remains as `<app>.3dsx.bak` (the old copy of that `.bak`, if there was one,
   is only deleted once the new one exists). To roll back, rename the `.bak` to `.3dsx`.
6. **Errors.** With a broken `apps.ini` (an unknown key, a badly written repo) the Apps page says
   `apps.ini has an error` and the line; Luma3DS and GodMode9 are still checked. Without `apps.ini` it shows
   `No apps yet` with the path to copy it to. A broken `state.json` only leaves a warning in the log: the
   apps show `Version unknown` until you install one.
7. **Language and text console.** R (or `EN | ES`) also changes the texts on this page. If the
   graphical interface did not start, the text screen lists the apps and their state (without installing).

What you send me: the result of each step, a photo of the Apps page after A and after X,
`state.json` and `log.txt`.

### Apps — sources other than GitHub (Codeberg, GitLab, Universal-DB)

Same write rules as above (only `sdmc:/3ds/`). Use the `apps.ini` from [`docs/apps.ini`](apps.ini): one
app per source.

1. **Check (A).** Each row shows on the right, in small print, where it comes from: `GitHub`, `Codeberg`, `GitLab` or
   `Universal-DB`. There is one request per app; all the Universal-DB ones share a single download of
   `data/full.json` (about 0.5 MB compressed). The `GitHub: N requests left` footer still counts only the GitHub ones.
   - PASS: each app shows `Not installed` (or `Up to date` / `Update available` if you already have it) with `Latest <version>`.
2. **Install (X).** The confirmation says what was checked about the file: `SHA-256 from GitHub: …` (GitHub),
   `Codeberg: size only, no checksum` / `Universal-DB: size only, no checksum` (only the size) or
   `GitLab: no size or checksum, TLS only`.
   - PASS on the PC: the SHA-256 of `sdmc:/3ds/<App>.3dsx` is that of the file given by the release address
     (download it with `curl -L` into a new folder and compare). `state.json` stores in `apps` the full
     address as `repo` (`https://gitlab.com/…`), the tag and, for Universal-DB, `updated`.
3. **Universal-DB.** A Universal-DB app is `Up to date` while the `updated` of its entry is the one
   saved when it was installed (Universal-Updater decides it the same way): a `git` version that gets rebuilt
   appears as `Update available` even if the tag does not change. A name that does not exist gives
   `Universal-DB has no entry with that name.`; a DS-only entry, `This Universal-DB entry is not for the 3DS.`
4. **Errors.** An address outside the accepted ones makes the Apps page say `apps.ini has an error` with the
   list of valid forms. If a source limits requests, only that source's apps stop.

### Apps — install as CIA (real console)

A CIA is installed on the SD by the system installer (AM), which writes the ticket to NAND `ticket.db` (you accepted this).
Normal applications only; FirmSync never touches firmware or NAND media. Make a copy of the SD first.

1. `apps.ini` with a small app as CIA, for example `[CtrAlarmo]` / `repo = https://codeberg.org/FelixHomebrew/CtrAlarmo` / `format = cia`.
2. **A**, then **X**. FirmSync downloads the CIA (progress bar), validates it and asks with: name and tag,
   `CIA: title <id>, version x.y.z`, size, `contents match their TMD hash` and the integrity line.
   - PASS: after **Yes** `.cia installed: look for it on the HOME Menu.` appears and the icon shows up on the HOME Menu.
     `state.json` has in `cias` the title ID with its `title_version` and the tag. The row changes to `Up to date`.
3. **Same version again.** Delete `state.json` (or use another console) and repeat: AM answers `0xC8E083FC` and FirmSync
   shows a second question `Reinstall <app>?` (the installed copy is removed first; the system save
   data is lost; no tickets are deleted). **No (B)** removes nothing. **Yes (A)** removes and reinstalls.
4. `dry_run = true` in `config.ini`: the CIA is still downloaded to `sdmc:/3ds/firmsync/tmp/` and validated; only the installation with AM is skipped (AM is not called, nothing is installed) and the message says so.
5. **How to remove a CIA** (to repeat tests): open FBI, Manage titles, SD titles (or User
   applications), pick the app, Delete title. This also deletes its save data.
- You send me: a photo of each question, `state.json`, `log.txt` (every AM call carries its result code).

### Apps — extra files (`extras/<app>/`)

Same write rules (only `sdmc:/`). Make a copy of the SD first.

1. Prepare an app with two extras, for example Anemone3DS: on the SD create
   `3ds/firmsync/extras/Anemone3DS/3ds/Anemone3DS/config.json` and
   `3ds/firmsync/extras/Anemone3DS/gm9/scripts/extra.gm9` (the content does not matter), and in `apps.ini`
   `[Anemone3DS]` with `repo = astronautlevel2/Anemone3DS` and `format = 3dsx`. Delete `sdmc:/3ds/Anemone3DS.3dsx` if it exists.
2. **Install (A, X).** The confirmation adds `Extras: 2 files, 0 replace (old kept as .bak), 0 conflicts`.
   - PASS: after **Yes** the message says `extras: 2 written`; `sdmc:/3ds/Anemone3DS/config.json` and `sdmc:/gm9/scripts/extra.gm9`
     exist with the same SHA-256 as their originals in `extras/`; `log.txt` has one `extras Anemone3DS: written …` line per file.
3. **Update with a changed file.** Edit `sdmc:/3ds/Anemone3DS/config.json` by hand, delete `sdmc:/gm9/scripts/extra.gm9`
   and in `state.json` change the app's tag to an old one (`v1.0.0`); press **A** and **X**. The confirmation says `Extras: 2 files, 0 replace (old kept as .bak), 1 conflict`.
   - PASS: `config.json` still has your edit, `config.json.new` appears with the content from `extras/`, `extra.gm9` is written again,
     and the message says `1 written, 1 kept as .new (config.json.new)`.
4. **Refusal.** Put `extras/Anemone3DS/boot.firm` and repeat: the confirmation says `Extras: boot.firm not allowed; none copied.`, the app is
   updated anyway and no extra is copied; `log.txt` gives the full reason. Delete it afterwards.
5. **`dry_run = true`**: nothing of the extras is written; `log.txt` has `dry-run extras …: … would be written / replaced / kept as .new` per file (in Spanish `se escribiría`, `se reemplazaría`, `se guardaría como .new`).
6. **Under `gm9/` nothing is ever replaced.** With the app uninstalled, leave a `sdmc:/gm9/scripts/extra.gm9` different from the one in `extras/` and reinstall: yours stays intact and `extra.gm9.new` appears.
- You send me: a photo of each confirmation and of the final message, `log.txt`, and the SHA-256 of the files on the SD and in `extras/`.

### Kept settings (keep)

It writes to the SD (only `sdmc:/`, with the safe write). Make a copy of the SD first. `keep` goes in `apps.ini`, per app; FirmSync
saves those files in `sdmc:/3ds/firmsync/extras/<app>/<the same path>` and puts them back. It syncs after each check (**A**)
and right after installing or updating that app; only with installed and enabled apps; the sync does not need the network.

1. **`dry_run = true` first.** With Checkpoint installed, in `apps.ini`:
   `[Checkpoint]` / `repo = FlagBrew/Checkpoint` / `format = 3dsx` / `keep = 3ds/Checkpoint/config.json`, and for cloudpoint
   `[cloudpoint]` / `repo = <its repo>` / `keep = 3ds/Cloudpoint/settings.ini`. Press **A** in Apps. Nothing is written;
   `log.txt` says `keep Checkpoint: would save 3ds/Checkpoint/config.json` (in Spanish `se guardaría`), and the status line does not change.
2. **Save (only on the SD).** Set `dry_run = false` and press **A**.
   - PASS: `sdmc:/3ds/firmsync/extras/Checkpoint/3ds/Checkpoint/config.json` exists with the same SHA-256 as the one in `3ds/Checkpoint/`;
     `log.txt` has `keep Checkpoint: saved 3ds/Checkpoint/config.json`; the status line says `Settings: 1 saved, 0 applied`
     (`Ajustes: 1 guardados, 0 aplicados`); `state.json` has a `"kept"` record with that path.
3. **Apply (only in `extras/`).** Change the copy in `extras/` (different content) and press **A**.
   - PASS: the file on the SD now has the content of `extras/`, the previous one remains as `<file>.bak` next to the one on the SD,
     and `log.txt` says `keep Checkpoint: applied …`.
4. **Another console.** Copy `sdmc:/3ds/firmsync/extras/` and `sdmc:/3ds/firmsync/apps.ini` to the second console (without `state.json`),
   install the apps there (or let FirmSync install them with **L**) and press **A**. With no file on the SD, the saved ones are put in place by themselves
   (`applied`); if the app already had different settings on that console, FirmSync **asks** (next step).
5. **The question.** When the two sides differ and there is no record of the last sync (or both changed),
   `<app>: settings differ` appears with the files (up to 4 and `+N more`). **A** and **X** wait half a second and for you to release all keys
   (so that an earlier press does not answer for you); **B** answers immediately:
   - **A, «Use saved»**: the copy in `extras/` goes to the SD (the SD one remains as `.bak`).
   - **X, «Keep this console's»**: the SD one goes to `extras/` (the saved one remains as `.bak` next to it, in `extras/<app>/`).
   - **B, «Later»**: nothing is written or recorded; it asks again at the next check.
   PASS: each answer leaves the result described, `log.txt` has `keep <app>: asked, the user chose …`, and after A or X the
   next check no longer asks.
6. **The `.bak` files**: next to the file being replaced, on the SD (`3ds/Checkpoint/config.json.bak`) or in `extras/<app>/…/config.json.bak`;
   the second replacement leaves `.bak.old`. Files ending in `.bak`, `.tmp` or `.bak.old` next to a saved one are FirmSync's
   copies and are not synced, but the `.bak` files of `extras/<app>/` count towards that folder's limit of 64 files: if FirmSync says
   there are too many files, delete the old `.bak` files there.
7. **Deleting is not synced.** Delete the file on the SD: the next check puts it back from `extras/`. To stop
   keeping it, remove it from `keep` (and delete it from both sides).
8. **App installed with another tool** (FBI, Universal-Updater…; before v0.7.1 it was skipped without notice). With cloudpoint installed that way and
   `keep = 3ds/Cloudpoint/user.key` in `[cloudpoint]`, press **A**.
   - PASS: `log.txt` says `keep cloudpoint: saved 3ds/Cloudpoint/user.key` and
     `sdmc:/3ds/firmsync/extras/cloudpoint/3ds/Cloudpoint/user.key` exists. Do not send me that file: it is your key.
   - An app with `keep` that is not installed leaves `keep <app>: skipped, the app is not known to be installed`.
- You send me: a photo of the question and of the status line, `log.txt`, `state.json` and the SHA-256 of the files on the SD and in `extras/`.

### Emulator: kept settings

`tools/azahar/keep-scenarios.sh --3dsx FirmSync.3dsx --out /tmp/keep` (the `.3dsx` with `CFLAGS_EXTRA=-DFIRMSYNC_FAKE_LUMA_RELEASE`)
checks cases a, b, c-en and c-es with `sha256sum` (the check of the Demo app is a real request that receives 404; the sync is local in any case). It demonstrates the flow and the screen, not the console.

### Apps — a CIA with its files in a zip (real console)

It writes the NAND (ticket) and the SD. **Before: NAND backup with GodMode9** (the CIA writes its ticket to the NAND), a copy of the SD and a copy of `apps.ini`. Test `dry_run = true` first, then the real one.

1. `apps.ini`:
   ```
   [Nimbus]
   repo = PretendoNetwork/nimbus
   format = zip
   zip_asset = cia.*.zip
   ```
   (without `zip_asset` you see `Choose a file first…`: the release ships `3dsx.*.zip` and `cia.*.zip`; **X** opens the list, mark `cia.*.zip`).
2. **Rehearsal** (`dry_run = true`): **A**, then **X**. It downloads the zip (progress bar), extracts the CIA to `tmp/`, validates it and asks with:
   `Nimbus <tag>`, `CIA: title <id>, version x.y.z; … contents match the TMD`, `Files: N (new: …)` and `Into sdmc:/3ds/nimbus/update/… ; hashes in the log`.
   - PASS: after **Yes** the message says `Dry run: … files checked, nothing written` and `.cia downloaded to tmp and validated; dry run, AM not called`; the SD does not change
     (`3ds/nimbus/update/` does not exist) and `log.txt` has `dry-run extras Nimbus: … would be written` per file.
3. **Real** (`dry_run = false`): the same; after **Yes** `.cia installed: look for it on the HOME Menu` and `files: N written`.
   - PASS: the Nimbus icon shows up on HOME; the files of `3ds/nimbus/update/` exist with the SHA-256 of those in the zip (`sha256sum` on the PC);
     `state.json` has `cias` (with `asset`) and `zip_files` with the tag and the hash of each file; the row changes to `Up to date`.
4. **Update with a file of yours changed.** Edit a file in `3ds/nimbus/update/`, put an old tag for the app in `state.json` and repeat:
   the confirmation says `…as .new: 1` with the name; PASS: your file stays the same and `<file>.new` appears. A file you did not touch is replaced and leaves a `.bak`.
5. **Refusals**: a zip with two `.cia` files, or a path with `..`, is not installed (message in the row and full reason in `log.txt`); nothing is written.
- You send me: a photo of each question and of the final message, `state.json`, `log.txt`, the SHA-256 of the files on the SD and in the zip.

### Apps — a large zip: Vapecord (real console)

It does not write the NAND: only the SD. It needs about 20 MB free.

1. Put the `[Vapecord]` section of `docs/apps.ini` in your `sdmc:/3ds/firmsync/apps.ini`.
2. **Rehearsal** (`dry_run = true`): Apps page, **A**, then **X** on `Vapecord`. PASS: the question says `Files: 364 (…)`, and after **Yes** no
   new file is left in `luma/plugins/` or `Vapecord/` (there may be empty folders).
3. **Real** (`dry_run = false`): the same. PASS: the bottom counts `Files: n of 364…` with the bar advancing; at the end `files: 364 written` and the row
   changes to `Up to date`. `Vapecord/Data/PreSet/Furniture Sets/Pavé Series.inv` exists, with the `é` spelled correctly when viewed on the PC.
4. Exit, go back in and press **A**: PASS if `Vapecord` is still `Up to date` and the check does not stall for several seconds.
5. In Rosalina (**L + down + SELECT**) enable the plugin loader and open Animal Crossing: New Leaf: PASS if the plugin appears.
6. **Halfway**: with the plugin not installed (or deleting `Vapecord/` first), start the installation and, around file 50, close FirmSync from
   HOME. Open it and press **A**: PASS if the row does **not** say `Up to date`. Install again: PASS if it finishes, says `Up to date` and stays so after another **A**.
- Roll back: delete the `Vapecord/` folder and the game's folders in `luma/plugins/`; remove the section from `apps.ini`.
- You send me: `log.txt` (it says how long it took) and whether the plugin appears.
- In Azahar (2026-12-29): all 364 files ended up identical to those in the zip. That does not say how long it takes on a console.

### Apps — open_agb_firm (real console)

It does not write the NAND: only the SD. Even so, `dry_run = true` first.

1. Copy the `[open_agb_firm]` section of `docs/apps.ini` to your `sdmc:/3ds/firmsync/apps.ini`.
2. **Rehearsal**: Apps page, **A**, then **X** on `open_agb_firm`. The question says `FIRM (valid): SD luma/payloads/open_agb_firm.firm`,
   `Files: 2 (…)`, `zip: GitHub: size only, no checksum` and `Hold START at boot to choose a payload`. PASS: after **Yes**, nothing changes on the SD.
3. **Real**: the same. PASS: `luma/payloads/open_agb_firm.firm` and `3ds/open_agb_firm/gba_db.bin` exist; no
   `LICENSE*.txt` or `README.md` appears in the root of the SD; the row changes to `Up to date`. With version `beta_2024-12-24`, the SHA-256 are `640c00a7…edcf5` and `08c92403…3856b`.
4. Power off, power on holding **START**: PASS if Luma shows a menu with GodMode9 and open_agb_firm, and both boot.
5. Power on without touching anything: PASS if the console boots as usual.
6. Go back to FirmSync: PASS if Luma and GodMode9 are still "Up to date" and their copies in CTRNAND ask for nothing new.
- Roll back: delete `luma/payloads/open_agb_firm.firm` (or rename its `.bak`) and the `3ds/open_agb_firm/` folder.
- You send me: a photo of the question and of the Luma menu, and `log.txt`.

### Apps — zip installed by another tool (real console)

1. With Nimbus already installed and its section in `apps.ini`, open FirmSync, go to Apps and press **A**.
2. It must say **Up to date** (or **Update available** if yours is older), never "Not installed". The first time takes a
   bit longer: it downloads the zip into memory to read its title. In `log.txt`: `Nimbus: the .cia in the zip of v… is title 000400000d40d200, version …`.
3. Press **A** again: the state is the same and that line is not repeated.

### Apps — several matching files: ask (real console)

Copy `apps.ini` before starting. The picker **saves `apps.ini` even if `dry_run = true`**: it is an explicit edit of yours (the same as the Universal-DB browser); the dry run covers installations, not that edit.

1. `apps.ini`: `[ftpd]` / `repo = mtheall/ftpd` / `format = cia` (the release ships `ftpd.cia` and `ftpd-classic.cia`, with the same title ID `000400000BEEF500`).
2. **A**: the row says `Choose a file first: the release has several (press X on the app).` and there are no updates to install; **L** does not install it (the log
   says `Install everything missing: ftpd skipped: …`, or `Update all: …` when another app has an update).
3. **X**: the bottom list shows the files with their size. Tap (or **A**) `ftpd.cia`, **START**: `apps.ini` now has `cia_asset = ftpd.cia` and the app is checked again.
   - PASS: the row no longer asks you to choose; **B** in the list cancels without changing `apps.ini`.
4. Repeat marking both: the second becomes its own section `[ftpd-classic]` with its `cia_asset`. Install `[ftpd]`; when installing `[ftpd-classic]` FirmSync **refuses**
   (`title … is already installed by [ftpd] from another file`) before calling the installer, because the title ID is the same.
- You send me: a photo of the list and of each message, `apps.ini` before and after, `log.txt`.

### Apps — search Universal-DB (4f)

It writes `sdmc:/3ds/firmsync/config.ini` and `apps.ini` (always with the safe function: it checks that the result loads,
keeps a `.bak`) and, when installing, only where installation already wrote. Those two edits are explicit actions of yours: they are
saved **even if `dry_run = true`**; installation does respect `dry_run`. Make a copy of the SD first.

1. **Switch.** Apps page: top right `Universal-DB: off`. Tap it.
   - PASS: it changes to `Universal-DB: on` (green) and **Y** (`Search Universal-DB`) becomes active. `config.ini` now has
     `[apps]` with `universal_db_browser = true` and nothing else has changed (`diff config.ini config.ini.bak`). Tap it again: it goes back to `false`.
2. **Search (Y).** Type `anemone` on the keyboard. `Downloading Universal-DB…` appears (a download of ~2.3 MB) and the list.
   - PASS: `Anemone3DS` with `3DSX+CIA`, author and version; B goes back without changing anything. A search with no results says
     `No 3DS apps match "<text>".`. With more than 50 results, the list footer says `N more: search for something longer`.
3. **Details and add.** A opens the details: author, version, formats with sizes and the first lines of the description.
   `Yes (A)` (active after half a second) adds the app and checks its version; the usual install confirmation follows.
   - PASS: `apps.ini` ends with `[Anemone3DS]` and `repo = https://db.universal-team.net/3ds/anemone3ds` (with a comment header if the file was new);
     a repeated name gets ` 2`, ` 3`. If the current `apps.ini` is broken, nothing is added and the message says why.
4. **Remove (B).** With an app selected on the Apps page, B asks `Remove <app> from the list?` and warns that the app stays installed.
   - PASS: after Yes, the section disappears from `apps.ini` (the others intact) and the `.3dsx` (and the CIA, on the HOME Menu) **are still there**.
5. **Install everything missing (L).** With 2 or more apps in `apps.ini` not installed and checked (A): L asks once
   (`Install 2 missing apps?`, with their names) and installs them one after another.
   - PASS: each app ends `Up to date`; the log (SELECT) has one `Install everything missing: <app> installed` line per app and the
     final notice says `N of M installed`. One that fails does not stop the following ones (`...; failed: A`); a network, SD or site limit failure
     stops the batch (`...; stopped at X: ...`).
   - With a CIA app in the list: the question marks it `(CIA, asks again)` and, when its turn comes, its own confirmation appears
     (title, version, check); **B** skips it and the batch goes on (`1 skipped`).
   - With an update pending in any installed app, L is `Update all` instead: see the next section.
6. **Language.** R changes all these texts to Spanish (`Buscar en Universal-DB`, `¿Quitar … de la lista?`, `¿Instalar 2 apps que faltan?`).

### Apps — update all

You need two installed apps with an update. Without waiting for a release: on the computer, put an **older release's** `.3dsx` in the app's place and, in
that app's record in `sdmc:/3ds/firmsync/state.json`, set `tag` to that release and `sha256` to the file's (`sha256sum`). Changing only `tag` is not
enough: FirmSync compares the file itself with the release.

1. **A**, then the Apps page. PASS: those apps say `Update available` and L reads `Update all` / `installed apps`.
2. **L**. PASS: one question, `Update 2 apps?`, with their names and versions (`ftpd: v3.1 -> v3.2.1`); apps on the list that are not installed are **not** in it, nor those with `Version unknown`.
3. **Yes (A)**. PASS: they update one after another and end `Up to date`; the message says `2 of 2 updated.` and the log has one
   `Update all: <app> updated` line per app. An app with a CIA asks its own question when its turn comes; **B** there skips only that app,
   and also at a "Reinstall?" question: the summary then says `1 skipped`, not `updated`.
4. With no updates left, L reads `Install all` / `missing apps` again (dimmed if nothing is missing).
5. **R**: `Actualizar todo` / `lo instalado`, `¿Actualizar 2 apps?`.

### Release notes

You need an update pending in Luma3DS, GodMode9 or an app (see the previous section for an app).

1. Start that update (**X**, or **L** for GodMode9). PASS: the question has three buttons: `Yes (A)`, `What's new (X)`, `No (B)`.
2. **X**, or touch it. PASS: the top screen shows the author's text from its beginning and the bottom one `What's new in <name> <version>`. The D-pad, the
   stick and the stylus scroll. The text is in the author's language. A very long one ends with `(The text goes on: see the release's page.)`; with no
   text the page says `The author wrote no notes for this version.`
3. **B**. PASS: the same question is back, nothing was written, and `Yes` stays dimmed for half a second. **A** then updates; **B** cancels.
4. Keep **A** pressed while you leave the notes with **B**. PASS: it does not count as yes.
5. A first install, `Update 2 apps?` and FirmSync's own update have no such button. With 3D on, the page looks flat, like the log.
6. **R** (before the question): `Novedades`, `Novedades de <name> <version>`.

### Self-update (4g)

**Since v0.6.0 FirmSync checks itself when it opens, not with A.** On opening it shows `Checking FirmSync…` (B cancels). If there is a
new version, the update question appears by itself (B = later; the `Update FirmSync` chip stays on the Firmware page). Without Wi-Fi, the
status line says `FirmSync: could not check (…)` and no window appears. A checks Luma, GodMode9 and the apps, no longer FirmSync.
In the steps below, "A, tap `Update FirmSync`" is now "open FirmSync and answer the question (or tap the chip)".

There are two published versions, `v0.1.0` and `v0.2.0`: the test is updating the first to the second. Before anything, copy the
current `.3dsx` and `.cia` aside (to roll back).

1. **Development build.** With the one you already have (version `0.0.0-dev` or a hash): A. The bottom shows the pill
   `Dev build · no release yet` (or `latest vX.Y.Z` when one exists) and the `Update FirmSync` chip does **not** appear.
   - PASS: nothing is offered or downloaded; the log says `development build … (never updated automatically)` or `no release published`.
2. **Old version installed.** Download `FirmSync.3dsx` and `FirmSync.cia` from release `v0.1.0` and install that `.3dsx` in
   `sdmc:/3ds/`. The latest published version, `v0.2.0`, is the one offered.
3. **Rehearsal first.** Set `dry_run = true` in `config.ini`, run the 0.1.0 `.3dsx`, A, tap `Update FirmSync`, Yes.
   - PASS: message `Dry run: FirmSync … was downloaded and checked; nothing was written`; the `.3dsx` does not change (same SHA-256) and there is no `.bak`.
4. **For real (.3dsx).** With `dry_run = false`: A, `Update FirmSync`, Yes.
   - PASS: `FirmSync v0.2.0 installed. Restart FirmSync to use it.`; the file has the SHA-256 of the GitHub asset and `FirmSync.3dsx.bak`
     exists with the previous one; on restart the title shows the new version. To roll back: copy the `.bak` over the `.3dsx`.
   - **Not yet tested on a console:** the running `.3dsx` is held open by romfs; FirmSync closes it (`romfsExit`) just before writing and reopens it
     (`romfsInit`) afterwards. Note whether the write works and whether, after installing, you can still press A (network) without restarting; if it does not reopen,
     `FirmSync could not reopen its resources … restart FirmSync now` must appear. Paste `log.txt`.
5. **CIA.** Install the 0.1.0 CIA with FBI, run it from HOME, A, `Update FirmSync`, Yes (make the console backup first).
   - PASS: `FirmSync v0.2.0 installed…`; after restarting from HOME it is the new version. If you already have that version (or a newer one) it ends with
     `that version, or a newer one, is already installed` and does **not** ask whether to delete (FirmSync is never deleted before updating it).
6. **A bad version is not offered.** A version marked as prerelease, or without SHA-256 on GitHub: the chip does not appear and A says
   `FirmSync … was not offered: …`. A freshly published version whose files are not there yet (CI adds them minutes later) is not an error: the grey
   pill says `FirmSync vX.Y.Z is being published` and A, `try again in a few minutes`.
   If FirmSync cannot update itself here (invalid path, it does not know how it was installed), the pill says `Self-update off: …` with the reason.
7. **Language.** R: the pill, the chip and the question switch to Spanish (`FirmSync v0.2.0 disponible`, `Actualizar FirmSync`, `¿Actualizar FirmSync?`).
8. **Old CIA to v0.5.2 (title version).** CIAs up to v0.5.1 only carried the last number as title version (v0.3.4 = 4,
   v0.5.1 = 1), and AM refused the update with `that version, or a newer one, is already installed`. From the CIA you have installed
   (e.g. v0.3.4): A, `Update FirmSync`, Yes.
   - PASS: `FirmSync v0.5.2 installed…`; on opening it again from HOME, the bottom shows 0.5.2.

In the emulator (interface and flow only, never a real network): `make CFLAGS_EXTRA=-DFIRMSYNC_FAKE_SELF_RELEASE VERSION=0.0.1` reads the version and the
file from `sdmc:/3ds/firmsync/fake-self/` (`release.json`, `FirmSync.3dsx` or `FirmSync.cia`) instead of the network, uses
`sdmc:/3ds/FirmSync.3dsx` as its own path, draws `TEST BUILD` and `make cia` refuses it. `-DFIRMSYNC_FAKE_SELF_RELEASE_AS_CIA` tests the CIA route.


## Milestone 8 — configurable paths and long errors

0. **Long log lines (SELECT).** Open the log with a long line in `log.txt` (for example an error with a full
   path). PASS: the line splits into several rows at normal size (nothing shrinks or ends in "…"), the continuation rows
   are indented, it can be read in full by scrolling (D-Pad, stick or stylus), the log starts with the last lines at the bottom, and the
   text at the bottom says "Lines a–b of n" counting log lines, not rows. If the log is huge, the first row says
   "… older lines not shown" (and a line of more than about 15 rows ends in "… rest of the line not shown"): it is never cut silently.
   (Azahar: `FIRMSYNC_FAKE_LUMA_RELEASE`, a seeded `log.txt` and `key n`.)

1. **Custom paths.** In `config.ini` set `sd_path = sdmc:/backup/start_Luma.firm`, `boot3dsx_path = sdmc:/launcher/boot.3dsx`
   and `cacert_path = sdmc:/certs/ca.pem`, with `dry_run = true` first. Press A and X: the confirmation and the log name
   exactly those paths. PASS: with `dry_run = false`, the three files appear there (and `.bak` if they already existed) and
   `boot.firm`, `boot.3dsx` and `config/ssl/cacert.pem` are **not** created at the default paths. (Azahar: `tools/azahar/luma-scenarios.sh`, scenario `P`.)
2. **Long error.** Break a line of `config.ini` (for example `sd_path = sdmc:/boot.bin`) and open the app. PASS: the log
   screen appears with the whole message, split into readable lines (B goes back), and the status line still says the error.
   (Azahar: scenarios `Q` in English and `Q2` in Spanish.)
3. **GodMode9 with custom paths.** With the `gm9_*` entries of `config.ini` pointing to custom paths (Azahar: scenarios `P` and `P2` of
   `tools/azahar/gm9-scenarios.sh`), install with `dry_run = true` and then `false`. PASS: the files appear at those paths and
   not at the default ones; the confirmation and `log.txt` name those paths.
4. **Log rotation.** With a `log.txt` larger than 256 KiB, open the app and press the log button (Azahar: scenario `R`).
   PASS: `log.old.txt` exists, `log.txt` starts anew, and the log screen shows the last lines of both.
5. **Full PARADA/STOPPED text.** If a replacement fails after moving the original (there is no tampering scenario in the
   emulator; on console, only if it happens), the message says what is missing, what to rename and the old file, and ends with
   "Full paths: log.txt." / "Rutas completas: log.txt.". PASS: the end of the text is not cut off and `log.txt` carries the line
   `ERROR: restoring ...` with the three full paths, unabbreviated. (The text and its maximum length are tested by `make test-msgfmt`.)
6. **Write errors.** SD write messages carry `errno` and what to do (SD full or locked); every refusal
   before writing leaves `NOT WRITTEN <path>: <reason>` in `log.txt`.

## Crisp text (bundled Noto Sans fonts)

It writes nothing. Look at the console with 3D off and, if you can, compare with the previous version (v0.2.4).

1. **Crispness.** Go through all the screens: the main one (cards, pills, A/X/Y/L buttons, bottom bar), the confirmation
   (A, then B), the log (SELECT), the Apps page and the progress of a download. PASS: the letters have a clean edge, with no
   halo or double stroke on the bold ones, and no text appears bigger or smaller than it was; nothing spills out of its
   pill or button.
2. **Accents and symbols.** Press R (Spanish). PASS: `á é í ó ú ñ ¿ ¡ …` look right on the buttons and messages (`Cruceta: página / elegir`
   fits whole next to the tabs).
3. **Non-Latin name (Universal-DB).** Turn Universal-DB on and search for an app whose name has non-Latin characters (for
   example Japanese). PASS: that name appears in the console's system font (not with boxes or gaps) and the rest of the screen
   stays in Noto Sans.
4. **Fonts that do not load (only if it happens).** If `log.txt` says `Font romfs:/fonts/... could not be loaded`, text of that size
   appears in the system font (as in v0.2.4), the rest stays in Noto Sans and the app works the same: tell me with that `log.txt`.
5. **Memory and startup.** Each font (~0.5 MB) is loaded the first time a screen uses it. PASS: the app starts with no noticeable
   delay, opening a screen for the first time (log, Apps, confirmation) does not feel slow, and downloads and installing
   a CIA still work (no memory errors in `log.txt`).
6. **Exit.** Press START. PASS: it returns to the Homebrew Launcher (or to the HOME Menu if you use the `.cia`) without hanging or an error screen.
7. **800 px mode (top screen; all but the Old 2DS).** Compare with v0.7.1. PASS: the letters on top look clearly
   finer and without stair-stepping, the margins are as before, and the Apps list is clipped cleanly at top and bottom when scrolling.
   Try 3D up and down, HOME and back, closing the lid and opening it, and the Universal-DB keyboard: the screen comes back
   whole. On exiting with START, the Homebrew Launcher (or the HOME Menu) looks normal.
8. **Old 2DS.** PASS: the app shows whole on top (not half a screen stretched or stripes) and with smooth letters, less crisp than on the others.
9. **Touch screen.** PASS: the lettering is somewhat bigger than in v0.7.1; nothing spills out of its button or gets cut where it used to fit. Also look at
   a long confirmation (GodMode9, a CIA) and the progress of a download.

## Universal-DB icons

It writes only in `sdmc:/3ds/firmsync/udb/` (two sheets `universal-db-0.t3x` and `universal-db-1.t3x`, and `sheets.json`, through the safe write). It needs Wi-Fi the first time and about 6 MB free on the SD: the sheets weigh about 1.3 MB and 0.17 MB, and the safe write leaves `<file>.bak` with the previous version beside them, so each update of the sheets (and of `sheets.json`) also leaves the old file as `.bak` (up to about 3 MB in total). With `dry_run = true` the sheets are downloaded at each search and never saved: neither the sheets nor `sheets.json`, and `log.txt` says nothing about it (the download bar appears again at each search). Look at the console with 3D off.

1. **First download.** Turn Universal-DB on, open the Apps page and press Y (search). Type some text and accept. PASS: the waiting screen "Downloading the Universal-DB list." (in Spanish «Descargando la lista de Universal-DB.») appears with the progress bar, first the list and then the sheets; afterwards, in the results and on an app's screen, each row carries its icon (or a colored square with the initial if that app has none). `log.txt` shows no Universal-DB line containing `refused`, `failed`, `could not`, `HTTP` or `placeholders only` (in Spanish `rechaz`, `falló`, `no se pudo`, `HTTP` or `solo marcadores`), and `universal-db-0.t3x`, `universal-db-1.t3x` and `sheets.json` exist.
2. **Second search.** Leave the search and search again. PASS: there is no new download of the sheets (only the app list, as before), the icons appear the same and `log.txt` adds no line about sheets.
3. **Deleted sheet.** Delete `sdmc:/3ds/firmsync/udb/universal-db-1.t3x` (with GodMode9 or from the PC) and search again. PASS: the sheet is downloaded again (progress bar), the file reappears and the icons still show.
4. **Without Wi-Fi.** With the sheets already on the SD, turn the console's Wi-Fi off and search. PASS: the search fails the same as before (the app list cannot be downloaded), without hanging; FirmSync does not start the search without network even if the sheets are on the SD. With the list already open (Wi-Fi on and then off), the icons already showing stay.
5. **Memory.** Open and close the search five times and then install an app from the list (X or A on its screen). PASS: there is no `Universal-DB icons: not enough linear memory` in `log.txt`, the icons appear all five times and the installation ends fine (the icons are freed before installing).
6. **Refused sheet (only if it happens).** If `log.txt` says `Universal-DB sheet ... is refused (...)` or `Universal-DB icons: sheet N could not be loaded`, the app goes on with colored squares and works the same: tell me with that `log.txt`.

## Checking without it looking frozen

It writes nothing. With several apps in `apps.ini` (the more, the easier to see).

1. **Progress.** A. PASS: while it checks, the text changes at each item (`Checking <name> (N/M)…`; in Spanish
   `Comprobando <nombre> (N/M)…`), the bar advances and the dots of the indicator move; the screen never stays still.
2. **Cancel.** A again and B halfway. PASS: the message is `Check cancelled: N of M checked.` (in Spanish
   `Comprobación cancelada: N de M comprobados.`); the rows already checked keep their state, the others say `Not checked`
   (`Sin comprobar`) and no row is in red. `log.txt` records no `ERROR` for the cancellation.
3. **Check again.** A without touching B. PASS: everything is checked normally, the same as before.
4. **HOME during the check.** A, press HOME and go back to the app. PASS: the check carries on where it was and finishes
   normally (HOME only pauses: `aptMainLoop()` blocks and returns true on return; it does not cancel). Then A again and
   close the app from HOME (close software): PASS: it exits cleanly, with no error screen (only that closing makes
   `!aptMainLoop()` cancel the check).
5. **Without Wi-Fi.** Turn Wi-Fi off and A. PASS: the usual network message appears, with no cancellation summary.

## Edges and animations

It writes nothing. Look at the console up close (preferably on an Old 3DS, which is the slowest).

1. **Edges.** PASS: the corners of the cards and buttons, the circles of the letters (A, X, Y, L), the ✓/! marks and the
   logo look smooth, without stair-stepping; the frame of the selected row in Apps is a thin, clean border.
2. **Startup.** Open the app. PASS: the logo and the two cards come in one after another, rising a little (less than half a second).
3. **Page change.** Left/right or tap the tabs. PASS: the page slides and the green tab moves to the other one;
   nothing flickers.
4. **List.** In Apps, down and up (pressed and held). PASS: the frame slides from row to row and the list scrolls
   smoothly; the rows are clipped cleanly at top and bottom.
5. **State.** Press A. PASS: while it checks, the label pulses softly; when it finishes it changes color gradually; the progress
   bar advances without jumps.
6. **Press.** Tap a button or a chip (EN/ES, Universal-DB). PASS: the button darkens for an instant and its text drops 1 pixel before
   anything happens.
7. **Dialogs.** Open a confirmation (install) and the file picker list. PASS: they rise a little and appear in less than a
   quarter of a second. "Yes" still waits half a second and for you to release all keys; B closes at once.
8. **Smoothness.** PASS: nothing stutters or slows down, not on an Old 3DS either; if something is slow, note which screen it was.

## Navigate while busy (v0.6.0)

It writes nothing by itself; use a check (A) or a normal installation.

1. **During a check.** Press A and, while it spins, press left/right or tap the tabs. PASS: the page changes;
   in Apps, up/down moves the selection. B still cancels the check.
2. **During a download or installation** (L in Apps, "install all"). PASS: the same as step 1; the bar keeps advancing and at
   the end the installed app is the one chosen at the start, even if you moved the selection.
3. **What does nothing while it works:** A, X, Y, L, START, SELECT (log), R and the EN/ES chip. PASS: nothing starts or
   closes; when it finishes, nothing you pressed runs by itself.
4. **Pauses.** When connecting to a server the screen must no longer stop (see the next section). When closing a
   CIA installation or writing files it may stay still for 1–2 s; note it if it is longer.

## Performance: before and after

It does not write to the NAND. You need two `.3dsx`: the earlier code plus the `perf` line (commit `fb87dcf`, "before") and the new one ("after"), and the
same `apps.ini` for both. It has not been measured on any console yet: the number that counts is yours.

1. **The measurement.** With each `.3dsx`: open the app, wait for startup to finish, press **A** and wait for the end. In
   `sdmc:/3ds/firmsync/log.txt` look for the last `perf check:` line. PASS: in "after" there are fewer connections than requests and the
   total milliseconds and the longest pause (`longest gap`) go down. Press A again: new connections should be 0 or almost.
   Send the lines of both versions and say whether it is an Old or a New 3DS.
2. **Move while it checks.** After pressing A, left/right several times. PASS: the page slides, without jumping,
   also while it connects; the circular indicator does not stop.
3. **B right after A.** PASS: "Cancelling…" appears and it finishes in a few seconds, without closing or freezing.
4. **HOME during a check**, and go back. PASS: it carries on or ends with a clear error. Repeat closing the app from HOME: it closes.
5. **Sleep.** Check, close the lid for a minute, open it and check again. PASS: the second check works.
6. **Hold down in Apps**, idle and while it checks. PASS: the selection advances by itself, row by row, without jerks.
7. **New 3DS with the CIA.** Install `FirmSync.cia` and repeat step 1: it uses the console's full speed.

## Download speed

It does not write to the NAND. Use the same console, the same Wi-Fi and the same app in both versions.

1. With v0.9.0, install a large app (for example Red-Viper) and time only the download bar.
2. With the new version, repeat it. PASS: it takes clearly less.
3. While it downloads, move the selection and change page. PASS: the screen responds, even if somewhat less smoothly than before.
4. **Exit during a download** (it used to hang the console). Three times, each halfway through a large download: **B**; HOME; HOME and close the
   app from the menu. PASS: B says `Cancelled`; HOME cancels and goes to the menu in a few seconds; on return the app responds, and on closing it it does not
   hang. Repeat it during a check. It matters above all on an Old 3DS.
5. In `sdmc:/3ds/firmsync/log.txt` (with v0.9.1: 311-449 KiB/s and `socket buffer 8192`) look for `perf download:`. Send those lines and say whether it is an Old or a New 3DS: they say the KiB/s and
   how much time was spent saving. It should now say `socket buffer 32768`.
6. If error 28 (timeout) appears, send the `perf request failed:` line: it says which phase it got stuck in.
7. Press **B** halfway through the GodMode9 download. PASS: its card still says there is an update and the button downloads it again without
   checking again. With HOME: it goes to the menu without any dialog appearing first.

## Menu sounds

It does not write to the NAND; the switch writes `config.ini` on the SD. It needs `sdmc:/3ds/dspfirm.cdc` (README, "Menu sounds") and the
console volume turned up.

1. **Each sound.** Change page and app: a short tap. Press a button or "Yes": two rising notes. B or "No" in a dialog, or B in
   the log: two falling notes. Check with Wi-Fi off: a double low sound, only once.
2. **Silence where due.** At the end of the list, on a greyed-out button or on the page you are already on, nothing sounds.
3. **Hold down** in a long list. PASS: separate, soft taps, not a buzz.
4. **The switch.** Tap the note: grey and silent. Close and open the app: still off. Tap it again: green and it sounds.
5. **HOME and sleep.** Press HOME just as something sounds and go back; close the lid and open it. PASS: no note keeps ringing and the sounds
   still work.
6. **Without the file.** Rename `dspfirm.cdc` and open the app. PASS: everything works silently and `log.txt` has an `ndspInit` warning.
7. **Volume.** Compare it with the HOME Menu and say whether it is annoying, too quiet or some sound you do not like.
8. **CIA.** Repeat step 1 with `FirmSync.cia` installed: it uses a different permission for sound.

## GitHub token (optional)

1. Without the file, press **A**: on the bottom, "GitHub: N requests left" with N below 60.
2. Create the token (README, "GitHub requests and token"), save it in `sdmc:/3ds/firmsync/github-token.txt`, restart and press **A**: N is around 5,000.
   In `log.txt`: `GitHub: using the token of …`, and the token does not appear on any line.
3. Change one letter of the token, restart and press **A**: everything is checked the same and "Checked, but the GitHub token does not work" appears.

## 3D menus

It does not write to the NAND. You need a console with a 3D screen (3DS, 3DS XL, New 3DS or New 3DS XL).

1. With the 3D slider down, open FirmSync. PASS: the same as the previous version, with crisp text.
2. On the Apps page, raise the slider gradually. PASS: the rows sink a little, without narrowing, and the selected one stays in front, somewhat taller and lighter.
   The background stays flat. The letters soften, but keep their shape. Say whether the change is annoying.
3. Move the selection with the D-Pad, also holding it down. PASS: one row goes down while the other goes up, without looking doubled, and the one going up does not seem to shrink.
4. On the Firmware page: the two cards sink a little and their state labels stay in front.
5. Raise and lower the slider with the log open (SELECT), with a question on screen and during a download. PASS: nothing is cut off or hangs.
6. With the slider up, press HOME, go back, and exit with START. PASS: the HOME Menu and the app look right.
7. On an Old 2DS or a New 2DS XL nothing changes.
