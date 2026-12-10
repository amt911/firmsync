/* What the CTRNAND sync says: the confirmation before each file, and the result of a run ("N of M written", the failing
 * file named). Pure, EN and ES; the 3DS side only displays and logs these. */
#ifndef FIRMSYNC_CORE_CTRNAND_TEXT_H
#define FIRMSYNC_CORE_CTRNAND_TEXT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/ctrnand.h"
#include "core/ui_view.h" /* FS_UI_CONFIRM_MAX_LINES, FS_UI_CONFIRM_LINE_MAX */

#define FS_CN_MAX_FILES 2 /* Luma's boot.firm and the GodMode9 payload */

typedef struct {
    fs_cn_comp comp;
    const char *src;               /* the SD file: sdmc:/... */
    const char *dest;              /* inside CTRNAND: /boot.firm */
    uint8_t sd_hash[FS_SHA256_SIZE];
    uint64_t sd_size;
    bool ctr_present;              /* a CTRNAND file is there now */
    uint8_t ctr_hash[FS_SHA256_SIZE]; /* the old one: valid when ctr_present */
    int battery_percent;           /* -1 unknown */
    bool charger;                  /* adapter connected */
    bool dry_run;
} fs_cn_confirm_in;

/* The confirmation of one file: title and FS_UI_CONFIRM_MAX_LINES lines (all used): source, destination, SD hash and size,
 * the CTRNAND hash being replaced (or "missing"), battery, the dry-run or backup line, and the NAND-backup reminder.
 * Hashes are shown as their first 16 hex digits; the log has them whole. Returns the number of lines. */
int fs_cn_build_confirm(fs_lang lang, const fs_cn_confirm_in *c, char *title, size_t tcap,
                        char lines[FS_UI_CONFIRM_MAX_LINES][FS_UI_CONFIRM_LINE_MAX]);

typedef enum {
    FS_CN_O_NOT_RUN = 0, /* the run stopped before it */
    FS_CN_O_WRITTEN,
    FS_CN_O_DRY_OK,      /* dry run: the temporary file was written, verified and deleted */
    FS_CN_O_FAILED,                /* failed before anything was replaced (nothing to restore) */
    FS_CN_O_FAILED_RESTORED,       /* failed after the backup: the previous file was put back */
    FS_CN_O_FAILED_RESTORE_FAILED, /* failed after the backup AND the previous file could not be put back: <dest>.bak holds it */
} fs_cn_outcome;

typedef struct {
    fs_cn_comp comp;
    const char *dest;
    fs_cn_outcome outcome;
    const char *detail;  /* the reason of a failure (may be NULL) */
} fs_cn_file_result;

/* The second confirmation of a forced sync: one block per set bit of `mask` (fs_cn_force_message, wrapped), nothing dropped.
 * Returns the number of lines, or -1 when they would not all fit in FS_UI_CONFIRM_MAX_LINES: the caller then must not
 * go on (a reason the user did not see is never forced). `in` gives comp and the two versions. */
int fs_cn_build_force_confirm(fs_lang lang, const fs_cn_input *in, unsigned mask, char *title, size_t tcap,
                              char lines[FS_UI_CONFIRM_MAX_LINES][FS_UI_CONFIRM_LINE_MAX]);

/* One sentence for the screen: "N of M written", and when a file failed its name and reason and what was not attempted.
 * Dry run says nothing was replaced. */
void fs_cn_build_result(fs_lang lang, const fs_cn_file_result *r, size_t n, bool dry_run, char *out, size_t cap);

/* The log line of one file: every file of a run gets one (written, checked, failed, not attempted). */
void fs_cn_build_log_line(fs_lang lang, const fs_cn_file_result *r, char *out, size_t cap);

/* Word-wraps `text` into at most `max_lines` lines of `width` bytes (a word longer than a line is cut on a character
 * boundary); returns the lines used, or -1 when the text does not fit (nothing is dropped silently). Used to show a long
 * result in full where the sentence confirmation's 7 lines are not enough. */
int fs_cn_wrap(const char *text, size_t width, int max_lines, char lines[][FS_UI_CONFIRM_LINE_MAX]);

#endif
