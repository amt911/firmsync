/* Which files of a downloaded release archive FirmSync keeps, and whether the archive is safe to
 * unpack at all (AGENTS.md § Console safety: zip slip refused, never "sanitized"). */
#ifndef FIRMSYNC_CORE_RELEASE_PLAN_H
#define FIRMSYNC_CORE_RELEASE_PLAN_H

#include <stdbool.h>

#include "core/i18n.h"
#include <stddef.h>
#include <stdint.h>

#include "core/paths.h"

#define FS_ARCHIVE_MAX_ENTRIES 512
#define FS_ARCHIVE_MAX_TOTAL (32u * 1024u * 1024u) /* bytes unpacked, all files */
#define FS_ARCHIVE_MAX_FILE (16u * 1024u * 1024u)  /* bytes, one file */
#define FS_PLAN_MAX 128

typedef enum { FS_COMPONENT_LUMA, FS_COMPONENT_GM9 } fs_component;

/* What validates a kept file before it is written (src/core/content.c, firm.c). */
typedef enum { FS_KIND_FIRM, FS_KIND_3DSX, FS_KIND_PEM, FS_KIND_SHA, FS_KIND_FILE } fs_content_kind;

typedef struct {
    const char *name; /* as stored in the archive; directories end in '/' */
    uint32_t size;
    bool is_dir;
} fs_archive_entry;

typedef struct {
    size_t index;            /* into the entry list */
    char path[FS_PATH_MAX];  /* relative destination, same as the entry name */
    fs_content_kind kind;
} fs_plan_item;

typedef struct {
    size_t n;
    fs_plan_item items[FS_PLAN_MAX];
} fs_release_plan;

typedef struct {
    bool want_boot3dsx;   /* Luma: also boot.3dsx */
    bool want_cacert;     /* Luma: also config/ssl/cacert.pem */
    bool want_gm9_folder; /* GodMode9: also everything under gm9/ */
} fs_plan_options;

typedef enum {
    FS_PLAN_OK = 0,
    FS_PLAN_UNSAFE_ENTRY, /* an entry path that is absolute, has '..', '\\', ':' ... */
    FS_PLAN_DUPLICATE,    /* two entries with the same name (case-insensitive, as on FAT) */
    FS_PLAN_TOO_MANY,     /* more entries, or more kept files, than the limits */
    FS_PLAN_TOO_BIG,      /* one file or the total over the limits */
    FS_PLAN_MISSING,      /* a required file is not in the archive */
} fs_plan_result;

/* Checks EVERY entry (even the ones not kept) and lists the files to keep. On failure `detail`
 * names the offending entry or missing file. */
fs_plan_result fs_release_plan_build(fs_component c, const fs_archive_entry *entries, size_t n,
                                     const fs_plan_options *opt, fs_release_plan *out, char *detail,
                                     size_t detail_len);

const char *fs_plan_result_message(fs_plan_result r, fs_lang lang);

#endif
