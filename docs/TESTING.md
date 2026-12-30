# TESTING — pruebas en la consola

Lo que ningún test del PC puede comprobar se prueba aquí, en tu 3DS. Cada paso dice qué hacer y qué
tiene que verse; si algo no coincide, para en ese paso y mándame una foto de la pantalla y el
archivo `sdmc:/3ds/firmsync/log.txt`.

> El emulador (Azahar) solo sirve para ver la interfaz. La red, la batería y cualquier escritura se
> prueban en la consola real.

## Antes de nada

- Luma3DS instalado y arrancando bien desde la SD.
- Wi-Fi configurado en la consola.
- Unos 10 MB libres en la SD.
- Hasta el hito 5, FirmSync no escribe en la NAND. **El hito 6 sí (Y = Sync SD to CTRNAND): antes de probarlo necesitas una
  copia de seguridad de la NAND hecha con GodMode9 y una SD con un Luma que arranque** (ver § Hito 6).

## Hito 4 — comprobar y descargar (no instala nada)

Esta versión solo lee la consola y escribe dentro de `sdmc:/3ds/firmsync/`. No toca `boot.firm`, ni
`luma/payloads`, ni `gm9/`, ni la NAND.

**Instalar:** copia `FirmSync.3dsx` (de la release o de los *artifacts* del PR) a `sdmc:/3ds/` y
ábrelo desde el Homebrew Launcher; o instala `FirmSync.cia` con FBI y ábrelo desde el menú HOME.

La interfaz es gráfica: **arriba** el estado (cabecera con Wi-Fi y batería, una tarjeta por
componente y, abajo del todo, cuándo se comprobó y cuántas consultas a GitHub quedan); **abajo** los
botones, que se pulsan con la cruceta/botones o tocándolos con el lápiz. La app sale **en inglés**; **R**
(o tocar el selector `EN | ES` de la barra de abajo) la pasa a español y vuelta, y lo guarda en
`config.ini`. Los textos de abajo son los de la pantalla en inglés, con el español entre paréntesis.

1. **Arranque.** Arriba salen `FirmSync v…`, la batería y la señal Wi-Fi, y dos tarjetas
   (`Luma3DS`, `GodMode9`) con el estado `Not checked` (`Sin comprobar`). En Luma3DS, `Running` es la
   versión que está ejecutándose y `On the SD` la del archivo de la SD; en GodMode9, `On the SD`. Lo que
   no se sabe sale como `—`. Abajo, `Actions`: solo el botón **A** (`Check for updates`) está activo; los
   demás salen apagados. Abajo del todo: `Not checked yet` (`Aún sin comprobar`).
   - PASS: se crea `sdmc:/3ds/firmsync/config.ini` con los valores por defecto (`language = en`) y
     `log.txt` empieza por `FirmSync v…`.
2. **Comprobar (A, o tocar el botón).** Sale `Checking…` (`Comprobando…`) y después, en cada tarjeta, `Latest`
   (hoy `v13.5` y `v2.2.3`) y el estado: `Update available` (naranja) o `Up to date` (verde). Abajo del
   todo: `Checked just now — GitHub: N requests left`. Los botones **X** (`Download Luma3DS`) y **L**
   (`Download GodMode9`) se encienden solo para el componente con `Update available`; **Y**
   (`Sync SD to CTRNAND`) sigue apagado (llegará con el hito 6).
   - PASS: versiones correctas; en el log, una línea por componente.
   - Si sale un error de red o de certificados, el texto aparece en rojo abajo y en la tarjeta con un
     triángulo naranja: apunta el texto exacto, es lo que más me interesa.
3. **Descargar (X para Luma3DS, L para GodMode9).** Abajo sale una barra de progreso con
   `Downloading GodMode9… 1.2 / 3.4 MB`; mientras dura, los cuatro botones salen apagados. Al final la
   tarjeta pasa a `Downloaded` (azul) con `Downloaded and verified in tmp/` y una marca verde, y abajo sale
   `GodMode9 v2.2.3: 28 files downloaded and verified.` (la ruta completa va al log).
   - PASS, mirándolo en el PC:
     - `tmp/Luma3DSv13.5.zip` con SHA-256 `c2b701143beaf4efd30794839d0802b58ea3d06355580485485bfe6806a0e2a3`
     - `tmp/luma-v13.5/boot.firm`, `boot.3dsx`, `config/ssl/cacert.pem`
     - `tmp/GodMode9-v2.2.3-20260331144941.zip` con SHA-256 `3673b86240efa4b47769d2d22e1c9e234a906c40163ed54c821164143501beca`
     - `tmp/gm9-v2.2.3/GodMode9.firm`, `GodMode9.firm.sha` y la carpeta `gm9/` (26 archivos)
   - Si un componente ya está al día, su botón de descarga está apagado.
   - Si GitHub publica una versión con una etiqueta que la app no entiende, la tarjeta dice
     `Unknown version` (`Versión desconocida`) y el botón de descarga sigue activo: solo descarga a
     `tmp/`; preguntar antes de instalar una versión así es del hito 5.
4. **Registro (SELECT).** Se ven las últimas líneas del log en la pantalla de arriba; cruceta o lápiz
   desplazan y B vuelve.
5. **Idioma (R o tocar `EN | ES`).** Toda la pantalla pasa a español y abajo sale «Idioma: español.».
   Sal con START y vuelve a abrir la app: sigue en español, y `config.ini` tiene `language = es` (el
   resto del archivo igual; queda un `config.ini.bak` con el anterior). R otra vez vuelve al inglés.
6. **Nada fuera de su carpeta.** En el PC: `boot.firm`, `luma/payloads/` y `gm9/` de la SD siguen
   igual que antes (mismo tamaño y fecha).
7. **Sin red.** Activa el modo avión (o apaga el router) y pulsa A: tiene que salir un error de red
   claro, sin colgarse. START sale de la app.
8. **Si la interfaz gráfica no arranca** (no debería pasar), la app cae a la pantalla de texto de
   antes (A comprobar, B descargar, R idioma) y el log dice `graphical interface did not start`.

Qué me mandas: el resultado de cada paso (PASS o lo que viste), una foto de las dos pantallas en los
pasos 2 y 3, y `sdmc:/3ds/firmsync/log.txt`.

## Hito 5 — instalar Luma3DS en la SD

Desde esta versión, **X** (`Install Luma3DS`, antes `Download`) descarga la release y, si todo valida, la
instala **en la SD**: `boot.3dsx`, `config/ssl/cacert.pem` y, el último, `boot.firm`. **No escribe nada en la
NAND** (eso es el hito 6): Luma 12 o posterior se copia solo a CTRNAND en su primer arranque.

Antes: ten a mano un modo de volver atrás con el PC o con GodMode9 (una SD con un Luma que arranque, o la
copia `boot.firm.bak` que FirmSync deja al lado), y **haz la primera prueba con `dry_run = true`** en `config.ini`.

1. **Simulacro (`dry_run = true`).** Pulsa **A** y luego **X**. Sale una pregunta con las versiones (`On the SD`,
   `Running`, `New`), una línea por archivo con su destino y `hash viejo -> hash nuevo` (o `new`, o `same file,
   skipped`) y `Dry run: checked, nothing is written`. Sí. Abajo: `Dry run: Luma3DS v13.5 would install 3 files;
   nothing was written.` (`Simulacro: Luma3DS v13.5 instalaría 3 archivos; no se escribió nada.`).
   - PASS: `boot.firm`, `boot.3dsx` y `cacert.pem` de la SD no cambian (mismos SHA-256); el log lista los tres.
     Un simulacro escribe y verifica el `.tmp` antes de parar, así que puede **crear carpetas vacías** (p. ej. `config/ssl/`)
     pero ningún archivo definitivo.
2. **Instalación real (`dry_run = false`).** Igual; tras el Sí, abajo: `Luma3DS v13.5 installed on the SD. Reboot: ...`.
   - Cuenta la versión que lleva `boot.firm` dentro (es la que arranca). Sale una **segunda** pregunta
     (`Are you sure?`) si es más antigua que la de la SD o que la que se ejecuta, si es la misma versión con otro archivo,
     si la etiqueta de la release dice otra versión que el archivo (la pregunta nombra las dos) o si la etiqueta no es un
     número de versión. Si no hay `boot.firm` en la SD se compara con el Luma que se ejecuta.
   - Si el `boot.firm` de la SD ya es el de la release pero `boot.3dsx` o `cacert.pem` están desactualizados, se ofrece
     escribir solo esos (confirmación normal). Si los tres coinciden: `nothing to install`.
   - Si el `boot.firm` de la SD **no es Luma** (otro FIRM que alguien arranca), se **rechaza** con el motivo; solo
     se puede forzar contestando Sí a `boot.firm is not Luma3DS` (muestra el destino, los hashes viejo y nuevo y la
     versión detectada) y de nuevo a la confirmación (dos preguntas).
   - Si se para a medias: `N of M files written; stopped at <archivo>`; `state.json` y el log recogen lo ya escrito. Si
     además falla devolver un archivo, el mensaje dice `STOPPED: <ruta> is MISSING` y dónde están el nuevo (`.tmp`) y el
     original (`.bak`): renombra uno a la ruta con GodMode9 o un PC.
   - PASS en el PC: los tres archivos de la SD tienen el SHA-256 de los de `tmp/luma-v13.5/` (y del zip de la release);
     los anteriores quedan como `.bak`; `state.json` guarda la etiqueta y los hashes; el log tiene una línea por archivo.
