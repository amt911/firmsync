# Milestone 3 — Pure logic with host tests: implementation plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Every piece of FirmSync logic that does not need the console (SHA-256, version tags, FIRM
validation, path rules, `config.ini`, `state.json`, the `gm9/` policy, UTF-8 → CP437 text), built as
plain C in `src/core/`, tested on the PC with `make test`, with coverage and mutation gates.

**Architecture:** `src/core/*.c` + `include/core/*.h` never include `<3ds.h>`; they compile both in the
3DS build (devkitARM) and in a host build (system gcc, ASan + UBSan) that links them with
`tests/test_*.c`. Vendored code lives in `lib/` (B-Con SHA-256, cJSON). IO stays out: functions take
buffers and plain structs and return results; the 3DS side (later milestones) reads files and acts.
Parsing the GitHub API JSON is pure too, but lands in milestone 4 next to the code that uses it.

**Tech Stack:** C99, gcc (host) and devkitARM r68 + libctru 2.7.1 (3DS), B-Con `sha256.c`, cJSON
v1.7.19, gcovr 8.9, universalmutator 1.14.1.

**Spec:** `docs/superpowers/specs/2026-12-09-firmsync-design.md`, read together with
`docs/RESEARCH.md` (wins where they differ) and `AGENTS.md` § *User decisions*.

## Global Constraints

- C99, `-Wall -Wextra -Werror` in both builds; vendored code (`lib/`) compiles with its own flags,
  never edited in place.
- No mutable globals in `src/core/`. No `malloc` except where a function's contract says the caller
  frees (only `fs_state_serialize`).
- `src/core/` never includes `<3ds.h>` (the host build proves it).
- User-facing strings (error messages) in Spanish, UTF-8 in the source; identifiers, comments,
  commits in English. Public names prefixed `fs_` / `FS_`.
- Expected values in tests are literals written by hand (SHA-256 from FIPS 180-2 or `sha256sum`),
  never recomputed with the code under test.
- Every safety check (FIRM rules, path rules, policy rows, config rejections) has a test built to
  break exactly that check, and is seen failing once (sabotage step in its task).
- Gates: coverage ≥ 80 % lines and branches over `src/core/`, ≥ 90 % for `firm.c`, `paths.c`,
  `gm9_policy.c`; mutation score ≥ 60 % over `src/core/`.
- Heavy runs (`make coverage`, `make mutation`) inside
  `systemd-run --user --scope -p MemoryHigh=5G -p MemoryMax=6G -p MemorySwapMax=0`.

## Review Focus

1. **`config.ini` edited on Windows** — CRLF line endings and a UTF-8 BOM must parse exactly like
   LF/no BOM. Test in Task 7.
2. **Sloppy paths in `config.ini`** — trailing spaces are trimmed; `sdmc://boot.firm`,
   `sdmc:/luma/../boot.firm`, `/RW/luma/x.firm`, `/rw/luma/`, `/boot.firm.bak` are rejected with a
   message naming the key, never accepted as some other path. Tests in Tasks 5 and 7.
3. **Truncated or empty download** — a FIRM cut inside a section, a 0-byte or 0x1FF-byte buffer and a
   header claiming 4 GiB sections are rejected with a result code, no read past the buffer (ASan
   proves it). Tests in Task 4.
4. **`state.json` half-written by a power cut, or from a newer FirmSync** — parse fails with an
   error; the caller's documented fallback is "no previous state", which makes the policy write
   `.new` files instead of overwriting. Tests in Tasks 8 and 9.
5. **Odd tags** — `v1.9.3pre1`, `v13.5-hotfix`, `13.5` (no `v`), `v13`, `v13.5.1.2`, `v65536.0`,
   empty: parsed or reported unknown by fixed rules; an unknown tag is never "newer". Tests in Task 3.

---

### Task 1: Host test harness, SHA-256, CI job

**Files:**
- Create: `lib/sha256/sha256.c`, `lib/sha256/sha256.h` (B-Con `crypto-algorithms` commit
  `cfbde48414baacf51fc7c74f275190881f037d32`, public domain), `lib/sha256/VERSION`, `lib/sha256/README.md`
  (source URL, commit, licence line)
- Create: `include/core/hash.h`, `src/core/hash.c`
- Create: `tests/check.h`, `tests/test_hash.c`
- Modify: `Makefile` (host goals + 3DS `SOURCES`), `.github/workflows/build.yml` (job `host-tests`)

