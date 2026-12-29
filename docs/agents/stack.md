# Stack

Toolchain and libraries FirmSync builds with (moved here from `AGENTS.md` to keep it under its 32 KiB budget).

| Piece | Version / source | Role |
| --- | --- | --- |
| devkitARM + libctru | `devkitpro/devkitarm` container pinned by digest, plus libctru 2.7.1 pinned by `tools/dkp-setup.sh` | 3DS toolchain, system calls, text console |
| 3ds portlibs | exact names verified with `dkp-pacman -Ss` in `docs/RESEARCH.md` | libcurl + mbedtls (HTTPS), libarchive + zlib (unzip) |
| cJSON | vendored in `lib/cJSON/` | `state.json`, GitHub API responses |
| LZMA SDK | vendored in `lib/lzma-sdk/` (7-Zip 26.06, public domain) | `.7z` releases (`core/sevenz.c`) |
| Noto Sans | vendored in `lib/noto-sans/` (v2.015, OFL 1.1), built to `.bcfnt` by `mkbcfnt` | UI text fonts, baked per pixel size |
| makerom + bannertool | pinned release + SHA-256 in `tools/setup-cia-tools.sh` | `.cia` packaging, banner and icon |
| gcc (host) | system gcc | `make test` over `src/core/` |
| Azahar (emulator) | optional | UI and navigation only |
