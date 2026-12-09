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
- Ninguna versión de FirmSync hasta ahora escribe en la NAND. **Cuando llegue la primera que lo haga
  (hitos 6 y 7), antes de probarla necesitarás una copia de seguridad de la NAND hecha con GodMode9
  y una SD con un Luma que arranque.** Este documento lo recordará en ese punto.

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
