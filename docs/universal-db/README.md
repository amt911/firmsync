# Entrada de FirmSync en Universal-DB (preparada, NO enviada)

`firmsync.json` es el borrador de la entrada de FirmSync para [Universal-DB](https://db.universal-team.net) (base de datos de
Universal-Updater). **Nadie ha abierto nada en su repositorio**: enviarla es decisión tuya.

## Antes de enviar (requisitos, en este orden)

1. **OBLIGATORIO — prueba en una 3DS real.** Las reglas de Universal-DB exigen pruebas en hardware original; un emulador como Azahar no basta.
   Hasta que pruebes FirmSync en tu consola (ver [`docs/TESTING.md`](../TESTING.md)), no la envíes.
2. **El texto del PR o de la issue lo escribes tú.** Su política prohíbe usar un LLM para redactar las descripciones de PRs e
   issues. También prohíbe usar un LLM para generar código u otros recursos *de la propia Universal-DB*: este `firmsync.json` lo
   redactó un asistente, así que **reescríbelo tú a mano** (son 7 líneas) y no copies el archivo tal cual.
3. **Declara el uso de LLM como `"yes"`** (`llm_generation`). FirmSync tiene commits atribuidos a Claude, así que `"minor"` no
   es válido: esa categoría exige que no haya commits atribuidos a un LLM. Declarar mal el uso puede hacer que quiten la app.
4. Comprueba que hay una release publicada con `FirmSync.3dsx` y `FirmSync.cia` (Universal-DB lee las descargas de GitHub Releases).

## Qué lleva la entrada

| Campo | Valor | De dónde sale |
| --- | --- | --- |
| `github` | `amt911/firmsync` | el repositorio; el resto (título, autor, descripción, licencia, versión, descargas) lo rellena su script desde la API de GitHub |
| `systems` | `["3DS"]` | solo 3DS |
| `categories` | `["utility"]` | herramienta |
| `unique_ids` | `[1006871]` | `APP_UNIQUE_ID` 0xF5D17 del `Makefile` (el ID único del CIA) |
| `llm_generation` | `"yes"` | regla de LLM de arriba |
| `icon` | `resources/icon.png` (48x48) | URL raw de GitHub |
| `image` | `resources/banner.png` (256x128) | URL raw de GitHub |

Las URL `raw.githubusercontent.com/.../main/resources/...` apuntan a `main` del repositorio, así que solo funcionan cuando esos
archivos estén en `main`.

## Cómo enviarla (dos caminos)

- **Issue** de petición de app en `Universal-Team/db`, con la plantilla que ofrecen; es lo más corto.
- **Pull request** que añade `source/apps/firmsync.json` (el nombre del archivo es el del título, en minúsculas) con el JSON, tras
  hacer un fork del repositorio. Sigue su `CONTRIBUTING.md`.

Fuentes: `CONTRIBUTING.md` y `README.md` de `Universal-Team/db`; las citas exactas están en `docs/FACTS.md` § Universal-DB entry.

El campo `llm_generation` y sus valores (`no`, `minor`, `yes`) están comprobados en entradas actuales de `Universal-Team/db`
(`source/apps/universal-updater.json:14`, `3dbbs.json:9`); ver `docs/FACTS.md`.