**Interfaces:**
- Produces:
  - `void fs_sha256(const uint8_t *data, size_t len, uint8_t out[32]);`
  - `void fs_sha256_to_hex(const uint8_t digest[32], char out[65]);` (lowercase, NUL-terminated)
  - `bool fs_sha256_from_hex(const char *hex, uint8_t out[32]);` (exactly 64 hex chars, either case)
  - `tests/check.h`: `CHECK(cond)`, `CHECK_EQ_INT(a, b)`, `CHECK_EQ_STR(a, b)`, `CHECK_EQ_MEM(a, b, n)`
    print file:line, expected and actual, count failures; `CHECK_DONE()` returns non-zero if any
    failed. Never `assert()` (vanishes under `-DNDEBUG`).
  - `make test` / `make test-<name>` (host only, no `DEVKITARM` needed).

- [ ] **Step 1:** Vendor B-Con `sha256.c/.h` at the commit above (download into a new scratch dir,
  copy the two files, write `VERSION` = commit and `README.md`).
- [ ] **Step 2: Write the failing test** `tests/test_hash.c`:
  - `fs_sha256("", 0)` → hex `e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855`
  - `"abc"` → `ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad`
  - `"abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq"` →
    `248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1`
  - one million `'a'` → `cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0`
  - `fs_sha256_from_hex` round-trips the `"abc"` digest; rejects 63 chars, 65 chars, a `g`, a
    leading space; accepts uppercase.
- [ ] **Step 3: Makefile host goals.** Host goals: `test`, `test-%`, `coverage`, `mutation`,
  `firmcheck`, `host-clean`. When every goal on the command line is a host goal, skip the
  `DEVKITARM` check and the `3ds_rules` include; mixing host and 3DS goals in one call is an error
  with a message. Host flags: `HOSTCC ?= cc`,
  `-std=c99 -Wall -Wextra -Werror -g -O1 -fno-omit-frame-pointer -fsanitize=address,undefined
  -Iinclude -Ilib/sha256 -Ilib/cJSON`; vendored `.c` files compiled without `-Werror`. Binaries go to
  `build/host/`; `make test` builds every `tests/test_*.c` against all of `src/core/*.c` + vendored
  sources and runs them, failing on the first non-zero exit. 3DS side: `SOURCES := src src/core
  lib/sha256` (cJSON added in Task 8), `INCLUDES := include lib/sha256`.
- [ ] **Step 4:** `make test-hash` → FAIL (undefined `fs_sha256`).
- [ ] **Step 5:** Implement `src/core/hash.c` over B-Con's `sha256_init/update/final`.
- [ ] **Step 6:** `make test` → PASS; `tools/dkp.sh make` → builds (core compiled for ARM, `-Werror`).
- [ ] **Step 7: Sabotage:** flip one hex digit in the expected `"abc"` digest → `make test` FAILS
  with file:line and both values; restore.
- [ ] **Step 8: CI:** job `host-tests` on `ubuntu-latest` (no container): checkout (pinned SHA as in
  `build`), `make test`. Runs on the same triggers as `build`.
- [ ] **Step 9: Commit** `build(core): host test harness and vendored SHA-256`.

### Task 2: Build against libctru 2.7.1

**Files:**
- Create: `tools/dkp-setup.sh` (runs **inside** the container)
- Modify: `tools/dkp.sh`, `.github/workflows/build.yml`, `docs/FACTS.md`, `docs/FINDINGS.md` if
  something bites

**Interfaces:**
- Produces: `tools/dkp-setup.sh` — `dkp-pacman -Sy`, `dkp-pacman -Sw --noconfirm libctru`, check the
  cached `libctru-2.7.1-1-any.pkg.tar.zst` against SHA-256
  `cb47403414c9b1c4f6655d142d424f281b01694b10eb1265a435ef5ae51f9fb3` (fail closed: a newer libctru
  in the repo means a mismatch and an error telling the human to re-pin), then
  `dkp-pacman -U --noconfirm` on that file. Idempotent: exits 0 at once if `dkp-pacman -Q libctru`
  already says `2.7.1-1`.
- `tools/dkp.sh`: builds once, and reuses, a local image `firmsync-dkp:<first 12 hex of
  sha256(tools/dkp-setup.sh)>` from the pinned digest + `tools/dkp-setup.sh` (podman/docker build with
  an inline Containerfile), then runs the command in it.
