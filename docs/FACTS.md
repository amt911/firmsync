# FACTS — FirmSync

This is the repo's **shared working memory between agents**. `AGENTS.md` § *Rules by topic*
(agent orchestration) makes it the file every agent reads when it starts and appends to when it
finishes, so the next one doesn't re-derive what this one already checked.

## What goes here

A fact earns its place if **all** of these hold:

- It was **verified against the repo or the running system** — read in the code, printed by the
  command, seen on the console. Not remembered, not inferred, not planned.
- A fresh agent starting cold would otherwise spend real time rediscovering it.
- It is a *fact*, not a decision. Decisions go in the spec or in `AGENTS.md` § *User decisions*.

Not here: gotchas that aren't deducible from the code (`docs/FINDINGS.md`), and the researched
answers about Luma3DS, GodMode9, libctru and 3dbrew (`docs/RESEARCH.md`, with sources). **This file
is allowed to go stale**; nothing should depend on it being complete.

## Format

Grouped by area, one line per fact, newest first inside its group. `verified:` says **how you
know** — `read <file>:<line>`, `ran <command>`, `sha256sum`. A line without it is a rumor.

---

## Toolchain & pinned inputs

- `devkitpro/devkitarm` image — digest
  `sha256:15b79ce75822c289538d8153da5fa7aafe5e6adc32ad8a575a197beca0f0761b`, created 2026-06-10.
  *(verified: `podman image inspect`, 2026-12-09)*
- makerom — `3DSGuy/Project_CTR` release `makerom-v0.19.0`, asset `makerom-v0.19.0-ubuntu_x86_64.zip`,
  SHA-256 `287b809dec064e0ad597e3d272c49ecb7eed41693d5ee6fef9d8a8aa24c2497e` (digest published by
  GitHub). *(verified: `gh api repos/3DSGuy/Project_CTR/releases/latest`, 2026-12-09)*
- `LICENSE` — canonical GPLv3 text from <https://www.gnu.org/licenses/gpl-3.0.txt>, SHA-256
  `3972dc9744f6499f0f9b2dbf76696f2ae7ad8af9b23dde66d6af86c9dfb36986`. *(verified: `sha256sum`,
  2026-12-09)*

## Commands that work here

- Nothing yet beyond `AGENTS.md` § *Commands*.
