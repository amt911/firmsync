#include "core/ioreason.h"

#include <stdio.h>

void fs_io_fail_text(const fs_io_fail *f, fs_lang lang, char *out, size_t outlen)
{
    if (outlen == 0) {
        return;
    }
    switch (f->why) {
    case FS_IO_SYSCALL:
        if (f->err == 0) { /* the library failed without saying why */
            snprintf(out, outlen, "%s", FS_TR(lang, "unknown error", "error desconocido"));
        } else {
            snprintf(out, outlen, "errno %d", f->err);
        }
        break;
    case FS_IO_TOO_BIG:
        snprintf(out, outlen, "%s", FS_TR(lang, "larger than allowed", "más grande de lo permitido"));
        break;
    case FS_IO_SHORT_READ:
        snprintf(out, outlen, "%s", FS_TR(lang, "short read", "lectura incompleta"));
        break;
    case FS_IO_NO_MEMORY:
        snprintf(out, outlen, "%s", FS_TR(lang, "out of memory", "sin memoria"));
        break;
    case FS_IO_BAD_PATH:
        snprintf(out, outlen, "%s", FS_TR(lang, "path not allowed", "ruta no permitida"));
        break;
    case FS_IO_OK:
    default:
        out[0] = '\0';
        break;
    }
}
