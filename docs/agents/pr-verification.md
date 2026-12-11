# Agentic PR verification (MANDATORY on every PR)

> Part of `AGENTS.md`, kept in its own file so `AGENTS.md` fits the 32 KiB Codex reads by
> default. Its rules bind all the same: `AGENTS.md` lists the hard ones in *Rules by topic* and
> says when to read this file. Edit the rule here, not a copy of it.

## Agentic PR verification (MANDATORY on every PR)

**Every PR MUST be verified before merge, and the verdict MUST be posted as a PR comment**
(`gh pr comment`). Running the pass and posting the verdict is **not optional**. The pass never
merges; it waits for the user.

There is no running app an agent can drive here — the product runs on the user's console — so the
"drive the app" engine of the template becomes this checklist, run from a **clean checkout of the PR
branch** (its own worktree):

1. **Build from clean** in the pinned container: `tools/dkp.sh make clean`, `tools/dkp.sh make`,
   `tools/dkp.sh make cia`. Report the size and SHA-256 of `FirmSync.3dsx` and `FirmSync.cia`.
2. **Host tests**: `make test` and `make coverage` — the counts and the coverage of `src/core/`
   against the gate; when the PR touches `src/core/`, also mutation over the lines it changed:
   `MUTATION_BASE=origin/main make mutation` (inside the memory cgroup; not run by CI) with its score. The
   whole of `src/core/` now takes hours ([measured](test-build-speed.md)): run it only when asked.
3. **Sabotage every safety check the PR touched**: disable it, show which test goes red, restore. A
   check that no test catches is a finding.
4. **Read the diff against `AGENTS.md` § *Console safety***: any write outside the safe-write
   function, a path outside the whitelist, TLS verification weakened, a `gm9/` deletion, a config
   value that silently overrides another, a NAND write without confirmation. Any of these is a
   blocking finding in the verdict.
5. **Structure**: what the diff does to the
   [Design principles](design-principles.md#design-principles--solid-applied-with-judgement) — a
   `<3ds.h>` include creeping into `src/core/`, a second copy of a helper, a speculative abstraction.
6. **Hardware**: list the `docs/TESTING.md` steps this PR needs on the console and say plainly that
   they are **pending the user** unless the user has already reported them. Never "verified on
   hardware" from the emulator.

The verdict is advisory — it never merges and never vetoes on its own — but producing it on every PR
is required. **Trigger:** right after the PR exists; in "normal mode" the user opens the PR and the
agent runs the pass and comments (no push needed); in "modo desatendido" the agent pushes its branch,
opens the PR and runs the pass itself.