- CI `build` job: first step after checkout runs `tools/dkp-setup.sh`.

- [ ] **Step 1:** Write `tools/dkp-setup.sh`; run it in a throwaway container → `libctru 2.7.1-1`.
- [ ] **Step 2: Sabotage:** change one hex digit of the pinned hash → the script fails with the
  re-pin message; restore.
- [ ] **Step 3:** Wire `tools/dkp.sh`; `tools/dkp.sh dkp-pacman -Q libctru` → `libctru 2.7.1-1`;
  `tools/dkp.sh make clean && tools/dkp.sh make && tools/dkp.sh make cia` → both built.
- [ ] **Step 4:** Wire CI; push happens at the end of the milestone (see Task 11).
- [ ] **Step 5:** `docs/FACTS.md`: the libctru pin (version, SHA-256, verified how).
- [ ] **Step 6: Commit** `build: pin libctru 2.7.1 on top of the devkitARM image`.

### Task 3: Version tags

**Files:** Create `include/core/version.h`, `src/core/version.c`, `tests/test_version.c`

**Interfaces:**
- Produces:
  - `typedef struct { uint16_t major, minor, patch; uint8_t nparts; } fs_version_t;` (`nparts` 2 or 3)
  - `bool fs_version_parse(const char *tag, fs_version_t *out);` — optional leading `v`, then 2 or 3
    dot-separated decimal parts, each 0–65535, no sign, nothing before or after. Everything else →
    `false` (= "desconocida"; the caller asks for confirmation, spec § Red). Suffixes such as the
    dev-build `-abcdef12` are handled by `fs_find_version_after` (Task 4), not here.
  - `int fs_version_compare(const fs_version_t *a, const fs_version_t *b);` → −1/0/1 by
    major, minor, patch (`13.5` == `13.5.0`).
  - `fs_version_t fs_version_from_luma(uint32_t packed);` — `(packed>>24)`, `(packed>>16)&0xFF`,
    `(packed>>8)&0xFF`, `nparts = 3`.
  - `void fs_version_format(const fs_version_t *v, char *buf, size_t n);` → `v13.5` / `v13.3.2`
    (as many parts as parsed; `from_luma` prints 3).

- [ ] **Step 1: Failing tests** `test_version.c`:
  - parse: `v13.3.2`→13.3.2/3; `v13.5`→13.5.0/2; `13.5`→ok; `v2.2.3`→ok; `v256.0`→ok;
    rejected: `""`, `"v"`, `"v13"`, `"v13.5.1.2"`, `"v1.9.3pre1"`, `"v13.5-hotfix"`,
    `"v13.5-abcdef12"`, `"v13.5-"`, `"vv13.5"`,
    `" v13.5"`, `"v13..5"`, `"v13.5."`, `"v65536.0"`, `"v-1.0"`, `NULL`.
  - compare: `v13.5` > `v13.4.9`; `v13.5` == `v13.5.0`; `v2.10.0` > `v2.9.9`; `v12.0` < `v13.0`.
  - `fs_version_from_luma(0x0D050000)` → 13.5.0; `0x0D030200` → 13.3.2; format → `v13.5.0`.
- [ ] **Step 2:** `make test-version` → FAIL.
- [ ] **Step 3:** Implement.
- [ ] **Step 4:** `make test` → PASS.
- [ ] **Step 5: Sabotage:** make `compare` ignore `patch` → a test fails; restore.
- [ ] **Step 6: Commit** `feat(core): parse and compare release tags`.

### Task 4: FIRM validation and embedded version strings

**Files:** Create `include/core/firm.h`, `src/core/firm.c`, `tests/test_firm.c`,
`tests/firm_builder.h` + `tests/firm_builder.c` (builds synthetic FIRMs in memory), `tools/firmcheck.c`