3. **Reiniciar.** Arranca Luma. Para ver su versión: mantén **SELECT** al encender (menú de Luma) o mira `Running`
   en FirmSync tras otro `Check`.
4. **Volver atrás.** Con GodMode9 (o en el PC) renombra `boot.firm.bak` a `boot.firm` (y `boot.3dsx.bak`, `cacert.pem.bak`).
5. **`tmp/` corrupto.** Si cambias un archivo de `tmp/luma-v13.5/` a mano y vuelves a pulsar **X** sin descargar, FirmSync
   descarga de nuevo (borra la marca `luma-v13.5.ready.json` al empezar); si la descarga no termina no hay marca y no instala.

`log.txt` pasa a `log.old.txt` al empezar cuando llega a 256 KiB (una sola generación).

### Emulador (Azahar)

`tools/azahar/` ejecuta el `.3dsx` en Azahar con configuración y datos **aislados** (no toca `~/.var/app/org.azahar_emu.Azahar`).
`make CFLAGS_EXTRA=-DFIRMSYNC_FAKE_LUMA_RELEASE` lee la release de Luma (`release.json` y el zip) de
`sdmc:/3ds/firmsync/fake-luma/` en vez de la red, dibuja `TEST BUILD` y `make cia` lo rechaza.

## Hito 7 — instalar GodMode9 en la SD

Desde esta versión, **L** (`Install GodMode9`, antes `Download`) descarga la release y, si todo valida, la instala **en la
SD**: primero los archivos de `gm9/` (si `update_gm9_folder = true`), y el último el payload (`GodMode9.firm`, en
`sd_payload_path`; vale `start_GodMode9.firm`, `x_GodMode9.firm`...). **No escribe nada en la NAND**: la copia del payload a
CTRNAND es el hito 6. `GodMode9_dev.firm` (consolas de desarrollo) y `ntrboot/` nunca se instalan.

Antes: **haz la primera prueba con `dry_run = true`**. Si ya tienes scripts propios en `gm9/`, haz una copia de esa carpeta.

1. **Simulacro (`dry_run = true`).** **A** y luego **L**. Sale una pregunta con la versión de la SD y la nueva, el payload
   como `hash viejo -> hash nuevo  ruta`, `gm9/: copied N, overwritten M.`, `Conflicts (kept as .new): K. Identical: S.` y
   `Dry run: ...`. Sí. Abajo: `Dry run: GodMode9 v2.2.3 would write N files; nothing was written.`
   - PASS: ningún archivo definitivo cambia (SHA-256 igual); puede haber carpetas vacías nuevas (`gm9/scripts/`...).
2. **Instalación real.** Igual con `dry_run = false`. Abajo: `GodMode9 v2.2.3 installed.` y, si hay conflictos,
   `Conflicts (K): <archivos> (see log.txt).`
   - La política de `gm9/` (por cada archivo de la release): no está en la SD, se copia; está y es igual al de la release
     anterior que anotó `state.json` (no lo tocaste), se sobrescribe (queda `.bak`); está pero es distinto (lo editaste) o
     **no hay estado previo**, no se toca: la versión nueva va a `<archivo>.new` y se lista como conflicto en `log.txt`
     (`CONFLICT: gm9/...`); ya es idéntico, nada. **Nunca se borra nada de `gm9/`**, ni lo que la release nueva ya no trae.
   - Los `*.here` de `gm9/support/` (0 bytes) se instalan como cualquier archivo; tu `seeddb.bin` y `decTitleKeys.bin`
     no se tocan.
   - Segunda pregunta (`Are you sure?`) si el payload es más antiguo que el de la SD, la misma versión con otro archivo, la
     etiqueta no es una versión o dice otra que el archivo. Un payload de la SD que **no es GodMode9** se rechaza salvo que
     contestes Sí a `Payload is not GodMode9` (y de nuevo a la confirmación).
   - **Tus archivos auxiliares no se tocan.** La escritura segura rota `<archivo>.tmp`, `.bak` y `.bak.old`; en `gm9/` un
     archivo tuyo con uno de esos nombres se perdería. `state.json` (`godmode9.gm9_aux`) anota el hash de cada `.bak` y `.new`
     que hizo FirmSync. Si junto al destino hay un `.tmp` o `.bak.old`, un `.bak` que no es el anotado o (en un conflicto) un
     `.new` distinto del anotado (lo editaste), ese archivo **no se escribe**, cuenta como conflicto y el log dice
     `not written: <ruta> is not a backup FirmSync made. Rename or move it...`. Prueba: crea `gm9/scripts/X.gm9.bak` a mano y
     actualiza; sigue intacto. Los nombres con `~` y un dígito (alias cortos FAT) se rechazan.
   - Si todo es idéntico (`GodMode9 ... nothing to install`), se anotan igualmente la etiqueta y los hashes (no en simulacro),
     para que no se vuelva a ofrecer y la siguiente versión sobrescriba lo que no tocaste.
   - Un payload de la SD solo cuenta como GodMode9 si es un FIRM válido **y** dice `GodMode9 v`; un archivo cualquiera con ese
     texto es "no es GodMode9" (pregunta doble para forzar).
   - Si se para a medias: `GodMode9: N of M files written; stopped at <archivo>`; `state.json` y el log recogen lo hecho
     (también los conflictos de los pasos ya hechos).
   - El resultado nombra los 3 primeros conflictos y `and K more (see log.txt)`.
   - PASS en el PC: el payload tiene el SHA-256 de `GodMode9.firm` del zip; cada archivo de `gm9/` el suyo (o está su `.new`);
     `state.json` (`godmode9`) guarda la etiqueta, el payload y, en `gm9_release`, el hash **de la release** de cada archivo.
3. **Abrir GodMode9.** Reinicia con el botón del chainloader de Luma pulsado (por defecto **START**; si renombraste el payload,
   el botón de su nombre) y mira la versión en la pantalla de inicio.
4. **Conflicto.** Edita un script de `gm9/scripts/`, baja la etiqueta de `godmode9` en `state.json` a una anterior (y
   deja el archivo editado) y vuelve a pulsar **L** (con una versión más nueva disponible o la misma: te pregunta). Debe
   aparecer `<script>.new`, el tuyo queda como lo dejaste y el log dice `CONFLICT`.
5. **Volver atrás.** Con GodMode9 o en el PC, renombra `GodMode9.firm.bak` a `GodMode9.firm` (cada archivo sobrescrito de
   `gm9/` también tiene su `.bak`).

### Emulador: GodMode9

`tools/azahar/gm9-scenarios.sh` (A simulacro, B instalación, C actualización con conflicto en español, D rechazo de un
payload que no es GodMode9, E parada a medias porque `gm9/scripts` es un archivo) con el zip real de la release y una compilación `-DFIRMSYNC_FAKE_LUMA_RELEASE`, que lee la
release de GodMode9 de `sdmc:/3ds/firmsync/fake-gm9/` si existe `release.json` allí.

## Hito 6 — sincronizar la SD con CTRNAND (escribe en la NAND)

**Esto escribe en la NAND de tu consola.** El visto bueno del usuario para escribir NAND es del 2026-12-10. Nada de esto se
ha probado en una consola todavía: el emulador (Azahar) no abre el archivo de CTRNAND (devuelve `0xC8804478` al abrirlo), así
que solo se ha visto la interfaz.

**Antes de la primera prueba (obligatorio):**

1. Una **copia de seguridad de la NAND** hecha con GodMode9 (su menú de copia de la NAND), guardada fuera de la consola.
2. Una **SD con un Luma que arranque** (boot9strap arranca primero el `boot.firm` de la SD y solo si falta o está roto el de
   CTRNAND; con la SD puesta, una copia mala en CTRNAND no te deja sin consola).
3. Batería por encima de `min_battery_percent` o cargador conectado, y la tapa abierta.
4. `config.ini`: `[luma] ctrnand_sync = true` (y `[godmode9] ctrnand_payload_sync = true` para el payload; ya es el valor por defecto).

**Pasos:**

1. **Solo lectura.** Abre FirmSync (sin pulsar nada más). Las tarjetas de Luma3DS y GodMode9 enseñan `CTRNAND: igual que la
   SD` / `distinto de la SD` / `no existe` / `no se pudo leer (0x........)`. Cada **A** lo vuelve a leer. Esto no escribe nada.
   - PASS: con GodMode9, calcula el SHA-256 de `1:/boot.firm` (y de `1:/rw/luma/payloads/GodMode9.firm`) y de los de la SD: la
     tarjeta dice `igual` si y solo si coinciden. `no se pudo leer (código)` con un archivo que existe es un hallazgo: **para
     aquí**, apunta el código del log y no sigas (si no se puede leer, no se escribe).
   - **Y encendido (desde v0.2.1).** Si alguna tarjeta dice `distinto de la SD`, `no existe` o `no se pudo leer`, el botón
     **Y** está encendido aunque la copia no esté permitida. Al pulsarlo sale la pregunta de copia o, si algo la impide, el
     motivo completo (por ejemplo batería baja sin cargador, Luma no detectado o espacio libre desconocido) y no se escribe
     nada. En `log.txt` la línea `CTRNAND …: …, decision 3 (reason N): <motivo>` dice lo mismo. Con `igual que la SD` en
     las dos tarjetas, Y sigue apagado.
