# FirmSync

Aplicación homebrew para Nintendo 3DS que mantiene al día el CFW de la consola:

- **Luma3DS**: actualiza el `boot.firm` de la SD y lo **sincroniza con CTRNAND**, para que la consola
  arranque también sin SD.
- **GodMode9**: actualiza el payload `.firm` **y la carpeta `gm9/`**, sin tocar nunca los scripts ni
  los archivos que hayas modificado.

**Instalar Luma3DS en la SD (hito 5):** el botón **X** descarga la release, valida cada archivo (FIRM completo,
3DSX, PEM) y, tras una confirmación (dos si es más antigua, la misma versión con otro archivo o una etiqueta que no se
entiende), escribe `boot.3dsx`, `config/ssl/cacert.pem` y, el último, `boot.firm`, cada uno con su `.bak`. Un `boot.firm`
de la SD que no sea Luma se rechaza salvo que lo fuerces. **Sincronizar con CTRNAND (hito 6):** cada comprobación compara en solo lectura `/boot.firm` y el payload de GodMode9 de CTRNAND con los de la SD
(la tarjeta dice si son iguales); **Y** copia lo que difiera, con una confirmación por archivo (dos si hay que forzar), `.bak` y verificación por hash.
**Escribe en la NAND**: necesita una copia de la NAND hecha con GodMode9 y una SD con un Luma que arranque. Prueba primero con `dry_run = true`;
pasos en [`docs/TESTING.md`](docs/TESTING.md).

**Instalar GodMode9 en la SD (hito 7):** el botón **L** descarga la release, comprueba el FIRM y su `.sha` y, tras una
confirmación, escribe primero los archivos de `gm9/` y el último el payload (`GodMode9.firm`, con su `.bak`). En `gm9/`: lo
que no está se copia, lo que no has tocado se sobrescribe, lo que has modificado (o si no hay estado previo) se deja y la
versión nueva va a `<archivo>.new`, que se lista como conflicto. Nunca borra nada de `gm9/`, nunca instala
`GodMode9_dev.firm` ni `ntrboot/`. La copia del payload a CTRNAND es el hito 6.

> ⚠️ **En desarrollo. Todavía no hace nada útil: no la uses en tu consola.** Escribir en la NAND es
> delicado; la seguridad va por delante de las funciones. El estado de cada hito está en
> [`docs/ROADMAP.md`](docs/ROADMAP.md).

## Descargas

Cada [release](../../releases) publicada lleva `FirmSync.3dsx` (para el Homebrew Launcher) y
`FirmSync.cia` (para instalar), compilados por GitHub Actions
([`.github/workflows/build.yml`](.github/workflows/build.yml)). Cada push a `main` y cada pull request
dejan también los dos archivos como *artifacts* del workflow.

## Más apps (`apps.ini`)

