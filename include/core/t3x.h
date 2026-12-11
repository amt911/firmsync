/* Validator for citro2d .t3x sprite sheets (tex3ds output: header, sub-image table, LZ11 texture).
 * libctru's LZ11 decompressor does not check that a back-reference stays inside the bytes already written,
 * so a downloaded sheet's stream is proven well-formed here, by a full walk, before citro2d sees it. */
#ifndef FIRMSYNC_CORE_T3X_H
#define FIRMSYNC_CORE_T3X_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/i18n.h"

typedef struct {
    int nsub, width, height;
    size_t tex_bytes; /* decompressed texture: width * height * 4 */
    size_t trailing;  /* bytes after the LZ11 stream */
} fs_t3x_info;

/* Checks `len` bytes at `b`. On failure returns false and, when `err` is not NULL, writes the reason in `lang` into err[errlen]. `out` may be NULL. */
bool fs_t3x_check(fs_lang lang, const uint8_t *b, size_t len, fs_t3x_info *out, char *err, size_t errlen);

#endif