**Interfaces:**
- Consumes: `fs_sha256` (Task 1), `fs_version_t`, `fs_version_parse` (Task 3).
- Produces:
  - `typedef enum { FS_FIRM_OK = 0, FS_FIRM_ERR_SIZE, FS_FIRM_ERR_MAGIC, FS_FIRM_ERR_NO_SECTIONS,
    FS_FIRM_ERR_SECTION_OFFSET, FS_FIRM_ERR_SECTION_ALIGN, FS_FIRM_ERR_SECTION_BOUNDS,
    FS_FIRM_ERR_SECTION_ADDRESS, FS_FIRM_ERR_SECTION_HASH, FS_FIRM_ERR_ENTRYPOINT,
    FS_FIRM_ERR_BOOT9STRAP } fs_firm_result;`
  - `fs_firm_result fs_firm_validate(const uint8_t *data, size_t size, int *bad_section);`
    (`bad_section` = 0–3 for section errors, −1 otherwise; may be NULL)
  - `const char *fs_firm_result_message(fs_firm_result r);` — Spanish, one line each.
  - `bool fs_find_version_after(const uint8_t *data, size_t size, const char *prefix, fs_version_t *out);`
    — scans every occurrence of `prefix`; the bytes right after it up to the first byte that is not
    `[0-9.]` must parse with `fs_version_parse` and be followed by `' '`, `'-'` or `'\0'`; first
    match wins. Callers use `"Luma3DS v"` and `"GodMode9 v"` (RESEARCH § 3).
  - `tools/firmcheck.c` + `make firmcheck` → `build/host/firmcheck <file>…` prints
    `<file>: OK` or the message, exit 1 on any failure.

Rules, in this order (RESEARCH § 4; little-endian u32 fields):
1. `size < 0x200` or `size > 0x400000` → `ERR_SIZE`. Magic ≠ `FIRM` → `ERR_MAGIC`.
2. Bytes 0x3D–0x3F == `'B','9','S'` → `ERR_BOOT9STRAP`.
3. For each section with `size != 0`: `offset < 0x200` → `ERR_SECTION_OFFSET`; `offset % 0x200`,
   `size % 0x200` or `address % 4` ≠ 0 → `ERR_SECTION_ALIGN`; `offset + size` overflows or > file size
   → `ERR_SECTION_BOUNDS`; `[address, address+size]` (overflow-checked) not inside one of
   `0x08000040–0x08100000`, `0x18000000–0x18600000`, `0x1FF00000–0x1FFFFC00`, `0x20000000–0x27FFFA00`
   → `ERR_SECTION_ADDRESS`; SHA-256 of the bytes ≠ header hash → `ERR_SECTION_HASH`.
4. No non-empty section → `ERR_NO_SECTIONS`. ARM9 entry = 0 or not inside a section, or ARM11 entry
   ≠ 0 and not inside a section → `ERR_ENTRYPOINT`.

- [ ] **Step 1: Builder.** `firm_builder` builds a FIRM with up to 4 sections from
  `{address, size, fill_byte}` plus entrypoints, computes offsets (0x200-aligned, contiguous) and
  section hashes, and lets a test poke any byte afterwards. Two presets copy the layouts of the real
  releases: Luma v13.5 (`0x18180000/0x2A600`, `0x1FF80000/0x800`, `0x08006000/0x18A00`,
  `0x18000000/0x7800`, ARM9 entry `0x08006000`, ARM11 entry `0x1FF80000`) and GM9 v2.2.3
  (`0x08000040/0x73C00`, `0x080A0000/0x39800`, `0x1FF80000/0x4000`, empty 4th; ARM9 entry
  `0x08000070`, ARM11 entry `0x1FF81DC0`).
- [ ] **Step 2: Failing tests** `test_firm.c`, one per rule: both presets → `OK`; empty buffer,
  0x1FF bytes, 0x400001 bytes → `ERR_SIZE`; `FIRN` → `ERR_MAGIC`; `B9S` marker → `ERR_BOOT9STRAP`;
  offset 0x100 → `ERR_SECTION_OFFSET`; size 0x201, offset 0x210, address 0x18000002 →
  `ERR_SECTION_ALIGN`; buffer cut 0x200 bytes into section 2, and size `0xFFFFFE00` →
  `ERR_SECTION_BOUNDS` with `bad_section` right; address `0x10000000` and `0x1FFFFA00`+0x400 (crosses
  the end) → `ERR_SECTION_ADDRESS`; one byte flipped in section 3's data → `ERR_SECTION_HASH`,
  `bad_section == 3`; all four sizes 0 → `ERR_NO_SECTIONS`; ARM9 entry 0, ARM9 entry outside, ARM11
  entry outside → `ERR_ENTRYPOINT`. `fs_firm_result_message` non-empty for every value.
  Version finder: buffer `"...Luma3DS v%d.%d...Luma3DS v13.5 configuration..."` → 13.5;
  `"GodMode9 v2.2.3\0"` → 2.2.3; `"Luma3DS v13.5-abcdef12 configuration"` → 13.5; prefix at the very
  end of the buffer → false, no over-read.
