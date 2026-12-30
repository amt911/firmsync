# FirmSync

Aplicación homebrew para Nintendo 3DS que mantiene al día el CFW de la consola desde la propia consola.

> **Aviso:** FirmSync escribe en la tarjeta SD y, si tú lo pides, en la **NAND** de la consola. Todavía no se ha probado en una
> consola real: haz una copia de la NAND (ver [Seguridad](#seguridad-antes-de-escribir-nada)) y empieza siempre con
> `dry_run = true`. Software con licencia GPLv3, **sin ninguna garantía**.

## Qué hace y qué no

Hace:

- Comprueba la última versión de **Luma3DS** y de **GodMode9** (GitHub) y te la enseña; **nunca descarga nada ni escribe en la NAND
  ni en archivos instalados sin que tú pulses y confirmes**. Al arrancar solo crea `config.ini` y `log.txt` en `sdmc:/3ds/firmsync/`.
- Instala **Luma3DS** en la SD (`boot.firm`, `boot.3dsx`, `config/ssl/cacert.pem`) y lo **sincroniza con CTRNAND**
  (`nand:/boot.firm`), para que la consola arranque también sin SD.
- Actualiza **GodMode9**: su payload `.firm` y la carpeta `gm9/`, sin tocar tus scripts ni los archivos que hayas cambiado.
- Instala y actualiza otras apps homebrew (`.3dsx` o `.cia`) de una lista tuya (`apps.ini`), con un buscador de **Universal-DB**.
- Se actualiza a sí misma.
- Verifica todo: TLS con certificados propios, SHA-256 cuando el sitio lo da, estructura del FIRM, y relee cada archivo escrito
  comparando su hash. Cada archivo que se reemplaza deja una copia `.bak`.

No hace:

- No instala Luma3DS ni un CFW desde cero (necesitas ya un 3DS con Luma que arranque), ni toca la NAND de otro modo que no sea el
  `boot.firm` de Luma y el payload de GodMode9 de `/rw/luma/payloads/`.
- No envía ninguna petición hasta que pulsas un botón; entonces consulta las APIs de las releases y descarga los archivos de la release. No envía datos personales.
- No hace copias de la NAND (eso lo hace GodMode9, ver Seguridad).
- Cualquier escritura fuera de las rutas permitidas se rechaza, diga lo que diga la configuración.

## Instalar

Descarga de la [página de releases](../../releases) uno de estos archivos (ambos tienen su SHA-256 en la release):

- **`FirmSync.3dsx`**: cópialo a `sdmc:/3ds/` (o a `sdmc:/3ds/firmsync/`) y ábrelo desde el Homebrew Launcher.
- **`FirmSync.cia`**: instálalo con FBI u otro instalador; sale en el menú HOME.

## Primer arranque

1. Abre FirmSync. Crea `sdmc:/3ds/firmsync/config.ini` con los valores por defecto (en inglés) y `log.txt`.
2. Pulsa **R** (o toca `EN | ES`) para cambiar el idioma; se guarda en `config.ini`.
3. Pon **`dry_run = true`** en `config.ini` para la primera prueba: se hace todo menos el último paso de escritura.
4. Pulsa **A** para comprobar versiones. Nada se escribe todavía.
5. Con **X** instalas la versión nueva de Luma3DS; con **Y** sincronizas la SD con CTRNAND. Cada acción pregunta antes.

## Los botones

| Botón | Qué hace |
| --- | --- |
| **A** | Comprueba Luma3DS, GodMode9 y tus apps (y la versión de FirmSync). |
| **X** | Descarga e instala la versión comprobada en la SD (Luma3DS) o la app marcada. |
| **Y** | Sincroniza la SD con CTRNAND (Luma y payload de GodMode9). En la página Apps, busca en Universal-DB si lo has activado. |
| **L** | En Apps, instala todo lo que falte de `apps.ini`. |
| **R** | Cambia el idioma EN / ES. |
| **SELECT** | Ver el registro (`log.txt`). |
| **B** | Atrás o cancelar. En Apps, quita la app marcada de la lista (sigue instalada). |

Todos los botones también se tocan con el lápiz.

## Sonidos del menú

Suenan al moverte, aceptar, volver atrás y cuando algo termina en error. Se apagan y encienden con el botón de la nota (♪) de la barra
de abajo: verde, encendidos; gris, apagados. La elección se guarda en `config.ini` (`sound`).

La consola solo puede reproducirlos si existe `sdmc:/3ds/dspfirm.cdc`, que muchas apps homebrew también usan. Si no lo tienes, créalo
una vez: abre el menú de Rosalina (L + abajo + SELECT), entra en *Miscellaneous options* y elige *Dump DSP firmware*. Sin ese archivo
FirmSync funciona igual, en silencio, y lo dice en `log.txt`.

Una versión de FirmSync anterior a los sonidos no reconoce la clave `sound` y rechaza el `config.ini`: si vuelves a una, borra esa línea.

## `config.ini`

Está en `sdmc:/3ds/firmsync/config.ini`. Lo que falte toma el valor por defecto. Una línea mal escrita no se ignora: la app dice
el archivo, la línea y qué corregir, y no hace nada hasta que lo arregles. Las rutas se validan al cargar y otra vez antes de cada
escritura.

```ini
[general]
language = en                 ; en | es
include_prereleases = false   ; true: acepta versiones preliminares de GitHub
min_battery_percent = 20      ; 0-100: por debajo, no escribe en la NAND (salvo que cargues)
dry_run = false               ; true: ensayo, ver más abajo
sound = true                  ; sonidos del menú (necesitan sdmc:/3ds/dspfirm.cdc)

[luma]
enabled = true
sd_path = sdmc:/boot.firm                   ; debe acabar en .firm
ctrnand_sync = true                         ; sincronizar con CTRNAND
ctrnand_path = /boot.firm                   ; solo puede ser /boot.firm
update_boot3dsx = true
boot3dsx_path = sdmc:/boot.3dsx
update_cacert = true
cacert_path = sdmc:/config/ssl/cacert.pem

[godmode9]
enabled = true
sd_payload_path = sdmc:/luma/payloads/GodMode9.firm   ; debe acabar en .firm
update_gm9_folder = true
gm9_folder_path = sdmc:/gm9
ctrnand_payload_sync = true
ctrnand_payload_path = /rw/luma/payloads/GodMode9.firm  ; un .firm dentro de /rw/luma/

[apps]
universal_db_browser = false  ; true: activa el buscador de Universal-DB
```

Notas:

- Puedes **renombrar** los payloads (por ejemplo `start_GodMode9.firm` o `x_GodMode9.firm`)
  y mover `sd_path` o `gm9_folder_path`. FirmSync escribe exactamente donde dice el archivo, y en ningún otro sitio.
- Se rechaza una ruta con `..`, una ruta de la NAND en una clave de la SD (y al revés), dos claves que apunten al mismo archivo, o un
  destino fuera de la lista permitida (`/boot.firm` y `.firm` dentro de `/rw/luma/`).
- En la NAND, FirmSync **nunca** escribe fuera de esa lista, aunque `config.ini` diga otra cosa.

## Consultas a GitHub y token (opcional)

FirmSync pregunta a GitHub qué versiones hay. Sin cuenta, GitHub deja hacer **60 consultas por hora** a toda tu red, contando todas tus
consolas. Con un token de una cuenta gratuita son **5.000 por hora**. Abajo, en la pantalla táctil, ves las que te quedan.

| Qué haces | Consultas |
|---|---|
| Abrir FirmSync (busca su propia actualización) | 1 |
| Comprobar con **A** | 1 por Luma3DS, 1 por GodMode9 y 1 por cada app de GitHub de `apps.ini` |
| Añadir una app de GitHub desde el buscador, o elegir entre varios archivos | 1 |
| Descargar e instalar | 0 |

Si llegas al límite no se rompe nada: FirmSync dice a qué hora se renueva.

### Crear el token

1. Entra en GitHub con tu cuenta y abre <https://github.com/settings/personal-access-tokens/new> (o *Settings → Developer settings →
   Personal access tokens → Fine-grained tokens → Generate new token*).
2. **Token name**: el que quieras, por ejemplo `FirmSync`. **Expiration**: como mucho un año.
3. **Repository access**: deja **Public repositories**. **No añadas ningún permiso**: FirmSync solo lee lo público.
4. Pulsa **Generate token** y copia el texto (empieza por `github_pat_`). GitHub solo lo enseña esa vez.

### Ponerlo en la consola

1. En el PC, crea un archivo de texto llamado `github-token.txt` que contenga **solo el token**, en una línea, sin comillas ni nada más.
   En Windows, comprueba que no se llame `github-token.txt.txt`.
2. Cópialo a la SD, en `sdmc:/3ds/firmsync/github-token.txt`.
3. Abre FirmSync (si estaba abierto, ciérralo antes) y pulsa **A**: abajo deben quedar cerca de 5.000 consultas.

Puedes usar el mismo archivo en todas tus consolas; comparten las 5.000. Para dejar de usarlo, borra el archivo.

### Si no funciona

| `log.txt` dice | Qué hacer |
|---|---|
| `GitHub: se usa el token de …` | Se ha leído bien |
| `… no contiene un token` | Hay algo más en el archivo, o está cortado: deja solo el token |
| `GitHub no acepta el token …` | Está caducado, revocado o mal copiado: crea otro |
| Nada sobre el token | El archivo no está en esa carpeta o tiene otro nombre |

Con un token que no sirve, FirmSync avisa y sigue sin él, con las 60 de siempre.

**Seguridad:** el archivo queda **sin cifrar** en la SD y quien tenga la tarjeta puede leerlo. Por eso no debe llevar permisos. Si pierdes la
SD, bórralo en <https://github.com/settings/personal-access-tokens>. No lo compartas ni lo subas a ningún sitio. FirmSync lo envía solo
a `api.github.com`, y nunca lo modifica ni lo escribe en `log.txt`.

## `apps.ini`: tus otras apps

Copia [`docs/apps.ini`](docs/apps.ini) a `sdmc:/3ds/firmsync/apps.ini` y deja las apps que quieras. Una sección `[Nombre]` por
app, con `repo` (obligatorio) de dónde salen las versiones: `propietario/nombre` o `https://github.com/propietario/nombre`,
`https://codeberg.org/...`, `https://gitlab.com/...` o `https://db.universal-team.net/3ds/<nombre>`. Opcionales: `asset`, `path`,
`format = 3dsx | cia | zip | both`, `cia_asset`, `zip_asset`, `payload`, `enabled`. Otra dirección, `http://` o una con `?` se rechaza.

- En la página **Apps** (cruceta izquierda/derecha o tocar la pestaña): **A** comprueba, **X** instala o actualiza la app marcada
  (antes pregunta con el archivo, la ruta y el SHA-256).
- Un **CIA** se valida antes de dárselo al instalador del sistema: máximo 64 MiB, solo aplicaciones normales, contenido
  comprobado contra su TMD. Si esa versión ya está instalada, pregunta otra vez antes de quitarla y reinstalar.
- **Extras** (opcional): lo que pongas en `sdmc:/3ds/firmsync/extras/<nombre de la app>/` se copia con la app reflejando la raíz
  de la SD (`extras/Anemone3DS/3ds/Anemone3DS/config.json` va a `sdmc:/3ds/Anemone3DS/config.json`). Al instalar se escribe todo y
  lo que reemplaza deja `.bak`; al actualizar solo se escribe lo que falta y si ya existe uno distinto queda al lado como
  `<archivo>.new`. Bajo `gm9/` nunca se reemplaza nada. Nunca se escribe en `boot.firm`, `boot.3dsx`, `luma/config.ini`,
  `luma/payloads/` ni en `3ds/firmsync/`. Límites por app: 64 archivos, 4 MiB cada uno, 16 MiB en total.

- **Ajustes guardados** (`keep = ruta, ruta/` en la sección de la app, rutas desde la raíz de la SD; una `/` final es una carpeta):
  FirmSync guarda esos archivos en `extras/<app>/` y los vuelve a poner, en los dos sentidos, tras cada comprobación y justo después
  de instalar o actualizar la app (solo apps instaladas, sin red). Si solo cambió un lado, gana el nuevo; si cambiaron los dos, o
  no hay registro, pregunta una vez por app: **A** usar los guardados, **X** quedarse con los de esta consola, **B** luego (no
  escribe nada). Lo que se sustituye queda como `.bak`; borrar un archivo no se sincroniza. Copia `extras/` y `apps.ini` a otra
  consola para llevar tus ajustes. Pasos de prueba en [`docs/TESTING.md`](docs/TESTING.md).

- **Apps en un `.zip`** (`format = zip`, `zip_asset`, por defecto `*.zip`; también vale un `.7z`): para versiones que traen un CIA y archivos para la SD
  en un mismo zip, como Nimbus (`cias/nimbus.cia` y `3ds/nimbus/update/...`). El zip se baja a memoria (máximo 16 MiB), se
  comprueba su tamaño y su SHA-256 cuando el sitio lo da, y se miran **todos** los nombres antes de sacar un byte: una ruta con
  `..`, absoluta, con `\` o `:`, dos entradas con el mismo nombre o un archivo que también es carpeta se rechazan enteros. Solo
  se admite **un** `.cia` por zip (más de uno: se rechaza, no se elige). El CIA se saca a `tmp/`, se valida como cualquier otro
  y pasa por el instalador del sistema; el resto de archivos van a la raíz de la SD con las mismas reglas que los extras
  (480 archivos, 8 MiB cada uno, 32 MiB en total; nunca `boot.firm`, `luma/config.ini`, `3ds/firmsync/`...). Un archivo que
  FirmSync escribió y no has tocado se reemplaza dejando `.bak`; uno que cambiaste tú, o que ya estaba antes, se queda y el nuevo
  va a `<archivo>.new`. En `gm9/` nunca se reemplaza. `state.json` guarda el hash de cada archivo escrito (hasta 1024 entre todas
  las apps). `format = zip` no admite `asset`, `path` ni `cia_asset`, y `zip_asset` no vale con otro formato.
- **Solo el CIA de un zip** (`only_cia = true`, solo con `format = zip`): no copia a la SD los demás archivos. Es para mGBA, que mete todo en una
  carpeta con el nombre de la versión: sin esto, cada versión dejaría otra carpeta en la SD. No vale junto con `payload`. Si la app ya se instaló con sus
  archivos, esos se quedan en la SD y FirmSync deja de anotarlos. Las versiones anteriores a v0.12.0 no conocen esta clave y rechazan el `apps.ini` entero.
- **Programas que arranca Luma** (`payload = <archivo>.firm`, solo con `format = zip`): para open_agb_firm (juegos de GBA), cuya
  versión es un `.7z` con el `.firm` y su base de juegos. El `.firm` va a `sdmc:/luma/payloads/`, **solo en la SD, nunca en la
  CTRNAND**, y solo si es un FIRM válido; si ya había otro distinto con ese nombre, queda como `.bak`. No se copian los textos sueltos del
  archivo (licencias, léeme). Para usarlo, mantén **START** al arrancar la consola: con más de un payload (GodMode9 y este) Luma
  enseña un menú; con uno solo, lo arranca directamente. GitHub no da el SHA-256 de esta versión: la pregunta avisa de que solo se comprueba el tamaño.
- **Varios archivos que coinciden** (por ejemplo `ftpd.cia` y `ftpd-classic.cia`): FirmSync **no elige**. La app queda con
  `Choose a file first…` y **X** abre una lista en la pantalla de abajo (tocar o **A** marca, **START** u **OK** guarda, **B**
  cancela). El primer archivo marcado queda como `asset`, `cia_asset` o `zip_asset` de la sección; cada otro se añade como
  sección propia (`[ftpd-classic]`) y `apps.ini` se guarda con la escritura segura. Con **L** (instalar lo que falta) esas apps
  se saltan y queda una línea en el registro. Dos secciones del mismo repo (si una instala un CIA o un zip) tienen que nombrar
  cada una su archivo exacto, sin `*`; y si un CIA tiene el ID de título de otra sección, no se instala (reemplazaría esa app).

### Buscador de Universal-DB

Apagado por defecto: toca el interruptor `Universal-DB: off` de la página Apps (o `universal_db_browser = true`). Con él encendido,
**Y** abre el teclado: escribe parte del nombre, del autor o del identificador y sale la lista (solo apps de 3DS con `.3dsx` o
`.cia`). **A** abre la ficha; **Yes (A)** añade la app a `apps.ini` y sigue con la pregunta de instalación. Quitar una app de la
lista no la desinstala. La lista (unos 2,3 MB) se baja al buscar y se libera al salir.

## Los tres flujos de escritura

### Luma3DS en la SD (X)

Descarga la release de Luma3DS, valida cada archivo (FIRM completo, 3DSX, PEM) y pregunta una vez (dos si es más antigua que la
actual, la misma versión con otro archivo, o una etiqueta que no se entiende). Escribe `boot.3dsx`, `config/ssl/cacert.pem` y,
**el último**, `boot.firm`, cada uno con su `.bak`. Un `boot.firm` de la SD que no sea Luma se rechaza salvo que lo fuerces. Los
archivos idénticos se omiten.

### GodMode9 en la SD (L)

El botón **L** descarga la release de GodMode9, comprueba el FIRM y su `.sha`, y pregunta una vez (con la lista de lo que hará).
Escribe **primero** los archivos de `gm9/` y, **el último**, el payload (`GodMode9.firm` en `sd_payload_path`, con su `.bak`). Va
todo a la SD; **GodMode9 no se escribe nunca en la NAND**, salvo la copia del payload a `/rw/luma/payloads/` del paso de CTRNAND
(siguiente apartado), que es otra acción tuya con su propia confirmación.

La carpeta `gm9/` (`gm9_folder_path`) sigue esta política, archivo por archivo, y **nunca borra nada**:

| Situación del archivo en la SD | Qué hace FirmSync |
| --- | --- |
| No existe | Lo copia. |
| Existe y es idéntico al nuevo | Lo omite. |
| Existe y no lo has tocado desde la última instalación de FirmSync | Lo sobrescribe con el nuevo (queda su `.bak`). |
| Existe y lo has modificado (o FirmSync no tiene registro previo) | Lo deja como está y escribe la versión nueva al lado como `<archivo>.new`; sale en la lista de conflictos. |
| Está en la SD pero ya no en la release | Lo deja. |

No instala `GodMode9_dev.firm` ni `ntrboot/`. Para saber qué has tocado, FirmSync guarda los hashes de lo que instaló en
`sdmc:/3ds/firmsync/state.json`: si borras ese archivo, todo lo que difiera se trata como conflicto (nada se pisa). Con
`dry_run = true` escribe un `.tmp`, lo verifica y lo borra; no coloca nada (ver `dry_run`).

### Sincronizar con CTRNAND (Y) — escribe en la NAND

Cada comprobación **compara en solo lectura** `/boot.firm` y el payload de GodMode9 de CTRNAND con los de la SD; la tarjeta dice
si son iguales. **Y** copia lo que difiera, con una confirmación por archivo (dos si hay que forzar). Para cada archivo: escribe
`<archivo>.tmp`, lo relee y compara el hash, rota `.bak` y lo coloca; si algo falla, restaura el anterior. Necesita una copia de la
NAND hecha con GodMode9 y una SD con un Luma que arranque.

## `dry_run`: el ensayo

Con `dry_run = true` FirmSync hace todo menos el último paso: descarga, valida y escribe y verifica el `.tmp`, pero **no
renombra** ni reemplaza nada, y lo borra. Puede dejar carpetas vacías (por ejemplo `config/ssl/`), nunca un archivo. En CTRNAND el
ensayo escribe un único archivo temporal de prueba y lo borra. `log.txt` dice qué se habría hecho (`dry-run ...`). Las ediciones de
`config.ini` y `apps.ini` que haces tú desde la app se guardan siempre.

## Seguridad antes de escribir nada

1. **Copia de la NAND con GodMode9** (`Scripts` o *NAND backup*) a un lugar seguro, y **verifica** que se creó.
2. Ten **una SD con un Luma3DS que arranque** (copia de `boot.firm` aparte): si la NAND se estropea, la SD es tu salida.
3. **Batería** por encima de `min_battery_percent` o cargador conectado.
4. **No mantengas pulsado POWER ni apagues la consola mientras escribe.** FirmSync bloquea HOME y el reposo durante la escritura,
   pero no puede evitar que apagues a mano.
5. Empieza con `dry_run = true` y mira `log.txt`.

## Recuperar con `.bak`

Cada archivo reemplazado deja al lado su copia anterior: `boot.firm.bak` (y `boot.firm.bak.old` si ya había un `.bak`).

- **SD:** copia el `.bak` sobre el archivo original con GodMode9 o desde el PC (`boot.firm.bak` → `boot.firm`).
- **CTRNAND (`1:/`):** arranca con la SD (Luma) y abre GodMode9 (como lo tengas configurado en Luma): ve a `1:/`, copia `boot.firm.bak` o
  `rw/luma/payloads/GodMode9.firm.bak` sobre el archivo y confirma. Si quedó un `.tmp`, bórralo.
- Si la consola no arranca ni con SD, restaura la copia de la NAND con GodMode9.

## Registro (`log.txt`)

`sdmc:/3ds/firmsync/log.txt`: una línea con hora por cada escritura, omisión, conflicto, rechazo y error, con la ruta, los hashes
o el código de error. No guarda contraseñas ni datos personales. Al llegar a 256 KiB pasa a `log.old.txt` y empieza otro. Se ve en
la app con **SELECT**. Si algo falla, **guarda este archivo antes de pedir ayuda**.

## Autoactualización

Con la misma pulsación de **A**, FirmSync mira su última versión publicada en `amt911/firmsync`. Si hay una más nueva sale
«FirmSync vX.Y.Z disponible» y un chip **Update FirmSync**; al tocarlo pregunta una vez (versiones, archivo, tamaño, destino y
SHA-256) y sustituye el `.3dsx` desde el que corre (el anterior queda como `FirmSync.3dsx.bak`) o instala su CIA sobre sí mismo.
Después, reinicia FirmSync. Solo versiones **publicadas** (no borrador ni prerelease), con el SHA-256 que da GitHub, y las
compilaciones de desarrollo (`0.0.0-dev`) nunca se actualizan. **Volver atrás:** copia `FirmSync.3dsx.bak` sobre `FirmSync.3dsx`;
con el CIA, reinstala el anterior con FBI.

## Preguntas frecuentes

**¿Por qué dice «No se pudo ...» y un número?** El número (`0x...`, `errno`, `curl`, `libarchive`) es el código del sistema; el
texto dice qué archivo y qué hacer. Está también en `log.txt`.

**Dice que mire la fecha y hora.** La conexión segura falla si el reloj de la consola está mal: ponlo bien en Ajustes.

**¿Funciona sin Wi-Fi?** Se abre y lee tu SD, pero comprobar y descargar necesitan red.

**¿Puedo cambiar de dónde se actualiza FirmSync?** Solo al compilar (`make SELF_REPO=dueño/nombre`); no hay clave en `config.ini`.

**Mi `apps.ini` tiene un error.** La página Apps lo dice (línea y clave); Luma3DS y GodMode9 siguen funcionando.

**Quiero compilar o contribuir.** Mira [`docs/DEVELOPMENT.md`](docs/DEVELOPMENT.md) y [`AGENTS.md`](AGENTS.md). El estado de cada
hito está en [`docs/ROADMAP.md`](docs/ROADMAP.md) y las pruebas en consola en [`docs/TESTING.md`](docs/TESTING.md).

## Licencia

GPLv3 — ver [`LICENSE`](LICENSE).