2. **Simulacro (`dry_run = true`).** Pulsa **Y** (`Sync SD to CTRNAND`). Por cada archivo sale una pregunta: origen, destino
   (`nand:/boot.firm`, `nand:/rw/luma/payloads/GodMode9.firm`), hash de la SD, hash actual de CTRNAND, batería, la línea de que
   **un simulacro escribe igualmente un archivo temporal `.tmp` en CTRNAND y lo borra**, y el recordatorio de la copia de la NAND.
   Si Luma en ejecución no es la versión de la SD (más antigua, más nueva, no comparable) o existe el archivo
   `sdmc:/luma/.i_am_fine_with_outdated_luma_on_nand`, sale una **segunda** pregunta con el motivo.
   - Un simulacro **nunca crea carpetas** en CTRNAND: si falta `/rw/luma/payloads` acaba bien y dice que la copia real la crearía.
   - PASS: abajo `Simulacro: 2 de 2 comprobados, no se reemplazó nada.`; con GodMode9 los SHA-256 de `1:/boot.firm` y del
     payload siguen iguales que antes; no queda ningún `.tmp` ni `.bak` nuevo.
3. **Copia real (`dry_run = false`).** Igual; tras el Sí, abajo `CTRNAND: 2 de 2 escritos.`
   - PASS con GodMode9: `1:/boot.firm` y `1:/rw/luma/payloads/GodMode9.firm` tienen **el mismo SHA-256 que los de la SD**; el
     anterior queda como `1:/boot.firm.bak` (y `.bak` del payload); no queda ningún `.tmp` ni `.bak.old`; `state.json` guarda la
     ruta y el hash; `log.txt` tiene una línea por archivo con el hash viejo y el nuevo.
4. **Reiniciar** con la SD puesta y luego **sin SD** (apagada): tiene que arrancar Luma en las dos pruebas.
5. **Volver atrás** (con GodMode9, o con el PC desde una SD): copia `1:/boot.firm.bak` sobre `1:/boot.firm` (o renómbralo si
   falta `boot.firm`). Lo mismo con el `.bak` del payload.

**Si algo falla a medias.** El mensaje y `log.txt` dicen qué archivo falló (`N de M escritos`) y los que no se intentaron.
Si falló y se **restauró** el anterior, no hay nada que hacer. Si **no se pudo restaurar**, el mensaje es grande y dice
`NO SE PUDO RESTAURAR`: `1:/boot.firm` falta; el anterior está en `1:/boot.firm.bak` y el nuevo ya verificado en
`1:/boot.firm.tmp`: con GodMode9 renombra `boot.firm.bak` (o `.tmp`) a `boot.firm`. Si queda un `boot.firm.bak.old` es la
copia anterior a la última.

**Ventana de riesgo.** Entre «renombrar `boot.firm` a `.bak`» y «renombrar `.tmp` a `boot.firm`» no hay `boot.firm` en
CTRNAND durante dos operaciones del sistema de archivos. Con la SD puesta no importa (boot9strap arranca el de la SD).
**Mantener pulsado POWER apaga la consola igual**: ningún programa puede impedirlo; FirmSync solo desactiva HOME y el reposo
mientras escribe. No lo pulses durante la copia.

Azahar (UI solamente): `tools/azahar/ctrnand-scenarios.sh` (ver el propio script) usa `make CFLAGS_EXTRA=-DFIRMSYNC_FAKE_CTRNAND_ENV`
(solo pruebas: batería y Luma en ejecución fijos, el archivo se ve como «no existe»; dibuja `TEST BUILD`, `make cia` lo rechaza)
para enseñar las tarjetas, las preguntas y el fallo real de abrir CTRNAND, que en el emulador no se puede abrir.

## Apps — instalar y actualizar apps de `apps.ini`

Escribe solo dentro de `sdmc:/3ds/` (el `.3dsx` de cada app) y de `sdmc:/3ds/firmsync/` (`state.json`,
`log.txt`). No toca Luma, GodMode9, la NAND ni el `boot.firm`.

1. **Preparar.** Copia [`docs/apps.ini`](apps.ini) a `sdmc:/3ds/firmsync/apps.ini`. Para probar la
   instalación desde cero, borra antes `sdmc:/3ds/Anemone3DS.3dsx` si existe.
2. **Página Apps.** Abre FirmSync y pulsa **derecha** en la cruceta (o toca la pestaña `Apps` abajo).
   Arriba salen las apps del archivo, una fila por app, con `Not checked` (sin leer los archivos hasta comprobar) (`Sin comprobar`); la fila
   marcada lleva el borde verde y **arriba/abajo** la cambia (con más de 5 apps la lista se desplaza).
   - PASS: los nombres son los de `apps.ini`; **A** está activo y **X** apagado (todavía no se ha comprobado).
3. **Comprobar (A).** Una consulta a GitHub por app (más Luma y GodMode9). Cada fila pasa a
   `Not installed` / `Up to date` / `Update available` / `Version unknown` con `Installed v1  Latest v2` (`Instalada …  Última …`; solo `Latest …` si no está instalada).
   - PASS: una app que no está en la SD sale `Not installed`; **X** dice `Install <app>`. Una app
     ya instalada por otro medio sale `Version unknown` y **X** dice `Update <app>`.
4. **Instalar (X).** Sale la confirmación con la app, la etiqueta, la ruta y el SHA-256 (o «GitHub no da
   suma de comprobación…»). **B** o `No` cancela y no escribe nada; `Yes (A)` se activa tras medio segundo.
   Después sale la barra de progreso y al final `<app> <tag> installed.` (`instalada.`); la fila pasa a `Up to date`.
   - PASS en el PC: `sdmc:/3ds/<App>.3dsx` existe y su SHA-256 es el del archivo de la release en
     GitHub; `sdmc:/3ds/firmsync/state.json` tiene en `apps` un registro con la ruta, el repo, la
     etiqueta y ese mismo SHA-256; `log.txt` tiene las líneas `wrote …`, `installed in …`.
5. **Actualizar.** Con un `.3dsx` anterior en la SD, A → `Update available` o `Version unknown` y X lo
   reemplaza. La versión anterior queda como `<app>.3dsx.bak` (la copia vieja de ese `.bak`, si había,
   solo se borra cuando la nueva existe). Para volver atrás, renombra el `.bak` a `.3dsx`.
6. **Errores.** Con un `apps.ini` roto (una clave desconocida, un repo mal escrito) la página Apps dice
   `apps.ini has an error` y la línea; Luma3DS y GodMode9 se siguen comprobando. Sin `apps.ini` sale
   `No apps yet` con la ruta donde copiarlo. Un `state.json` roto solo deja un aviso en el log: las
   apps salen `Version unknown` hasta que instales una.
7. **Idioma y consola de texto.** R (o `EN | ES`) cambia también los textos de esta página. Si la
   interfaz gráfica no arrancara, la pantalla de texto lista las apps y su estado (sin instalar).

Qué me mandas: el resultado de cada paso, una foto de la página Apps tras A y tras X, el
`state.json` y `log.txt`.

### Apps — fuentes distintas de GitHub (Codeberg, GitLab, Universal-DB)

Mismas reglas de escritura que arriba (solo `sdmc:/3ds/`). Usa el `apps.ini` de [`docs/apps.ini`](apps.ini): una
app por fuente.

1. **Comprobar (A).** Cada fila lleva a la derecha, en pequeño, de dónde sale: `GitHub`, `Codeberg`, `GitLab` o
   `Universal-DB`. Hay una consulta por app; todas las de Universal-DB comparten una sola descarga de
   `data/full.json` (unos 0,5 MB comprimido). El pie `GitHub: N consultas` sigue contando solo las de GitHub.
   - PASS: cada app sale `Not installed` (o `Up to date` / `Update available` si ya la tienes) con `Latest <versión>`.
2. **Instalar (X).** La confirmación dice qué se comprobó del archivo: `SHA-256 from GitHub: …` (GitHub),
   `Codeberg: size only, no checksum` / `Universal-DB: size only, no checksum` (solo el tamaño) o
   `GitLab: no size or checksum, TLS only`.
   - PASS en el PC: el SHA-256 de `sdmc:/3ds/<App>.3dsx` es el del archivo que da la dirección de la release
     (descárgalo con `curl -L` en una carpeta nueva y compara). `state.json` guarda en `apps` la dirección
     completa como `repo` (`https://gitlab.com/…`), la etiqueta y, para Universal-DB, `updated`.
3. **Universal-DB.** Una app de Universal-DB está `Up to date` mientras el `updated` de su entrada sea el que
   se guardó al instalarla (así lo decide también Universal-Updater): una versión `git` que se reconstruye
   aparece como `Update available` aunque la etiqueta no cambie. Un nombre que no existe da
   `Universal-DB has no entry with that name.`; una entrada solo de DS, `This Universal-DB entry is not for the 3DS.`
4. **Errores.** Una dirección fuera de las admitidas hace que la página Apps diga `apps.ini has an error` con la
   lista de formas válidas. Si una fuente limita las consultas, solo se paran las apps de esa fuente.

