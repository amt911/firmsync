# RESEARCH — what the real code says (step 0 of the spec)

Research of 2026-12-09. Every claim cites the file and line in a specific commit, or the
page it comes from. If something here contradicts the spec
([`superpowers/specs/2026-12-09-firmsync-design.md`](superpowers/specs/2026-12-09-firmsync-design.md)),
**this wins**, and the change was communicated to the user before going on.

Reference versions (shallow clones; the links point to these commits):

| Project | Ref | Commit |
| --- | --- | --- |
| Luma3DS | tag `v13.5` (latest release, 2026-11-02) | `a50bf165f04f91c1bcf8a9384f773d4855cf50e1` |
| GodMode9 | `master` (latest release `v2.2.3`, 2026-03-31) | `a8cf4fe78c3c03b606fbd3fb4f9258e107348ddf` |
| Hamcha/lumaupdate | `master` (2018-01-03) | `ad220f74fedb75ad9b3d3491dfc18c4f63962a3b` |
| KunoichiZ/lumaupdate (fork) | `master` (2022-03-18) | `ecdbbb9ded7653d2e85208ff0e848787fbe5ed45` |
| Universal-Updater | `master` (2026-12-01) | `5ae9a32bb27b4e5d641efadd28efc73cd94416c1` |
| FBI | `master` (2022-11-11) | `ec259153e25fc77ee999b8caadac7e73d2e5e41a` |
| libctru | `2.7.0` (the one in the pinned image) / `v2.7.1` (latest) | — |

Link abbreviations: `L:` = `https://github.com/LumaTeam/Luma3DS/blob/a50bf165f04f91c1bcf8a9384f773d4855cf50e1/`,
`G:` = `https://github.com/d0k3/GodMode9/blob/a8cf4fe78c3c03b606fbd3fb4f9258e107348ddf/`,
`K:` = `https://github.com/KunoichiZ/lumaupdate/blob/ecdbbb9ded7653d2e85208ff0e848787fbe5ed45/`,
`U:` = `https://github.com/Universal-Team/Universal-Updater/blob/5ae9a32bb27b4e5d641efadd28efc73cd94416c1/`.

---

## ⚠️ Summary: what changes with respect to the spec

In order of importance. Points 1 and 2 already have a user decision (see the end).