- [ ] **Step 3:** `make test-firm` → FAIL. **Step 4:** implement. **Step 5:** `make test` → PASS.
- [ ] **Step 6: Real releases (manual, not committed):** download `Luma3DSv13.5.zip` and
  `GodMode9-v2.2.3-20260331144941.zip` into `build/dl/` (check the SHA-256s in `docs/RESEARCH.md`
  § 5), unzip, `make firmcheck` and run it on `boot.firm` and `GodMode9.firm` → both `OK`;
  `GodMode9_dev.firm` → whatever it says, written in the PR.
- [ ] **Step 7: Sabotage** each rule once (disable its `if`) → its test fails; restore.
- [ ] **Step 8: Commit** `feat(core): validate FIRM images and find embedded versions`.

### Task 5: Path rules

**Files:** Create `include/core/paths.h`, `src/core/paths.c`, `tests/test_paths.c`

**Interfaces:**
- Produces:
  - `#define FS_PATH_MAX 256` (bytes incl. NUL)
  - `typedef enum { FS_PATH_OK = 0, FS_PATH_EMPTY, FS_PATH_TOO_LONG, FS_PATH_BAD_CHAR,
    FS_PATH_NOT_SD, FS_PATH_NOT_CTRNAND_ALLOWED, FS_PATH_TRAVERSAL, FS_PATH_NOT_FILE } fs_path_result;`
  - `fs_path_result fs_path_check_sd(const char *path);` — starts with `sdmc:/`; no `//`, no `..`
    or `.` component, no `\`, no byte < 0x20 or 0x7F, no `:` after the prefix; length < `FS_PATH_MAX`.
  - `fs_path_result fs_path_check_ctrnand(const char *path);` — same character rules; either exactly
    `/boot.firm`, or starts with `/rw/luma/` and has a non-empty last component (case-sensitive:
    `/RW/luma/x.firm` → `NOT_CTRNAND_ALLOWED`).
  - `fs_path_result fs_path_check_relative(const char *rel);` — archive entries and `gm9/` files:
    non-empty components, no leading `/`, no `..`/`.`, no `\`, no `:`; UTF-8 bytes ≥ 0x80 allowed.
  - `bool fs_path_has_suffix(const char *path, const char *suffix);` (case-insensitive, for `.firm`)
  - `const char *fs_path_result_message(fs_path_result r);` (Spanish)

- [ ] **Step 1: Failing tests** — SD OK: `sdmc:/boot.firm`, `sdmc:/luma/payloads/x_GodMode9.firm`,
  `sdmc:/gm9`; SD rejected: `""`, `/boot.firm`, `SDMC:/boot.firm`, `sdmc:boot.firm`, `sdmc://boot.firm`,
  `sdmc:/luma/../boot.firm`, `sdmc:/./boot.firm`, `sdmc:/a\b`, `sdmc:/a:b`, a 256-byte path, a path
  with `\t`. CTRNAND OK: `/boot.firm`, `/rw/luma/payloads/GodMode9.firm`; rejected: `/boot.firm.bak`,
  `/boot.firm/`, `/rw/luma/`, `/rw/luma`, `/RW/luma/x.firm`, `/rw/luma/../sys/x`, `/ro/sys/HWCAL0.dat`,
  `/title/x`, `/rw/sys/SecureInfo_A`, `rw/luma/x.firm`, `1:/boot.firm`, `nand:/boot.firm`. Relative
  OK: `scripts/GM9Megascript.gm9`, `languages/ja.frf`, `scripts/ゲーム.gm9`; rejected: `/etc/x`,
  `../x`, `a/../b`, `a//b`, `a\b`, `c:x`, `""`, `a/`.
- [ ] **Step 2:** FAIL → **Step 3:** implement → **Step 4:** PASS.
- [ ] **Step 5: Sabotage:** remove the `..` check → tests fail; restore.
- [ ] **Step 6: Commit** `feat(core): SD, CTRNAND whitelist and archive path rules`.