### Apps — instalar como CIA (consola real)

Un CIA lo instala el instalador del sistema (AM) en la SD y escribe el ticket en NAND `ticket.db` (lo aceptaste).
Solo aplicaciones normales; FirmSync nunca toca firmware ni medios NAND. Haz antes una copia de la SD.

1. `apps.ini` con una app pequeña como CIA, por ejemplo `[CtrAlarmo]` / `repo = https://codeberg.org/FelixHomebrew/CtrAlarmo` / `format = cia`.
2. **A**, luego **X**. FirmSync descarga el CIA (barra de progreso), lo valida y pregunta con: nombre y etiqueta,
   `CIA: title <id>, version x.y.z`, tamaño, `contents match their TMD hash` y la línea de integridad.
   - PASS: tras **Yes** sale `.cia installed: look for it on the HOME Menu.` y el icono aparece en el menú HOME.
     `state.json` tiene en `cias` el ID del título con su `title_version` y la etiqueta. La fila pasa a `Up to date`.
3. **Misma versión otra vez.** Borra `state.json` (o usa otra consola) y repite: AM contesta `0xC8E083FC` y FirmSync
   enseña una segunda pregunta `Reinstall <app>?` (la copia instalada se quita antes; los datos de guardado de
   sistema se pierden; no se borran tickets). **No (B)** no quita nada. **Yes (A)** quita y reinstala.
4. `dry_run = true` en `config.ini`: el CIA se descarga igualmente a `sdmc:/3ds/firmsync/tmp/` y se valida; solo se omite la instalación con AM (no se llama a AM, no se instala nada) y el mensaje lo dice.
5. **Cómo quitar un CIA** (para repetir pruebas): abre FBI, Gestionar títulos, Títulos de la SD (o Aplicaciones
   de usuario), elige la app, Borrar título. Esto también borra sus datos de guardado.
- Me mandas: foto de cada pregunta, `state.json`, `log.txt` (cada llamada a AM lleva su código de resultado).

### Apps — archivos extra (`extras/<app>/`)

Mismas reglas de escritura (solo `sdmc:/`). Haz una copia de la SD antes.

1. Prepara una app con dos extras, por ejemplo Anemone3DS: crea en la SD
   `3ds/firmsync/extras/Anemone3DS/3ds/Anemone3DS/config.json` y
   `3ds/firmsync/extras/Anemone3DS/gm9/scripts/extra.gm9` (el contenido da igual), y en `apps.ini`
   `[Anemone3DS]` con `repo = astronautlevel2/Anemone3DS` y `format = 3dsx`. Borra `sdmc:/3ds/Anemone3DS.3dsx` si existe.
2. **Instalar (A, X).** La confirmación añade `Extras: 2 files, 0 replace (old kept as .bak), 0 conflicts`.
   - PASS: tras **Yes** el mensaje dice `extras: 2 written`; `sdmc:/3ds/Anemone3DS/config.json` y `sdmc:/gm9/scripts/extra.gm9`
     existen con el mismo SHA-256 que sus originales de `extras/`; `log.txt` tiene una línea `extras Anemone3DS: written …` por archivo.
3. **Actualizar con un archivo cambiado.** Edita `sdmc:/3ds/Anemone3DS/config.json` a mano, borra `sdmc:/gm9/scripts/extra.gm9`
   y cambia en `state.json` la etiqueta de la app a una antigua (`v1.0.0`); pulsa **A** y **X**. La confirmación dice `Extras: 2 files, 0 replace (old kept as .bak), 1 conflict`.
   - PASS: `config.json` sigue con tu edición, aparece `config.json.new` con el contenido de `extras/`, `extra.gm9` vuelve a escribirse,
     y el mensaje dice `1 written, 1 kept as .new (config.json.new)`.
4. **Rechazo.** Pon `extras/Anemone3DS/boot.firm` y repite: la confirmación dice `Extras: boot.firm not allowed; none copied.`, la app se
   actualiza igualmente y no se copia ningún extra; `log.txt` da el motivo completo. Bórralo después.
5. **`dry_run = true`**: no se escribe nada de los extras; `log.txt` tiene `dry-run extras …: … would be written / replaced / kept as .new` por archivo (en español `se escribiría`, `se reemplazaría`, `se guardaría como .new`).
6. **Bajo `gm9/` nunca se reemplaza.** Con la app desinstalada, deja un `sdmc:/gm9/scripts/extra.gm9` distinto del de `extras/` y reinstala: el tuyo queda intacto y aparece `extra.gm9.new`.
- Me mandas: foto de cada confirmación y del mensaje final, `log.txt`, y el SHA-256 de los archivos de la SD y de `extras/`.

### Ajustes guardados (`keep`)

Escribe en la SD (solo `sdmc:/`, con la escritura segura). Haz una copia de la SD antes. `keep` va en `apps.ini`, por app; FirmSync
guarda esos archivos en `sdmc:/3ds/firmsync/extras/<app>/<la misma ruta>` y los vuelve a poner. Sincroniza tras cada comprobación (**A**)
y justo después de instalar o actualizar esa app; solo con apps instaladas y activadas; la sincronización no necesita red.

1. **`dry_run = true` primero.** Con Checkpoint instalado, en `apps.ini`:
   `[Checkpoint]` / `repo = FlagBrew/Checkpoint` / `format = 3dsx` / `keep = 3ds/Checkpoint/config.json`, y para cloudpoint
   `[cloudpoint]` / `repo = <su repo>` / `keep = 3ds/Cloudpoint/settings.ini`. Pulsa **A** en Apps. No se escribe nada;
   `log.txt` dice `keep Checkpoint: would save 3ds/Checkpoint/config.json` (en español `se guardaría`), y la línea de estado no cambia.
2. **Guardar (solo en la SD).** Pon `dry_run = false` y pulsa **A**.
   - PASS: existe `sdmc:/3ds/firmsync/extras/Checkpoint/3ds/Checkpoint/config.json` con el mismo SHA-256 que el de `3ds/Checkpoint/`;
     `log.txt` tiene `keep Checkpoint: saved 3ds/Checkpoint/config.json`; la línea de estado dice `Settings: 1 saved, 0 applied`
     (`Ajustes: 1 guardados, 0 aplicados`); `state.json` tiene un registro `"kept"` con esa ruta.
3. **Aplicar (solo en `extras/`).** Cambia la copia de `extras/` (otro contenido) y pulsa **A**.
   - PASS: el archivo de la SD tiene ahora el contenido de `extras/`, el anterior queda como `<archivo>.bak` junto al de la SD,
     y `log.txt` dice `keep Checkpoint: applied …`.
4. **Otra consola.** Copia `sdmc:/3ds/firmsync/extras/` y `sdmc:/3ds/firmsync/apps.ini` a la segunda consola (sin `state.json`),
   instala allí las apps (o deja que FirmSync las instale con **L**) y pulsa **A**. Sin archivo en la SD, los guardados se ponen solos
   (`applied`); si la app ya tenía ajustes distintos en esa consola, FirmSync **pregunta** (paso siguiente).
5. **La pregunta.** Cuando los dos lados difieren y no hay registro de la última sincronización (o ambos cambiaron), sale
   `<app>: settings differ` con los archivos (hasta 4 y `+N more`). **A** y **X** esperan medio segundo y a que sueltes todas las teclas
   (para que una pulsación anterior no responda por ti); **B** responde de inmediato:
   - **A, «Use saved»**: la copia de `extras/` pasa a la SD (la de la SD queda como `.bak`).
   - **X, «Keep this console's»**: la de la SD pasa a `extras/` (la guardada queda como `.bak` junto a ella, en `extras/<app>/`).
   - **B, «Later»**: no se escribe ni se registra nada; vuelve a preguntar en la siguiente comprobación.
   PASS: cada respuesta deja el resultado descrito, `log.txt` tiene `keep <app>: asked, the user chose …`, y tras A o X la
   siguiente comprobación ya no pregunta.
6. **Los `.bak`**: junto al archivo que se sustituye, en la SD (`3ds/Checkpoint/config.json.bak`) o en `extras/<app>/…/config.json.bak`;
   la segunda sustitución deja `.bak.old`. Los archivos que acaban en `.bak`, `.tmp` o `.bak.old` junto a uno guardado son copias de
   FirmSync y no se sincronizan, pero los `.bak` de `extras/<app>/` cuentan para el límite de 64 archivos de esa carpeta: si FirmSync dice
   que hay demasiados archivos, borra ahí los `.bak` viejos.
7. **Borrar no se sincroniza.** Borra el archivo en la SD: la siguiente comprobación lo vuelve a poner desde `extras/`. Para dejar de
   guardarlo, quítalo de `keep` (y bórralo de los dos lados).
8. **App instalada con otra herramienta** (FBI, Universal-Updater…; antes de v0.7.1 se omitía sin avisar). Con cloudpoint instalado así y
   `keep = 3ds/Cloudpoint/user.key` en `[cloudpoint]`, pulsa **A**.
   - PASS: `log.txt` dice `keep cloudpoint: saved 3ds/Cloudpoint/user.key` y existe
     `sdmc:/3ds/firmsync/extras/cloudpoint/3ds/Cloudpoint/user.key`. No me mandes ese archivo: es tu clave.
   - Una app con `keep` que no está instalada deja `keep <app>: skipped, the app is not known to be installed`.
