# FirmSync

Aplicación homebrew para Nintendo 3DS que mantiene al día el CFW de la consola:

- **Luma3DS**: actualiza el `boot.firm` de la SD y lo **sincroniza con CTRNAND**, para que la consola
  arranque también sin SD.
- **GodMode9**: actualiza el payload `.firm` **y la carpeta `gm9/`**, sin tocar nunca los scripts ni
  los archivos que hayas modificado.

> ⚠️ **En desarrollo. Todavía no hace nada útil: no la uses en tu consola.** Escribir en la NAND es
> delicado; la seguridad va por delante de las funciones. El estado de cada hito está en
> [`docs/ROADMAP.md`](docs/ROADMAP.md).

## Licencia

GPLv3 — ver [`LICENSE`](LICENSE).
