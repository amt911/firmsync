# FirmSync — spec (written by the user, 2026-12-09)

> This is the user's own prompt, kept **verbatim** below the line as the project's approved spec.
> Do not edit it to match what was built: when research or the user changes a decision, record the
> change in `docs/RESEARCH.md` (what the real code says, with sources) or in `AGENTS.md`
> § *User decisions*, and leave this text as the user wrote it. Status of each milestone lives in
> `docs/ROADMAP.md`.

---

# Prompt: FirmSync — actualizador de Luma3DS y GodMode9 para 3DS (con sincronización a CTRNAND)

> Nombre provisional: **FirmSync**. Cámbialo donde aparezca si quieres otro.

## Contexto

Quiero desarrollar una aplicación homebrew para Nintendo 3DS (escrita en C con libctru) que mantenga al día el CFW de la consola. Hoy en día Universal-Updater actualiza el `boot.firm` de Luma3DS en la SD, pero deja dos cosas sin resolver:

1. No copia el `boot.firm` nuevo a CTRNAND, que es lo que arranca la consola cuando no hay SD. Esa copia hay que hacerla a mano con GodMode9.
2. Al actualizar GodMode9 solo se actualiza el `.firm`, no la carpeta `gm9/` (scripts y archivos de soporte).

FirmSync tiene que resolver esas dos cosas de forma segura. Escribir en la NAND es delicado, así que **la seguridad tiene prioridad sobre las funciones**.

Desarrollo en Linux. Usa devkitPro (devkitARM + libctru) y sus portlibs.

---

## Paso 0 — Investiga y verifica ANTES de escribir código

No des por buena ninguna de estas suposiciones. Compruébalas en el código fuente o en la documentación (3dbrew, repos de GitHub) y escribe lo que encuentres en `docs/RESEARCH.md`, citando ficheros, líneas y URLs:

1. **Acceso a CTRNAND desde homebrew.** El antiguo Luma3DS Updater (repo `Hamcha/lumaupdate`) escribía en CTRNAND. Averigua cómo: qué archive de FS usaba (`ARCHIVE_NAND_CTR_FS` u otro), con qué rutas y si necesita algún permiso especial que Luma concede a los 3dsx/CIA. Comprueba si sirve igual lanzado como 3dsx desde el Homebrew Launcher y como CIA instalado.
2. **Carpeta de Luma en CTRNAND.** Creo que, cuando Luma arranca desde CTRNAND, usa `/rw/luma/` para la config y los payloads del chainloader. Compruébalo en el código de Luma3DS (repo `LumaTeam/Luma3DS`).
3. **Versión de Luma en ejecución.** Creo que Luma la expone con `svcGetSystemInfo` usando su categoría propia (0x10000). Encuentra el tipo y el parámetro exactos y el formato del valor que devuelve.
4. **Formato FIRM.** Verifica en 3dbrew la estructura de la cabecera: magic `FIRM`, entrypoints, las 4 cabeceras de sección con offset, dirección, tamaño, método de copia y SHA-256, y la firma. La validación del paso de escritura segura depende de esto.
5. **Assets de las releases.**
   - Luma3DS: qué assets publica la última release (formato del archivo comprimido, si es .zip o .7z, y dónde va el `boot.firm` dentro).
   - GodMode9 (repo `d0k3/GodMode9`): nombre del asset y contenido exacto del zip (`GodMode9.firm`, carpeta `gm9/` y qué subcarpetas trae).
6. **HTTPS en 3DS.** Mira cómo resuelve Universal-Updater (repo `Universal-Team/Universal-Updater`) las descargas: libcurl con mbedtls, cómo inicializa `soc`, de dónde saca los certificados CA y cómo sigue redirecciones.
7. **Portlibs disponibles.** Lista los paquetes de devkitPro que hacen falta (`3ds-curl`, `3ds-mbedtls`, `3ds-libarchive`, `3ds-zlib`, etc.) y comprueba los nombres exactos con `dkp-pacman -Ss`.

Si algo resulta ser distinto de lo que pone este documento, **manda lo que encuentres en el código real**. Avísame del cambio antes de seguir.

---

## Alcance

