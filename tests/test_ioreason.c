#include <stdio.h>
#include <string.h>

#include "check.h"
#include "core/ioreason.h"

static const char *text(fs_io_why why, int err, fs_lang lang)
{
    static char buf[64];
    fs_io_fail f = {why, err};
    fs_io_fail_text(&f, lang, buf, sizeof(buf));
    return buf;
}

int main(void)
{
    /* a code only for a real system call */
    CHECK_EQ_STR(text(FS_IO_SYSCALL, 13, FS_LANG_EN), "errno 13");
    CHECK_EQ_STR(text(FS_IO_SYSCALL, 28, FS_LANG_ES), "errno 28");
    CHECK_EQ_STR(text(FS_IO_SYSCALL, 0, FS_LANG_EN), "unknown error");
    CHECK_EQ_STR(text(FS_IO_SYSCALL, 0, FS_LANG_ES), "error desconocido");
    /* every other reason prints no number, even when err holds a stale value */
    CHECK_EQ_STR(text(FS_IO_TOO_BIG, 13, FS_LANG_EN), "larger than allowed");
    CHECK_EQ_STR(text(FS_IO_TOO_BIG, 13, FS_LANG_ES), "más grande de lo permitido");
    CHECK_EQ_STR(text(FS_IO_SHORT_READ, 13, FS_LANG_EN), "short read");
    CHECK_EQ_STR(text(FS_IO_SHORT_READ, 13, FS_LANG_ES), "lectura incompleta");
    CHECK_EQ_STR(text(FS_IO_NO_MEMORY, 13, FS_LANG_EN), "out of memory");
    CHECK_EQ_STR(text(FS_IO_NO_MEMORY, 13, FS_LANG_ES), "sin memoria");
    CHECK_EQ_STR(text(FS_IO_BAD_PATH, 13, FS_LANG_EN), "path not allowed");
    CHECK_EQ_STR(text(FS_IO_BAD_PATH, 13, FS_LANG_ES), "ruta no permitida");
    for (int w = FS_IO_BAD_PATH; w <= FS_IO_NO_MEMORY; w++) {
        if (w != FS_IO_SYSCALL) {
            CHECK(strstr(text((fs_io_why)w, 77, FS_LANG_EN), "77") == NULL);
        }
    }
    CHECK_EQ_STR(text(FS_IO_OK, 0, FS_LANG_EN), "");
    /* a tiny buffer is cut, never overrun, and stays terminated */
    char small[5];
    fs_io_fail f = {FS_IO_NO_MEMORY, 0};
    fs_io_fail_text(&f, FS_LANG_EN, small, sizeof(small));
    CHECK_EQ_STR(small, "out ");
    fs_io_fail_text(&f, FS_LANG_EN, small, 0); /* no write at all */
    return CHECK_DONE();
}