- Me mandas: foto de la pregunta y de la línea de estado, `log.txt`, `state.json` y el SHA-256 de los archivos de la SD y de `extras/`.

### Emulador: ajustes guardados

`tools/azahar/keep-scenarios.sh --3dsx FirmSync.3dsx --out /tmp/keep` (el `.3dsx` con `CFLAGS_EXTRA=-DFIRMSYNC_FAKE_LUMA_RELEASE`)
comprueba con `sha256sum` los casos a, b, c-en y c-es (la comprobación de la app Demo es una petición real que recibe 404; la sincronización es local en cualquier caso). Demuestra el flujo y la pantalla, no la consola.

### Apps — un CIA con sus archivos en un zip (consola real)

Escribe la NAND (ticket) y la SD. **Antes: copia de seguridad de la NAND con GodMode9** (el CIA escribe su ticket en la NAND), copia de la SD y copia de `apps.ini`. Prueba primero `dry_run = true`, después el real.

1. `apps.ini`:
   ```
   [Nimbus]
   repo = PretendoNetwork/nimbus
   format = zip
   zip_asset = cia.*.zip
   ```
   (sin `zip_asset` se ve `Choose a file first…`: la versión trae `3dsx.*.zip` y `cia.*.zip`; **X** abre la lista, marca `cia.*.zip`).
2. **Simulacro** (`dry_run = true`): **A**, luego **X**. Baja el zip (barra de progreso), saca el CIA a `tmp/`, lo valida y pregunta con:
   `Nimbus <tag>`, `CIA: title <id>, version x.y.z; … contents match the TMD`, `Files: N (new: …)` y `Into sdmc:/3ds/nimbus/update/… ; hashes in the log`.
   - PASS: tras **Yes** el mensaje dice `Dry run: … files checked, nothing written` y `.cia downloaded to tmp and validated; dry run, AM not called`; la SD no cambia
     (`3ds/nimbus/update/` no existe) y `log.txt` tiene `dry-run extras Nimbus: … would be written` por archivo.
3. **Real** (`dry_run = false`): lo mismo; tras **Yes** `.cia installed: look for it on the HOME Menu` y `files: N written`.
   - PASS: el icono de Nimbus sale en HOME; los archivos de `3ds/nimbus/update/` existen con el SHA-256 del zip (`sha256sum` en el PC);
     `state.json` tiene `cias` (con `asset`) y `zip_files` con la etiqueta y el hash de cada archivo; la fila pasa a `Up to date`.
4. **Actualizar con un archivo tuyo cambiado.** Edita un archivo de `3ds/nimbus/update/`, pon en `state.json` una etiqueta vieja para la app y repite:
   la confirmación dice `…as .new: 1` con el nombre; PASS: tu archivo queda igual y aparece `<archivo>.new`. Un archivo que no tocaste se reemplaza y deja `.bak`.
5. **Rechazos**: un zip con dos `.cia`, o una ruta con `..`, no se instala (mensaje en la fila y motivo completo en `log.txt`); nada se escribe.
- Me mandas: foto de cada pregunta y del mensaje final, `state.json`, `log.txt`, el SHA-256 de los archivos de la SD y del zip.

### Apps — un zip grande: Vapecord (consola real)

No escribe la NAND: solo la SD. Necesita unos 20 MB libres.

1. Pon la sección `[Vapecord]` de `docs/apps.ini` en tu `sdmc:/3ds/firmsync/apps.ini`.
2. **Simulacro** (`dry_run = true`): página Apps, **A**, luego **X** sobre `Vapecord`. PASS: la pregunta dice `Archivos: 364 (…)`, y tras **Sí** no
   queda ningún archivo nuevo en `luma/plugins/` ni en `Vapecord/` (puede haber carpetas vacías).
3. **Real** (`dry_run = false`): lo mismo. PASS: abajo cuenta `Archivos: n de 364…` con la barra avanzando; al final `archivos: 364 escritos` y la fila
   pasa a `Al día`. Existe `Vapecord/Data/PreSet/Furniture Sets/Pavé Series.inv`, con la `é` bien escrita al verlo en el PC.
4. Sal, vuelve a entrar y pulsa **A**: PASS si `Vapecord` sigue `Al día` y la comprobación no se para varios segundos.
5. En Rosalina (**L + abajo + SELECT**) activa el cargador de plugins y abre Animal Crossing: New Leaf: PASS si aparece el plugin.
6. **A medias**: con el plugin sin instalar (o borrando antes `Vapecord/`), empieza la instalación y, hacia el archivo 50, cierra FirmSync desde
   HOME. Ábrelo y pulsa **A**: PASS si la fila **no** dice `Al día`. Instala otra vez: PASS si termina, dice `Al día` y sigue así tras otra **A**.
- Volver atrás: borra la carpeta `Vapecord/` y las de `luma/plugins/` del juego; quita la sección de `apps.ini`.
- Me mandas: `log.txt` (dice cuánto tardó) y si el plugin aparece.
- En Azahar (2026-12-29): los 364 archivos quedaron idénticos a los del zip. Eso no dice cuánto tarda en una consola.

### Apps — open_agb_firm (consola real)

No escribe la NAND: solo la SD. Aun así, primero `dry_run = true`.

1. Copia la sección `[open_agb_firm]` de `docs/apps.ini` a tu `sdmc:/3ds/firmsync/apps.ini`.
2. **Simulacro**: página Apps, **A**, luego **X** sobre `open_agb_firm`. La pregunta dice `FIRM (válido): SD luma/payloads/open_agb_firm.firm`,
   `Archivos: 2 (…)`, `zip: GitHub: solo tamaño, sin suma de comprobación` y `Mantén START al arrancar para elegir payload`. PASS: tras **Sí**, nada cambia en la SD.
3. **Real**: lo mismo. PASS: existen `luma/payloads/open_agb_firm.firm` y `3ds/open_agb_firm/gba_db.bin`; en la raíz de la SD no aparece ningún
   `LICENSE*.txt` ni `README.md`; la fila pasa a `Al día`. Con la versión `beta_2024-12-24`, los SHA-256 son `640c00a7…edcf5` y `08c92403…3856b`.
4. Apaga, enciende manteniendo **START**: PASS si Luma enseña un menú con GodMode9 y open_agb_firm, y los dos arrancan.
5. Enciende sin tocar nada: PASS si la consola arranca como siempre.
6. Vuelve a FirmSync: PASS si Luma y GodMode9 siguen «Al día» y sus copias en CTRNAND no piden nada nuevo.
- Volver atrás: borra `luma/payloads/open_agb_firm.firm` (o renombra su `.bak`) y la carpeta `3ds/open_agb_firm/`.
- Me mandas: foto de la pregunta y del menú de Luma, y `log.txt`.

### Apps — zip instalado por otra herramienta (consola real)

1. Con Nimbus ya instalado y su sección en `apps.ini`, abre FirmSync, ve a Apps y pulsa **A**.
2. Debe decir **Al día** (o **Actualización disponible** si la tuya es más antigua), nunca «No instalada». La primera vez tarda un
   poco más: descarga el zip en memoria para leer su título. En `log.txt`: `Nimbus: el .cia del zip de v… es el título 000400000d40d200, versión …`.
3. Pulsa **A** otra vez: el estado es el mismo y esa línea ya no se repite.

### Apps — varios archivos que coinciden: preguntar (consola real)

Copia `apps.ini` antes de empezar. El selector **guarda `apps.ini` aunque `dry_run = true`**: es una edición tuya explícita (igual que el navegador de Universal-DB); el simulacro cubre las instalaciones, no esa edición.

1. `apps.ini`: `[ftpd]` / `repo = mtheall/ftpd` / `format = cia` (la versión trae `ftpd.cia` y `ftpd-classic.cia`, con el mismo ID de título `000400000BEEF500`).
2. **A**: la fila dice `Choose a file first: the release has several (press X on the app).` y no hay actualizaciones que instalar; **L** no la instala (el registro
   dice `Install everything missing: ftpd skipped: …`).
3. **X**: la lista de abajo muestra los archivos con su tamaño. Toca (o **A**) `ftpd.cia`, **START**: `apps.ini` pasa a tener `cia_asset = ftpd.cia` y la app se comprueba de nuevo.
   - PASS: la fila ya no pide elegir; **B** en la lista cancela sin cambiar `apps.ini`.
4. Repite marcando los dos: el segundo queda como sección propia `[ftpd-classic]` con su `cia_asset`. Instala `[ftpd]`; al instalar `[ftpd-classic]` FirmSync **se niega**
   (`title … is already installed by [ftpd] from another file`) antes de llamar al instalador, porque el ID de título es el mismo.
- Me mandas: foto de la lista y de cada mensaje, `apps.ini` antes y después, `log.txt`.

### Apps — buscar en Universal-DB (4f)

Escribe en `sdmc:/3ds/firmsync/config.ini` y `apps.ini` (siempre con la función segura: comprueba que el resultado se carga,
guarda `.bak`) y, al instalar, solo donde ya escribía la instalación. Esas dos ediciones son acciones tuyas explícitas: se
guardan **aunque `dry_run = true`**; la instalación sí respeta `dry_run`. Haz antes una copia de la SD.

