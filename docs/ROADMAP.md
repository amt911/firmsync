# ROADMAP — FirmSync

Milestones from the spec ([`superpowers/specs/2026-12-09-firmsync-design.md`](superpowers/specs/2026-12-09-firmsync-design.md),
§ *Hitos*). Update this file in the same change that moves a milestone.

| # | Milestone | Status | Notes |
| --- | --- | --- | --- |
| 1 | Environment: README install guide, hello world `.3dsx`, `make cia`, CI + release assets | done (2026-12-09) | built locally and in CI; the release-attach job runs for the first time on the first published release |
| 2 | Research: `docs/RESEARCH.md` (spec § Paso 0) | done (2026-12-09) | reviewed by the user; decisions in `AGENTS.md` § User decisions |
| 3 | Pure logic + host tests (versions, FIRM, `gm9/` policy, config) | done (2026-12-09) | 8 modules in `src/core/`; coverage and mutation gates; plan in `docs/superpowers/plans/` |
| 4 | Network: latest Luma and GM9 on screen, TLS verified | in review (`feat/network`) | also downloads, verifies and unpacks into `sdmc:/3ds/firmsync/tmp/`; hardware checklist in `docs/TESTING.md` |
| 4b | Extra homebrew apps from `apps.ini` (Anemone3DS and similar): check, install and update `.3dsx` | in review (`feat/apps`) | user request 2026-12-09; design in `docs/superpowers/specs/2026-12-09-extra-apps-design.md`; Apps page, confirmation, `state.json` records; steps in `docs/TESTING.md` § Apps |
| 4c | Apps from GitLab, Codeberg and Universal-DB | in review (`feat/app-sources`) | user request 2026-12-09; design § 1 in `docs/superpowers/specs/2026-12-09-apps-sources-cia-extras-design.md`; research in `docs/RESEARCH.md` § Apps: fuentes; steps in `docs/TESTING.md` § Apps |
| 4d | Apps as CIA too (`format = 3dsx \| cia \| both`), applications only | in review (`feat/app-cia`) | user OK 2026-12-09 for AM to write the ticket to NAND `ticket.db`; design § 2; steps in `docs/TESTING.md` § Apps — CIA; real-console test by the user pending |
| 4e | Per-app extra files from `sdmc:/3ds/firmsync/extras/<app>/` | in review (`feat/app-extras`) | user request 2026-12-09; design § 3; steps in `docs/TESTING.md` § Apps — extras; real-console test by the user pending |
| 4f | Universal-DB browser: search from the app, add to `apps.ini`, remove, install everything missing | in review (`feat/udb-browser`) | user approval 2026-12-09 ("Me parece bien"); design § 1 in `docs/superpowers/specs/2026-12-09-udb-browser-self-update-design.md`; steps in `docs/TESTING.md` § Apps — Universal-DB browser; real-console test by the user pending |
| 4g | FirmSync updates itself: checks its own release with the same A press, replaces its `.3dsx` (safe write, `.bak`) or installs its CIA over itself (AM, own title only) | in review (`feat/self-update`) | user approval 2026-12-09 ("que se actualice la propia app"); design § 2 in `docs/superpowers/specs/2026-12-09-udb-browser-self-update-design.md`; steps in `docs/TESTING.md` § Autoactualización; no release is published yet, so the real-console test by the user waits for the first one |
| 5 | Update Luma on the SD through the safe-write function | pending | From the milestone 4 review: remove the old `.bak` only once the new backup exists; clear or mark `tmp/` so a partial download is never installed; ask before installing a tag that does not parse; rotate `log.txt` |
| 6 | Sync Luma **and the GodMode9 payload** to CTRNAND | pending | **writes NAND — needs the user's explicit go**; GM9 added by the user 2026-12-09 |
| 7 | GodMode9: SD payload + `gm9/` folder policy | pending | SD only now (the CTRNAND copy moved to 6) |
| 8 | Polish: configurable paths tested, log, error messages, user README | pending | |
| 9 | *(optional)* citro2d UI; Universal-Updater DB entry | UI moved up (user, 2026-12-09): style "A · Noche" on `feat/ui-citro2d`, English/Spanish | UDB entry still pending |

## Waiting on the user

- Hello world on the console or in an emulator: not run yet (no Azahar on this machine).
