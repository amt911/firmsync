/* The texts of the GodMode9 install (milestone 7): the confirmation, the refusal question and the result sentence. Kept
 * apart from ui_view.c, which holds the Luma ones. Pure: no console, no files. */
#ifndef FIRMSYNC_CORE_UI_VIEW_GM9_H
#define FIRMSYNC_CORE_UI_VIEW_GM9_H

#include <stdbool.h>
#include <stddef.h>

#include "core/gm9_install.h"
#include "core/ui_view.h"

typedef struct {
    const fs_gm9_plan *plan; /* verdict OK */
    bool have_sd;            /* the SD payload is GodMode9 and has this version */
    fs_version_t sd;
    bool dry_run;
} fs_ui_gm9_confirm;

/* The one confirmation of "Download GodMode9": versions (SD, new); the payload as "old -> new  destination" (short SHA-256
 * first, so a long path never hides it); when the release's gm9/ folder is part of the plan, how many files are copied,
 * overwritten, kept as .new (conflicts) and identical; a note on the .bak and the order; the dry-run line. Returns the lines. */
int fs_ui_build_gm9_confirm(fs_lang lang, const fs_ui_gm9_confirm *c, char *title, size_t tcap,
                            char lines[FS_UI_CONFIRM_MAX_LINES][FS_UI_CONFIRM_LINE_MAX]);

/* The question shown when the SD payload is not GodMode9 (plan verdict FS_GM9_V_NOT_GM9): the sentence, then the file, the
 * old and new short SHA-256 and the version inside the new file. */
int fs_ui_build_notgm9_confirm(fs_lang lang, const fs_gm9_plan *p, char *title, size_t tcap,
                               char lines[FS_UI_CONFIRM_MAX_LINES][FS_UI_CONFIRM_LINE_MAX]);

/* The sentence after an install: what was installed (`payload` false: only the gm9/ folder changed) and, when there are
 * conflicts, how many files were saved as .new (the list is in log.txt). */
void fs_ui_build_gm9_result(fs_lang lang, const char *version, bool payload, unsigned conflicts, char *out, size_t cap);

#endif