1. **Interruptor.** Página Apps: arriba a la derecha `Universal-DB: off`. Tócalo.
   - PASS: pasa a `Universal-DB: on` (verde) y **Y** (`Search Universal-DB`) se activa. `config.ini` tiene ahora
     `[apps]` con `universal_db_browser = true` y nada más ha cambiado (`diff config.ini config.ini.bak`). Tócalo otra vez: vuelve a `false`.
2. **Buscar (Y).** Escribe `anemone` en el teclado. Sale `Downloading Universal-DB…` (una descarga de ~2,3 MB) y la lista.
   - PASS: `Anemone3DS` con `3DSX+CIA`, autor y versión; B vuelve sin cambiar nada. Una búsqueda sin resultados dice
     `No 3DS apps match "<texto>".`. Con más de 50 resultados, el pie de la lista dice `N more: search for something longer`.
3. **Ficha y añadir.** A abre la ficha: autor, versión, formatos con tamaños y las primeras líneas de la descripción.
   `Yes (A)` (activo tras medio segundo) añade la app y comprueba su versión; sigue la confirmación de instalación de siempre.
   - PASS: `apps.ini` termina con `[Anemone3DS]` y `repo = https://db.universal-team.net/3ds/anemone3ds` (con una cabecera de comentarios si el archivo era nuevo);
     un nombre repetido recibe ` 2`, ` 3`. Si el `apps.ini` actual está roto, no se añade nada y el mensaje dice por qué.
4. **Quitar (B).** Con una app marcada en la página Apps, B pregunta `Remove <app> from the list?` y avisa de que la app sigue instalada.
   - PASS: tras Yes, la sección desaparece de `apps.ini` (las demás intactas) y el `.3dsx` (y el CIA, en el menú HOME) **siguen ahí**.
5. **Instalar todo lo que falta (L).** Con 2 o más apps en `apps.ini` sin instalar y comprobadas (A): L pregunta una vez
   (`Install 2 missing apps?`, con sus nombres) y las instala una tras otra.
   - PASS: cada app termina `Up to date`; el registro (SELECT) tiene una línea `Install everything missing: <app> installed` por app y el
     aviso final dice `N of M installed`. Una que falle no impide las siguientes (`...; failed: A`); un fallo de red, SD o límite del sitio
     para la tanda (`...; stopped at X: ...`).
   - Con una app CIA en la lista: la pregunta la marca `(CIA, asks again)` y, al llegar su turno, aparece su confirmación propia
     (título, versión, comprobación); **B** la omite y la tanda sigue (`1 skipped`).
6. **Idioma.** R cambia todos estos textos a español (`Buscar en Universal-DB`, `¿Quitar … de la lista?`, `¿Instalar 2 apps que faltan?`).

### Autoactualización (4g)

**Desde v0.6.0 FirmSync se comprueba a sí mismo al abrirse, no con A.** Al abrirlo sale `Checking FirmSync…` (B cancela). Si hay una
versión nueva, la pregunta de actualizar sale sola (B = luego; el chip `Update FirmSync` sigue en la página Firmware). Sin Wi-Fi, la
línea de estado dice `FirmSync: could not check (…)` y no sale ninguna ventana. A comprueba Luma, GodMode9 y las apps, ya no FirmSync.
En los pasos de abajo, «A, toca `Update FirmSync`» es ahora «abre FirmSync y responde a la pregunta (o toca el chip)».

Hay dos versiones publicadas, `v0.1.0` y `v0.2.0`: la prueba es actualizar la primera a la segunda. Antes de nada, copia el
`.3dsx` y el `.cia` actuales aparte (para volver atrás).

1. **Compilación de desarrollo.** Con la que ya tienes (versión `0.0.0-dev` o un hash): A. Abajo sale la píldora
   `Dev build · no release yet` (o `latest vX.Y.Z` cuando exista) y **no** aparece el chip `Update FirmSync`.
   - PASS: nada se ofrece ni se descarga; el registro dice `development build … (never updated automatically)` o `no release published`.
2. **Versión vieja instalada.** Descarga `FirmSync.3dsx` y `FirmSync.cia` de la release `v0.1.0` e instala ese `.3dsx` en
   `sdmc:/3ds/`. La última versión publicada, `v0.2.0`, es la que se ofrece.
3. **Simulacro primero.** Pon `dry_run = true` en `config.ini`, ejecuta el `.3dsx` 0.1.0, A, toca `Update FirmSync`, Yes.
   - PASS: mensaje `Dry run: FirmSync … was downloaded and checked; nothing was written`; el `.3dsx` no cambia (mismo SHA-256) y no hay `.bak`.
4. **De verdad (.3dsx).** Con `dry_run = false`: A, `Update FirmSync`, Yes.
   - PASS: `FirmSync v0.2.0 installed. Restart FirmSync to use it.`; el archivo tiene el SHA-256 del asset de GitHub y existe `FirmSync.3dsx.bak`
     con el anterior; al reiniciar el título muestra la versión nueva. Para volver atrás: copia el `.bak` sobre el `.3dsx`.
   - **Sin probar en consola todavía:** el `.3dsx` en marcha lo tiene abierto romfs; FirmSync lo cierra (`romfsExit`) justo antes de escribir y lo reabre
     (`romfsInit`) después. Anota si la escritura funciona y si, tras instalar, aún puedes pulsar A (red) sin reiniciar; si no se reabre, debe salir
     `FirmSync could not reopen its resources … restart FirmSync now`. Pega el `log.txt`.
5. **CIA.** Instala el CIA 0.1.0 con FBI, ejecútalo desde HOME, A, `Update FirmSync`, Yes (haz antes la copia de seguridad de la consola).
   - PASS: `FirmSync v0.2.0 installed…`; tras reiniciar desde HOME es la versión nueva. Si ya tienes esa versión (o una más nueva) termina con
     `that version, or a newer one, is already installed` y **no** pregunta si borrar (nunca se borra FirmSync antes de actualizarlo).
6. **Una versión mala no se ofrece.** Una versión marcada como prerelease, o sin SHA-256 en GitHub: el chip no aparece y A dice
   `FirmSync … was not offered: …`. Una versión recién publicada cuyos archivos aún no están (CI los añade minutos después) no es un error: la píldora
   gris dice `FirmSync vX.Y.Z is being published` y A, `try again in a few minutes`.
   Si FirmSync no puede actualizarse aquí (ruta no válida, no sabe cómo se instaló), la píldora dice `Self-update off: …` con el motivo.
7. **Idioma.** R: la píldora, el chip y la pregunta pasan a español (`FirmSync v0.2.0 disponible`, `Actualizar FirmSync`, `¿Actualizar FirmSync?`).
8. **CIA viejo a v0.5.2 (versión de título).** Los CIA hasta v0.5.1 solo llevaban el último número como versión de título (v0.3.4 = 4,
   v0.5.1 = 1), y AM rechazaba la actualización con `that version, or a newer one, is already installed`. Desde el CIA que tengas instalado
   (p. ej. v0.3.4): A, `Update FirmSync`, Yes.
   - PASS: `FirmSync v0.5.2 installed…`; al volver a abrirlo desde HOME, abajo pone 0.5.2.

En el emulador (solo interfaz y flujo, nunca red real): `make CFLAGS_EXTRA=-DFIRMSYNC_FAKE_SELF_RELEASE VERSION=0.0.1` lee la versión y el
archivo de `sdmc:/3ds/firmsync/fake-self/` (`release.json`, `FirmSync.3dsx` o `FirmSync.cia`) en vez de la red, usa
`sdmc:/3ds/FirmSync.3dsx` como ruta propia, dibuja `TEST BUILD` y `make cia` lo rechaza. `-DFIRMSYNC_FAKE_SELF_RELEASE_AS_CIA` prueba la ruta CIA.


## Hito 8 — rutas configurables y errores largos

0. **Líneas largas del registro (SELECT).** Abre el registro con una línea larga en `log.txt` (por ejemplo un error con una ruta
   completa). PASS: la línea se parte en varias filas al tamaño normal (nada se encoge ni acaba en «…»), las filas de continuación
   salen sangradas, se lee entera al desplazar (cruceta, stick o lápiz), el registro empieza con las últimas líneas abajo, y el
   texto de abajo dice «Lines a–b of n» contando líneas del log, no filas. Si el log es enorme, la primera fila dice
   «… older lines not shown» (y una línea de más de unas 15 filas termina en «… rest of the line not shown»): nunca se corta en silencio.
   (Azahar: `FIRMSYNC_FAKE_LUMA_RELEASE`, un `log.txt` sembrado y `key n`.)

1. **Rutas propias.** En `config.ini` pon `sd_path = sdmc:/backup/start_Luma.firm`, `boot3dsx_path = sdmc:/launcher/boot.3dsx`
   y `cacert_path = sdmc:/certs/ca.pem`, con `dry_run = true` primero. Pulsa A y X: la confirmación y el registro nombran
   exactamente esas rutas. PASS: con `dry_run = false`, los tres archivos aparecen ahí (y `.bak` si ya existían) y **no** se
   crea `boot.firm`, `boot.3dsx` ni `config/ssl/cacert.pem` en las rutas por defecto. (Azahar: `tools/azahar/luma-scenarios.sh`, escenario `P`.)