### Task 6: UTF-8 → CP437 text

**Files:** Create `include/core/text.h`, `src/core/text.c`, `tests/test_text.c`

**Interfaces:**
- Produces: `size_t fs_utf8_to_cp437(const char *in, char *out, size_t outlen);` — returns bytes
  written (excluding NUL); always NUL-terminates when `outlen > 0`; truncates on a character
  boundary. Map: ASCII as is; `á`0xA0 `é`0x82 `í`0xA1 `ó`0xA2 `ú`0xA3 `ñ`0xA4 `Ñ`0xA5 `ü`0x81 `Ü`0x9A
  `¿`0xA8 `¡`0xAD `É`0x90 `ç`0x87 `Ç`0x80 `ª`0xA6 `º`0xA7 `«`0xAE `»`0xAF; `Á Í Ó Ú` → `A I O U`;
  any other code point, or invalid/overlong/truncated UTF-8 → `?` (one per bad sequence).

- [ ] **Step 1: Failing tests:** `"Configuración"` → bytes `Configuraci\xA2n`; `"¿Sincronizar?"`;
  `"ÁÉÍÓÚ"` → `A\x90IOU`; `"€"` → `?`; lone `\xC3` at the end → `?`; overlong `\xC0\xAF` → `?`;
  `outlen` 1 → `""`; `outlen` 4 with `"aáb"` → `a\xA0b`; `outlen` 3 with `"aáb"` → `a\xA0`.
- [ ] **Step 2:** FAIL → **Step 3:** implement → **Step 4:** PASS → **Step 5: Sabotage** (map `ó` to
  `o`) → fails; restore.
- [ ] **Step 6: Commit** `feat(core): convert UTF-8 text to the console's CP437 font`.

### Task 7: `config.ini`

**Files:** Create `include/core/config.h`, `src/core/config.c`, `tests/test_config.c`

**Interfaces:**
- Consumes: `fs_path_check_sd`, `fs_path_check_ctrnand`, `fs_path_has_suffix`, `FS_PATH_MAX` (Task 5).
- Produces:
  - ```c
    typedef struct {
        bool include_prereleases; int min_battery_percent; bool dry_run;
        struct { bool enabled; char sd_path[FS_PATH_MAX]; bool ctrnand_sync;
                 char ctrnand_path[FS_PATH_MAX]; bool update_boot3dsx; char boot3dsx_path[FS_PATH_MAX];
                 bool update_cacert; char cacert_path[FS_PATH_MAX]; } luma;
        struct { bool enabled; char sd_payload_path[FS_PATH_MAX]; bool update_gm9_folder;
                 char gm9_folder_path[FS_PATH_MAX]; bool ctrnand_payload_sync;
                 char ctrnand_payload_path[FS_PATH_MAX]; } gm9;
    } fs_config_t;
    typedef struct { int line; char message[200]; } fs_config_error_t;
    ```
  - `void fs_config_defaults(fs_config_t *cfg);` — the spec's example values, plus `dry_run = false`,
    `update_boot3dsx = true`, `boot3dsx_path = sdmc:/boot.3dsx`, `update_cacert = true`,
    `cacert_path = sdmc:/config/ssl/cacert.pem`.
  - `bool fs_config_parse(const char *text, size_t len, fs_config_t *cfg, fs_config_error_t *err);`
    — starts from defaults; on `false`, `err->line` (0 = whole-file check) and a Spanish message that
    names the section and key.
  - `size_t fs_config_default_text(char *buf, size_t n);` — the default file (sections `[general]`,
    `[luma]`, `[godmode9]`, Spanish `;` comments); returns the length needed.

Parsing rules: optional UTF-8 BOM; LF or CRLF; lines ≤ 511 bytes; blank lines and lines starting with
`;` or `#` ignored; inline comment = `;` or `#` preceded by whitespace; `key = value`, both trimmed;
sections and keys lower-case ASCII exactly as in the defaults. Errors: unknown section, unknown key,
key before any section, duplicate section, duplicate key, missing `=`, empty value, boolean not
`true`/`false`, integer not 0–100, path that fails its check, `.firm` paths (`luma.sd_path`,
`gm9.sd_payload_path`, `gm9.ctrnand_payload_path`) without `.firm`, `luma.ctrnand_path` ≠
`/boot.firm`, `gm9.ctrnand_payload_path` not under `/rw/luma/`, two SD destinations equal (any pair
of `luma.sd_path`, `luma.boot3dsx_path`, `luma.cacert_path`, `gm9.sd_payload_path`) or a file inside
`gm9_folder_path`.

