# Milestone 8 (polish) and milestone 9 prep (Universal-DB entry) — plan

Spec: `docs/superpowers/specs/2026-12-09-firmsync-design.md`, Hitos 8 and 9. Brief from the coordinator: paths tested end to end,
clear errors, complete log, user README, Universal-DB entry **prepared, never submitted**. Milestone 7 (GodMode9 on the SD) is in
review on another branch: the parts that depend on it are done after it merges (merge `origin/main`, never rebase).

- [ ] 1. Configurable paths: host tests config -> plan for every path key (luma_install, ctrnand; gm9_install after the merge),
      refusals kept; sabotage row; one Azahar scenario with a renamed payload.
- [ ] 2. Error messages: audit every `FS_TR` error; fix what lacks the file, the code or the next step; EN/ES review; table
      before -> after; Azahar captures of the longest ones.
- [ ] 3. Log: one line per write, skip, conflict, refusal and error, with path and hashes or code; gaps closed; on-screen tail
      after rotation; no secrets.
- [ ] 4. README for the user (Spanish); developer build notes to `docs/DEVELOPMENT.md`.
- [ ] 5. Universal-DB entry under `docs/universal-db/` (their JSON format) plus the steps to submit; sources in FACTS.
- [ ] 6. Docs: ROADMAP 8 and 9, FACTS, FINDINGS, TESTING.
- [ ] 7. After the merge of milestone 7: GodMode9 paths tests, GodMode9 error/log audit, README GodMode9 flow.
- [ ] 8. Gates: `make test`, coverage, sabotage, check-writers + symbol scan, clean container `.3dsx` and `.cia`, review of the
      own diff against the checklist.