2. **Error largo.** Rompe una línea de `config.ini` (por ejemplo `sd_path = sdmc:/boot.bin`) y abre la app. PASS: sale la pantalla de
   registro con el mensaje entero, partido en líneas legibles (B vuelve), y la línea de estado sigue diciendo el error.
   (Azahar: escenarios `Q` en inglés y `Q2` en español.)
3. **GodMode9 con rutas propias.** Con `gm9_*` de `config.ini` apuntando a rutas propias (Azahar: escenarios `P` y `P2` de
   `tools/azahar/gm9-scenarios.sh`), instala con `dry_run = true` y luego `false`. PASS: los archivos aparecen en esas rutas y
   no en las de por defecto; la confirmación y `log.txt` nombran esas rutas.
4. **Rotación del registro.** Con un `log.txt` de más de 256 KiB, abre la app y pulsa el botón del registro (Azahar: escenario `R`).
   PASS: existe `log.old.txt`, `log.txt` empieza nuevo, y la pantalla de registro muestra las últimas líneas de ambos.
5. **Texto PARADA/STOPPED completo.** Si un reemplazo falla tras mover el original (no hay escenario de manipulación en el
   emulador; en consola, solo si ocurre), el mensaje dice qué falta, qué renombrar y el archivo viejo, y termina con
   "Full paths: log.txt." / "Rutas completas: log.txt.". PASS: el final del texto no está cortado y `log.txt` lleva la línea
   `ERROR: restoring ...` con las tres rutas completas, sin abreviar. (El texto y su longitud máxima los prueba `make test-msgfmt`.)
6. **Errores de escritura.** Los mensajes de escritura en la SD llevan `errno` y qué hacer (SD llena o bloqueada); cada rechazo
   antes de escribir deja `NOT WRITTEN <ruta>: <motivo>` en `log.txt`.

## Texto nítido (fuentes Noto Sans incluidas)

No escribe nada. Mira la consola con el 3D apagado y, si puedes, compara con la versión anterior (v0.2.4).

1. **Nitidez.** Recorre todas las pantallas: la principal (tarjetas, pastillas, botones A/X/Y/L, barra inferior), la confirmación
   (A, luego B), el registro (SELECT), la página Apps y el progreso de una descarga. PASS: las letras tienen el borde limpio, sin
   halo ni doble trazo en las negritas, y ningún texto aparece más grande o más pequeño de lo que era; nada se sale de su
   pastilla o botón.
2. **Acentos y símbolos.** Pulsa R (español). PASS: `á é í ó ú ñ ¿ ¡ …` se ven bien en los botones y mensajes (`Cruceta: página / elegir`
   cabe entera junto a las pestañas).
3. **Nombre no latino (Universal-DB).** Activa Universal-DB y busca una app cuyo nombre lleve caracteres no latinos (por ejemplo
   japoneses). PASS: ese nombre sale con la letra del sistema de la consola (no con cuadros ni huecos) y el resto de la pantalla
   sigue con Noto Sans.
4. **Fuentes que no cargan (solo si ocurre).** Si `log.txt` dice `Font romfs:/fonts/... could not be loaded`, el texto de ese tamaño
   sale con la letra del sistema (como en v0.2.4), el resto sigue con Noto Sans y la app funciona igual: dímelo con ese `log.txt`.
5. **Memoria y arranque.** Cada fuente (~0,5 MB) se carga la primera vez que una pantalla la usa. PASS: la app arranca sin retraso
   apreciable, abrir por primera vez una pantalla (registro, Apps, confirmación) no se nota lento, y las descargas y la instalación
   de un CIA siguen funcionando (sin errores de memoria en `log.txt`).
6. **Salir.** Pulsa START. PASS: vuelve al Homebrew Launcher (o al menú HOME si usas el `.cia`) sin cuelgue ni pantalla de error.
7. **Modo de 800 px (pantalla de arriba; todas menos la Old 2DS).** Compara con la v0.7.1. PASS: las letras de arriba se ven claramente
   más finas y sin escalones, los márgenes son los de antes, y la lista de Apps se recorta bien arriba y abajo al desplazarla.
   Prueba el 3D subido y bajado, HOME y volver, cerrar la tapa y abrirla, y el teclado de Universal-DB: la pantalla vuelve
   entera. Al salir con START, el Homebrew Launcher (o el menú HOME) se ve normal.
8. **Old 2DS.** PASS: la app se ve entera arriba (no media pantalla estirada ni rayas) y con las letras suaves, menos nítida que en las otras.
9. **Pantalla táctil.** PASS: la letra es algo mayor que en la v0.7.1; nada se sale de su botón ni se corta donde antes cabía. Mira también
   una confirmación larga (GodMode9, un CIA) y el progreso de una descarga.

## Iconos de Universal-DB

Escribe solo en `sdmc:/3ds/firmsync/udb/` (dos hojas `universal-db-0.t3x` y `universal-db-1.t3x`, y `sheets.json`, por la escritura segura). Necesita Wi-Fi la primera vez y unos 6 MB libres en la SD: las hojas pesan unos 1,3 MB y 0,17 MB, y la escritura segura deja al lado `<archivo>.bak` con la versión anterior, así que cada actualización de las hojas (y de `sheets.json`) deja también el archivo viejo como `.bak` (hasta unos 3 MB en total). Con `dry_run = true` las hojas se bajan en cada búsqueda y no se guardan nunca: ni las hojas ni `sheets.json`, y `log.txt` no dice nada de ello (en cada búsqueda vuelve a salir la barra de descarga). Mira la consola con el 3D apagado.

1. **Primera descarga.** Activa Universal-DB, abre la página Apps y pulsa Y (buscar). Escribe un texto y acepta. PASS: sale la pantalla de espera «Descargando la lista de Universal-DB.» (en inglés «Downloading the Universal-DB list.») con la barra de progreso, primero la lista y luego las hojas; después, en los resultados y en la pantalla de una app, cada fila lleva su icono (o un cuadro de color con la inicial si esa app no tiene). `log.txt` no muestra ninguna línea de Universal-DB que contenga `rechaz`, `falló`, `no se pudo`, `HTTP` o `solo marcadores` (en inglés `refused`, `failed`, `could not`, `HTTP` o `placeholders only`), y existen `universal-db-0.t3x`, `universal-db-1.t3x` y `sheets.json`.
2. **Segunda búsqueda.** Sal de la búsqueda y vuelve a buscar. PASS: no hay descarga nueva de las hojas (solo la lista de apps, como antes), los iconos salen igual y `log.txt` no añade ninguna línea de hojas.
3. **Hoja borrada.** Borra `sdmc:/3ds/firmsync/udb/universal-db-1.t3x` (con GodMode9 o desde el PC) y busca otra vez. PASS: la hoja se descarga de nuevo (barra de progreso), el archivo reaparece y los iconos siguen saliendo.
4. **Sin Wi-Fi.** Con las hojas ya en la SD, apaga el Wi-Fi de la consola y busca. PASS: la búsqueda falla igual que antes (no se puede bajar la lista de apps), sin cuelgue; FirmSync no arranca la búsqueda sin red aunque las hojas estén en la SD. Con la lista ya abierta (Wi-Fi encendido y luego apagado), los iconos que ya salen se quedan.
5. **Memoria.** Abre y cierra la búsqueda cinco veces y después instala una app de la lista (X o A en su pantalla). PASS: no hay `Iconos de Universal-DB: no hay memoria lineal suficiente` en `log.txt`, los iconos salen las cinco veces y la instalación termina bien (los iconos se liberan antes de instalar).
6. **Hoja rechazada (solo si ocurre).** Si `log.txt` dice `Se rechaza la hoja de Universal-DB ... (...)` o `Iconos de Universal-DB: la hoja N no se pudo cargar`, la app sigue con cuadros de color y funciona igual: dímelo con ese `log.txt`.

## Comprobar sin que parezca colgada

No escribe nada. Con varias apps en `apps.ini` (cuantas más, mejor se ve).

1. **Progreso.** A. PASS: mientras comprueba, el texto cambia en cada elemento (`Checking <nombre> (N/M)…`; en español
   `Comprobando <nombre> (N/M)…`), la barra avanza y los puntos del indicador se mueven; la pantalla nunca se queda quieta.
2. **Cancelar.** A otra vez y B a la mitad. PASS: el mensaje es `Check cancelled: N of M checked.` (en español
   `Comprobación cancelada: N de M comprobados.`); las filas ya comprobadas conservan su estado, las demás dicen `Not checked`
   (`Sin comprobar`) y no hay ninguna fila en rojo. `log.txt` no registra un `ERROR` por la cancelación.
3. **Volver a comprobar.** A sin tocar B. PASS: todo se comprueba con normalidad, igual que antes.
4. **HOME durante la comprobación.** A, pulsa HOME y vuelve a la app. PASS: la comprobación sigue donde iba y termina
   con normalidad (HOME solo pausa: `aptMainLoop()` bloquea y devuelve true al volver; no cancela). Después, A otra vez y
   cierra la app desde HOME (cerrar software): PASS: sale limpia, sin pantalla de error (solo ese cierre hace que
   `!aptMainLoop()` cancele la comprobación).
