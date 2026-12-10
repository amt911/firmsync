# RESEARCH — lo que dice el código real (paso 0 del spec)

Investigación del 2026-12-09. Cada afirmación cita el fichero y la línea en un commit concreto, o la
página de la que sale. Si algo de aquí contradice el spec
([`superpowers/specs/2026-12-09-firmsync-design.md`](superpowers/specs/2026-12-09-firmsync-design.md)),
**manda esto**, y el cambio se le ha comunicado al usuario antes de seguir.

Versiones de referencia (clones superficiales; los enlaces apuntan a estos commits):

| Proyecto | Ref | Commit |
| --- | --- | --- |
| Luma3DS | tag `v13.5` (última release, 2026-11-02) | `a50bf165f04f91c1bcf8a9384f773d4855cf50e1` |
| GodMode9 | `master` (última release `v2.2.3`, 2026-03-31) | `a8cf4fe78c3c03b606fbd3fb4f9258e107348ddf` |
| Hamcha/lumaupdate | `master` (2018-01-03) | `ad220f74fedb75ad9b3d3491dfc18c4f63962a3b` |
| KunoichiZ/lumaupdate (fork) | `master` (2022-03-18) | `ecdbbb9ded7653d2e85208ff0e848787fbe5ed45` |
| Universal-Updater | `master` (2026-12-01) | `5ae9a32bb27b4e5d641efadd28efc73cd94416c1` |
| FBI | `master` (2022-11-11) | `ec259153e25fc77ee999b8caadac7e73d2e5e41a` |
| libctru | `2.7.0` (la de la imagen fijada) / `v2.7.1` (última) | — |

Abreviaturas de enlace: `L:` = `https://github.com/LumaTeam/Luma3DS/blob/a50bf165f04f91c1bcf8a9384f773d4855cf50e1/`,
`G:` = `https://github.com/d0k3/GodMode9/blob/a8cf4fe78c3c03b606fbd3fb4f9258e107348ddf/`,
`K:` = `https://github.com/KunoichiZ/lumaupdate/blob/ecdbbb9ded7653d2e85208ff0e848787fbe5ed45/`,
`U:` = `https://github.com/Universal-Team/Universal-Updater/blob/5ae9a32bb27b4e5d641efadd28efc73cd94416c1/`.

---

## ⚠️ Resumen: lo que cambia respecto al spec

Por orden de importancia. Los puntos 1 y 2 ya tienen decisión del usuario (ver el final).

