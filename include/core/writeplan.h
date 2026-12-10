/* The rename steps of fs_safe_write (backup rotation and putting the new file in place), as pure data so their ORDER is
 * tested. src/fsutil.c executes exactly the steps this returns, and on a failure exactly the undo steps it returns.
 *
 * The rule (ROADMAP, milestone 4 review): the old <path>.bak is never removed before the new file is in place and the
 * new backup exists. It is first moved aside to <path>.bak.old; only after the final rename is it dropped; if anything
 * fails in between, everything moves back. */
#ifndef FIRMSYNC_CORE_WRITEPLAN_H
#define FIRMSYNC_CORE_WRITEPLAN_H

#include <stdbool.h>
#include <stddef.h>

typedef enum {
    FS_WS_DROP_STALE_OLD,   /* remove <path>.bak.old (a leftover of an interrupted run) */
    FS_WS_BAK_TO_OLD,       /* rename <path>.bak -> <path>.bak.old */
    FS_WS_PATH_TO_BAK,      /* rename <path> -> <path>.bak */
    FS_WS_TMP_TO_PATH,      /* rename <path>.tmp -> <path> */
    FS_WS_DROP_OLD,         /* remove <path>.bak.old: the last step, and never fatal */
    FS_WS_UNDO_PATH_TO_BAK, /* rename <path>.bak -> <path> */
    FS_WS_UNDO_BAK_TO_OLD,  /* rename <path>.bak.old -> <path>.bak */
} fs_ws_step;

#define FS_WS_MAX 8

/* The steps of the commit, in order. `target_exists`: something is at <path>; `bak_exists`: a <path>.bak is there. */
size_t fs_writeplan_commit(bool target_exists, bool bak_exists, fs_ws_step out[FS_WS_MAX]);

/* The steps that put things back after commit[done] failed (commit[0..done) had succeeded): the undo of each completed
 * step that has one, last first. */
size_t fs_writeplan_undo(const fs_ws_step *commit, size_t done, fs_ws_step out[FS_WS_MAX]);

/* A failure of this step does not undo the install (it is a cleanup). */
bool fs_writeplan_is_cleanup(fs_ws_step s);

#endif
