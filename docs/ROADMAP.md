# ROADMAP — FirmSync

Milestones from the spec ([`superpowers/specs/2026-12-09-firmsync-design.md`](superpowers/specs/2026-12-09-firmsync-design.md),
§ *Hitos*). Update this file in the same change that moves a milestone.

| # | Milestone | Status | Notes |
| --- | --- | --- | --- |
| 1 | Environment: README install guide, hello world `.3dsx`, `make cia`, CI + release assets | done (2026-12-09) | built locally and in CI; the release-attach job runs for the first time on the first published release |
| 2 | Research: `docs/RESEARCH.md` (spec § Paso 0) | done (2026-12-09) | reviewed by the user; decisions in `AGENTS.md` § User decisions |
| 3 | Pure logic + host tests (versions, FIRM, `gm9/` policy, config) | done (2026-12-09) | 8 modules in `src/core/`; coverage and mutation gates; plan in `docs/superpowers/plans/` |
| 4 | Network: latest Luma and GM9 on screen, TLS verified | done (#4, #5) | also downloads, verifies and unpacks into `sdmc:/3ds/firmsync/tmp/`; hardware checklist in `docs/TESTING.md` |
| 4b | Extra homebrew apps from `apps.ini` (Anemone3DS and similar): check, install and update `.3dsx` | done (#6) | user request 2026-12-09; design in `docs/superpowers/specs/2026-12-09-extra-apps-design.md`; Apps page, confirmation, `state.json` records; steps in `docs/TESTING.md` § Apps |
| 4c | Apps from GitLab, Codeberg and Universal-DB | done (#7) | user request 2026-12-09; design § 1 in `docs/superpowers/specs/2026-12-09-apps-sources-cia-extras-design.md`; research in `docs/RESEARCH.md` § Apps: sources; steps in `docs/TESTING.md` § Apps |
| 4d | Apps as CIA too (`format = 3dsx \| cia \| both`), applications only | done (#9) | user OK 2026-12-09 for AM to write the ticket to NAND `ticket.db`; design § 2; steps in `docs/TESTING.md` § Apps — CIA; real-console test by the user pending |
| 4e | Per-app extra files from `sdmc:/3ds/firmsync/extras/<app>/` | done (#10) | user request 2026-12-09; design § 3; steps in `docs/TESTING.md` § Apps — extras; real-console test by the user pending |
| 4f | Universal-DB browser: search from the app, add to `apps.ini`, remove, install everything missing | done (#11) | user approval 2026-12-09 ("Me parece bien"); design § 1 in `docs/superpowers/specs/2026-12-09-udb-browser-self-update-design.md`; steps in `docs/TESTING.md` § Apps — Universal-DB browser; real-console test by the user pending |
| 4g | FirmSync updates itself: checks its own release with the same A press, replaces its `.3dsx` (safe write, `.bak`) or installs its CIA over itself (AM, own title only) | done (#12) | user approval 2026-12-09 ("que se actualice la propia app"); design § 2 in `docs/superpowers/specs/2026-12-09-udb-browser-self-update-design.md`; steps in `docs/TESTING.md` § Self-update; real-console test: `v0.1.0` to `v0.2.0` |
| 5 | Install Luma on the SD through the safe-write function | done (#14) | `X` downloads and installs (`boot.3dsx`, `cacert.pem`, `boot.firm` last) after one confirmation, a second one for older / same version / unparsed tag, refusal for a non-Luma SD `boot.firm`; ready marker in `tmp/`; `.bak` rotation planned by `core/writeplan`; `log.txt` rotation; no CTRNAND write |
| 6 | Sync Luma **and the GodMode9 payload** to CTRNAND | done (#15, #20); the user reports the copy works on a console (v0.2.1, 2026-12-10) | user's explicit go for NAND writes 2026-12-10; read-only compare on every check, `Y` copies after a confirmation per file (two if forced), `.tmp` -> verify -> `.bak` rotation (`core/writeplan`) -> rename; whitelist `/boot.firm` and `/rw/luma/*.firm`; steps in `docs/TESTING.md` § Milestone 6; **the real-console test is the user's** |
| 7 | GodMode9: SD payload + `gm9/` folder policy | done (#16) | `L` downloads and installs: `gm9/` files by the spec's table (copy / overwrite when untouched / `<file>.new` + conflict / skip), never a delete, payload last; marker lists the whole release; `state.json` keeps the release hashes; SD only (the CTRNAND copy is 6) |
| 8 | Polish: configurable paths tested, log, error messages, user README | done (#17) | config -> plan mappings for Luma, CTRNAND and GodMode9 live in core and are tested field by field (`fs_luma_input_from_config`, `fs_cn_paths_from_config`, `fs_gm9_input_from_config`); error strings carry the file, the code (`fs_io_fail`) and the next step, long paths are shortened so the hint survives, `make audit-strings` checks every `FS_TR` pair; refusals and rename failures are logged, the log page shows `log.old.txt` after a rotation; Spanish user README, build notes in `docs/DEVELOPMENT.md`; Azahar scenarios P, Q, R |
| 9 | *(optional)* citro2d UI; Universal-Updater DB entry | UI done (#3, #5): style "A · Noche", English/Spanish | UDB entry prepared in `docs/universal-db/`; submission is the user's (hand-written PR, hardware test first) |

## Releases and console feedback (2026-12-10)

The user asked for a release at every step ("en cada paso genera versión"). Each release is published by the agent.

- **`v0.1.0` and `v0.2.0`:** milestones 1–8.
- **`v0.2.1` (#20):** Y is lit whenever CTRNAND differs from the SD, and a refused copy says why. The user reports that the
  CTRNAND copy now works on their console.
- **`v0.2.2` (#21):** CIA installs ask whether the SD title database exists before creating it. On the console, v0.2.1's
  self-update had stopped at `AM_InitializeExternalTitleDatabase` (`0xC8A0802D`). The fix's console test is the user's.

## Next, in the user's order

1. **`v0.2.3`:** long log lines wrapped on the log page (`fix/log-wrap`). Published.
   **`v0.2.4`:** real Apps status for CIAs installed by other tools, so L installs the missing ones (`fix/app-status`, #23).
   Published; works on the user's console (user, 2026-12-10: "funciona bien").
2. **`v0.3.0`:** apps released as a `.zip`, for Nimbus (`docs/superpowers/specs/2026-12-10-zip-apps-design.md`).
   Then **open_agb_firm in `apps.ini`** (user, 2026-12-29), on `feat/payload-apps`: `payload = <file>.firm`, `.7z` archives, SD only. Design
   `docs/superpowers/specs/2026-12-29-payload-apps-design.md`; console steps `docs/TESTING.md` § Apps — open_agb_firm (the user's to do).
3. **Crisp text:** bundled Noto Sans bitmap fonts drawn 1:1 (`feat/crisp-text`).
4. **Universal-DB icons:** shown while searching. Done on branch `feat/udb-icons` (steps in `docs/TESTING.md` § Universal-DB icons; console test by the user pending).
5. **A non-blocking update check:** the app must not look frozen while it checks (user, 2026-12-10: "al final de todo eso").
   Done on `feat/check-progress`: the check shows the current item, a bar and a spinner, and B cancels it; the console test steps are in
   `docs/TESTING.md`.
6. **Sharper icons, boxes and logo, with animations** (user, 2026-12-10: "los iconos y recuadros, así como el logo dentro de la
   app, están demasiado pixelados y no tiene animaciones… para el final"). Done on `feat/ui-polish` (design
   `docs/superpowers/specs/2026-12-11-ui-polish-design.md`): anti-aliased sprite atlas for discs, rings, marks and the logo; motion
   from `osGetTime()` (page slide, selection glide, smooth scroll, pill cross-fade and pulse, progress follow, pressed state,
   dialog and picker entrance). Console steps in `docs/TESTING.md` § Edges and animations.
7. **Text still slightly blurry on `v0.3.4`** (user, 2026-12-11). Done on `fix/text-blur` for `v0.5.1`: the baked glyphs' faint
   anti-aliasing fringe is cut and their edges stretched (`tools/sharpen-fonts.py`, `docs/FINDINGS.md`); console check in
   `docs/TESTING.md` § Crisp text.
8. **Kept settings, done for `v0.4.0`** (user, 2026-12-11, option A; `feat/keep-settings`): `apps.ini` `keep = <paths>` saves each app's
   settings files into `extras/<app>/` and puts them back, both ways, after every check and after each install or update; a
   conflict is asked once per app (A "Use saved", X "Keep this console's", B "Later"). Design
   `docs/superpowers/specs/2026-12-11-keep-settings-design.md`; console steps in `docs/TESTING.md` § Kept settings (keep);
   emulator scenarios `tools/azahar/keep-scenarios.sh` (UI and file flow only; the console test is the user's).
9. **`v0.5.0`: the UI polish** (item 6, branch `feat/ui-polish`), after `v0.4.0`. Done; item 7 followed as `v0.5.1`.
10. **`v0.5.2`: the CIA title version.** Every CIA up to v0.5.1 kept only the micro number (makerom 0.19.0 bug, `docs/FINDINGS.md`),
   so the self-update from the v0.3.4 CIA was refused as a downgrade. Patched makerom, and `make cia` checks the version.
   Console step: `docs/TESTING.md` § Self-update, step 8.
11. **`v0.6.0`: navigate while busy, FirmSync's own check at launch** (user, 2026-12-11, "me vale"). Design
   `docs/superpowers/specs/2026-12-11-busy-nav-self-launch-design.md`: the progress callbacks move the page and the Apps
   selection (`fs_ui_pick_busy`, no threads); FirmSync's release is asked once at start-up and offered at once, no longer by A.
   Console steps: `docs/TESTING.md` § Navigate while busy and § Self-update.
12. **Performance of the check** (user, 2026-12-23: "es al comprobar, va mal, al moverme faltan animaciones también"). Done on
   `feat/perf-sound`: requests, hashes and large parses on one worker thread, connections kept between requests, text laid out once,
   full speed on a New 3DS, held D-pad repeats, a `perf` log line. Design `docs/superpowers/specs/2026-12-23-performance-sound-design.md`;
   console steps `docs/TESTING.md` § Performance: before and after (not timed on a console yet). Merged (#36).
13. **Menu sounds** (user, 2026-12-23: "que tuviera algo de sonido al moverse por los menus"). Done on `feat/menu-sounds`: move, accept,
   back and error cues, a switch in the bottom bar, `[general] sound`. Same design, section 5; console steps `docs/TESTING.md`
   § Menu sounds (how it sounds on a console: the user's to say).
14. **`v0.7.1`: kept settings for apps another tool installed** (user, 2026-12-29: cloudpoint's `user.key` was never saved). Done on
   `fix/keep-adopted-cia` (`docs/FINDINGS.md`); console step `docs/TESTING.md` § Kept settings (keep), step 8.
17. **Optional GitHub token** (user, 2026-12-29: "lo del token de github me parece bien"). Done on `feat/github-token`: 5000 requests an hour
   instead of 60. Design `docs/superpowers/specs/2026-12-29-github-token-design.md`; console steps `docs/TESTING.md` § GitHub token.
15. **Sharper text** (user, 2026-12-29: "mucho más nítido… se sigue viendo tan pixelado"). Done on `feat/wide-text`: 800 px top screen
   (not on the Old 2DS), larger text on the touch screen, full anti-aliasing. Design
   `docs/superpowers/specs/2026-12-29-wide-text-design.md`; console steps `docs/TESTING.md` § Crisp text, 7-9 (the user's to do).
16. **A zip app another tool installed is recognised** (user, 2026-12-29: Nimbus "me dice que no está instalado… ya está a la última
   versión"). Done on `fix/zip-installed-elsewhere` (`docs/FINDINGS.md`); console step `docs/TESTING.md` § Apps — zip installed by another tool.
18. **Faster downloads** (user, 2026-12-29: "la velocidad de descarga es insufrible"). On `fix/download-speed` (`docs/FINDINGS.md`); how
   much it gains is only known on a console: `docs/TESTING.md` § Download speed.
19. **Large zips: Vapecord** (user, 2026-12-29: "venga vale"). On `feat/large-zips`, with the larger receive buffer of item 18: a zip app may
   have 480 files, 8 MiB each, 32 MiB together. Design `docs/superpowers/specs/2026-12-29-large-zips-design.md`; console steps
   `docs/TESTING.md` § Apps — a large zip.
20. **Half-done zip installs** (user, 2026-12-30: "arreglalo venga"). On `fix/zip-half-done`: `docs/FINDINGS.md`, § Marking a half-done install.
21. **3D menus** (user, 2026-12-30: "ponte con el 3d"). On `feat/menu-3d`: with the 3D slider up the selected row stands out, and the text goes back to
    400 px (the console has one or the other). Design `docs/superpowers/specs/2026-12-30-menu-3d-design.md`; how the depth looks is the user's to
    say: `docs/TESTING.md` § 3D menus.
22. **What a cancel leaves behind** (user, 2026-12-30: "arregla los detalles menores"). On `fix/cancel-details`: a cancelled Luma3DS or GodMode9
    download can be started again at once, no dialog opens after a HOME press, and a reinstall that changed nothing leaves no mark.
23. **Deeper 3D** (user, 2026-12-30, after trying it on a console). On `feat/deeper-3d`: rows sink, the selected one comes out further and grows, dots
    behind, and 3D keeps the 800 px mode's letters. Replaces item 21's depths and its "text goes back to 400 px". Pending: the user's console.
24. **mGBA** (user, 2026-12-30: "también quiero que añadas mgba"). On `feat/zip-only-cia`: `only_cia = true` installs an archive's CIA and leaves its
    files out. Real release installed in the emulator. Pending: the user's console.
25. **3D without dots or narrow rows** (user, 2026-12-30, after v0.12.0 on a console). On `fix/3d-rework`: last section of the 3D design. The
    user tried two test builds on a console and chose the softer one (B).
26. **English as the main language** (user, 2026-12-30). On `docs/english`: README, TESTING, RESEARCH, DEVELOPMENT and the Universal-DB notes, the published
    release notes and the repository's description. The app keeps both languages. The specs keep the user's own words.
27. **Update all** (user, 2026-12-30: "me parece bien"). On `feat/update-all`: L on the Apps page updates every installed app that has an update; with none
    it installs what is missing, as before. Design `docs/superpowers/specs/2026-12-30-update-all-notes-design.md`; console steps `docs/TESTING.md`
    § Apps — update all.
28. **Release notes** (user, 2026-12-30: "me parece bien"). On `feat/release-notes`: the question before an update of an app, Luma3DS or GodMode9 has
    a "What's new" button (X). Same design as item 27, section 2; console steps `docs/TESTING.md` § Release notes.
