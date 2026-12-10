# Desarrollo de FirmSync

Cómo compilar y probar FirmSync. La guía para usarlo está en el [`README`](../README.md); las reglas del proyecto, en
[`AGENTS.md`](../AGENTS.md); los pasos de prueba en consola, en [`TESTING.md`](TESTING.md).

## Compilar

### Opción A — contenedor (recomendada, no instala nada en el sistema)

Necesitas `podman` o `docker`. El script usa la imagen oficial `devkitpro/devkitarm`, fijada por digest
(la misma que usa CI):

```bash
tools/dkp.sh make        # -> FirmSync.3dsx
tools/dkp.sh make cia    # -> FirmSync.cia
tools/dkp.sh make clean
```

`make cia` descarga y prepara `makerom` y `bannertool` en `tools/bin/` la primera vez
([`tools/setup-cia-tools.sh`](../tools/setup-cia-tools.sh)): cada descarga va fijada por SHA-256, y
`makerom` se compila desde su código fuente (v0.19.0) porque el binario publicado necesita una glibc
más nueva que la del contenedor.

### Opción B — devkitPro instalado en Linux

La guía oficial está en <https://devkitpro.org/wiki/Getting_Started> y
<https://devkitpro.org/wiki/devkitPro_pacman>. Resumen de lo que hace la imagen oficial de devkitPro
([`devkitPro/docker`](https://github.com/devkitPro/docker)), que es la referencia que usamos:

- **Debian / Ubuntu**:

  ```bash
  wget https://apt.devkitpro.org/install-devkitpro-pacman
  chmod +x ./install-devkitpro-pacman
  sudo ./install-devkitpro-pacman
  sudo dkp-pacman -S 3ds-dev
  ```

- **Arch Linux**: devkitPro se añade como repositorio de `pacman`. Hay que importar y firmar sus
  claves siguiendo la guía oficial y añadir a `/etc/pacman.conf`:

  ```ini
  [dkp-libs]
  Server = https://pkg.devkitpro.org/packages

  [dkp-linux]
  Server = https://pkg.devkitpro.org/packages/linux/$arch
  ```

  y después `sudo pacman -Syu` y `sudo pacman -S 3ds-dev`.

- **Portlibs** que usará FirmSync (red y descompresión): `3ds-curl`, `3ds-mbedtls`,
  `3ds-libarchive`, `3ds-zlib` — la lista exacta queda fijada en [`docs/RESEARCH.md`](RESEARCH.md).
  Se instalan con `sudo dkp-pacman -S <paquete>` (en Arch, `sudo pacman -S <paquete>`).
- El paquete `devkit-env` deja las variables en `/etc/profile.d/devkit-env.sh`
  (`DEVKITPRO=/opt/devkitpro`, `DEVKITARM=$DEVKITPRO/devkitARM`); abre una sesión nueva tras instalar.

Luego, en la raíz del repo: `make` y `make cia`.

## Tests

La lógica que no necesita la consola (versiones, validación de FIRM, rutas, `config.ini`,
`state.json`, la política de `gm9/`, el texto para la pantalla) está en `src/core/` y se prueba en el
PC con el gcc del sistema, sin devkitPro:

```bash
make test        # todos los tests (con AddressSanitizer y UBSan)
make venv        # una vez: gcovr y universalmutator en tools/.venv
make coverage    # mínimo de cobertura
make mutation    # mínimo de mutación (tarda unos minutos)
```

`make firmcheck && build/host/firmcheck boot.firm GodMode9.firm` pasa la validación de FIRM de
FirmSync sobre archivos reales.