1. **Luma3DS already copies its `boot.firm` to CTRNAND by itself, since v12.0 (Feb. 2023).** The first
   time a version newer than the last one booted starts from the SD, it copies the SD `boot.firm`
   to `nand:/boot.firm` (see [A](#a-luma-already-syncs-ctrnand-by-itself)). The spec's problem 1
   ("does not copy the new `boot.firm` to CTRNAND") **no longer exists** for Luma ≥ 12.0, unless the
   user has created the opt-out file that v13.5 added. Luma syncing in
   FirmSync becomes mostly a **check** (CTRNAND same as or different from the SD).
2. **The Luma3DS Updater that wrote to CTRNAND is not `Hamcha/lumaupdate`** (that one only wrote to the
   SD), but its fork **`KunoichiZ/lumaupdate`** ([§1](#1-ctrnand-access-from-homebrew)).
3. **3dbrew says the `NAND CTR FS` archive (0x567890AB) is not accessible through `fs:USER`**, but
   KunoichiZ/lumaupdate and FBI open it with a normal `FSUSER_OpenArchive`. The real code wins, but it has
   to be **checked on the console with a read-only test** before writing anything
   ([§1](#1-ctrnand-access-from-homebrew)).
4. **The spec's FIRM validation is weaker than Luma's and GM9's.** I propose adding what they
   check: 0x200 alignment of offset and size, load addresses within allowed ranges,
   ARM9 entrypoint inside a section, maximum size, and refusing FIRMs marked as boot9strap
   ([§4](#4-firm-format)).
5. **The libctru console font is CP437**: it has `á é í ó ú ñ Ñ ü ¿ ¡ É` but **not** `Á Í Ó Ú`.
   Spanish messages need to be converted from UTF-8 to CP437 ([E](#e-the-console-font-is-cp437)).
6. **The pinned devkitPro image ships libctru 2.7.0, and the Luma v13.5 notes ask for libctru
   ≥ 2.7.1** for homebrew in extended memory modes (Dev1). I propose building with 2.7.1
   ([F](#f-libctru-271)).
7. **Tags do not always have three parts** (`v13.5`), and **GM9 prereleases are not in date
   order** (`v2.2.0` pre was published after `v2.2.1`): always compare by tag, never by date
   ([H](#h-github-api)).
8. **Battery**: the exact percentage comes from `MCUHWC_GetBatteryLevel` (service `mcu::HWC`, only
   one session at a time); `PTMU_GetBatteryLevel` only gives steps 0–5 ([C](#c-battery)).

---

## 1. CTRNAND access from homebrew

**What the updater did.** `Hamcha/lumaupdate` (`master`, 2018) is the updater of the
arm9loaderhax era and **does not touch CTRNAND**: it only opens `ARCHIVE_SDMC` (`source/lumautils.cpp:12`,
`source/arnutil.cpp:52`) and writes the payload to the SD (`source/update.cpp:9`, default path
`/arm9loaderhax.bin` in `source/main.cpp:60`). Its `reboot` branch (2017) does not either. The one who added CTRNAND
was the fork **KunoichiZ/lumaupdate** (419 ★, the "Luma3DS Updater" used with `boot.firm`):

- It opens the CTRNAND root with `FSUSER_OpenArchive(&ctrArchive, ARCHIVE_NAND_CTR_FS, fsMakePath(PATH_EMPTY, ""))`
  — `K:source/update.cpp#L93-L96` (backup) and `K:source/update.cpp#L226-L227` (write).
- Path: `/boot.firm` in the archive root (`K:source/update.cpp#L94`, `#L234`).
- Backup: `FSUSER_RenameFile("/boot.firm" → "/boot.firm.bak")`; if it fails with `0xC82044BE` (the destination
  already exists) it deletes the old `.bak` and retries; `0xC8804478` = there was no `boot.firm`
  (`K:source/update.cpp#L104-L121`).
- Write: `FSUSER_OpenFile(..., FS_OPEN_WRITE | FS_OPEN_CREATE)` + `FSFILE_Write(..., FS_WRITE_FLUSH)`
  (`K:source/update.cpp#L235-L245`). It does **not** write to a temporary file, **nor** re-read or compare a hash.
- Permissions its CIA asks for: `FileSystemAccess: DirectSdmc, Core, CtrNandRo, CtrNandRw, CtrNandRoWrite`
  and `IoAccessControl: FsMountNand, FsMountNandRoWrite, FsMountTwln, FsMountWnand, FsMountCardSpi`
  (`K:rominfo.rsf#L24-L35`).

FBI opens the same archive the same way: `files_open_nand_warning(ARCHIVE_NAND_CTR_FS)`
(`source/fbi/files.c:441`) → `FSUSER_OpenArchive(&arch, id, path)` (`source/core/fs.c:99`).

**Constants (libctru 2.7.0, `include/3ds/services/fs.h`):** `ARCHIVE_SDMC = 0x00000009` (l. 58),
`ARCHIVE_NAND_RW = 0x1234567D` (l. 64), `ARCHIVE_NAND_RO = 0x1234567E` (l. 65),
`ARCHIVE_NAND_CTR_FS = 0x567890AB` (l. 69). Access bits (`include/3ds/exheader.h`):
`FSACCESS_NANDRO_RO = BIT(9)`, `FSACCESS_NANDRW = BIT(10)`, `FSACCESS_NANDRO_RW = BIT(11)` (l. 36-38).

**Contradiction with 3dbrew.** The archive table of
[Filesystem services](https://www.3dbrew.org/wiki/Filesystem_services) says for `0x567890AB NAND CTR FS`:
accessible through FS **No**, through FSPXI **Yes**, access mask "?". The code of two widely used homebrew apps
says otherwise. **Safety decision:** the first step of milestone 6 on hardware will be **read
only** — open `ARCHIVE_NAND_CTR_FS`, read `/boot.firm` and show its SHA-256 — and nothing is written
to CTRNAND until that test passes on your console.

**Same for 3dsx and CIA?** Under Luma, yes, because of two Luma patches:

- **PM gives all FS permissions to every process** it launches, not only to 3dsx:
  `storageInfo.fs_access_info = 0xFFFFFFFF;` with the comment "Not in official PM: patch local caps
  to give access to everything" (`L:sysmodules/pm/source/launch.c#L76-L79`).
- **The 3dsx loader (hbldr)** does the same in the exheader it builds:
  `localcaps0->storage_info.fs_access_info = 0xFFFFFFFF; // Give access to everything`
  (`L:sysmodules/loader/source/hbldr.c#L284`).
- **SM does not check the service list:** `return true; // Service access list checks removed for
  Luma3DS` (`L:sysmodules/sm/source/services.c#L45`). Any process can open any service
  (also `mcu::HWC`, see [C](#c-battery)).

So, **launched as 3dsx or installed as CIA, under Luma, FirmSync has access to CTRNAND without
asking for anything in the RSF**. Even so, the CIA's RSF asks, since milestone 6, for a **subset** of
KunoichiZ's permissions, so as not to depend only on the PM patch:

| Permission | KunoichiZ | FirmSync (`resources/app.rsf`) | Why |
| --- | --- | --- | --- |
| `DirectSdmc` | yes | yes (it was already there) | the SD |
| `CtrNandRo` (bit 9), `CtrNandRw` (bit 10) | yes | **yes** | open `ARCHIVE_NAND_CTR_FS` and write `/boot.firm` and `/rw/luma/` |
| `IoAccessControl: FsMountNand` | yes | **yes** | mount the NAND |
| `CtrNandRoWrite` (bit 11), `FsMountNandRoWrite` | yes | **no** | writing to `nand:/ro`: FirmSync never does |
| `FsMountTwln`, `FsMountWnand` | yes | **no** | TWL and W partitions: out of scope (spec) |
| `FsMountCardSpi`, `Core` | yes | **no** | unrelated to CTRNAND |

The criterion is least privilege: what is left out would widen the reach of a mistaken write.
**Untested:** that `CtrNandRw` alone (without `CtrNandRoWrite`) is enough to open and write in
`ARCHIVE_NAND_CTR_FS` from the CIA is not verified; the read-only test on the console will tell
(`docs/TESTING.md`). If some permission were missing, the effect is an FS error (nothing is written), not a
risk to booting; the `.3dsx` would not notice (Luma gives it full access).

## 2. Luma's folder in CTRNAND

**Confirmed.** Luma picks its folder according to where it booted from:

- `const char *mainDir = isSd ? "/luma" : "/rw/luma";` and does `f_chdir` to it
  (`L:arm9/source/fs.c#L46-L66`).
- `isSdMode` comes from the path boot9strap launched Luma from: `sdmc` → SD, `nand` → CTRNAND
  (`L:arm9/source/main.c#L147-L156`).
- The chainloader payloads are looked up in `payloads/` **relative to that folder**
  (`L:arm9/source/fs.c#L261-L269`); the absolute path passed to the payload is
  `sdmc:/luma/<path>` or `nand:/rw/luma/<path>` (`L:arm9/source/firm.c#L304-L306`).
- Names: the per-button pattern is `<button>_*.firm` (`#define PATTERN(a) a "_*.firm"`,
  `L:arm9/source/fs.h#L31`), e.g. `start_GodMode9.firm`, `x_GodMode9.firm`. With no button, the
  menu with all the folder's `.firm` files is shown.
- Luma itself creates `nand:/rw/luma/payloads` during the upgrade process
  (`L:arm9/source/fs.c#L532`).

**Consequence:** a payload in `nand:/rw/luma/payloads/` **is only used when Luma boots from
CTRNAND** (without SD, or with an SD without a valid `boot.firm`). With the SD inserted, Luma uses
`sdmc:/luma/payloads/`. The spec's path `ctrnand_payload_path = /rw/luma/payloads/GodMode9.firm` is
correct, and so is the `/boot.firm` + `/rw/luma/` whitelist.

## 3. Running Luma version

**Confirmed:** `svcGetSystemInfo(&out, 0x10000, 0)`.

- Type `0x10000`, parameter `0` → `SYSTEM_VERSION(versionMajor, versionMinor, versionBuild)`
  (`L:k11_extension/source/svc/GetSystemInfo.c#L38-L53`), and
  `#define SYSTEM_VERSION(major, minor, revision) (((major)<<24)|((minor)<<16)|((revision)<<8))`
  (`L:k11_extension/include/types.h#L78-L79`). That is: `major = out >> 24`,
  `minor = (out >> 16) & 0xFF`, `build = (out >> 8) & 0xFF`.
- The code itself asks to use only parameters `0`, `1` and `0x200`: "Please do not use these, except
  0, 1, and 0x200" (`#L49-L50`). `1` = commit hash (`#L54-L56`), `0x200` = `isRelease`
  (`#L151-L153`). `0x203` = `isSdMode` exists (`#L160-L162`) but is outside the stable list.
- Rosalina uses it the same way: `svcGetSystemInfo(&out, 0x10000, 0)` (`L:sysmodules/rosalina/source/menu.c#L449`).
- If the version has no third part (`v13.5`), `VERSION_BUILD` is 0
  (`L:arm9/Makefile#L15`, `#L30-L31`): running Luma v13.5 = `13.5.0`.
- Without Luma (another CFW), the call fails: FirmSync must treat it as "Luma not detected" and not
  offer the CTRNAND sync.

**Version of the SD `boot.firm` without booting it.** The binary carries the string
`"Luma3DS v13.5 configuration"` (checked with `strings` on the release's `boot.firm`): it comes
from `CONFIG_TITLE = "$(APP_TITLE) $(REVISION) configuration"` (`L:arm9/Makefile#L170`), with
`REVISION` = `git describe` (`#L12`): `v13.5` in a release, `v13.5-<hash>` in a development
build. It is the same thing lumaupdate did (`versionMemsearch`). If it does not appear, "unknown".
GodMode9 likewise: its `.firm` contains `"GodMode9 v2.2.3"`.

## 4. FIRM format

**Header** ([3dbrew: FIRM](https://www.3dbrew.org/wiki/FIRM), checked):

| Offset | Size | Field |
| --- | --- | --- |
| 0x000 | 4 | magic `FIRM` |
| 0x004 | 4 | boot priority (normally 0) |
| 0x008 | 4 | ARM11 entrypoint |
| 0x00C | 4 | ARM9 entrypoint |
| 0x010 | 0x30 | reserved |
| 0x040 | 4 × 0x30 | section headers |
| 0x100 | 0x100 | RSA-2048 signature of the header's SHA-256 |

**Section header (0x30):** `+0x00` offset, `+0x04` physical load address, `+0x08` size
(0 = section does not exist), `+0x0C` copy method (0 NDMA, 1 XDMA, 2 memcpy; Process9 ignores it),
`+0x10` SHA-256 of the section (32 bytes).

**The signature is no use for validating**: the Luma and GM9 FIRMs are not signed by Nintendo (boot9strap
boots through sighax), so validation rests on the section hashes.

**Checked with the real releases** (check script on the downloaded files): the 4
sections of Luma v13.5's `boot.firm` and the 3 of `GodMode9.firm` v2.2.3 have offset and size
inside the file and their SHA-256 matches the header's; GM9's empty section has a zero
hash.

**What Luma and GM9 check on top** — I propose adopting it (it is what Luma itself requires to
boot a payload, `L:arm9/source/firm.c#L60-L107`, and what GM9 requires to install or boot one,
`G:arm9/source/game/firm.c#L12-L37`, `#L39-L70`, `#L93-L149`):

- `section.offset ≥ 0x200`; `offset % 0x200 == 0` and `size % 0x200 == 0`; `address % 4 == 0`.
- No overflow of `address + size`; `offset + size` inside the file.
- Load address within allowed ranges. Luma: `0x08000000–0x08100000`,
  `0x18000000–0x18600000`, `0x1FF00000–0x1FFFFC00`, `0x20000000–0x28000000`. GM9 (bootable):
  `0x08000040–0x08100000`, `0x18000000–0x18600000`, `0x1FF00000–0x1FFFFC00`, `0x20000000–0x27FFFA00`.
- ARM9 entrypoint ≠ 0 and inside some section; ARM11 = 0 or inside some section.
- Total size ≤ 4 MiB (`FIRM_MAX_SIZE 0x400000`, `G:arm9/source/game/firm.h#L7`).
- **Refuse boot9strap FIRMs**: GM9 recognizes them by `'B','9','S'` in bytes 0x3D–0x3F of the
  header (`G:arm9/source/game/firm.c#L106-L108`). Installing b9s is out of scope; such a FIRM
  is never written.

## 5. Release assets

**Luma3DS v13.5** (latest, 2026-11-02, not a prerelease): a single asset, **`Luma3DSv13.5.zip`** (ZIP, not
7z), 545 619 bytes, SHA-256 `c2b701143beaf4efd30794839d0802b58ea3d06355580485485bfe6806a0e2a3`
(digest published by GitHub and checked). Contents:

```text
boot.firm                 307712   ← at the root of the zip
boot.3dsx                 390912   ← Homebrew Menu
config/ssl/cacert.pem     200116   ← CA bundle for homebrew with cURL (v13.5 note)
```

The v13.5 notes explain the `cacert.pem`: "ships with an updated `cacert.pem` which does not
contain the compromised eMudhra and Sectigo certificates. `cacert.pem` is used by homebrew that uses
cURL". Unzipping into the SD root leaves it at `sdmc:/config/ssl/cacert.pem`, the path
Universal-Updater uses
([§6](#6-https-on-3ds)). **Open question:** the spec only updates `boot.firm`; should FirmSync
also update `boot.3dsx` and `config/ssl/cacert.pem` when updating Luma?

**GodMode9 v2.2.3** (latest, 2026-03-31): a single asset, **`GodMode9-v2.2.3-20260331144941.zip`**
(the name carries date and time: it has to be picked by the pattern `GodMode9-*.zip`), 3 493 133 bytes, SHA-256
`3673b86240efa4b47769d2d22e1c9e234a906c40163ed54c821164143501beca`. Contents:

```text
GodMode9.firm              726528   ← the payload
GodMode9.firm.sha              32   ← raw SHA-256 of GodMode9.firm (checked: it matches)
GodMode9_dev.firm (+ .sha)         ← for development consoles: NEVER install on a retail one
ntrboot/GodMode9_ntr*.firm (+ .sha) ← for ntrboot: out of scope
gm9/languages/*.trf, *.frf          ← translations (22 files)
gm9/scripts/GM9Megascript.gm9
gm9/scripts/NANDManager.gm9
gm9/support/decTitleKeys.bin.here  ← empty files (0 bytes): markers
gm9/support/seeddb.bin.here
README.md, lua-doc.md, elf/*.elf, sample/*.gm9|*.lua
```

Subfolders of `gm9/`: **`languages/`, `scripts/`, `support/`**. Careful with `support/`: the user puts
`seeddb.bin` and `decTitleKeys.bin` there; the spec's policy does not touch them (they do not come in the release).
The `.sha` gives an extra check for free: `SHA-256(GodMode9.firm) == GodMode9.firm.sha` before
installing.

## 6. HTTPS on 3DS

How Universal-Updater does it (`U:source/utils/download.cpp`):

- **`soc`**: `memalign(0x1000, 0x100000)` and `socInit(buf, 0x100000)` — 1 MiB aligned to 4 KiB
  (`#L179-L189`).
- **cURL** (`#L207-L223`): `CURLOPT_FOLLOWLOCATION 1`, `CURLOPT_MAXREDIRS 50`,
  `CURLOPT_FAILONERROR 1`, `CURLOPT_CONNECTTIMEOUT 20`, `CURLOPT_USERAGENT`, HTTP/2 over TLS,
  `CURLOPT_ACCEPT_ENCODING "gzip"`, writing through `CURLOPT_WRITEFUNCTION`.
- **Certificates**: `CURLOPT_CAINFO` = `sdmc:/config/ssl/cacert.pem` (`#L56`, `#L220-L221`), that is,
  **from the SD**, not from romfs.
- **Bad example that is not copied**: if `cacert.pem` is missing, it downloads it from `https://curl.se/ca/cacert.pem`
  **with TLS verification disabled** (`sslVerify = false` in `UpdateCACert`, `#L845-L858`). FirmSync
  does not do that: the bundle goes inside romfs (as the spec says) and `CURLOPT_SSL_VERIFYPEER` is not touched.
- It links `-lcurl -lmbedtls -lmbedx509 -lmbedcrypto -larchive -lbz2 -llzma -lz -lzstd`
  (`U:Makefile#L125`) and decompresses with libarchive, `archive_read_support_format_all`
  (`U:source/utils/extract.cpp#L44-L54`).

**Redirects and TLS chains (checked today from the PC):**

- `github.com/<owner>/<repo>/releases/download/...` answers **302** to
  `release-assets.githubusercontent.com` (another domain): `CURLOPT_FOLLOWLOCATION` is needed.
- `api.github.com` and `github.com`: Sectigo ECDSA certificate (`Sectigo Public Server Authentication
  CA DV E36` → `Root E46` → `USERTrust ECC Certification Authority`).
- `release-assets.githubusercontent.com`: Let's Encrypt (`YR2` → `Root YR` → `ISRG Root X1`).
- Luma v13.5's `cacert.pem` contains `USERTrust ECC`, `Sectigo Public Server Authentication Root
  E46` and `ISRG Root X1`; the bundle we pin for romfs has to contain them too (milestone 4).
- devkitPro's mbedtls 2.28.8 has TLS 1.2, ECDSA, P-256 and **P-384** enabled
  (`include/mbedtls/config.h`: `MBEDTLS_SSL_PROTO_TLS1_2`, `MBEDTLS_ECDSA_C`,
  `MBEDTLS_ECP_DP_SECP384R1_ENABLED`, `MBEDTLS_KEY_EXCHANGE_ECDHE_ECDSA_ENABLED`); cURL 8.4.0 is
  built with mbedTLS (`curl-config --features`: `SSL`, `mbedTLS`, `HTTPS`). No TLS 1.3.

## 7. Available portlibs

`dkp-pacman -Ss` inside the pinned image (with the database synced today), exact names:

| Package | Version | What for | Depends on |
| --- | --- | --- | --- |
| `3ds-curl` | 8.4.0-1 | HTTPS | `3ds-zlib`, `3ds-mbedtls` |
| `3ds-mbedtls` | 2.28.8-1 | TLS, and SHA-256 on the console | — |
| `3ds-libarchive` | 3.7.4-1 | decompress the `.zip` files | `3ds-bzip2`, `3ds-zlib`, `3ds-liblzma`, `3ds-libzstd` |
| `3ds-zlib` | 1.3.1-1 | deflate | — |
| `3ds-bzip2`, `3ds-liblzma`, `3ds-libzstd` | 1.0.8-1, 5.8.2-1, 1.5.5-2 | libarchive dependencies | — |
| `libctru` | 2.7.0-1 installed, **2.7.1-1 available** | — | — |

All are in the `3ds-portlibs` group, which the official image already ships whole. Link order, from the
`.pc` files: `-lcurl -lmbedtls -lmbedx509 -lmbedcrypto -lz` (`libcurl.pc`) and
`-larchive -lz -lbz2 -llzma -llz4 -lzstd` (`libarchive.pc`: **also `-llz4`**, package `3ds-lz4`,
which does not show up in the pacman dependencies but does in the `.pc`).

**JSON**: `3ds-jansson` 2.13 and `3ds-libjson-c` 0.16 exist, but **vendored cJSON is still
better here**: the pure logic is tested on the PC with gcc, and cJSON (two files, MIT) compiles the same on
both sides without installing anything on the host.

**SHA-256**: on the console mbedtls provides it; the pure logic (FIRM validation) also needs it on the
PC. Decided in the milestone 3 plan (vendor mbedtls's `sha256.c`, Apache-2.0, compatible with
GPLv3, for both sides).

---

## Extras the spec did not ask about but that change the design

### A. Luma already syncs CTRNAND by itself

`doLumaUpgradeProcess()` (`L:arm9/source/fs.c#L505-L535`):

```c
// Users can opt out of all CTRNAND writes done here. ...
bool noNandWrites = mountSdCardPartition(false) &&
    f_stat("sdmc:/luma/.i_am_fine_with_outdated_luma_on_nand", NULL) == FR_OK;

// Try to boot.firm to CTRNAND, when applicable
if (!noNandWrites && isSdMode && memcmp(launchedPathForFatfs, "sdmc:", 5) == 0)
    ok = fileCopy(launchedPathForFatfs, "nand:/boot.firm", true, fileCopyBuffer, sizeof(fileCopyBuffer));
```

- **When**: on reading the configuration stored in the MCU, if the Luma version stored there is
  lower than the one running, or if that data is not valid
  (`L:arm9/source/config.c#L747-L756`, `#L765-L769`). In practice: **the first boot from the
  SD of a new version**. Same trigger since v12.0 (`config.c` of `v12.0`, l. 668-684).
- **From which version**: the copy to `nand:/boot.firm` appears in **v12.0** (it is not in v11.0 or
  v10.x); the opt-out file `.i_am_fine_with_outdated_luma_on_nand` appears in **v13.5**
  (checked in `arm9/source/fs.c` of each tag).
- **How it copies**: `fileCopy(..., replace = true)` opens the destination with `FA_CREATE_ALWAYS` and writes
  over it (`L:arm9/source/fs.c#L161-L233`): no temporary file, no backup, no re-read. But it is done by **the
  new Luma already booted**, which is precisely the spec's safety condition ("only after the
  new Luma has booted properly").
- It also makes a backup of `HWCAL`, `LocalFriendCodeSeed`, `SecureInfo`, `otp.bin` and bootroms in
  `luma/backups/` (`#L442-L503`) and creates `nand:/rw/luma/payloads`.

**What is left for FirmSync for Luma and CTRNAND:** show whether CTRNAND matches the SD (read),
explain that rebooting is enough for Luma to copy itself, and cover the cases Luma does not: the
user created the opt-out file, Luma booted from somewhere other than the SD, or the SD `boot.firm`
is of the same version as the running one (e.g. reinstalled). **The GM9 payloads in
CTRNAND are still FirmSync's job**: Luma creates the folder but does not copy payloads.

**FirmSync's rule for syncing Luma (milestone 6, decided in the 2026-12-10 review).** The spec only
asks to stop when the running Luma is *older* than the SD `boot.firm`. But the principle is
"only a Luma that has already booted is copied to CTRNAND", and that requires the running one to be **exactly** the SD
one:

- running **older** than the SD: the new Luma has never booted → refused by default ("Reboot
  and check that the new Luma boots before copying it to CTRNAND");
- running **newer** than the SD: the SD file is not what booted (Luma came from CTRNAND, or the
  file changed after boot) → copying it would put an untested Luma in CTRNAND → refused by
  default ("The SD Luma (vX) is not the one running (vY)…");
- SD or running version that cannot be interpreted → no plain offer either;
- the three cases, and the opt-out file, can be forced with two confirmations; a plain offer requires
  `running == SD`. This applies only to Luma's `boot.firm`, not to the GodMode9 payload.

**Reading CTRNAND.** Only the FS code `0xC8804478` ("not found", the same one KunoichiZ treats
as "there was no `boot.firm`") counts as "the file does not exist"; any other failure (another code, error while
reading, short read) is "could not be read" and blocks the write. If on the console a missing folder
returned another code, the effect would be not offering the copy (safe), and it would be noted here.

**Battery with the PTM fallback.** Without an MCU reading, only a step whose lower bound (31 % for 4,
61 % for 5) reaches `min_battery_percent` and that is at least 4 is accepted: with a minimum of 50, only step 5. The charger
exempts from the level, but only if the adapter state could be read.

### B. boot9strap boot order

README of [SciresM/boot9strap](https://github.com/SciresM/boot9strap): "Launches "boot.firm" off of the
SD card or CTRNAND", the SD first; if it is missing or corrupt, the CTRNAND one (yellow/orange LED); if
**both** are missing or corrupt, it does not boot (white/magenta/red). A broken `boot.firm` in CTRNAND
only leaves the console unable to boot if the SD one also fails — but that is precisely the case the
CTRNAND copy exists for, so it is treated as critical.

Risk window of the spec's steps 6–7: between "rename to `.bak`" and "rename `.tmp` to the
final name" there is no `boot.firm` in CTRNAND for the duration of two FS operations. With the SD inserted it does
not matter; it will be documented in `docs/TESTING.md`.

### C. Battery

- **`MCUHWC_GetBatteryLevel(u8 *level)`** (libctru `services/mcuhwc.h:65`) → **percentage 0–100**
  ([3dbrew: MCUHWC:GetBatteryLevel](https://www.3dbrew.org/wiki/MCUHWC:GetBatteryLevel)). Service
  `mcu::HWC`: "Only one session can be open per service at a time"; if another session is open, MCU
  waits for it to close ([3dbrew: MCU Services](https://www.3dbrew.org/wiki/MCU_Services)). Rosalina
  opens and closes it on each use (`L:sysmodules/rosalina/source/luma_config.c#L90-L94`): FirmSync must
  open it, read and close it right away, never leave it open.
- **`PTMU_GetBatteryLevel`** → only steps 0–5 (5 = 61–100 %, 4 = 31–60 %, 3 = 11–30 %, 2 = 6–10 %,
  1 = 1–5 %), and "only reliable without charger" ([3dbrew: PTM:GetBatteryLevel](https://www.3dbrew.org/wiki/PTM:GetBatteryLevel)).
  As a fallback, **conservative**: if there is no MCU reading, require step ≥ 4 (≥ 31 %).
- **Charger**: `PTMU_GetAdapterState` (1 = connected, also with a full battery) and
  `PTMU_GetBatteryChargeState` (1 = charging) ([3dbrew: PTM Services](https://www.3dbrew.org/wiki/PTM_Services)).

### D. HOME and sleep

`aptSetHomeAllowed` / `aptSetSleepAllowed` exist in libctru 2.7.0 (`services/apt.h:161`, `:170`).
`aptSetSleepAllowed(false)` answers `APTREPLY_REJECT` to the sleep request while the app is
active (`libctru/source/services/apt.c:268-280`, `:565-567` in `v2.7.0`). A limitation that cannot be
avoided in software: **holding POWER down turns the console off all the same** (hardware cut by the MCU; not
verified in code, it is the known behaviour). That is why writing to a temporary file + verifying +
renaming is the real protection, and blocking HOME/sleep only reduces risk.

### E. The console font is CP437

The `consoleInit` font (`default_font_bin` in `libctru.a`, 2048 bytes = 256 glyphs of 8×8) is
**CP437** (rendered from the library and checked by eye): `0x81 ü`, `0x82 é`, `0x90 É`, `0xA0 á`,
`0xA1 í`, `0xA2 ó`, `0xA3 ú`, `0xA4 ñ`, `0xA5 Ñ`, `0xA8 ¿`, `0xAD ¡`. **It has no `Á Í Ó Ú`.** The
console draws bytes, so a `printf` of UTF-8 comes out as two junk glyphs. Proposal: a pure
UTF-8 → CP437 function (in `src/core/`, with tests) that all on-screen text goes through; the
missing accented capitals are written without the accent.

### F. libctru 2.7.1

The most recent `devkitpro/devkitarm` image (the pinned one, of 2026-06-10) ships libctru 2.7.0; 2.7.1
came out on 2026-11-01 with, among others, "allocateHeaps: clamp app heap to heap VMA area size" and "Complete
MCU services implementation" ([release](https://github.com/devkitPro/libctru/releases/tag/v2.7.1)). The
Luma v13.5 notes say: "using memory modes that provide more RAM to applications (such as Dev1)
requires rebuilding homebrew applications with libctru v2.7.1 or later" (that the fix is the one in
`allocateHeaps` is my own deduction, they do not say so). Proposal (milestone 3): install on top of the pinned
image the package `libctru-2.7.1-1`, pinned by SHA-256, in `tools/dkp.sh` and in CI.

### G. Renaming and `.bak` on FS

`FSUSER_RenameFile` fails if the destination exists (`0xC82044BE`, according to KunoichiZ's handling,
`K:source/update.cpp#L104-L112`). Step 6 of the spec ("only one `.bak` per file") implies: delete the
previous `.bak` → rename the current one to `.bak` → rename `.tmp` to the final name. If the last
step fails, the `.bak` is restored (step 9).

### H. GitHub API

- `GET /repos/{owner}/{repo}/releases/latest`: "the most recent non-prerelease, non-draft release,
  sorted by the created_at attribute", and `created_at` is **the date of the release's commit**, not the
  publication date ([GitHub docs](https://docs.github.com/en/rest/releases/releases#get-the-latest-release)).
  Checked today: Luma → `v13.5`, GM9 → `v2.2.3`. Even so, FirmSync compares the returned tag with the
  installed one and does not take it for granted that "latest" is always the highest number.
- Without a `User-Agent` header the API answers **403** (checked with `curl -H 'User-Agent:'`).
- Without authentication: `x-ratelimit-limit: 60`, and the headers `x-ratelimit-remaining`,
  `x-ratelimit-used`, `x-ratelimit-reset` (epoch in seconds) come in every response.
- **Release order**: in GM9, `v2.2.0` (prerelease) has publication date 2026-03-29,
  later than `v2.2.1` (2025-10-24). With `include_prereleases = true` one has to compare by tag, never
  by date or by the order of the list.
- **Tag format**: Luma uses `v13.5` and `v13.3.2` (two or three parts); GM9 `v2.2.3` and prereleases
  such as `v1.9.3pre1`. The parser accepts an optional `v` + 2 or 3 numbers; anything else (`pre1`, suffixes) is
  "unknown" or prerelease, and confirmation is asked for, as the spec says.

### I. Licences

- **Luma3DS**: GPLv3 (`LICENSE`) with the additional terms **7.b and 7.c** in the header of its
  sources (`L:arm9/source/main.c#L18-L24`): preserve legal notices and attributions, and do not present
  a modified version as the original. If its code is ever reused, both are complied with.
- **GodMode9**: "GPL v2 or … any later revisions of the GPL" (`G:README.md#L174-L175`); the
  repo's `license.txt` is the text of the GPLv3. Compatible with FirmSync's GPLv3.
- **cJSON** (MIT) and **mbedtls** (Apache-2.0): compatible with GPLv3.

---

## What was decided here and what remains open

Decided (technical, within the spec): extended FIRM validation (§4), UTF-8 → CP437 (E), battery with
MCU and conservative PTM fallback (C), vendored cJSON (§7), libctru 2.7.1 (F), first CTRNAND
test read only (§1).

**Decided by the user (2026-12-09), detail in `AGENTS.md` § *User decisions*:**

1. "Sync Luma3DS SD → CTRNAND" always compares (read only) and, if CTRNAND and the SD do not
   match, syncs them by writing with the safe function and all its checks: it is the
   generic mechanism, whatever the reason for the difference. If Luma's opt-out file exists,
   the difference is shown and nothing is written unless the user forces it.
2. When updating Luma, `boot.3dsx` and `config/ssl/cacert.pem` are updated too, with configurable
   paths and their own validation (magic `3DSX`; PEM with at least one certificate).

## Apps: sources and CIA installation

Research of 2026-12-09 (nothing was run or edited in the repositories consulted). Real
responses saved as trimmed samples in `tests/fixtures/` (`gitlab-*.json`, `codeberg-*.json`,
`udb-full.json`). Links pinned to commit: libctru v2.7.1 (`62b7c42c`), FBI (`ec259153`),
Universal-Updater (`5ae9a32b`, 2026-12-01), Luma3DS (`78d2a27c`, 2026-12-06); 3dbrew pages read
with `?action=raw` the same day. Part A is only summarized here (the CIA PR will use it); part B is
the one the sources PR implements.

### A. CIA on a console with Luma3DS (summary)

- **A1. libctru 2.7.1 API** (`libctru/include/3ds/services/am.h`): `amInit` opens `am:net` first
  (`am.c:23`); Luma gives `am:net` to a `.3dsx` (`sysmodules/loader/source/hbldr.c:43-47`) and that session
  has the commands to install, list and delete. Install: `AM_StartCiaInstall(MEDIATYPE_SD, &h)` →
  `FSFILE_Write(h, &n, offset, buf, size, FS_WRITE_FLUSH)` in chunks → `AM_FinishCiaInstall(h)`;
  `AM_CancelCIAInstall(h)` if it fails. **SD title database** (2026-12-10, tested on a console by the
  user): `AM_InitializeExternalTitleDatabase(false)` *creates* `title.db` and `import.db` (3dbrew, *AMPXI:InitializeTitleDatabase*)
  and, if they already exist, fails with `0xC8A0802D` (level *status*, summary *invalid state*, module AM). FBI never calls it:
  it installs on the database that already exists and only calls `AM_QueryAvailableExternalTitleDatabase(NULL)` after deleting a title from
  the SD, without looking at the result (`source/fbi/action/installcias.c:132-143`); according to 3dbrew that query is *AMPXI:ReloadDBS*,
  which reloads `title.db` and `import.db` into memory and returns whether they are available. Universal-Updater creates it at startup and
  ignores the result (`source/init.cpp:136`). FirmSync queries first and only creates it if AM says it is not available
  (unverified: what AM answers if only one of the two files is missing). There are also
  `AM_GetTitleInfo`, `AM_DeleteTitle`, `AM_GetCiaFileInfo`, `AM_StartCiaInstallOverwrite` (nobody uses it;
  behaviour unverified).
- **A2. FBI and Universal-Updater** install any title ID, delete the previous title first (FBI
  also the ticket) and do not compare versions. UU writes `toRead` bytes on each pass (not the ones read)
  and ignores the results. AM's error for the same version is `0xC8E083FC` (with a question mark on
  3dbrew) and for an earlier version `0xD8E08027` (3dbrew, *AMPXI*, "Errors"); not tested on hardware.
- **A3. What a CIA writes**: the title in `sdmc:/Nintendo 3DS/<ID0>/<ID1>/title/…`, entries in
  the SD's `dbs/title.db` and `import.db`, and **the ticket in the NAND's `ticket.db`** (3dbrew
  *Title_Database*, *Titles*). That is the only NAND effect that could be verified.
- **A4. Signatures**: Luma patches Process9's signature checks with no switch
  (`arm9/source/firm.c:599-600`, `patches.c:331-346`); without the patch AM refuses homebrew CIAs
  (`0xD8E0806A`). Not verified on earlier Luma versions or on other CFW.
- **A5. CIA format** (3dbrew *CIA*, *Title_metadata*, *Ticket*): header of `0x2020` bytes; sections
  (certificates, ticket, TMD, content, meta) aligned to 64 bytes; the title ID is in the TMD at
  `signature + 0x4C` (big-endian u64), the version at `+0x9C` and the ticket ID at `signature + 0x9C`. The
  signature sizes follow from the type (`0x010000` → `0x240`, `0x010001` → `0x140`, …). Normal applications:
  high part `0x00040000`; system unique ID `0x0`–`0x2FF`; firmware `0x00040138`.
- **A6. Installed version**: `AM_GetTitleInfo(MEDIATYPE_SD, 1, &id, &info).version` (u16: 6/6/4 bits);
  fails if the title is not installed. UU decides "there is an update" by the saved `updated` date,
  not by version.

### B7. GitLab (gitlab.com), real project `3ds-netpass/netpass`

- `GET https://gitlab.com/api/v4/projects/3ds-netpass%2Fnetpass/releases?per_page=2` → 200, 6379 bytes
  (`tests/fixtures/gitlab-netpass-releases.json`, trimmed). Headers: `ratelimit-limit: 500`,
  `ratelimit-name: throttle_unauthenticated_api`, `ratelimit-remaining: 499`, `ratelimit-reset: <epoch>`.
  Default order `released_at desc`. No special `-H Accept`.
- A release carries `tag_name`, `released_at`, `upcoming_release` (bool), `assets.sources[]` (generated
  zip/tar) and `assets.links[]` with `name`, `url`, `direct_asset_url`, `link_type`. **There is no
  `prerelease` field**; the only "not final" mark is `upcoming_release` (its semantics, future date, is
  general knowledge, unverified here). **Neither size nor digest** on any link.
- For NetPass the links are raw files of the repository at a commit
  (`https://gitlab.com/3ds-netpass/netpass/-/raw/<sha>/netpass.cia?inline=false`). `HEAD` → 200 direct,
  `content-length: 8287168` (same as Universal-DB's `size`), `accept-ranges: bytes`.
- `/releases/permalink/latest` costs two calls (relative 302 and then 200): not used.
- Universal-DB lists only two gitlab.com projects with downloads: `netpass` and `cec-tool`.

### B8. Codeberg (Forgejo API v1), real project `FelixHomebrew/CtrAlarmo`

- Server version: `{"version":"17.0.0-128-0e5e0de+gitea-1.22.0"}`; swagger at
  `https://codeberg.org/swagger.v1.json`.
- `GET https://codeberg.org/api/v1/repos/FelixHomebrew/CtrAlarmo/releases?limit=2` → 200
  (`tests/fixtures/codeberg-ctralarmo-releases.json`, trimmed). Limit headers in the form of the
  IETF draft: `ratelimit-policy: "baseline";q=2000;w=600` and `ratelimit: "baseline";r=1999;t=600`
  (2000 per 600 s; 1999 left; 600 s until reset).
- Release fields as on GitHub: `tag_name`, `draft`, `prerelease`, `assets[]` with `name`, `size`,
  `browser_download_url`, `uuid`; **no digest**. Direct download (200, no redirect) with
  `content-length` equal to `size`.
- It was not confirmed empirically that `releases/latest` skips prereleases; that is why the list is requested.
  Other Forgejo/Gitea (Universal-DB has one on `gitea.com`): untested.

### B9. Universal-DB

- Universal-Updater downloads `https://db.universal-team.net/unistore/universal-db.unistore` (1 MB).
  FirmSync uses `https://db.universal-team.net/data/full.json` instead: 200, `application/json`,
  2 326 012 bytes raw and 485 496 with `Accept-Encoding: gzip`, served by GitHub Pages
  (`cache-control: max-age=600`). No checksums and no `sha256`/`md5` anywhere.
- JSON list of 473 entries; there is no per-application JSON (`/data/<slug>.json` gives 404). Keys:
  `slug` (unique), `title`, `version` (free text, 7 nulls: `git`, `nightly-2.1`…), `updated` (ISO UTC,
  467 of 473), `systems` (`3DS` 400, `DS` 82 and one in lowercase `3ds`: compare case-insensitively),
  `unique_ids`, `downloads{name: {url, size}}` and `github`/`gitlab`/`forgejo`.
- Hosts of the 844 download URLs: github.com 807, db.universal-team.net 7, codeberg.org 7,
  gitlab.com 4 and others (one is `http://`: `lolsnes.kuribo64.net`).
- FBI's slug is `fbi-nh` (not `fbi`). Anemone3DS: `anemone3ds`; Checkpoint: `checkpoint`.
- Universal-Updater decides updates by comparing `updated` with the saved date
  (`store/meta.cpp:134-139`): FirmSync does the same for these apps.
- Measured memory (32-bit build): ≈ 2.3 MB of the text + ≈ 3.2 MB of cJSON.

### B10. Minimum HTTPS calls per source

| source | calls | detail |
| --- | --- | --- |
| GitHub | 1 (+ download) | `releases?per_page=5`; 60/h without an account; SHA-256 digest per file |
| GitLab | 1 (+ download) | `releases?per_page=5`; 500 per window; no size or digest |
| Codeberg | 1 (+ download) | `releases?limit=5`; 2000/600 s; size without digest |
| Universal-DB | 1 in total (+ download) | `full.json` once per check; the URLs point to GitHub, GitLab, Codeberg or other hosts |
