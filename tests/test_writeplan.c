#include <string.h>

#include "check.h"
#include "core/writeplan.h"

static size_t pos(const fs_ws_step *s, size_t n, fs_ws_step what)
{
    for (size_t i = 0; i < n; i++) {
        if (s[i] == what) {
            return i;
        }
    }
    return (size_t)-1;
}

static void test_commit_shapes(void)
{
    fs_ws_step s[FS_WS_MAX];
    size_t n = fs_writeplan_commit(false, false, s); /* first install of a file */
    CHECK_EQ_INT(n, 1);
    CHECK_EQ_INT(s[0], FS_WS_TMP_TO_PATH);
    n = fs_writeplan_commit(true, false, s); /* replacing, no old backup */
    CHECK_EQ_INT(n, 2);
    CHECK_EQ_INT(s[0], FS_WS_PATH_TO_BAK);
    CHECK_EQ_INT(s[1], FS_WS_TMP_TO_PATH);
    n = fs_writeplan_commit(true, true, s); /* replacing, with an old backup to rotate */
    CHECK_EQ_INT(n, 5);
    CHECK_EQ_INT(s[0], FS_WS_DROP_STALE_OLD);
    CHECK_EQ_INT(s[1], FS_WS_BAK_TO_OLD);
    CHECK_EQ_INT(s[2], FS_WS_PATH_TO_BAK);
    CHECK_EQ_INT(s[3], FS_WS_TMP_TO_PATH);
    CHECK_EQ_INT(s[4], FS_WS_DROP_OLD);
    /* a stray .bak with nothing at the path (target_exists false) is left alone */
    n = fs_writeplan_commit(false, true, s);
    CHECK_EQ_INT(n, 1);
    CHECK_EQ_INT(s[0], FS_WS_TMP_TO_PATH);
}

static void test_old_backup_goes_last(void)
{
    fs_ws_step s[FS_WS_MAX];
    size_t n = fs_writeplan_commit(true, true, s);
    /* the old backup is dropped only after the new backup exists AND the new file is in place */
    CHECK(pos(s, n, FS_WS_DROP_OLD) > pos(s, n, FS_WS_PATH_TO_BAK));
    CHECK(pos(s, n, FS_WS_DROP_OLD) > pos(s, n, FS_WS_TMP_TO_PATH));
    CHECK_EQ_INT(pos(s, n, FS_WS_DROP_OLD), n - 1);
    /* it is moved aside, never deleted, before the live file becomes the backup */
    CHECK(pos(s, n, FS_WS_BAK_TO_OLD) < pos(s, n, FS_WS_PATH_TO_BAK));
    CHECK(pos(s, n, FS_WS_DROP_STALE_OLD) < pos(s, n, FS_WS_BAK_TO_OLD));
    /* the live file is never left without a backup: the move to .bak comes before the new file goes in */
    CHECK(pos(s, n, FS_WS_PATH_TO_BAK) < pos(s, n, FS_WS_TMP_TO_PATH));
}

static void test_undo(void)
{
    fs_ws_step c[FS_WS_MAX], u[FS_WS_MAX];
    size_t n = fs_writeplan_commit(true, true, c);
    /* nothing done yet */
    CHECK_EQ_INT(fs_writeplan_undo(c, 0, u), 0);
    /* the stale drop done: nothing to undo */
    CHECK_EQ_INT(fs_writeplan_undo(c, 1, u), 0);
    /* BAK_TO_OLD done, PATH_TO_BAK failed: the old backup comes back */
    size_t k = fs_writeplan_undo(c, 2, u);
    CHECK_EQ_INT(k, 1);
    CHECK_EQ_INT(u[0], FS_WS_UNDO_BAK_TO_OLD);
    /* PATH_TO_BAK done, TMP_TO_PATH failed: the file comes back first, then the old backup */
    k = fs_writeplan_undo(c, 3, u);
    CHECK_EQ_INT(k, 2);
    CHECK_EQ_INT(u[0], FS_WS_UNDO_PATH_TO_BAK);
    CHECK_EQ_INT(u[1], FS_WS_UNDO_BAK_TO_OLD);
    (void)n;
    /* without an old backup */
    n = fs_writeplan_commit(true, false, c);
    k = fs_writeplan_undo(c, 0, u);
    CHECK_EQ_INT(k, 0); /* PATH_TO_BAK itself failed: nothing moved */
    k = fs_writeplan_undo(c, n - 1, u); /* TMP_TO_PATH failed */
    CHECK_EQ_INT(k, 1);
    CHECK_EQ_INT(u[0], FS_WS_UNDO_PATH_TO_BAK);
    /* first install: nothing was moved, nothing to undo */
    n = fs_writeplan_commit(false, false, c);
    CHECK_EQ_INT(fs_writeplan_undo(c, n - 1, u), 0);
}

static void test_cleanup_flag(void)
{
    CHECK(fs_writeplan_is_cleanup(FS_WS_DROP_OLD));
    CHECK(fs_writeplan_is_cleanup(FS_WS_DROP_STALE_OLD));
    CHECK(!fs_writeplan_is_cleanup(FS_WS_BAK_TO_OLD));
    CHECK(!fs_writeplan_is_cleanup(FS_WS_PATH_TO_BAK));
    CHECK(!fs_writeplan_is_cleanup(FS_WS_TMP_TO_PATH));
}

int main(void)
{
    test_commit_shapes();
    test_old_backup_goes_last();
    test_undo();
    test_cleanup_flag();
    return CHECK_DONE();
}
