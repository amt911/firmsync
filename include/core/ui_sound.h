/* Which menu sound an event gives. Pure: host-tested; src/sound.c plays the cues. */
#ifndef FIRMSYNC_CORE_UI_SOUND_H
#define FIRMSYNC_CORE_UI_SOUND_H

#include <stdbool.h>
#include <stdint.h>

#include "core/ui_layout.h"

typedef enum { FS_CUE_NONE = 0, FS_CUE_MOVE, FS_CUE_ACCEPT, FS_CUE_BACK, FS_CUE_ERROR, FS_CUE_COUNT } fs_cue;

#define FS_CUE_MOVE_GAP_MS 80 /* moves closer than this to the last one that sounded are silent: a held D-pad ticks, never buzzes */

/* `moved`: the page or the selected row really changed (only looked at for the page and selection actions). */
fs_cue fs_cue_action(fs_ui_action act, bool moved);
/* The cue once the action has run: a move that moved something. The others sounded before it, and never again at its end. */
fs_cue fs_cue_after(fs_ui_action act, bool moved);
fs_cue fs_cue_confirm(fs_ui_confirm_result r);
fs_cue fs_cue_choice(fs_ui_choice_result r);

typedef struct {
    uint64_t last_move_ms; /* when a move last sounded, 0 = never */
    unsigned error_seq;    /* number of the last error message that sounded */
} fs_cue_gate;             /* starts zeroed */

/* `c`, or FS_CUE_NONE for a move too soon after the last one that sounded (a clock that went back counts as long ago). */
fs_cue fs_cue_pass(fs_cue_gate *g, fs_cue c, uint64_t now_ms);
/* True once per message number, and only for an error. */
bool fs_cue_new_error(fs_cue_gate *g, bool is_error, unsigned message_seq);

#endif