- [ ] **Step 1: Failing tests:** defaults text parses back to `fs_config_defaults`; the spec's
  example block parses (inline comments); the same text with CRLF and with a BOM → identical struct;
  one test per error above, checking `err.line` and that `err.message` contains the key name;
  `ctrnand_payload_path = /ro/sys/HWCAL0.dat` → rejected; `sd_path = sdmc:/boot.firm   ` → trimmed,
  OK; 600-byte line → error; unknown key `ctrnand_sycn` → error naming it.
- [ ] **Step 2:** FAIL → **Step 3:** implement → **Step 4:** PASS.
- [ ] **Step 5: Sabotage:** let a duplicate key overwrite silently → the duplicate test fails; restore.
- [ ] **Step 6: Commit** `feat(core): parse and validate config.ini`.

### Task 8: `state.json`

**Files:** Create `lib/cJSON/{cJSON.c,cJSON.h,LICENSE,VERSION}` (v1.7.19), `include/core/state.h`,
`src/core/state.c`, `tests/test_state.c`; Modify `Makefile` (cJSON in both builds)

**Interfaces:**
- Consumes: `fs_sha256_to_hex`, `fs_sha256_from_hex` (Task 1), `FS_PATH_MAX`, `fs_path_check_relative`
  (Task 5).
- Produces:
  - `#define FS_STATE_MAX_FILES 128`
  - `typedef struct { char path[FS_PATH_MAX]; uint8_t sha256[32]; } fs_file_hash_t;`
  - `typedef struct { char tag[32]; size_t nfiles; fs_file_hash_t files[FS_STATE_MAX_FILES]; } fs_component_state_t;`
  - `typedef struct { fs_component_state_t luma, gm9; size_t ngm9_release;
     fs_file_hash_t gm9_release[FS_STATE_MAX_FILES]; } fs_state_t;` (`gm9_release` paths are relative
     to `gm9/`)
  - `void fs_state_init(fs_state_t *st);` (empty)
  - `bool fs_state_parse(const char *json, fs_state_t *st, char *err, size_t errlen);`
  - `char *fs_state_serialize(const fs_state_t *st);` (caller frees with `free`)
  - `const uint8_t *fs_state_gm9_release_hash(const fs_state_t *st, const char *relpath);` (NULL if absent)

JSON shape (`schema` must be exactly 1):

```json
{ "schema": 1,
  "luma":     { "tag": "v13.5",  "files": { "sdmc:/boot.firm": "<64 hex>" } },
  "godmode9": { "tag": "v2.2.3", "files": { "sdmc:/luma/payloads/GodMode9.firm": "<64 hex>" },
                "gm9_release": { "scripts/GM9Megascript.gm9": "<64 hex>" } } }
```

- [ ] **Step 1:** Vendor cJSON v1.7.19 (tag tarball into a scratch dir, SHA-256 of the tarball in
  `lib/cJSON/VERSION` and `docs/FACTS.md`).
- [ ] **Step 2: Failing tests:** serialize → parse round trip equals the input; missing `godmode9`
  → empty component, OK; `schema` 2 → error; not JSON / truncated in the middle (cut a valid file at
  half) → error, `st` left as `fs_state_init`; bad hex → error; `gm9_release` key `../x` → error;
  129 files → error; lookup finds `scripts/GM9Megascript.gm9`, returns NULL for an unknown path.
- [ ] **Step 3:** FAIL → **Step 4:** implement → **Step 5:** PASS; `tools/dkp.sh make` still builds.
- [ ] **Step 6: Commit** `feat(core): read and write state.json`.

### Task 9: `gm9/` policy

**Files:** Create `include/core/gm9_policy.h`, `src/core/gm9_policy.c`, `tests/test_gm9_policy.c`

