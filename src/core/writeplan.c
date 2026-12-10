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

fs_ws_result fs_writeplan_run(bool target_exists, bool bak_exists, fs_ws_exec exec, void *ctx)
{
    fs_ws_result r = {FS_WS_OK, FS_WS_TMP_TO_PATH, FS_WS_TMP_TO_PATH};
    fs_ws_step commit[FS_WS_MAX], undo[FS_WS_MAX];
    size_t n = fs_writeplan_commit(target_exists, bak_exists, commit);
    for (size_t i = 0; i < n; i++) {
        if (exec(commit[i], ctx) || fs_writeplan_is_cleanup(commit[i])) {
            continue;
        }
        r.status = FS_WS_FAILED_SAFE;
        r.failed = commit[i];
        size_t nu = fs_writeplan_undo(commit, i, undo);
        for (size_t u = 0; u < nu; u++) {
            if (!exec(undo[u], ctx)) {
                r.status = undo[u] == FS_WS_UNDO_PATH_TO_BAK ? FS_WS_STRANDED : FS_WS_OLD_BAK_LOST;
                r.undo_failed = undo[u];
                return r; /* never go on: the next undo step could overwrite the only copy of the original */
            }
        }
        return r;
    }
    return r;
}
