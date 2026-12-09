# ROADMAP — FirmSync

Milestones from the spec ([`superpowers/specs/2026-12-09-firmsync-design.md`](superpowers/specs/2026-12-09-firmsync-design.md),
§ *Hitos*). Update this file in the same change that moves a milestone.

| # | Milestone | Status | Notes |
| --- | --- | --- | --- |
| 1 | Environment: README install guide, hello world `.3dsx`, `make cia`, CI + release assets | done (2026-12-09) | built locally and in CI; the release-attach job runs for the first time on the first published release |
| 2 | Research: `docs/RESEARCH.md` (spec § Paso 0) | written, waiting for the user | **stop and show the user** before milestone 3 |
| 3 | Pure logic + host tests (versions, FIRM, `gm9/` policy, config) | pending | mutation tool chosen here |
| 4 | Network: latest Luma and GM9 on screen, TLS verified | pending | |
| 5 | Update Luma on the SD through the safe-write function | pending | `docs/TESTING.md` starts here |
| 6 | Sync Luma to CTRNAND | pending | **writes NAND — needs the user's explicit go** |
| 7 | GodMode9: payload + `gm9/` folder policy | pending | **writes NAND (optional payload sync) — needs the user's explicit go** |
| 8 | Polish: configurable paths tested, log, error messages, user README | pending | |
| 9 | *(optional)* citro2d UI; Universal-Updater DB entry | pending | UI workflow rules revisited here |

## Waiting on the user

- Read `docs/RESEARCH.md`, above all its summary: Luma ≥ 12.0 already copies itself to CTRNAND, and
  the CTRNAND archive access contradicts 3dbrew (to be checked read-only on the console).
- Decide what "Sync Luma3DS SD -> CTRNAND" does now that Luma does it itself (RESEARCH § A).
- Decide whether updating Luma also updates `boot.3dsx` and `config/ssl/cacert.pem` (RESEARCH § 5).
- Hello world on the console or in an emulator: not run yet (no Azahar on this machine).
