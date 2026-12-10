# Error-string audit (milestone 8)

Tool: `tools/audit-strings.py` (`make audit-strings` is the gate: EN and ES take the same printf arguments, Spanish `¿` and `¡` are
closed). It lists all 749 `FS_TR` pairs in `src/` and `src/core/`; `tools/audit-strings.py` alone prints the 279 error-like ones
with flags (`LONG` over 64 characters with each `%s` counted as 12, `NOWHAT` names no file and carries no code). The UI labels in
`core/ui_text.c` hold no errors and were skipped.

Review rules: say what happened, which file or thing, what to do, and the code where one exists. A string with no flag and
a context that names the file (the confirmation screens, the `Luma3DS:`, `CTRNAND`, `<app>:` prefixes, the wrapped CTRNAND
texts in `ctrnand_text.c`) was kept. Messages over 64 characters now go to the log screen wrapped (`show_long_error`,
`src/main.c`), so `LONG` is not a failure for them. Log-only lines keep their form (path, hashes or code).

## Changed strings (before -> after)

| Where | Before (EN) | After (EN) |
| --- | --- | --- |
| `fsutil.c` make folders | Could not create the destination folder. | Could not create the folder for %s (errno %d). Is the SD card full or locked? |
| `fsutil.c` write tmp | Error writing %s. | Could not write %s (errno %d). Is the SD card full or locked? |
| `fsutil.c` read back | Could not read %s back. | Could not read %s back (errno %d). The SD card may be faulty. |
| `fsutil.c` put in place | Could not put %s in place. | Could not put %s in place (errno %d); the old file is kept. |
| `fsutil.c` keep backup | Could not keep the backup %s. | Could not keep the backup %s (errno %d); nothing was replaced. |
| `fsutil.c` open CTRNAND | Could not open CTRNAND (0x%08lX). | Could not open CTRNAND (0x%08lX); nothing was written. |
| `fsutil.c` CTRNAND as SD path | CTRNAND is not written yet (milestone 6). | A CTRNAND path cannot be written as an SD file. |
| `net.c` connection | Could not set up the connection. | Could not set up the connection (out of memory). Close other apps and try again. |
| `net.c` SD write | Could not write the download to the SD card. | Could not write the download to the SD card (curl %d). Is it full or locked? |
| `zip_reader.c` | Could not unpack entry %zu. | Could not unpack entry %zu (libarchive %d: %s). The download may be corrupt: try again. |
| `app.c` config read | Could not read %s. | Could not read %s (missing, too big or the SD card is unreadable). |
| `app.c` apps.ini read | Could not read %s. | Could not read %s (too big or the SD card is unreadable). |
| `app.c` marker delete | could not remove the old ready marker. | could not delete the old ready marker in sdmc:/3ds/firmsync/tmp/. Is the SD card locked? |
| `app.c` marker add | could not record a file in the ready marker. | ... (out of memory). Close other apps and try again. |
| `app.c` state.json | could not build state.json (out of memory). | ... Close other apps and try again. |
| `app.c`, `self.c` CIA | could not finish writing the CIA to the SD card. | ... Is it full or locked? |
| `app.c` network (x2) | The network is not available. | The network is not available. Turn Wi-Fi on and try again. |
| `github.c` bad JSON (x4 sites) | ... sent a response that cannot be understood. | ... Try again later. |
| `paths.c` bad character | The path has a forbidden character (...) or a name ending in a dot or space. | Forbidden character in the path (...) or a name ending in a dot or space. (shorter) |

The Spanish side was changed in step (`No se pudo crear la carpeta de %s (errno %d). ¿La SD está llena o bloqueada?`, `Activa el
Wi-Fi e inténtalo de nuevo.`, `Inténtalo más tarde.`, `La descarga puede estar dañada: inténtalo de nuevo.` and the like).
Other changes in this milestone: refusals before the first write log `NOT WRITTEN <path>: <reason>` / `NO ESCRITO ...`; a failed
rename logs `ERROR rename A -> B: errno N`.

## Reviewed and kept

- `core/cia.c` refusals (`Refused: ...`): say what the file is and why; the file is named by the confirmation they appear in.
- `core/ctrnand*.c`, `core/luma_install.c`: the confirmation and result texts name the file and the next step (reviewed in milestone 6
  and 5); every failing NAND call carries its `0x%08lX` in `fsutil.c` and in the log.
- `core/firm.c`, `core/release_plan.c`, `core/state.c`, `core/marker.c`, `core/selfupdate.c`: a reason shown after a prefix that
  names the file or the release.
- `src/main.c` `error` / `not found` and `core/ui_view.c` `Error`: card labels and chips, not messages.

## Not done

- No line was judged by a native Spanish reviewer; the audit checks agreement and accents by reading and by the tool's
  punctuation check only.