FirmSync también puede instalar y mantener al día otras apps homebrew (Anemone3DS, FBI, Checkpoint…)
a partir de una lista tuya. Copia [`docs/apps.ini`](docs/apps.ini) a `sdmc:/3ds/firmsync/apps.ini` y
deja las apps que quieras: una sección `[Nombre]` por app, con `repo =` de dónde salen las versiones
(lo demás es opcional: `asset`, `path`, `enabled`). `repo` admite `propietario/nombre` o
`https://github.com/propietario/nombre` (GitHub), `https://codeberg.org/propietario/nombre`,
`https://gitlab.com/grupo/nombre` y `https://db.universal-team.net/3ds/<nombre>` (Universal-DB); cualquier
otra dirección, `http://` o una dirección con `?` se rechaza. En la app, pasa a la página
**Apps** con la cruceta (izquierda/derecha) o tocando su pestaña, pulsa **A** para comprobar y **X**
para instalar o actualizar la app marcada; antes te pregunta con el archivo, la ruta y el SHA-256.
Cada app puede instalarse como `.3dsx` (Homebrew Launcher), como `.cia` (aparece en el menú HOME) o ambos:
clave `format = 3dsx | cia | both` (por defecto `both`) y `cia_asset` (por defecto `*.cia`). Un CIA se valida antes
de dárselo al instalador del sistema (tamaño máximo 64 MiB, solo aplicaciones normales, contenido comprobado
contra el TMD); si esa versión ya está instalada, te lo pregunta una segunda vez antes de quitarla y reinstalar.
**Extras por app** (opcional): si existe `sdmc:/3ds/firmsync/extras/<nombre de la app>/`, su contenido se copia
con la app y refleja la raíz de la SD: `extras/Anemone3DS/3ds/Anemone3DS/config.json` va a
`sdmc:/3ds/Anemone3DS/config.json` (también valen `gm9/` y `luma/plugins/`). Al **instalar** una app que no estaba
instalada, cada extra se escribe (uno distinto que ya estuviera se reemplaza y su versión anterior queda en `.bak`),
salvo bajo `gm9/`: allí un extra nunca reemplaza un archivo distinto, ni al instalar, y queda al lado como `<archivo>.new`
(y un archivo de la versión de GodMode9 que `state.json` registra se rechaza);
al **actualizar**, solo se escriben los que faltan, y si el archivo ya existe y es distinto no se toca: el extra
queda al lado como `<archivo>.new` y se avisa (si ese `.new` ya tiene justo esos bytes, no se reescribe). Los idénticos se omiten. Nunca se escribe en `boot.firm`, `boot.3dsx`,
`luma/config.ini`, `luma/payloads/`, `3ds/firmsync/`, `Nintendo 3DS/`, ni en archivos que Luma o GodMode9 gestionan
según `config.ini`, ni en la ruta de instalación de ninguna app. Límites por app: 64 archivos, 4 MiB por archivo,
16 MiB en total y 8 niveles de carpetas; si algo los supera, una ruta no es válida (`..`, absoluta, caracteres raros;
solo ASCII, sin `~` seguido de un dígito ni componentes que empiecen por espacio), hay un enlace o entrada especial en la
carpeta, o algo en la SD estorba (una carpeta donde va un archivo, un archivo donde va una carpeta) no se copia nada
y la confirmación dice por qué. La confirmación muestra, por ejemplo, `Extras: 3 files, 1 replaces (old kept as .bak), 1 conflict`;
si la copia se corta por un error, el aviso dice `N of M extras copied before the error`; con `dry_run = true` solo
se anota en `log.txt` lo que se haría.

**Buscar en Universal-DB desde la app** (opcional, apagado por defecto). En la página **Apps**, toca el interruptor
`Universal-DB: off` de arriba a la derecha (o pon `universal_db_browser = true` en `[apps]` de `config.ini`: la app
reescribe ese archivo al tocarlo, conservando el resto). Con él encendido, **Y** abre el teclado del sistema: escribe parte
del nombre, del autor o del identificador y sale la lista (solo apps de 3DS con `.3dsx` o `.cia`; las que empiezan por
tu texto, primero; máximo 50 y un aviso de cuántas más hay; las que ya tienes en la lista salen marcadas). **A** abre la
ficha (autor, versión, formatos y tamaños, las primeras líneas de la descripción); **Yes (A)** añade la app a `apps.ini`
(sección con el nombre de la app, `repo = https://db.universal-team.net/3ds/<nombre>`) y sigue con la pregunta normal de
instalación. **B** sobre una app de la lista (página Apps) la quita de `apps.ini` tras preguntar: la app **sigue instalada**,
solo deja de comprobarse. **L** (`Install all missing apps`) pregunta una vez con la lista de las apps de `apps.ini` que
no están instaladas (útil tras reinstalar la consola, con el mismo `apps.ini`) y las instala una tras otra (las que son CIA se marcan en la pregunta y piden su propia confirmación antes de instalarse: **B**
la omite). Para si falla algo que afectaría a todas (red, límite del sitio, SD, batería baja, HOME); si falla solo una, sigue con
las demás. Cada una deja su resultado en el registro (SELECT). La lista de Universal-DB (unos 2,3 MB) se descarga al buscar y se libera al salir de
la búsqueda. Las ediciones de `apps.ini` y `config.ini` son acciones tuyas explícitas: se guardan aunque `dry_run = true`
(la instalación sí respeta `dry_run`). Antes de escribir se comprueba que el archivo resultante se carga; si no, no se toca.
Límite: 64 apps en `apps.ini`.

