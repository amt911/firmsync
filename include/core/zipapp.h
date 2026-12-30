/* Apps released as a .zip (format = zip, docs/superpowers/specs/2026-12-10-zip-apps-design.md): what a downloaded zip's
 * entry list means. Pure logic: src/zip_reader.c lists the zip, this decides which entry is the CIA and which entries are
 * mirrored onto the SD, and refuses anything unsafe before a byte is extracted. */
#ifndef FIRMSYNC_CORE_ZIPAPP_H
#define FIRMSYNC_CORE_ZIPAPP_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/extras.h"
#include "core/i18n.h"
#include "core/release_plan.h"
#include "core/state.h"

/* The CIA of a zip is unpacked into tmp/ on the SD and installed from there: at most this many bytes. */
#define FS_ZIPAPP_MAX_CIA (16u * 1024u * 1024u)

typedef enum {
    FS_ZIPAPP_OK = 0,
    FS_ZIPAPP_UNSAFE_ENTRY, /* an entry name with .., an absolute path, a backslash, a colon... (zip slip): refused, never "sanitized" */
    FS_ZIPAPP_DUPLICATE,    /* two entries of one name (case-insensitive, as on FAT) */
    FS_ZIPAPP_CLASH,        /* a file that is also a folder another entry needs */
    FS_ZIPAPP_MANY_CIAS,    /* more than one .cia: no silent pick */
    FS_ZIPAPP_CIA_TOO_BIG,  /* the .cia is over FS_ZIPAPP_MAX_CIA */
    FS_ZIPAPP_TOO_MANY,     /* more entries than FS_ARCHIVE_MAX_ENTRIES, or more files than FS_ZIPAPP_MAX_FILES */
    FS_ZIPAPP_TOO_BIG,      /* a file over FS_ZIPAPP_MAX_FILE_BYTES, or the files together over FS_ZIPAPP_MAX_BYTES */
    FS_ZIPAPP_NO_CIA,       /* only_cia, and the archive has no .cia */
    FS_ZIPAPP_NO_PAYLOAD,   /* the `payload` of apps.ini is not a file at the top of the archive */
    FS_ZIPAPP_NOTHING,      /* no .cia and no file: nothing to install */
} fs_zipapp_result;

typedef struct {
    int cia_index;                 /* the entry of the one .cia (any case), -1 for none */
    size_t nfiles;                 /* the other files, in entry order; directories are skipped */
    size_t file_index[FS_ZIPAPP_MAX_FILES];                /* their entries */
    char rel[FS_ZIPAPP_MAX_FILES][FS_EXTRAS_REL_MAX];      /* their path below the SD root */
    int payload;                   /* which of the files is the payload (rel = luma/payloads/<name>), -1 for none */
    size_t nleft_out;              /* with a payload: the other files at the top of the archive (readme, licences), not installed */
    char detail[320];              /* on a refusal: the entry (or the entries) at fault; "" otherwise */
} fs_zipapp_list;

/* Checks EVERY entry (the CIA's and the directories' too) and sorts them. On a refusal `out` has no CIA and no file, and
 * `detail` names the entry. The limits are FS_ZIPAPP_MAX_* (core/extras.h: 480 files, 8 MiB each, 32 MiB together; the CIA is not
 * counted). `payload` (NULL or "" = none): the file of that name at the top of the
 * archive goes to luma/payloads/, and of the rest only what is inside a folder is mirrored, as such releases tell the user to copy. */
fs_zipapp_result fs_zipapp_list_build(const fs_archive_entry *entries, size_t n, const char *payload, fs_zipapp_list *out);

/* only_cia of apps.ini: takes the files out of a list that was built (they are counted in nleft_out). FS_ZIPAPP_NO_CIA when nothing is left. */
fs_zipapp_result fs_zipapp_only_cia(fs_zipapp_list *list);

/* The bytes of one entry as they are inflated: the header's size is only a claim. `expected` is that claim, `cap` the most the
 * caller accepts for it (FS_ZIPAPP_MAX_CIA, FS_ZIPAPP_MAX_FILE_BYTES); take() every block as it comes out, and stop and fail
 * on the first false: no more than min(expected, cap) bytes are ever accepted. complete() is true when exactly `expected` came. */
typedef struct {
    uint64_t expected, limit, total;
    bool over; /* a block was refused */
} fs_byte_budget;
void fs_budget_init(fs_byte_budget *b, uint64_t expected, uint64_t cap);
bool fs_budget_take(fs_byte_budget *b, size_t n);
bool fs_budget_complete(const fs_byte_budget *b);

/* Is `dest` ("sdmc:/...", compared without case) recorded in state.json as written by another section than `app`? Then
 * the install is refused at plan time (no silent last-one-wins); *owner is that section's name. zip_files is keyed by path:
 * a path has one owner. */
bool fs_zipapp_dest_taken(const fs_state_t *st, const char *app, const char *dest, const char **owner);

const char *fs_zipapp_result_message(fs_zipapp_result r, fs_lang lang);

#endif
