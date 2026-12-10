/* Universal-DB icons, pure part: the info file's sheet list, FirmSync's own sheets.json record, the "is the record
 * current" decision, the global icon index -> (sheet, sub-image) lookup and "#rrggbb" colours. */
#ifndef FIRMSYNC_CORE_UDB_ICONS_H
#define FIRMSYNC_CORE_UDB_ICONS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/i18n.h"

#define FS_UDB_SHEETS_MAX 4
#define FS_UDB_SHEET_BYTES_MAX (4u * 1024u * 1024u)
/* A buffer that always fits a maximal sheets.json: 4 sheets, 48-character names, size 4 MiB, revision 2147483647
 * (638 characters) plus the NUL, with margin. */
#define FS_UDB_SHEETS_JSON_MAX 704

typedef struct {
    char name[49];
} fs_udb_sheet_name;

typedef struct {
    long revision;
    int n;
    fs_udb_sheet_name sheets[FS_UDB_SHEETS_MAX];
} fs_udb_info;

typedef struct {
    long revision;
    int n;
    struct {
        char name[49];
        uint8_t sha256[32];
        uint32_t size;
    } sheets[FS_UDB_SHEETS_MAX];
} fs_udb_sheets_rec;

/* Universal-DB's universal-db-info.json (not our file: only `revision` and `sheetURL` are read, other keys are
 * ignored). Every URL must start with https://db.universal-team.net/unistore/ and end in a safe name ending .t3x.
 * 1..FS_UDB_SHEETS_MAX sheets. On failure `err` (may be NULL) gets the reason in `lang` (EN or ES). */
bool fs_udb_info_parse(fs_lang lang, const char *json, size_t len, fs_udb_info *out, char *err, size_t errlen);

/* FirmSync's own sheets.json: strict, unknown or repeated keys are refused. */
bool fs_udb_sheets_read(fs_lang lang, const char *json, size_t len, fs_udb_sheets_rec *out, char *err, size_t errlen);

/* Writes the record as JSON (NUL-terminated) into buf[n]; returns the byte count without the NUL, or -1 when it
 * does not fit or when the record breaks the rules (n out of range, a name that fails the name rule, size over 4 MiB). */
int fs_udb_sheets_write(const fs_udb_sheets_rec *r, char *buf, size_t n);

/* The record matches the latest info: same revision and the same sheet names in the same order. */
bool fs_udb_sheets_current(const fs_udb_sheets_rec *have, const fs_udb_info *latest);

/* Global icon index -> sheet and sub-image, using each sheet's own sub-image count. False for no icon. */
bool fs_udb_icon_locate(int index, const int *counts, int nsheets, int *sheet, int *sub);

/* "#rrggbb" only. */
bool fs_udb_parse_color(const char *s, uint32_t *rgb);

#endif