Si `apps.ini`
tiene un error, la página Apps lo dice y Luma3DS/GodMode9 siguen funcionando.

## Autoactualización

FirmSync puede actualizarse a sí mismo. Con la misma pulsación de **A** que comprueba Luma3DS y GodMode9, mira la última
versión publicada en `amt911/firmsync` (una sola consulta; nada de red al arrancar). Si hay una más nueva aparece abajo una
píldora «FirmSync vX.Y.Z disponible» y, en la pestaña Firmware, un chip táctil **Update FirmSync**. Al tocarlo pregunta una
vez (versión actual y nueva, archivo, tamaño, destino y SHA-256) y:

- Si lo ejecutas como `.3dsx`, descarga `FirmSync.3dsx`, comprueba tamaño, SHA-256 de GitHub y el propio archivo, y sustituye
  el archivo desde el que se ejecuta con la escritura segura; el anterior queda como `FirmSync.3dsx.bak`. El archivo puede estar en
  `sdmc:/3ds/` (por ejemplo `sdmc:/3ds/FirmSync.3dsx` o `sdmc:/3ds/Herramientas/FirmSync.3dsx`) o directamente en `sdmc:/3ds/firmsync/`
  (`sdmc:/3ds/firmsync/FirmSync.3dsx`, la disposición del Homebrew Launcher); **nunca** en una subcarpeta de `sdmc:/3ds/firmsync/`
  (`tmp/`, `extras/`…), en `gm9/` ni siendo un archivo de Luma o GodMode9. Si el lanzador no da la ruta del archivo, la autoactualización
  queda desactivada y la píldora dice por qué.
- Si lo ejecutas instalado (CIA), descarga `FirmSync.cia` y lo instala sobre sí mismo con el instalador del sistema (solo
  acepta el título de FirmSync; nunca borra primero; si esa versión ya está, termina con un aviso). Solo se considera CIA si el
  sistema dice que el programa en ejecución es el título de FirmSync; si no hay esa prueba ni una ruta `.3dsx`, no se actualiza.

Después muestra «Reinicia FirmSync»; el programa en marcha sigue siendo el anterior hasta que lo reinicies.

Reglas: solo una versión **publicada**, que no sea borrador ni prerelease, con etiqueta mayor que la que corre y con el SHA-256
que da GitHub (sin SHA-256 no hay actualización). **Las compilaciones de desarrollo (versión sin etiqueta, como `0.0.0-dev`) nunca
se actualizan**: solo muestran cuál es la última versión (o «sin versión publicada»). El repositorio se fija al compilar
(`make SELF_REPO=dueño/nombre`, por defecto `amt911/firmsync`); no existe ninguna clave de `config.ini` para cambiarlo, y con
`dry_run = true` se descarga y se comprueba todo pero no se escribe nada. Al compilar se quita una `v` inicial de `VERSION` (una compilación
local sobre la etiqueta exacta `v1.2.3` es una compilación de versión); una etiqueta con una parte mayor que 65535 no es una versión y se rechaza.
Una versión recién publicada cuyos archivos aún no están (CI los sube unos minutos después) se muestra como «se está publicando», no como error.

**Volver atrás:** con el `.3dsx`, copia `FirmSync.3dsx.bak` sobre `FirmSync.3dsx`; con el CIA, reinstala el CIA anterior con
FBI (instalar una versión más antigua encima exige borrar la actual primero).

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
([`tools/setup-cia-tools.sh`](tools/setup-cia-tools.sh)): cada descarga va fijada por SHA-256, y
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
  `3ds-libarchive`, `3ds-zlib` — la lista exacta queda fijada en [`docs/RESEARCH.md`](docs/RESEARCH.md).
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

## Licencia

GPLv3 — ver [`LICENSE`](LICENSE).