### Dentro
- **Luma3DS**
  - Comprobar si hay una versión nueva en GitHub Releases.
  - Descargar y actualizar el `boot.firm` de la SD.
  - Sincronizar el `boot.firm` de la SD con el de CTRNAND (`1:/boot.firm`, es decir, la raíz de CTRNAND).
- **GodMode9**
  - Comprobar si hay una versión nueva.
  - Actualizar el `.firm` del payload, con ruta configurable.
  - Actualizar la carpeta `gm9/` siguiendo la política de conflictos de más abajo.
  - Opcional: copiar el payload a la carpeta de payloads de Luma en CTRNAND (la que salga del paso 0.2), para poder usar GM9 sin SD.
- **Rutas configurables** para todos los archivos. Hay gente que renombra los payloads para el chainloader de Luma, por ejemplo `start_GodMode9.firm` o `x_GodMode9.firm`.

### Fuera (no lo implementes aunque parezca fácil)
- boot9strap, las particiones FIRM0/FIRM1, GodMode9 instalado como bootloader en FIRM, y cualquier escritura en NAND que no sea en CTRNAND. Si el usuario lo intenta mediante la configuración, rechazar con un error claro.
- Actualizar el firmware del sistema.

---

## Configuración y estado

### `sdmc:/3ds/firmsync/config.ini`
Se crea con valores por defecto si no existe. Ejemplo:

```ini
[general]
include_prereleases = false
min_battery_percent = 20      ; no escribir en NAND por debajo de esto salvo si está cargando

[luma]
enabled = true
sd_path = sdmc:/boot.firm
ctrnand_sync = true
ctrnand_path = /boot.firm      ; ruta dentro de CTRNAND

[godmode9]
enabled = true
sd_payload_path = sdmc:/luma/payloads/GodMode9.firm
update_gm9_folder = true
gm9_folder_path = sdmc:/gm9
ctrnand_payload_sync = false
ctrnand_payload_path = /rw/luma/payloads/GodMode9.firm   ; VERIFICAR en el paso 0.2
```

Valida la configuración al cargarla:
- Las rutas de CTRNAND tienen que estar dentro de una lista blanca de prefijos: `/boot.firm` y `/rw/luma/`.
- Las rutas de la SD tienen que empezar por `sdmc:/`.
- Si algo no cuadra, muestra el error en pantalla y no hagas nada.

### `sdmc:/3ds/firmsync/state.json`
Lo escribe la app. Por cada componente guarda:
- El tag de la versión instalada por FirmSync.
- El SHA-256 de cada archivo que instaló.
- Para `gm9/`, el SHA-256 de **cada archivo** tal como venía en la release. Esto hace falta para la política de conflictos.

Para el JSON, mete cJSON en `lib/` (vendorizado) salvo que exista un portlib mejor.

---

## Reglas de escritura segura (obligatorias)

Implementa **una única función** de escritura segura y úsala para todas las escrituras, en la SD y en CTRNAND:

1. **Validar antes de escribir.**
   - Si es un `.firm`, comprobar el magic, que tamaños y offsets de las secciones estén dentro del archivo y que el SHA-256 de cada sección coincida con el de la cabecera.
   - Si falla, abortar.
2. **Comprobar la batería.** Si es una escritura en NAND y la batería está por debajo de `min_battery_percent` sin cargador, abortar.
3. **Impedir interrupciones.** Desactivar el botón HOME y el modo reposo durante la operación (`aptSetHomeAllowed(false)` y `aptSetSleepAllowed(false)`) y restaurarlos siempre al salir, también si hay error.
4. **Escribir en temporal.** Escribir en `<ruta>.tmp` y hacer flush.
5. **Verificar lo escrito.** Releer el temporal, calcular su SHA-256 y compararlo con el esperado. Si no coincide, borrar el temporal y abortar.
6. **Hacer copia de seguridad.** Si ya existe un archivo en la ruta final, renombrarlo a `<ruta>.bak`. Solo se guarda un `.bak` por archivo.
7. **Colocar el nuevo.** Renombrar `<ruta>.tmp` a `<ruta>`.
8. **Registrar.** Apuntarlo en `sdmc:/3ds/firmsync/log.txt` con fecha, ruta y hashes antiguo y nuevo.
9. **Recuperarse de fallos.** Si cualquier paso falla después del 6, intentar restaurar el `.bak`.