5. **Sin Wi-Fi.** Apaga el Wi-Fi y A. PASS: sale el mensaje de red de siempre, sin resumen de cancelación.

## Bordes y animaciones

No escribe nada. Mira la consola de cerca (mejor en una Old 3DS, que es la más lenta).

1. **Bordes.** PASS: las esquinas de las tarjetas y los botones, los círculos de las letras (A, X, Y, L), las marcas ✓/! y el
   logo se ven suaves, sin escalones; el marco de la fila elegida en Apps es un borde fino y limpio.
2. **Arranque.** Abre la app. PASS: el logo y las dos tarjetas entran uno tras otro subiendo un poco (menos de medio segundo).
3. **Cambio de página.** Izquierda/derecha o toca las pestañas. PASS: la página se desliza y la pestaña verde se mueve a la otra;
   nada parpadea.
4. **Lista.** En Apps, abajo y arriba (pulsado y mantenido). PASS: el marco se desliza de fila en fila y la lista se desplaza
   suave; las filas se cortan limpias arriba y abajo.
5. **Estado.** Pulsa A. PASS: mientras comprueba, la etiqueta parpadea suave; al terminar cambia de color poco a poco; la barra
   de progreso avanza sin saltos.
6. **Pulsar.** Toca un botón o un chip (EN/ES, Universal-DB). PASS: el botón se oscurece un instante y su texto baja 1 píxel antes
   de que pase nada.
7. **Diálogos.** Abre una confirmación (instalar) y la lista de elegir archivo. PASS: suben un poco y aparecen en menos de un
   cuarto de segundo. «Sí» sigue esperando medio segundo y que sueltes todas las teclas; B cierra al momento.
8. **Fluidez.** PASS: nada va a tirones ni se ralentiza, tampoco en una Old 3DS; si algo va lento, apunta qué pantalla era.

## Moverse mientras trabaja (v0.6.0)

No escribe nada por sí mismo; usa una comprobación (A) o una instalación normal.

1. **Durante una comprobación.** Pulsa A y, mientras gira, pulsa izquierda/derecha o toca las pestañas. PASS: la página cambia;
   en Apps, arriba/abajo mueve la selección. B sigue cancelando la comprobación.
2. **Durante una descarga o instalación** (L en Apps, «instalar todo»). PASS: igual que el paso 1; la barra sigue avanzando y al
   terminar la app instalada es la que se eligió al empezar, aunque hayas movido la selección.
3. **Lo que no hace nada mientras trabaja:** A, X, Y, L, START, SELECT (registro), R y el chip EN/ES. PASS: nada empieza ni se
   cierra; al terminar, nada de lo pulsado se ejecuta solo.
4. **Pausas.** Al conectar con un servidor la pantalla ya no debe pararse (ver la sección siguiente). Al cerrar la instalación de un
   CIA o al escribir archivos puede quedarse quieta 1–2 s; anota si es más.

## Rendimiento: antes y después

No escribe en la NAND. Hacen falta dos `.3dsx`: el código de antes más la línea `perf` (commit `fb87dcf`, «antes») y el nuevo («después»), y el
mismo `apps.ini` para las dos. Todavía no se ha medido en ninguna consola: el número bueno es el tuyo.

1. **La medida.** Con cada `.3dsx`: abre la app, espera a que acabe el arranque, pulsa **A** y espera al final. En
   `sdmc:/3ds/firmsync/log.txt` busca la última línea `perf check:`. PASS: en «después» hay menos conexiones que peticiones y los
   milisegundos totales y la pausa más larga (`longest gap`) bajan. Pulsa A otra vez: las conexiones nuevas deben ser 0 o casi.
   Manda las líneas de las dos versiones y di si es una Old o una New 3DS.
2. **Moverse mientras comprueba.** Tras pulsar A, izquierda/derecha varias veces. PASS: la página se desliza, sin saltar de golpe,
   también mientras conecta; el indicador circular no se para.
3. **B justo después de A.** PASS: sale «Cancelando…» y termina en pocos segundos, sin cerrarse ni bloquearse.
4. **HOME durante una comprobación**, y volver. PASS: sigue o acaba con un error claro. Repite cerrando la app desde HOME: se cierra.
5. **Dormir.** Comprueba, cierra la tapa un minuto, ábrela y vuelve a comprobar. PASS: la segunda comprobación funciona.
6. **Mantener abajo en Apps**, quieto y mientras comprueba. PASS: la selección avanza sola, fila a fila, sin tirones.
7. **New 3DS con el CIA.** Instala `FirmSync.cia` y repite el paso 1: usa la velocidad completa de la consola.

## Velocidad de descarga

No escribe en la NAND. Usa la misma consola, la misma Wi-Fi y la misma app en las dos versiones.

1. Con la v0.9.0, instala una app grande (por ejemplo Red-Viper) y cronometra solo la barra de descarga.
2. Con la versión nueva, repítelo. PASS: tarda claramente menos.
3. Mientras descarga, mueve la selección y cambia de página. PASS: la pantalla responde, aunque vaya algo menos fluida que antes.
4. **Salir durante una descarga** (antes colgaba la consola). Tres veces, cada una a mitad de una descarga grande: **B**; HOME; HOME y cerrar la
   app desde el menú. PASS: B dice `Cancelado`; HOME cancela y sale al menú en unos segundos; al volver la app responde, y al cerrarla no se
   cuelga. Repítelo durante una comprobación. Importa sobre todo en una Old 3DS.
5. En `sdmc:/3ds/firmsync/log.txt` (con la v0.9.1: 311-449 KiB/s y `socket buffer 8192`) busca `perf download:`. Manda esas líneas y di si es una Old o una New 3DS: dicen los KiB/s y
   cuánto tiempo se fue en guardar. Ahora debe decir `socket buffer 32768`.
6. Si sale el error 28 (tiempo agotado), manda la línea `perf request failed:`: dice en qué fase se quedó.
7. Pulsa **B** a mitad de la descarga de GodMode9. PASS: su tarjeta sigue diciendo que hay actualización y el botón vuelve a descargarla sin
   comprobar otra vez. Con HOME: sale al menú sin que aparezca antes ningún diálogo.

## Sonidos del menú

No escribe en la NAND; el interruptor escribe `config.ini` en la SD. Necesita `sdmc:/3ds/dspfirm.cdc` (README, «Sonidos del menú») y el
volumen de la consola subido.

1. **Cada sonido.** Cambia de página y de app: un toque corto. Pulsa un botón o «Sí»: dos notas que suben. B o «No» en un diálogo, o B en
   el registro: dos notas que bajan. Comprueba con el Wi-Fi apagado: un sonido grave doble, una sola vez.
2. **Silencio donde toca.** Al final de la lista, en un botón apagado o en la página en la que ya estás no suena nada.
3. **Mantener abajo** en una lista larga. PASS: toques sueltos y suaves, no un zumbido.
4. **El interruptor.** Toca la nota: gris y en silencio. Cierra y abre la app: sigue apagado. Tócala otra vez: verde y suena.
5. **HOME y dormir.** Pulsa HOME justo al sonar algo y vuelve; cierra la tapa y ábrela. PASS: ninguna nota se queda sonando y los sonidos
   siguen funcionando.
6. **Sin el archivo.** Renombra `dspfirm.cdc` y abre la app. PASS: todo funciona en silencio y `log.txt` tiene un aviso de `ndspInit`.
7. **Volumen.** Compáralo con el menú HOME y di si molesta, si se oye poco o si algún sonido no te gusta.
8. **CIA.** Repite el paso 1 con `FirmSync.cia` instalado: usa otro permiso para el sonido.

## Token de GitHub (opcional)

1. Sin el archivo, pulsa **A**: abajo, «GitHub: N consultas libres» con N menor que 60.
2. Crea el token (README, «Consultas a GitHub y token»), guárdalo en `sdmc:/3ds/firmsync/github-token.txt`, reinicia y pulsa **A**: N ronda las 5.000.
   En `log.txt`: `GitHub: se usa el token de …`, y el token no aparece en ninguna línea.
3. Cambia una letra del token, reinicia y pulsa **A**: todo se comprueba igual y sale «Comprobado, pero el token de GitHub no sirve».

## Menús en 3D

No escribe en la NAND. Hace falta una consola con pantalla 3D (3DS, 3DS XL, New 3DS o New 3DS XL).

1. Con el deslizador 3D abajo, abre FirmSync. PASS: igual que la versión anterior, con el texto nítido.
2. En la página Apps, sube el deslizador poco a poco. PASS: la fila elegida sobresale, las demás se hunden y detrás hay puntos tenues. Las letras se
   suavizan, pero conservan su forma; las filas se estrechan un poco al hundirse. Di si el cambio sigue siendo molesto.
3. Mueve la selección con la cruceta, también manteniéndola pulsada. PASS: una fila baja mientras la otra sube, sin verse doble, y la que sube no parece encoger.
4. En la página Firmware: las dos tarjetas sobresalen un poco y sus etiquetas de estado algo más.
5. Sube y baja el deslizador con el registro abierto (SELECT), con una pregunta en pantalla y durante una descarga. PASS: nada se corta ni se cuelga.
6. Con el deslizador arriba, pulsa HOME, vuelve, y sal con START. PASS: el menú HOME y la app se ven bien.
7. En una Old 2DS o una New 2DS XL no cambia nada.
