# Test and build speed — measured

> Part of `AGENTS.md`, kept in its own file so `AGENTS.md` fits the 32 KiB Codex reads by
> default. Its rules bind all the same: `AGENTS.md` lists the hard ones in *Rules by topic* and
> says when to read this file. Edit the rule here, not a copy of it.

What is written here was **measured, not estimated** — with the date, the branch and how. Read it
before proposing a speed-up, and add to it when you measure something, **including what did not
help**: an idea that was tried and failed, written down with its numbers, is the one the next agent
won't spend an afternoon retrying.

## How to measure so the numbers mean something

- **Interleave** the two variants (base, branch, base, branch) and run each at least twice; a single
  pair is noise.
- **Same conditions:** inside the memory cgroup, same worker cap, build daemon stopped before each
  cold run (or warm for both), and **nothing else heavy running** — an idle Android emulator alone
  was measured eating ~5 cores, which invalidates any build timing taken next to it.
- **Measure where the time goes before cutting it.** The E2E tool's own run history (Maestro keeps
  14 days in `~/.maestro/tests`; Playwright's JSON/HTML report) says how many runs, how long and how
  many red — on the project these rules come from, the dominant term was relaunching the whole suite,
  not any single slow flow.

## Where the time goes

| Date | What | Runs | Time | Red |
| --- | --- | --- | --- | --- |
| 2026-12-09 | `make mutation`, all of `src/core/` (5057 valid mutants, 8 chunks of 40 in parallel) | 1 | 18 min 9 s | 0 (score 0.805) |
| 2026-12-09 | first mutation design: every mutant ran the whole `make test` (8 binaries relinked) | — | ~4 s per mutant, ~1 h projected | stopped |
| 2026-12-11 | `make mutation`, all of `src/core/`, box shared with another session (load ~7 of 24) | 1 | killed at the 1 h cap, no score | timed out |
| 2026-12-11 | 5 files (keep, config, state, ui_layout, ui_view): 13 771 valid mutants, 8 jobs | 1 | 90 min cap reached after keep + config (~5 300 analysed, ~60 per min): ~4 h projected for these 5 | timed out |
| 2026-12-11 | the same 3 files that were left, changed lines only (`--lines`, 762 mutants), 12 jobs | 1 | 9 min 28 s | 0 (score 0.73) |
| 2026-12-11 | `MUTATION_BASE=v0.3.4 tools/mutation.sh src/core/ui_view.c src/core/hash.c` (58 mutants, hash.c left out) | 1 | 28 s | 0 (score 0.79) |

## Before / after

| Task | Base | Branch | Δ |
| --- | --- | --- | --- |
| `make test` from clean (8 suites, ASan + UBSan) | 2.5 s | | |
| `make coverage` (rebuild with `--coverage`, gcovr) | 1.9 s | | |
| one mutant, own-module tests only, `-O0` | ~1.5 s | | |

## Tried and did NOT help — don't retry without new data

- Running every mutant against the full `make test`: ~4 s per mutant, about an hour for
  `src/core/` (2026-12-09). Replaced by own-module tests + chunks in parallel (18 min).
- Mutation testing in CI: not done — 18 min on 8 local workers would be 35+ min on GitHub's
  4 vCPUs on every push. It runs locally before a PR that touches `src/core/`.
