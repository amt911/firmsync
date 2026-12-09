# Tests — stack, layers, conventions

> Part of `AGENTS.md`, kept in its own file so `AGENTS.md` fits the 32 KiB Codex reads by
> default. Its rules bind all the same: `AGENTS.md` lists the hard ones in *Rules by topic* and
> says when to read this file. Edit the rule here, not a copy of it.

## The three layers

| Layer | What it proves | Where it runs | Who runs it |
| --- | --- | --- | --- |
| **Host tests** (`make test`) | the pure logic in `src/core/`: version tags, FIRM validation, config + path whitelist, `state.json`, the `gm9/` policy | PC, plain gcc, no libctru | agent, CI |
| **Emulator** (Azahar) | the menu, navigation, screens and error messages | PC | agent or user — **UI only** |
| **Hardware** (`docs/TESTING.md`) | network + TLS, SD and CTRNAND writes, battery, HOME/sleep lock, the running Luma version | the user's console | **the user** |

The emulator is never evidence for the network, the battery or a CTRNAND write. A result from the
console exists only once the user has reported it (or sent `sdmc:/3ds/firmsync/log.txt`).

## Run before declaring done

| Change touches | Run before claiming success |
| --- | --- |
| `src/core/` or `tests/` | `make test` (and `make coverage` + `make mutation` before the PR) |
| any `src/*.c`, `include/`, `Makefile`, `resources/` | `tools/dkp.sh make` **and** `tools/dkp.sh make cia` from a clean tree |
| a safety check (FIRM validation, whitelist, safe write, `gm9/` policy) | the above **plus** its sabotage: break the check on purpose, see a test go red, restore |
| something that writes on the console | the above, then a `docs/TESTING.md` entry for the user — the agent does not mark it verified |

## Conventions

- **Tests are plain C**, one executable per area (`tests/test_version.c`, `tests/test_firm.c`, …),
  with a tiny assertion header in `tests/` — no framework dependency unless a milestone plan picks
  one and says why. A failing assertion prints file, line, expected and actual, and the run exits
  non-zero.
- **Expected values are written by hand.** A test never recomputes the expectation with the code
  under test (no "hash it with our `sha256()` and compare with our `sha256()`"): SHA-256 vectors come
  from a known source (FIPS 180 examples, `sha256sum` output pasted in), version orderings are listed
  literally.
- **Synthetic FIRMs only**: tests build FIRM images in memory (header + sections + their hashes) and
  then break exactly one property per case. No real firmware in the repo.
- **Filesystem logic gets a seam, not a mock framework**: the `gm9/` policy takes "what exists on the
  SD and its hash" as data and returns a plan (copy / overwrite / write `.new` / skip); the 3DS side
  executes the plan. The policy is tested; the executor is covered on hardware.
- **Coverage**: `make coverage` builds the host tests with `--coverage`, without sanitizers and at
  `-O0` (their instrumentation adds branches gcov would count), and runs gcovr: ≥ 80 % lines and
  branches over `src/core/`, and ≥ 90 % for **each** of `firm.c`, `paths.c`, `gm9_policy.c` (one
  gcovr call per file: `--fail-under-*` only looks at the total of its filter). Excluding something
  needs a written reason.
- **Mutation**: `make mutation` runs `tools/mutation.sh`: universalmutator mutants, pruned by a real
  compile, each run against the tests of its module and of the modules that include its header;
  score = (killed − timeouts) / valid ≥ 0.60. An empty run is a failure.
- **Sanitizers on in host tests** (`-fsanitize=address,undefined`) — parsers of untrusted input (INI,
  JSON, FIRM headers, tags) are exactly where an out-of-bounds read hides.
