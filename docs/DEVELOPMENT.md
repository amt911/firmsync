# FirmSync development

How to build and test FirmSync. The guide to using it is in the [`README`](../README.md); the project rules, in
[`AGENTS.md`](../AGENTS.md); the console test steps, in [`TESTING.md`](TESTING.md).

## Building

### Option A — container (recommended, installs nothing on the system)

You need `podman` or `docker`. The script uses the official `devkitpro/devkitarm` image, pinned by digest
(the same one CI uses):

```bash
tools/dkp.sh make        # -> FirmSync.3dsx
tools/dkp.sh make cia    # -> FirmSync.cia
tools/dkp.sh make clean
```

`make cia` downloads and prepares `makerom` and `bannertool` in `tools/bin/` the first time
([`tools/setup-cia-tools.sh`](../tools/setup-cia-tools.sh)): each download is pinned by SHA-256, and
`makerom` is built from its source code (v0.19.0) because the published binary needs a newer glibc
than the container's.

### Option B — devkitPro installed on Linux

The official guide is at <https://devkitpro.org/wiki/Getting_Started> and
<https://devkitpro.org/wiki/devkitPro_pacman>. Summary of what devkitPro's official image does
([`devkitPro/docker`](https://github.com/devkitPro/docker)), which is the reference we use:

- **Debian / Ubuntu**:

  ```bash
  wget https://apt.devkitpro.org/install-devkitpro-pacman
  chmod +x ./install-devkitpro-pacman
  sudo ./install-devkitpro-pacman
  sudo dkp-pacman -S 3ds-dev
  ```

- **Arch Linux**: devkitPro is added as a `pacman` repository. You have to import and sign its
  keys following the official guide and add to `/etc/pacman.conf`:

  ```ini
  [dkp-libs]
  Server = https://pkg.devkitpro.org/packages

  [dkp-linux]
  Server = https://pkg.devkitpro.org/packages/linux/$arch
  ```

  and then `sudo pacman -Syu` and `sudo pacman -S 3ds-dev`.

- **Portlibs** FirmSync will use (networking and decompression): `3ds-curl`, `3ds-mbedtls`,
  `3ds-libarchive`, `3ds-zlib` — the exact list is pinned in [`docs/RESEARCH.md`](RESEARCH.md).
  They are installed with `sudo dkp-pacman -S <package>` (on Arch, `sudo pacman -S <package>`).
- The `devkit-env` package leaves the variables in `/etc/profile.d/devkit-env.sh`
  (`DEVKITPRO=/opt/devkitpro`, `DEVKITARM=$DEVKITPRO/devkitARM`); open a new session after installing.

Then, in the repo root: `make` and `make cia`.

## Tests

The logic that does not need the console (versions, FIRM validation, paths, `config.ini`,
`state.json`, the `gm9/` policy, the on-screen text) is in `src/core/` and is tested on the
PC with the system gcc, without devkitPro:

```bash
make test        # all the tests (with AddressSanitizer and UBSan)
make venv        # once: gcovr and universalmutator in tools/.venv
make coverage    # minimum coverage
make mutation    # minimum mutation score (takes a few minutes)
```

`make firmcheck && build/host/firmcheck boot.firm GodMode9.firm` runs FirmSync's FIRM
validation on real files.
