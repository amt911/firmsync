#include "core/writeplan.h"

size_t fs_writeplan_commit(bool target_exists, bool bak_exists, fs_ws_step out[FS_WS_MAX])
{
    size_t n = 0;
    if (target_exists) {
        if (bak_exists) {
            out[n++] = FS_WS_DROP_STALE_OLD;
            out[n++] = FS_WS_BAK_TO_OLD;
        }
        out[n++] = FS_WS_PATH_TO_BAK;
    }
    out[n++] = FS_WS_TMP_TO_PATH;
    if (target_exists && bak_exists) {
        out[n++] = FS_WS_DROP_OLD;
    }
    return n;
}

size_t fs_writeplan_undo(const fs_ws_step *commit, size_t done, fs_ws_step out[FS_WS_MAX])
{
    size_t n = 0;
    for (size_t i = done; i-- > 0;) {
        if (commit[i] == FS_WS_PATH_TO_BAK) {
            out[n++] = FS_WS_UNDO_PATH_TO_BAK;
        } else if (commit[i] == FS_WS_BAK_TO_OLD) {
            out[n++] = FS_WS_UNDO_BAK_TO_OLD;
        }
    }
    return n;
}

bool fs_writeplan_is_cleanup(fs_ws_step s)
{
    return s == FS_WS_DROP_STALE_OLD || s == FS_WS_DROP_OLD;
}