### Comprobación extra antes de sincronizar Luma a CTRNAND
- Si la versión de Luma que se está ejecutando (paso 0.3) es **más antigua** que la del `boot.firm` de la SD, el Luma nuevo no se ha arrancado nunca. En ese caso, avisa: "Reinicia la consola y comprueba que el Luma nuevo arranca bien antes de copiarlo a CTRNAND". Por defecto no copies, aunque el usuario puede forzarlo confirmando dos veces.
- Si el `boot.firm` de CTRNAND ya es idéntico al de la SD (mismo hash), no hacer nada.

---

## Política para la carpeta `gm9/`

Al actualizar GodMode9, por cada archivo de la release nueva:

| Situación | Qué hacer |
|---|---|
| El archivo no existe en la SD | Copiarlo. |
| Existe y su hash coincide con el de la release anterior guardado en `state.json` (el usuario no lo ha tocado) | Sobrescribirlo. |
| Existe y su hash NO coincide (el usuario lo ha modificado) o no hay estado previo | No tocarlo: guardar el nuevo como `<archivo>.new` y listarlo al final como conflicto. |
| Existe y ya es idéntico al nuevo | No hacer nada. |

**Nunca borres** archivos de `gm9/`, ni siquiera los que ya no vengan en la release nueva. Los scripts del usuario no se tocan jamás.

---

## Red

- Usa la API de GitHub: `GET https://api.github.com/repos/<owner>/<repo>/releases/latest`. Si `include_prereleases = true`, usa `/releases?per_page=5`.
- Cabeceras obligatorias:
  - `User-Agent: FirmSync/<versión>` (GitHub rechaza las peticiones sin User-Agent).
  - `Accept: application/vnd.github+json`.
- Sin autenticación el límite es de 60 peticiones por hora por IP. Haz una sola consulta por componente cada vez que el usuario lo pida y nunca consultes en bucle. Si la respuesta es 403 o 429, muestra un mensaje claro con la hora de reinicio (cabecera `X-RateLimit-Reset`).
- Para descargar los assets, activa `CURLOPT_FOLLOWLOCATION`, porque GitHub redirige a otro dominio.
- **Verificación TLS activada.** Mete el bundle de certificados CA en romfs y nunca pongas `CURLOPT_SSL_VERIFYPEER = 0`.
- Descarga a `sdmc:/3ds/firmsync/tmp/` y descomprime ahí con libarchive. Antes de copiar nada a su sitio, comprueba que dentro del archivo están los ficheros que se esperan.
- Compara las versiones interpretando los tags (`v13.3.2`, `v2.1.1`) por partes numéricas. Si un tag no se puede interpretar, trátalo como "desconocido" y pide confirmación al usuario.

---

## Interfaz

**Hito 1: consola de texto** con libctru (`consoleInit`) en la pantalla de arriba, y un menú sencillo:

```
FirmSync vX.Y.Z
---------------------------------------------
Luma3DS     ejecutando: v13.3.1   SD: v13.3.1   CTRNAND: distinto
GodMode9    SD: v2.1.0            última: v2.1.1  [actualización disponible]
---------------------------------------------
(A) Comprobar actualizaciones
(X) Actualizar Luma3DS (SD)
(Y) Sincronizar Luma3DS SD -> CTRNAND
(L) Actualizar GodMode9
(SELECT) Ver log    (START) Salir
```

- Toda escritura en NAND pide confirmación explícita y muestra qué archivo se va a escribir, dónde y con qué hash.
- La pantalla de abajo sirve para el progreso y los mensajes.
- La interfaz gráfica con citro2d queda para más adelante y no se toca hasta que todo lo demás esté hecho y probado.

---

## Arquitectura propuesta