**Interfaces:**
- Consumes: `fs_state_gm9_release_hash` (Task 8) — the caller passes its result in.
- Produces:
  - `typedef enum { FS_GM9_COPY, FS_GM9_OVERWRITE, FS_GM9_WRITE_NEW, FS_GM9_SKIP } fs_gm9_action;`
    (there is no delete action, by design)
  - `typedef struct { bool exists_on_sd; uint8_t sd_hash[32]; const uint8_t *prev_release_hash;
     uint8_t new_hash[32]; } fs_gm9_file_t;` (`prev_release_hash` NULL = no previous state)
  - `fs_gm9_action fs_gm9_decide(const fs_gm9_file_t *f);` — not on SD → COPY; on SD and equal to
    new → SKIP; on SD, previous known and SD equal to previous → OVERWRITE; otherwise → WRITE_NEW.

- [ ] **Step 1: Failing tests**, one per row of the spec table plus: SD == new and also != previous →
  SKIP (identical wins); no previous state and file on SD differs → WRITE_NEW; previous known, SD
  differs from both → WRITE_NEW.
- [ ] **Step 2:** FAIL → **Step 3:** implement → **Step 4:** PASS → **Step 5: Sabotage:** treat "no
  previous state" as untouched → test fails; restore.
- [ ] **Step 6: Commit** `feat(core): decide what to do with each gm9/ file`.

### Task 10: Coverage and mutation gates

**Files:** Create `tools/requirements-dev.txt` (`gcovr==8.9`, `universalmutator==1.14.1`),
`tools/mutation.sh`; Modify `Makefile`, `.github/workflows/build.yml`, `.gitignore` (`tools/.venv/`)

**Interfaces:**
- Produces:
  - `make venv` → `tools/.venv` from `tools/requirements-dev.txt`.
  - `make coverage` → rebuild tests with `--coverage`, run them, then
    `gcovr --root . --filter 'src/core/' --fail-under-line 80 --fail-under-branch 80`, and a second
    `gcovr` call with `--filter` on `firm.c|paths.c|gm9_policy.c` and 90/90.
  - `tools/mutation.sh [file…]` (default: every `src/core/*.c`): copies the repo (tracked files) into a
    `mktemp -d` dir and works there (universalmutator rewrites the source in place and leaves
    `.um.*` files); per file runs
    `mutate <file> c --mutantDir <dir> --cmd "<host cc> <host flags> -c <file> -o /dev/null"` (prunes
    mutants that do not compile; the `--cmd` string must **not** contain `MUTANT` — universalmutator
    1.14.1 crashes on it, `docs/FINDINGS.md`) then `analyze_mutants <file> "make test" --mutantDir <dir>
    --timeout 30`; sums valid and killed over all files; prints per-file and total scores; exits 1
    if the total < 0.60 **or if no mutant was analysed** (an empty run is a failure, not a pass).
  - `make mutation` → `tools/mutation.sh`.
  - CI job `host-tests` also runs `make venv coverage mutation`.

- [ ] **Step 1:** `make coverage` (inside the memory cgroup) → passes; record the numbers.
- [ ] **Step 2: Sabotage:** comment out one firm test → the 90 % gate fails; restore.
- [ ] **Step 3:** `make mutation` (inside the cgroup) → record per-file scores; for every surviving
  mutant in `firm.c`, `paths.c`, `gm9_policy.c`, add the test that kills it or write in the PR why it
  is equivalent.
- [ ] **Step 4: Sabotage:** run `tools/mutation.sh` with `make test` replaced by `true` → score 0, exit
  1; and with no source files → exit 1.
- [ ] **Step 5:** `docs/FINDINGS.md` entries: universalmutator `MUTANT` crash; unpruned mutants count
  as killed (inflated score). `docs/agents/test-build-speed.md`: coverage and mutation wall times.
- [ ] **Step 6: Commit** `test: coverage and mutation gates over src/core`.

### Task 11: Close the milestone

**Files:** Modify `AGENTS.md` (§ *Commands*: move `make test`, `make coverage`, add `make mutation`,
`make firmcheck`; § *CI & releases*), `docs/ROADMAP.md`, `docs/FACTS.md`, `README.md` (how to run the
tests)

- [ ] **Step 1:** Update the docs above; `wc -c AGENTS.md` ≤ 32768.
- [ ] **Step 2:** From a clean clone of the branch: `make test`, `make coverage`, `make mutation`,
  `tools/dkp.sh make`, `tools/dkp.sh make cia` — all pass; paste the summaries in the PR.
- [ ] **Step 3: Commit** `docs: close milestone 3`. Push the branch and open the PR (with the user's
  go), CI green, verdict comment per `docs/agents/pr-verification.md`, independent review.