1. **Luma3DS ya copia su `boot.firm` a CTRNAND por sí mismo, desde la v12.0 (feb. 2023).** La primera
   vez que arranca desde la SD una versión más nueva que la última que arrancó, copia el `boot.firm`
   de la SD a `nand:/boot.firm` (ver [A](#a-luma-ya-sincroniza-ctrnand-él-solo)). El problema 1 del
   spec («no copia el `boot.firm` nuevo a CTRNAND») **ya no existe** para Luma ≥ 12.0, salvo que el
   usuario haya creado el archivo de exclusión que añadió la v13.5. La sincronización de Luma en
   FirmSync pasa a ser sobre todo una **comprobación** (CTRNAND igual o distinto a la SD).
2. **El Luma3DS Updater que escribía en CTRNAND no es `Hamcha/lumaupdate`** (ese solo escribía en la
   SD), sino su fork **`KunoichiZ/lumaupdate`** ([§1](#1-acceso-a-ctrnand-desde-homebrew)).
3. **3dbrew dice que el archive `NAND CTR FS` (0x567890AB) no es accesible por `fs:USER`**, pero
   KunoichiZ/lumaupdate y FBI lo abren con `FSUSER_OpenArchive` normal. El código real gana, pero hay
   que **comprobarlo en la consola con una prueba de solo lectura** antes de escribir nada
   ([§1](#1-acceso-a-ctrnand-desde-homebrew)).
4. **La validación FIRM del spec es más floja que la de Luma y GM9.** Propongo añadir lo que ellos
   comprueban: alineación a 0x200 de offset y tamaño, direcciones de carga en rangos permitidos,
   entrypoint ARM9 dentro de una sección, tamaño máximo, y rechazar FIRMs marcados como boot9strap
   ([§4](#4-formato-firm)).
5. **La fuente de la consola de libctru es CP437**: tiene `á é í ó ú ñ Ñ ü ¿ ¡ É` pero **no** `Á Í Ó Ú`.
   Los mensajes en español necesitan pasar de UTF-8 a CP437 ([E](#e-la-fuente-de-la-consola-es-cp437)).
6. **La imagen de devkitPro fijada trae libctru 2.7.0, y las notas de Luma v13.5 piden libctru
   ≥ 2.7.1** para homebrew en modos de memoria ampliada (Dev1). Propongo compilar con 2.7.1
   ([F](#f-libctru-271)).
7. **Los tags no siempre tienen tres partes** (`v13.5`), y **las prereleases de GM9 no van en orden de
   fecha** (`v2.2.0` pre se publicó después de `v2.2.1`): comparar siempre por tag, nunca por fecha
   ([H](#h-api-de-github)).
8. **La batería**: el porcentaje exacto sale de `MCUHWC_GetBatteryLevel` (servicio `mcu::HWC`, una
   sola sesión a la vez); `PTMU_GetBatteryLevel` solo da tramos 0–5 ([C](#c-batería)).

---

## 1. Acceso a CTRNAND desde homebrew

**Lo que hacía el updater.** `Hamcha/lumaupdate` (`master`, 2018) es el updater de la época
arm9loaderhax y **no toca CTRNAND**: solo abre `ARCHIVE_SDMC` (`source/lumautils.cpp:12`,
`source/arnutil.cpp:52`) y escribe el payload en la SD (`source/update.cpp:9`, ruta por defecto
`/arm9loaderhax.bin` en `source/main.cpp:60`). Su rama `reboot` (2017) tampoco. Quien añadió CTRNAND
fue el fork **KunoichiZ/lumaupdate** (419 ★, el «Luma3DS Updater» que se usaba con `boot.firm`):

- Abre la raíz de CTRNAND con `FSUSER_OpenArchive(&ctrArchive, ARCHIVE_NAND_CTR_FS, fsMakePath(PATH_EMPTY, ""))`
  — `K:source/update.cpp#L93-L96` (copia de seguridad) y `K:source/update.cpp#L226-L227` (escritura).
- Ruta: `/boot.firm` en la raíz del archive (`K:source/update.cpp#L94`, `#L234`).
- Backup: `FSUSER_RenameFile("/boot.firm" → "/boot.firm.bak")`; si falla con `0xC82044BE` (el destino
  ya existe) borra el `.bak` viejo y repite; `0xC8804478` = no había `boot.firm`
  (`K:source/update.cpp#L104-L121`).
- Escritura: `FSUSER_OpenFile(..., FS_OPEN_WRITE | FS_OPEN_CREATE)` + `FSFILE_Write(..., FS_WRITE_FLUSH)`
  (`K:source/update.cpp#L235-L245`). **No** escribe en temporal, **no** relee ni compara hash.
- Permisos que pide su CIA: `FileSystemAccess: DirectSdmc, Core, CtrNandRo, CtrNandRw, CtrNandRoWrite`
  e `IoAccessControl: FsMountNand, FsMountNandRoWrite, FsMountTwln, FsMountWnand, FsMountCardSpi`
  (`K:rominfo.rsf#L24-L35`).

FBI abre el mismo archive igual: `files_open_nand_warning(ARCHIVE_NAND_CTR_FS)`
(`source/fbi/files.c:441`) → `FSUSER_OpenArchive(&arch, id, path)` (`source/core/fs.c:99`).

**Constantes (libctru 2.7.0, `include/3ds/services/fs.h`):** `ARCHIVE_SDMC = 0x00000009` (l. 58),
`ARCHIVE_NAND_RW = 0x1234567D` (l. 64), `ARCHIVE_NAND_RO = 0x1234567E` (l. 65),
`ARCHIVE_NAND_CTR_FS = 0x567890AB` (l. 69). Bits de acceso (`include/3ds/exheader.h`):
`FSACCESS_NANDRO_RO = BIT(9)`, `FSACCESS_NANDRW = BIT(10)`, `FSACCESS_NANDRO_RW = BIT(11)` (l. 36-38).

**Contradicción con 3dbrew.** La tabla de archives de
[Filesystem services](https://www.3dbrew.org/wiki/Filesystem_services) dice para `0x567890AB NAND CTR FS`:
accesible por FS **No**, por FSPXI **Sí**, máscara de acceso «?». El código de dos homebrew muy usados
dice lo contrario. **Decisión de seguridad:** el primer paso del hito 6 en hardware será de **solo
lectura** — abrir `ARCHIVE_NAND_CTR_FS`, leer `/boot.firm` y mostrar su SHA-256 — y no se escribe
nada en CTRNAND hasta que esa prueba pase en tu consola.

**¿3dsx y CIA igual?** Bajo Luma, sí, por dos parches de Luma:

- **PM da todos los permisos de FS a todo proceso** que lanza, no solo a los 3dsx:
  `storageInfo.fs_access_info = 0xFFFFFFFF;` con el comentario «Not in official PM: patch local caps
  to give access to everything» (`L:sysmodules/pm/source/launch.c#L76-L79`).
- **El cargador de 3dsx (hbldr)** hace lo mismo en el exheader que fabrica:
  `localcaps0->storage_info.fs_access_info = 0xFFFFFFFF; // Give access to everything`
  (`L:sysmodules/loader/source/hbldr.c#L284`).
- **SM no comprueba la lista de servicios:** `return true; // Service access list checks removed for
  Luma3DS` (`L:sysmodules/sm/source/services.c#L45`). Cualquier proceso puede abrir cualquier servicio
  (también `mcu::HWC`, ver [C](#c-batería)).

Por tanto, **lanzado como 3dsx o instalado como CIA, bajo Luma, FirmSync tiene acceso a CTRNAND sin
pedir nada en el RSF**. Aun así, el RSF de la CIA pide desde el hito 6 un **subconjunto** de los
permisos de KunoichiZ, para no depender solo del parche de PM:

| Permiso | KunoichiZ | FirmSync (`resources/app.rsf`) | Por qué |
| --- | --- | --- | --- |
| `DirectSdmc` | sí | sí (ya estaba) | la SD |
| `CtrNandRo` (bit 9), `CtrNandRw` (bit 10) | sí | **sí** | abrir `ARCHIVE_NAND_CTR_FS` y escribir `/boot.firm` y `/rw/luma/` |
| `IoAccessControl: FsMountNand` | sí | **sí** | montar la NAND |
| `CtrNandRoWrite` (bit 11), `FsMountNandRoWrite` | sí | **no** | escribir en `nand:/ro`: FirmSync nunca lo hace |
| `FsMountTwln`, `FsMountWnand` | sí | **no** | particiones TWL y W: fuera de alcance (spec) |
| `FsMountCardSpi`, `Core` | sí | **no** | sin relación con CTRNAND |

El criterio es el mínimo privilegio: lo que se quita ampliaría el alcance de una escritura equivocada.
**Sin probar:** que `CtrNandRw` solo (sin `CtrNandRoWrite`) baste para abrir y escribir en
`ARCHIVE_NAND_CTR_FS` desde la CIA no está verificado; lo dirá la prueba de solo lectura en la consola
(`docs/TESTING.md`). Si faltara algún permiso, el efecto es un error de FS (nada se escribe), no un
riesgo para el arranque; el `.3dsx` no lo notaría (Luma le da acceso total).

## 2. Carpeta de Luma en CTRNAND

**Confirmado.** Luma elige su carpeta según desde dónde arrancó:

- `const char *mainDir = isSd ? "/luma" : "/rw/luma";` y hace `f_chdir` a ella
  (`L:arm9/source/fs.c#L46-L66`).
- `isSdMode` sale de la ruta desde la que boot9strap lanzó Luma: `sdmc` → SD, `nand` → CTRNAND
  (`L:arm9/source/main.c#L147-L156`).
- Los payloads del chainloader se buscan en `payloads/` **relativo a esa carpeta**
  (`L:arm9/source/fs.c#L261-L269`); la ruta absoluta que se pasa al payload es
  `sdmc:/luma/<path>` o `nand:/rw/luma/<path>` (`L:arm9/source/firm.c#L304-L306`).
- Nombres: el patrón por botón es `<botón>_*.firm` (`#define PATTERN(a) a "_*.firm"`,
  `L:arm9/source/fs.h#L31`), p. ej. `start_GodMode9.firm`, `x_GodMode9.firm`. Sin botón se muestra
  el menú con todos los `.firm` de la carpeta.
- Luma crea él mismo `nand:/rw/luma/payloads` en el proceso de actualización
  (`L:arm9/source/fs.c#L532`).

**Consecuencia:** un payload en `nand:/rw/luma/payloads/` **solo se usa cuando Luma arranca desde
CTRNAND** (sin SD, o con la SD sin `boot.firm` válido). Con la SD puesta, Luma usa
`sdmc:/luma/payloads/`. La ruta `ctrnand_payload_path = /rw/luma/payloads/GodMode9.firm` del spec es
correcta, y la lista blanca `/boot.firm` + `/rw/luma/` también.

## 3. Versión de Luma en ejecución

**Confirmado:** `svcGetSystemInfo(&out, 0x10000, 0)`.

- Tipo `0x10000`, parámetro `0` → `SYSTEM_VERSION(versionMajor, versionMinor, versionBuild)`
  (`L:k11_extension/source/svc/GetSystemInfo.c#L38-L53`), y
  `#define SYSTEM_VERSION(major, minor, revision) (((major)<<24)|((minor)<<16)|((revision)<<8))`
  (`L:k11_extension/include/types.h#L78-L79`). Es decir: `major = out >> 24`,
  `minor = (out >> 16) & 0xFF`, `build = (out >> 8) & 0xFF`.
- El propio código pide usar solo los parámetros `0`, `1` y `0x200`: «Please do not use these, except
  0, 1, and 0x200» (`#L49-L50`). `1` = hash del commit (`#L54-L56`), `0x200` = `isRelease`
  (`#L151-L153`). `0x203` = `isSdMode` existe (`#L160-L162`) pero está fuera de la lista estable.
- Rosalina lo usa igual: `svcGetSystemInfo(&out, 0x10000, 0)` (`L:sysmodules/rosalina/source/menu.c#L449`).
- Si la versión no tiene tercera parte (`v13.5`), `VERSION_BUILD` vale 0
  (`L:arm9/Makefile#L15`, `#L30-L31`): Luma v13.5 en ejecución = `13.5.0`.
- Sin Luma (otro CFW), la llamada falla: FirmSync debe tratarlo como «Luma no detectado» y no
  ofrecer la sincronización a CTRNAND.

**Versión del `boot.firm` de la SD sin arrancarlo.** El binario lleva la cadena
`"Luma3DS v13.5 configuration"` (comprobado con `strings` sobre el `boot.firm` de la release): sale
de `CONFIG_TITLE = "$(APP_TITLE) $(REVISION) configuration"` (`L:arm9/Makefile#L170`), con
`REVISION` = `git describe` (`#L12`): `v13.5` en una release, `v13.5-<hash>` en una compilación de
desarrollo. Es lo mismo que hacía lumaupdate (`versionMemsearch`). Si no aparece, «desconocida».
GodMode9 igual: su `.firm` contiene `"GodMode9 v2.2.3"`.

## 4. Formato FIRM

**Cabecera** ([3dbrew: FIRM](https://www.3dbrew.org/wiki/FIRM), comprobado):

| Offset | Tamaño | Campo |
| --- | --- | --- |
| 0x000 | 4 | magic `FIRM` |
| 0x004 | 4 | prioridad de arranque (normalmente 0) |
| 0x008 | 4 | entrypoint ARM11 |
| 0x00C | 4 | entrypoint ARM9 |
| 0x010 | 0x30 | reservado |
| 0x040 | 4 × 0x30 | cabeceras de sección |
| 0x100 | 0x100 | firma RSA-2048 del SHA-256 de la cabecera |

**Cabecera de sección (0x30):** `+0x00` offset, `+0x04` dirección física de carga, `+0x08` tamaño
(0 = sección no existe), `+0x0C` método de copia (0 NDMA, 1 XDMA, 2 memcpy; Process9 lo ignora),
`+0x10` SHA-256 de la sección (32 bytes).

**La firma no sirve para validar**: los FIRM de Luma y GM9 no van firmados por Nintendo (boot9strap
arranca por sighax), así que la validación se apoya en los hashes de sección.

**Comprobado con las releases reales** (script de comprobación sobre los archivos descargados): las 4
secciones del `boot.firm` de Luma v13.5 y las 3 de `GodMode9.firm` v2.2.3 tienen offset y tamaño
dentro del archivo y su SHA-256 coincide con el de la cabecera; la sección vacía de GM9 tiene el hash
a cero.

**Lo que comprueban Luma y GM9 además** — propongo adoptarlo (es lo que el propio Luma exige para
arrancar un payload, `L:arm9/source/firm.c#L60-L107`, y lo que GM9 exige para instalar o arrancar uno,
`G:arm9/source/game/firm.c#L12-L37`, `#L39-L70`, `#L93-L149`):

- `section.offset ≥ 0x200`; `offset % 0x200 == 0` y `size % 0x200 == 0`; `address % 4 == 0`.
- Sin desbordamiento de `address + size`; `offset + size` dentro del archivo.
- Dirección de carga dentro de rangos permitidos. Luma: `0x08000000–0x08100000`,
  `0x18000000–0x18600000`, `0x1FF00000–0x1FFFFC00`, `0x20000000–0x28000000`. GM9 (arrancable):
  `0x08000040–0x08100000`, `0x18000000–0x18600000`, `0x1FF00000–0x1FFFFC00`, `0x20000000–0x27FFFA00`.
- Entrypoint ARM9 ≠ 0 y dentro de alguna sección; ARM11 = 0 o dentro de alguna sección.
- Tamaño total ≤ 4 MiB (`FIRM_MAX_SIZE 0x400000`, `G:arm9/source/game/firm.h#L7`).
- **Rechazar FIRMs de boot9strap**: GM9 los reconoce por `'B','9','S'` en los bytes 0x3D–0x3F de la
  cabecera (`G:arm9/source/game/firm.c#L106-L108`). Instalar b9s está fuera del alcance; un FIRM así
  no se escribe nunca.

## 5. Assets de las releases

**Luma3DS v13.5** (última, 2026-11-02, no prerelease): un solo asset, **`Luma3DSv13.5.zip`** (ZIP, no
7z), 545 619 bytes, SHA-256 `c2b701143beaf4efd30794839d0802b58ea3d06355580485485bfe6806a0e2a3`
(digest publicado por GitHub y comprobado). Contenido:

```text
boot.firm                 307712   ← en la raíz del zip
boot.3dsx                 390912   ← Homebrew Menu
config/ssl/cacert.pem     200116   ← bundle de CA para homebrew con cURL (nota de la v13.5)
```

Las notas de la v13.5 explican el `cacert.pem`: «ships with an updated `cacert.pem` which does not
contain the compromised eMudhra and Sectigo certificates. `cacert.pem` is used by homebrew that uses
cURL». Al descomprimir el zip en la raíz de la SD queda en `sdmc:/config/ssl/cacert.pem`, la ruta
que usa Universal-Updater
([§6](#6-https-en-3ds)). **Pregunta abierta:** el spec solo actualiza `boot.firm`; ¿debe FirmSync
actualizar también `boot.3dsx` y `config/ssl/cacert.pem` al actualizar Luma?

**GodMode9 v2.2.3** (última, 2026-03-31): un solo asset, **`GodMode9-v2.2.3-20260331144941.zip`**
(el nombre lleva fecha y hora: hay que elegirlo por patrón `GodMode9-*.zip`), 3 493 133 bytes, SHA-256
`3673b86240efa4b47769d2d22e1c9e234a906c40163ed54c821164143501beca`. Contenido:

```text
GodMode9.firm              726528   ← el payload
GodMode9.firm.sha              32   ← SHA-256 crudo de GodMode9.firm (comprobado: coincide)
GodMode9_dev.firm (+ .sha)         ← para consolas de desarrollo: NUNCA instalar en una retail
ntrboot/GodMode9_ntr*.firm (+ .sha) ← para ntrboot: fuera del alcance
gm9/languages/*.trf, *.frf          ← traducciones (22 archivos)
gm9/scripts/GM9Megascript.gm9
gm9/scripts/NANDManager.gm9
gm9/support/decTitleKeys.bin.here  ← archivos vacíos (0 bytes): marcadores
gm9/support/seeddb.bin.here
README.md, lua-doc.md, elf/*.elf, sample/*.gm9|*.lua
```

Subcarpetas de `gm9/`: **`languages/`, `scripts/`, `support/`**. Ojo con `support/`: el usuario pone
ahí `seeddb.bin` y `decTitleKeys.bin`; la política del spec no los toca (no vienen en la release).
El `.sha` da una comprobación extra gratis: `SHA-256(GodMode9.firm) == GodMode9.firm.sha` antes de
instalar.

## 6. HTTPS en 3DS

Cómo lo hace Universal-Updater (`U:source/utils/download.cpp`):

- **`soc`**: `memalign(0x1000, 0x100000)` y `socInit(buf, 0x100000)` — 1 MiB alineado a 4 KiB
  (`#L179-L189`).
- **cURL** (`#L207-L223`): `CURLOPT_FOLLOWLOCATION 1`, `CURLOPT_MAXREDIRS 50`,
  `CURLOPT_FAILONERROR 1`, `CURLOPT_CONNECTTIMEOUT 20`, `CURLOPT_USERAGENT`, HTTP/2 sobre TLS,
  `CURLOPT_ACCEPT_ENCODING "gzip"`, escritura por `CURLOPT_WRITEFUNCTION`.
- **Certificados**: `CURLOPT_CAINFO` = `sdmc:/config/ssl/cacert.pem` (`#L56`, `#L220-L221`), es decir,
  **de la SD**, no de romfs.
- **Mal ejemplo que no se copia**: si falta el `cacert.pem`, lo descarga de `https://curl.se/ca/cacert.pem`
  **con la verificación TLS desactivada** (`sslVerify = false` en `UpdateCACert`, `#L845-L858`). FirmSync
  no hace eso: el bundle va dentro de romfs (como dice el spec) y `CURLOPT_SSL_VERIFYPEER` no se toca.
- Enlaza `-lcurl -lmbedtls -lmbedx509 -lmbedcrypto -larchive -lbz2 -llzma -lz -lzstd`
  (`U:Makefile#L125`) y descomprime con libarchive, `archive_read_support_format_all`
  (`U:source/utils/extract.cpp#L44-L54`).

**Redirecciones y cadenas TLS (comprobado hoy desde el PC):**

- `github.com/<owner>/<repo>/releases/download/...` responde **302** a
  `release-assets.githubusercontent.com` (otro dominio): hace falta `CURLOPT_FOLLOWLOCATION`.
- `api.github.com` y `github.com`: certificado ECDSA de Sectigo (`Sectigo Public Server Authentication
  CA DV E36` → `Root E46` → `USERTrust ECC Certification Authority`).
- `release-assets.githubusercontent.com`: Let's Encrypt (`YR2` → `Root YR` → `ISRG Root X1`).
- El `cacert.pem` de Luma v13.5 contiene `USERTrust ECC`, `Sectigo Public Server Authentication Root
  E46` e `ISRG Root X1`; el bundle que fijemos para romfs tiene que contenerlos también (hito 4).
- mbedtls 2.28.8 de devkitPro tiene TLS 1.2, ECDSA, P-256 y **P-384** activados
  (`include/mbedtls/config.h`: `MBEDTLS_SSL_PROTO_TLS1_2`, `MBEDTLS_ECDSA_C`,
  `MBEDTLS_ECP_DP_SECP384R1_ENABLED`, `MBEDTLS_KEY_EXCHANGE_ECDHE_ECDSA_ENABLED`); cURL 8.4.0 está
  compilado con mbedTLS (`curl-config --features`: `SSL`, `mbedTLS`, `HTTPS`). TLS 1.3 no.

## 7. Portlibs disponibles

`dkp-pacman -Ss` dentro de la imagen fijada (con la base de datos sincronizada hoy), nombres exactos:

| Paquete | Versión | Para qué | Depende de |
| --- | --- | --- | --- |
| `3ds-curl` | 8.4.0-1 | HTTPS | `3ds-zlib`, `3ds-mbedtls` |
| `3ds-mbedtls` | 2.28.8-1 | TLS, y SHA-256 en la consola | — |
| `3ds-libarchive` | 3.7.4-1 | descomprimir los `.zip` | `3ds-bzip2`, `3ds-zlib`, `3ds-liblzma`, `3ds-libzstd` |
| `3ds-zlib` | 1.3.1-1 | deflate | — |
| `3ds-bzip2`, `3ds-liblzma`, `3ds-libzstd` | 1.0.8-1, 5.8.2-1, 1.5.5-2 | dependencias de libarchive | — |
| `libctru` | 2.7.0-1 instalada, **2.7.1-1 disponible** | — | — |

Todos son del grupo `3ds-portlibs`, que la imagen oficial ya trae entero. Orden de enlace, de los
`.pc`: `-lcurl -lmbedtls -lmbedx509 -lmbedcrypto -lz` (`libcurl.pc`) y
`-larchive -lz -lbz2 -llzma -llz4 -lzstd` (`libarchive.pc`: **también `-llz4`**, paquete `3ds-lz4`,
que no sale en las dependencias de pacman pero sí en el `.pc`).

**JSON**: existen `3ds-jansson` 2.13 y `3ds-libjson-c` 0.16, pero **cJSON vendorizado sigue siendo
mejor aquí**: la lógica pura se prueba en el PC con gcc, y cJSON (dos archivos, MIT) compila igual en
los dos lados sin instalar nada en el host.

**SHA-256**: en la consola lo da mbedtls; la lógica pura (validación FIRM) también lo necesita en el
PC. Se decide en el plan del hito 3 (vendorizar `sha256.c` de mbedtls, Apache-2.0, compatible con
GPLv3, para los dos lados).

---

## Extras que el spec no preguntaba pero cambian el diseño

### A. Luma ya sincroniza CTRNAND él solo

`doLumaUpgradeProcess()` (`L:arm9/source/fs.c#L505-L535`):

```c
// Users can opt out of all CTRNAND writes done here. ...
bool noNandWrites = mountSdCardPartition(false) &&
    f_stat("sdmc:/luma/.i_am_fine_with_outdated_luma_on_nand", NULL) == FR_OK;

// Try to boot.firm to CTRNAND, when applicable
if (!noNandWrites && isSdMode && memcmp(launchedPathForFatfs, "sdmc:", 5) == 0)
    ok = fileCopy(launchedPathForFatfs, "nand:/boot.firm", true, fileCopyBuffer, sizeof(fileCopyBuffer));
```

- **Cuándo**: al leer la configuración guardada en el MCU, si la versión de Luma guardada allí es
  menor que la que se está ejecutando, o si esos datos no son válidos
  (`L:arm9/source/config.c#L747-L756`, `#L765-L769`). En la práctica: **el primer arranque desde la
  SD de una versión nueva**. Mismo disparador desde la v12.0 (`config.c` de `v12.0`, l. 668-684).
- **Desde qué versión**: la copia a `nand:/boot.firm` aparece en **v12.0** (no está en v11.0 ni
  v10.x); el archivo de exclusión `.i_am_fine_with_outdated_luma_on_nand` aparece en **v13.5**
  (comprobado en `arm9/source/fs.c` de cada tag).
- **Cómo copia**: `fileCopy(..., replace = true)` abre el destino con `FA_CREATE_ALWAYS` y escribe
  encima (`L:arm9/source/fs.c#L161-L233`): sin temporal, sin backup, sin releer. Pero la hace **el
  Luma nuevo ya arrancado**, que es justo la condición de seguridad del spec («solo después de que el
  Luma nuevo haya arrancado bien»).
- Además hace copia de `HWCAL`, `LocalFriendCodeSeed`, `SecureInfo`, `otp.bin` y bootroms a
  `luma/backups/` (`#L442-L503`) y crea `nand:/rw/luma/payloads`.

**Qué le queda a FirmSync para Luma y CTRNAND:** mostrar si CTRNAND coincide con la SD (lectura),
explicar que basta con reiniciar para que Luma se copie, y cubrir los casos que Luma no cubre: el
usuario creó el archivo de exclusión, Luma arrancó desde un sitio que no es la SD, o el `boot.firm`
de la SD es de la misma versión que el que corre (p. ej. reinstalado). **Los payloads de GM9 en
CTRNAND sí siguen siendo cosa de FirmSync**: Luma crea la carpeta pero no copia payloads.

**Regla de FirmSync para sincronizar Luma (hito 6, decidida en la revisión del 2026-12-10).** El spec solo
pide frenar cuando el Luma en ejecución es *más antiguo* que el `boot.firm` de la SD. Pero el principio es
«solo se copia a CTRNAND un Luma que ya ha arrancado», y eso exige que el que corre sea **exactamente** el de
la SD:

- en ejecución **más antiguo** que la SD: el Luma nuevo no ha arrancado nunca → se rechaza por defecto («Reinicia
  y comprueba que el nuevo Luma arranca antes de copiarlo a CTRNAND»);
- en ejecución **más nuevo** que la SD: el archivo de la SD no es lo que arrancó (Luma salió de CTRNAND, o el
  archivo cambió después del arranque) → copiarlo pondría en CTRNAND un Luma sin probar → se rechaza por
  defecto («El Luma de la SD (vX) no es el que está en ejecución (vY)…»);
- versión de la SD o en ejecución que no se puede interpretar → tampoco hay oferta simple;
- los tres casos, y el archivo de exclusión, se pueden forzar con dos confirmaciones; una oferta simple exige
  `en ejecución == SD`. Esto se aplica solo al `boot.firm` de Luma, no al payload de GodMode9.

**Lectura de CTRNAND.** Solo el código de FS `0xC8804478` («no encontrado», el mismo que KunoichiZ trata
como «no había `boot.firm`») cuenta como «el archivo no existe»; cualquier otro fallo (otro código, error al
leer, lectura corta) es «no se pudo leer» y bloquea la escritura. Si en la consola una carpeta que falta
devolviera otro código, el efecto sería no ofrecer la copia (seguro), y se anotaría aquí.

**Batería con el respaldo de PTM.** Sin lectura del MCU solo se acepta un tramo cuya cota inferior (31 % el 4,
61 % el 5) alcance `min_battery_percent` y que sea al menos el 4: con mínimo 50, solo el tramo 5. El cargador
exime del nivel, pero solo si se pudo leer el estado del adaptador.

### B. Orden de arranque de boot9strap

README de [SciresM/boot9strap](https://github.com/SciresM/boot9strap): «Launches "boot.firm" off of the
SD card or CTRNAND», primero la SD; si falta o está corrupto, el de CTRNAND (LED amarillo/naranja); si
**los dos** faltan o están corruptos, no arranca (blanco/magenta/rojo). Un `boot.firm` roto en CTRNAND
solo deja la consola sin arrancar si además falla el de la SD — pero es justo el caso para el que
existe la copia en CTRNAND, así que se trata como crítico.

Ventana de riesgo de los pasos 6–7 del spec: entre «renombrar a `.bak`» y «renombrar `.tmp` al
nombre final» no hay `boot.firm` en CTRNAND durante dos operaciones de FS. Con la SD puesta no
importa; se documentará en `docs/TESTING.md`.

### C. Batería

- **`MCUHWC_GetBatteryLevel(u8 *level)`** (libctru `services/mcuhwc.h:65`) → **porcentaje 0–100**
  ([3dbrew: MCUHWC:GetBatteryLevel](https://www.3dbrew.org/wiki/MCUHWC:GetBatteryLevel)). Servicio
  `mcu::HWC`: «Only one session can be open per service at a time»; si otra sesión está abierta, MCU
  espera a que se cierre ([3dbrew: MCU Services](https://www.3dbrew.org/wiki/MCU_Services)). Rosalina la
  abre y la cierra en cada uso (`L:sysmodules/rosalina/source/luma_config.c#L90-L94`): FirmSync debe
  abrirla, leer y cerrarla al momento, nunca dejarla abierta.
- **`PTMU_GetBatteryLevel`** → solo tramos 0–5 (5 = 61–100 %, 4 = 31–60 %, 3 = 11–30 %, 2 = 6–10 %,
  1 = 1–5 %), y «solo fiable sin cargador» ([3dbrew: PTM:GetBatteryLevel](https://www.3dbrew.org/wiki/PTM:GetBatteryLevel)).
  Como respaldo, **conservador**: si no hay lectura del MCU, exigir tramo ≥ 4 (≥ 31 %).
- **Cargador**: `PTMU_GetAdapterState` (1 = conectado, también con la batería llena) y
  `PTMU_GetBatteryChargeState` (1 = cargando) ([3dbrew: PTM Services](https://www.3dbrew.org/wiki/PTM_Services)).

### D. HOME y reposo

`aptSetHomeAllowed` / `aptSetSleepAllowed` existen en libctru 2.7.0 (`services/apt.h:161`, `:170`).
`aptSetSleepAllowed(false)` responde `APTREPLY_REJECT` a la petición de reposo mientras la app está
activa (`libctru/source/services/apt.c:268-280`, `:565-567` en `v2.7.0`). Limitación que no se puede
evitar por software: **mantener pulsado POWER apaga la consola igual** (corte por hardware del MCU; no
verificado en código, es el comportamiento conocido). Por eso escribir en temporal + verificar +
renombrar es la protección real, y bloquear HOME/reposo solo reduce riesgos.

### E. La fuente de la consola es CP437

La fuente de `consoleInit` (`default_font_bin` en `libctru.a`, 2048 bytes = 256 glifos de 8×8) es
**CP437** (renderizada desde la librería y revisada a ojo): `0x81 ü`, `0x82 é`, `0x90 É`, `0xA0 á`,
`0xA1 í`, `0xA2 ó`, `0xA3 ú`, `0xA4 ñ`, `0xA5 Ñ`, `0xA8 ¿`, `0xAD ¡`. **No tiene `Á Í Ó Ú`.** La
consola pinta bytes, así que un `printf` de UTF-8 sale como dos glifos basura. Propuesta: una función
pura UTF-8 → CP437 (en `src/core/`, con tests) por la que pasa todo el texto en pantalla; las
mayúsculas acentuadas que faltan se escriben sin tilde.

### F. libctru 2.7.1

La imagen `devkitpro/devkitarm` más reciente (la fijada, del 2026-06-10) trae libctru 2.7.0; la 2.7.1
salió el 2026-11-01 con, entre otros, «allocateHeaps: clamp app heap to heap VMA area size» y «Complete
MCU services implementation» ([release](https://github.com/devkitPro/libctru/releases/tag/v2.7.1)). Las
notas de Luma v13.5 dicen: «using memory modes that provide more RAM to applications (such as Dev1)
requires rebuilding homebrew applications with libctru v2.7.1 or later» (que el arreglo sea el de
`allocateHeaps` es deducción mía, no lo dicen). Propuesta (hito 3): instalar encima de la imagen
fijada el paquete `libctru-2.7.1-1`, fijado por SHA-256, en `tools/dkp.sh` y en CI.

### G. Renombrar y `.bak` en FS

`FSUSER_RenameFile` falla si el destino existe (`0xC82044BE`, según el manejo de KunoichiZ,
`K:source/update.cpp#L104-L112`). El paso 6 del spec («solo un `.bak` por archivo») implica: borrar el
`.bak` anterior → renombrar el actual a `.bak` → renombrar `.tmp` al nombre final. Si falla el último
paso, se restaura el `.bak` (paso 9).

### H. API de GitHub

- `GET /repos/{owner}/{repo}/releases/latest`: «the most recent non-prerelease, non-draft release,
  sorted by the created_at attribute», y `created_at` es **la fecha del commit de la release**, no la
  de publicación ([docs de GitHub](https://docs.github.com/en/rest/releases/releases#get-the-latest-release)).
  Comprobado hoy: Luma → `v13.5`, GM9 → `v2.2.3`. Aun así FirmSync compara el tag devuelto con el
  instalado y no da por hecho que «latest» sea siempre el número más alto.
- Sin cabecera `User-Agent` la API responde **403** (comprobado con `curl -H 'User-Agent:'`).
- Sin autenticación: `x-ratelimit-limit: 60`, y las cabeceras `x-ratelimit-remaining`,
  `x-ratelimit-used`, `x-ratelimit-reset` (epoch en segundos) vienen en cada respuesta.
- **Orden de las releases**: en GM9, `v2.2.0` (prerelease) tiene fecha de publicación 2026-03-29,
  posterior a `v2.2.1` (2025-10-24). Con `include_prereleases = true` hay que comparar por tag, nunca
  por fecha ni por el orden de la lista.
- **Formato de tags**: Luma usa `v13.5` y `v13.3.2` (dos o tres partes); GM9 `v2.2.3` y prereleases
  como `v1.9.3pre1`. El parser acepta `v` opcional + 2 o 3 números; lo demás (`pre1`, sufijos) es
  «desconocido» o prerelease, y se pide confirmación, como dice el spec.

### I. Licencias

- **Luma3DS**: GPLv3 (`LICENSE`) con los términos adicionales **7.b y 7.c** en la cabecera de sus
  fuentes (`L:arm9/source/main.c#L18-L24`): conservar avisos legales y atribuciones, y no presentar
  una versión modificada como la original. Si algún día se reutiliza código suyo, se cumplen ambos.
- **GodMode9**: «GPL v2 or … any later revisions of the GPL» (`G:README.md#L174-L175`); el
  `license.txt` del repo es el texto de la GPLv3. Compatible con la GPLv3 de FirmSync.
- **cJSON** (MIT) y **mbedtls** (Apache-2.0): compatibles con GPLv3.

---

## Lo que se decidió aquí y lo que queda abierto

Decidido (técnico, dentro del spec): validación FIRM ampliada (§4), UTF-8 → CP437 (E), batería con
MCU y respaldo conservador en PTM (C), cJSON vendorizado (§7), libctru 2.7.1 (F), primera prueba de
CTRNAND de solo lectura (§1).

**Decidido por el usuario (2026-12-09), detalle en `AGENTS.md` § *User decisions*:**

1. «Sincronizar Luma3DS SD → CTRNAND» compara siempre (solo lectura) y, si CTRNAND y la SD no
   coinciden, los sincroniza escribiendo con la función segura y todas sus comprobaciones: es el
   mecanismo genérico, sea cual sea el motivo de la diferencia. Si existe el archivo de exclusión de
   Luma, se muestra la diferencia y no se escribe salvo que el usuario lo fuerce.
2. Al actualizar Luma se actualizan también `boot.3dsx` y `config/ssl/cacert.pem`, con rutas
   configurables y validación propia (magic `3DSX`; PEM con al menos un certificado).

## Apps: fuentes e instalación de CIA

Investigación del 2026-12-09 (nada se ejecutó ni se editó en los repositorios consultados). Respuestas
reales guardadas como muestras recortadas en `tests/fixtures/` (`gitlab-*.json`, `codeberg-*.json`,
`udb-full.json`). Enlaces fijados a commit: libctru v2.7.1 (`62b7c42c`), FBI (`ec259153`),
Universal-Updater (`5ae9a32b`, 2026-12-01), Luma3DS (`78d2a27c`, 2026-12-06); páginas de 3dbrew leídas
con `?action=raw` el mismo día. La parte A solo se resume aquí (la usará el PR de CIA); la parte B es
la que implementa el PR de fuentes.

### A. CIA en una consola con Luma3DS (resumen)

- **A1. API de libctru 2.7.1** (`libctru/include/3ds/services/am.h`): `amInit` abre `am:net` primero
  (`am.c:23`); Luma da `am:net` a un `.3dsx` (`sysmodules/loader/source/hbldr.c:43-47`) y esa sesión
  tiene los comandos de instalar, listar y borrar. Instalar: `AM_StartCiaInstall(MEDIATYPE_SD, &h)` →
  `FSFILE_Write(h, &n, offset, buf, size, FS_WRITE_FLUSH)` por trozos → `AM_FinishCiaInstall(h)`;
  `AM_CancelCIAInstall(h)` si falla. **Base de datos de títulos de la SD** (2026-12-10, probado en consola por el
  usuario): `AM_InitializeExternalTitleDatabase(false)` *crea* `title.db` e `import.db` (3dbrew, *AMPXI:InitializeTitleDatabase*)
  y, si ya existen, falla con `0xC8A0802D` (nivel *status*, resumen *invalid state*, módulo AM). FBI no la llama nunca:
  instala sobre la base que ya existe y solo llama a `AM_QueryAvailableExternalTitleDatabase(NULL)` tras borrar un título de
  la SD, sin mirar el resultado (`source/fbi/action/installcias.c:132-143`); según 3dbrew esa consulta es *AMPXI:ReloadDBS*,
  que recarga `title.db` e `import.db` en memoria y devuelve si están disponibles. Universal-Updater la crea al arrancar e
  ignora el resultado (`source/init.cpp:136`). FirmSync consulta primero y solo la crea si AM dice que no está disponible
  (sin verificar: qué responde AM si falta solo uno de los dos ficheros). También existen
  `AM_GetTitleInfo`, `AM_DeleteTitle`, `AM_GetCiaFileInfo`, `AM_StartCiaInstallOverwrite` (nadie lo usa;
  comportamiento sin verificar).
- **A2. FBI y Universal-Updater** instalan cualquier title ID, borran el título anterior antes (FBI
  también el ticket) y no comparan versiones. UU escribe `toRead` bytes en cada vuelta (no los leídos)
  e ignora los resultados. El error de AM por misma versión es `0xC8E083FC` (con interrogación en
  3dbrew) y por versión anterior `0xD8E08027` (3dbrew, *AMPXI*, "Errors"); no probados en hardware.
- **A3. Qué escribe un CIA**: el título en `sdmc:/Nintendo 3DS/<ID0>/<ID1>/title/…`, entradas en
  `dbs/title.db` e `import.db` de la SD, y **el ticket en `ticket.db` de la NAND** (3dbrew
  *Title_Database*, *Titles*). Ese es el único efecto en NAND que se pudo verificar.
- **A4. Firmas**: Luma parchea las comprobaciones de firma de Process9 sin interruptor
  (`arm9/source/firm.c:599-600`, `patches.c:331-346`); sin el parche AM rechaza los CIA caseros
  (`0xD8E0806A`). No verificado en versiones de Luma anteriores ni en otros CFW.
- **A5. Formato CIA** (3dbrew *CIA*, *Title_metadata*, *Ticket*): cabecera de `0x2020` bytes; secciones
  (certificados, ticket, TMD, contenido, meta) alineadas a 64 bytes; el ID del título está en el TMD en
  `firma + 0x4C` (u64 big-endian), la versión en `+0x9C` y el ID del ticket en `firma + 0x9C`. Los
  tamaños de firma salen del tipo (`0x010000` → `0x240`, `0x010001` → `0x140`, …). Aplicaciones normales:
  parte alta `0x00040000`; ID único de sistema `0x0`–`0x2FF`; firmware `0x00040138`.
- **A6. Versión instalada**: `AM_GetTitleInfo(MEDIATYPE_SD, 1, &id, &info).version` (u16: 6/6/4 bits);
  falla si el título no está instalado. UU decide "hay actualización" por la fecha `updated` guardada,
  no por versión.

### B7. GitLab (gitlab.com), proyecto real `3ds-netpass/netpass`

- `GET https://gitlab.com/api/v4/projects/3ds-netpass%2Fnetpass/releases?per_page=2` → 200, 6379 bytes
  (`tests/fixtures/gitlab-netpass-releases.json`, recortado). Cabeceras: `ratelimit-limit: 500`,
  `ratelimit-name: throttle_unauthenticated_api`, `ratelimit-remaining: 499`, `ratelimit-reset: <epoch>`.
  Orden por defecto `released_at desc`. Sin `-H Accept` especial.
- Una release trae `tag_name`, `released_at`, `upcoming_release` (bool), `assets.sources[]` (zip/tar
  generados) y `assets.links[]` con `name`, `url`, `direct_asset_url`, `link_type`. **No hay campo
  `prerelease`**; la única marca de "no final" es `upcoming_release` (su semántica, fecha futura, es de
  conocimiento general, sin verificar aquí). **Ni tamaño ni resumen** en ningún enlace.
- Para NetPass los enlaces son archivos crudos del repositorio en un commit
  (`https://gitlab.com/3ds-netpass/netpass/-/raw/<sha>/netpass.cia?inline=false`). `HEAD` → 200 directo,
  `content-length: 8287168` (igual que el `size` de Universal-DB), `accept-ranges: bytes`.
- `/releases/permalink/latest` cuesta dos llamadas (302 relativo y luego 200): no se usa.
- Universal-DB lista solo dos proyectos de gitlab.com con descargas: `netpass` y `cec-tool`.

### B8. Codeberg (Forgejo API v1), proyecto real `FelixHomebrew/CtrAlarmo`

- Versión del servidor: `{"version":"17.0.0-128-0e5e0de+gitea-1.22.0"}`; swagger en
  `https://codeberg.org/swagger.v1.json`.
- `GET https://codeberg.org/api/v1/repos/FelixHomebrew/CtrAlarmo/releases?limit=2` → 200
  (`tests/fixtures/codeberg-ctralarmo-releases.json`, recortado). Cabeceras de límite en la forma del
  borrador IETF: `ratelimit-policy: "baseline";q=2000;w=600` y `ratelimit: "baseline";r=1999;t=600`
  (2000 por 600 s; quedan 1999; 600 s hasta el reinicio).
- Campos de la release como en GitHub: `tag_name`, `draft`, `prerelease`, `assets[]` con `name`, `size`,
  `browser_download_url`, `uuid`; **sin resumen**. Descarga directa (200, sin redirección) con
  `content-length` igual a `size`.
- No se confirmó empíricamente que `releases/latest` salte las prereleases; por eso se pide la lista.
  Otros Forgejo/Gitea (Universal-DB tiene uno en `gitea.com`): sin probar.

### B9. Universal-DB

- Universal-Updater descarga `https://db.universal-team.net/unistore/universal-db.unistore` (1 MB).
  FirmSync usa en cambio `https://db.universal-team.net/data/full.json`: 200, `application/json`,
  2 326 012 bytes en bruto y 485 496 con `Accept-Encoding: gzip`, servido por GitHub Pages
  (`cache-control: max-age=600`). Sin sumas de comprobación ni `sha256`/`md5` en ninguna parte.
- Lista JSON de 473 entradas; no hay JSON por aplicación (`/data/<slug>.json` da 404). Claves:
  `slug` (único), `title`, `version` (texto libre, 7 nulos: `git`, `nightly-2.1`…), `updated` (ISO UTC,
  467 de 473), `systems` (`3DS` 400, `DS` 82 y uno en minúsculas `3ds`: comparar sin distinguir
  mayúsculas), `unique_ids`, `downloads{nombre: {url, size}}` y `github`/`gitlab`/`forgejo`.
- Hosts de las 844 URLs de descarga: github.com 807, db.universal-team.net 7, codeberg.org 7,
  gitlab.com 4 y otros (una es `http://`: `lolsnes.kuribo64.net`).
- El slug de FBI es `fbi-nh` (no `fbi`). Anemone3DS: `anemone3ds`; Checkpoint: `checkpoint`.
- Universal-Updater decide actualizaciones comparando `updated` con la fecha guardada
  (`store/meta.cpp:134-139`): FirmSync hace igual para estas apps.
- Memoria medida (compilación de 32 bits): ≈ 2,3 MB del texto + ≈ 3,2 MB de cJSON.

### B10. Llamadas HTTPS mínimas por fuente

| fuente | llamadas | detalle |
| --- | --- | --- |
| GitHub | 1 (+ descarga) | `releases?per_page=5`; 60/h sin cuenta; resumen SHA-256 por archivo |
| GitLab | 1 (+ descarga) | `releases?per_page=5`; 500 por ventana; sin tamaño ni resumen |
| Codeberg | 1 (+ descarga) | `releases?limit=5`; 2000/600 s; tamaño sin resumen |
| Universal-DB | 1 en total (+ descarga) | `full.json` una vez por comprobación; las URL apuntan a GitHub, GitLab, Codeberg u otros hosts |