```
firmsync/
├── Makefile                # basado en la plantilla de 3ds-examples, genera .3dsx y .cia
├── resources/              # icono, banner, audio del banner, archivo RSF para la CIA
├── romfs/cacert.pem
├── lib/cJSON/
├── docs/RESEARCH.md
├── docs/TESTING.md
├── include/ src/
│   ├── main.c              # bucle principal y menú
│   ├── config.c            # lectura y validación de config.ini
│   ├── state.c             # lectura y escritura de state.json
│   ├── net.c               # libcurl: consultar la API y descargar
│   ├── github.c            # interpretar releases y elegir el asset
│   ├── archive.c           # descomprimir con libarchive
│   ├── firm.c              # validar FIRM y calcular hashes de secciones
│   ├── fsutil.c            # acceso a SD y a CTRNAND, función de escritura segura
│   ├── luma.c              # lógica de Luma (versión en ejecución, actualizar, sincronizar)
│   ├── gm9.c               # lógica de GodMode9 y política de la carpeta gm9/
│   ├── version.c           # interpretar y comparar tags
│   └── log.c
└── tests/                  # tests en el PC (gcc normal) para la lógica pura
```

Toda la lógica pura (comparar versiones, validar FIRM, la política de `gm9/`, validar la configuración, interpretar el JSON) tiene que estar en ficheros que **no dependan de libctru**. Así se puede compilar y probar en el PC con gcc.

---

## Hitos y criterios de aceptación

1. **Entorno.**
   - Instrucciones en el README para instalar devkitPro y los portlibs en Linux.
   - Un "hola mundo" que compile como `.3dsx`.
   - `make cia` funcionando (makerom + bannertool) o documentado cómo conseguir esas herramientas.
2. **Investigación.** `docs/RESEARCH.md` completo (paso 0). Párate aquí y enséñamelo antes de seguir.
3. **Lógica pura con tests en el PC**, al menos para:
   - Versiones.
   - Validación FIRM, probando con un FIRM bueno y con FIRMs corrompidos a propósito (magic incorrecto, hash de sección incorrecto, tamaño fuera de rango).
   - Política de `gm9/` con todos los casos de la tabla.
   - Validación de la configuración, incluido el rechazo de rutas fuera de la lista blanca.
4. **Red.** Consultar la última versión de Luma y de GM9 y mostrarla en pantalla, con TLS verificado.
5. **Actualizar Luma en la SD** usando la función de escritura segura.
6. **Sincronizar Luma con CTRNAND**, con todas las comprobaciones de la sección de escritura segura.
7. **GodMode9**: el payload y la carpeta `gm9/`, con su política.
8. **Pulido.** Rutas configurables probadas, log, mensajes de error claros, README de usuario.
9. *(Opcional)* Interfaz con citro2d. Preparar la entrada para la base de datos de Universal-Updater.

Al terminar cada hito, resume qué se ha hecho, qué se ha probado y cómo, y qué queda pendiente. Pide confirmación antes de pasar a un hito que escriba en la NAND (6 y 7).

---

## Pruebas

- **Lógica pura:** `make test` en el PC.
- **Emulador (Azahar u otro similar):** solo para la interfaz y la navegación. No sirve para validar la red ni la escritura en CTRNAND.
- **Hardware real:** escribe en `docs/TESTING.md` una lista de pasos para probar en la consola. Empieza por un modo `--dry-run`, que se activa desde una opción de la configuración: hace todo menos el renombrado final y muestra lo que habría hecho.
- Antes de la primera prueba que escriba en la NAND, en `docs/TESTING.md` hay que recordar que se tenga un **backup de la NAND hecho con GodMode9** y una SD con un Luma que arranque bien.

---

## Estilo y normas

- C99, `-Wall -Wextra -Werror`.
- Sin variables globales mutables salvo el estado de la app, que va en un struct.
- Comprobar siempre los `Result` de libctru y los códigos de error de curl y libarchive. Cada error se muestra en pantalla y se apunta en el log con su código.
- Mensajes al usuario en español. Código, identificadores y comentarios en inglés.
- Licencia GPLv3, compatible con Luma3DS y GodMode9 si alguna vez se reutiliza algo suyo.
- Commits pequeños, uno por paso lógico.
- Si algo de este documento choca con lo que encuentres en el código real, o una decisión puede hacer que la consola no arranque, **para y pregúntame** en vez de suponer.
