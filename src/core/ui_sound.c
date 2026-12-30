#include "core/ui_sound.h"

fs_cue fs_cue_action(fs_ui_action act, bool moved)
{
    switch (act) {
    case FS_UI_ACT_SELECT_UP:
    case FS_UI_ACT_SELECT_DOWN:
    case FS_UI_ACT_PAGE_FIRMWARE:
    case FS_UI_ACT_PAGE_APPS:
        return moved ? FS_CUE_MOVE : FS_CUE_NONE;
    case FS_UI_ACT_NONE:
    case FS_UI_ACT_COUNT:
    case FS_UI_ACT_EXIT:
        return FS_CUE_NONE;
    default:
        return FS_CUE_ACCEPT;
    }
}

fs_cue fs_cue_after(fs_ui_action act, bool moved)
{
    fs_cue c = fs_cue_action(act, moved);
    return c == FS_CUE_MOVE ? c : FS_CUE_NONE;
}

fs_cue fs_cue_confirm(fs_ui_confirm_result r)
{
    return r == FS_UI_CONFIRM_YES || r == FS_UI_CONFIRM_NOTES ? FS_CUE_ACCEPT : r == FS_UI_CONFIRM_NO ? FS_CUE_BACK : FS_CUE_NONE;
}

fs_cue fs_cue_choice(fs_ui_choice_result r)
{
    if (r == FS_UI_CHOICE_FIRST || r == FS_UI_CHOICE_SECOND) {
        return FS_CUE_ACCEPT;
    }
    return r == FS_UI_CHOICE_LATER ? FS_CUE_BACK : FS_CUE_NONE;
}

fs_cue fs_cue_pass(fs_cue_gate *g, fs_cue c, uint64_t now_ms)
{
    if (c != FS_CUE_MOVE) {
        return c;
    }
    if (g->last_move_ms != 0 && now_ms >= g->last_move_ms && now_ms - g->last_move_ms < FS_CUE_MOVE_GAP_MS) {
        return FS_CUE_NONE;
    }
    g->last_move_ms = now_ms;
    return c;
}

bool fs_cue_new_error(fs_cue_gate *g, bool is_error, unsigned message_seq)
{
    if (!is_error || message_seq == g->error_seq) {
        return false;
    }
    g->error_seq = message_seq;
    return true;
}
