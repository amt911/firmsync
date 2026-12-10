/* Why a file helper failed, and how to say it: a code is printed only when a system call really set one. */
#ifndef FIRMSYNC_CORE_IOREASON_H
#define FIRMSYNC_CORE_IOREASON_H

#include <stddef.h>

#include "core/i18n.h"

typedef enum {
    FS_IO_OK = 0,
    FS_IO_BAD_PATH,   /* refused by the path rules or too long: no system call was made */
    FS_IO_SYSCALL,    /* a system call failed: `err` is its errno */
    FS_IO_TOO_BIG,    /* over the size the caller allows: no system call failed */
    FS_IO_SHORT_READ, /* fewer bytes than the size said: no code */
    FS_IO_NO_MEMORY   /* malloc failed: no code */
} fs_io_why;

typedef struct {
    fs_io_why why;
    int err; /* meaningful only for FS_IO_SYSCALL */
} fs_io_fail;

/* A short phrase for "(%s)" in a message: "errno 13", "larger than allowed", "short read", "out of memory", "path not allowed". */
void fs_io_fail_text(const fs_io_fail *f, fs_lang lang, char *out, size_t outlen);

#endif
