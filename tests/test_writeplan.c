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

/* A fake file system: three names, each present or not; rename fails when the source is missing (and, like the 3DS, when
 * the destination exists); `fail_at` makes the n-th call of that step fail. */
typedef struct {
    bool path, tmp, bak, old;
    fs_ws_step fail_step;
    bool fail_armed;
    int calls[8];
    fs_ws_step log[16];
    int nlog;
} fakefs;

static bool fake_exec(fs_ws_step st, void *vctx)
{
    fakefs *f = vctx;
    f->log[f->nlog++] = st;
    if (f->fail_armed && st == f->fail_step) {
        return false;
    }
    switch (st) {
    case FS_WS_DROP_STALE_OLD:
    case FS_WS_DROP_OLD:
        f->old = false;
        return true;
    case FS_WS_BAK_TO_OLD:
        if (!f->bak || f->old) return false;
        f->bak = false; f->old = true; return true;
    case FS_WS_PATH_TO_BAK:
        if (!f->path || f->bak) return false;
        f->path = false; f->bak = true; return true;
    case FS_WS_TMP_TO_PATH:
        if (!f->tmp || f->path) return false;
        f->tmp = false; f->path = true; return true;
    case FS_WS_UNDO_PATH_TO_BAK:
        if (!f->bak || f->path) return false;
        f->bak = false; f->path = true; return true;
    case FS_WS_UNDO_BAK_TO_OLD:
        if (!f->old || f->bak) return false;
        f->old = false; f->bak = true; return true;
    }
    return false;
}

static bool ran(const fakefs *f, fs_ws_step st)
{
    for (int i = 0; i < f->nlog; i++) {
        if (f->log[i] == st) return true;
    }
    return false;
}

static void test_run(void)
{
    /* success with an old backup: the old backup is gone, the new file is in place */
    fakefs f = {.path = true, .tmp = true, .bak = true};
    fs_ws_result r = fs_writeplan_run(true, true, fake_exec, &f);
    CHECK_EQ_INT(r.status, FS_WS_OK);
    CHECK(f.path && f.bak && !f.old && !f.tmp);
    /* the final rename fails: everything is put back, nothing lost */
    fakefs g = {.path = true, .tmp = true, .bak = true, .fail_step = FS_WS_TMP_TO_PATH, .fail_armed = true};
    r = fs_writeplan_run(true, true, fake_exec, &g);
    CHECK_EQ_INT(r.status, FS_WS_FAILED_SAFE);
    CHECK_EQ_INT(r.failed, FS_WS_TMP_TO_PATH);
    CHECK(g.path && g.bak && !g.old && g.tmp);
    /* the backup rename fails: the old backup comes back from .bak.old */
    fakefs h = {.path = true, .tmp = true, .bak = true, .fail_step = FS_WS_PATH_TO_BAK, .fail_armed = true};
    r = fs_writeplan_run(true, true, fake_exec, &h);
    CHECK_EQ_INT(r.status, FS_WS_FAILED_SAFE);
    CHECK(h.path && h.bak && !h.old);
    /* DOUBLE FAULT: the final rename fails AND putting the file back fails: stop. .bak.old must NOT be renamed over .bak
     * (the 3DS refuses it; a host would overwrite the only copy of the original). */
    fakefs s = {.path = true, .tmp = true, .bak = true, .fail_armed = true, .fail_step = FS_WS_UNDO_PATH_TO_BAK};
    s.tmp = false; /* the final rename fails ... */
    r = fs_writeplan_run(true, true, fake_exec, &s); /* ... and so does the undo of the backup rename */
    CHECK_EQ_INT(r.status, FS_WS_STRANDED);
    CHECK_EQ_INT(r.failed, FS_WS_TMP_TO_PATH);
    CHECK_EQ_INT(r.undo_failed, FS_WS_UNDO_PATH_TO_BAK);
    CHECK(!s.path && s.bak && s.old); /* path missing, the original kept as .bak, the older backup as .bak.old */
    CHECK(!ran(&s, FS_WS_UNDO_BAK_TO_OLD)); /* never attempted */
    /* putting the old backup back fails after the file came back */
    fakefs t = {.path = true, .tmp = false, .bak = true, .fail_armed = true, .fail_step = FS_WS_UNDO_BAK_TO_OLD};
    r = fs_writeplan_run(true, true, fake_exec, &t);
    CHECK_EQ_INT(r.status, FS_WS_OLD_BAK_LOST);
    CHECK(t.path && t.old);
    /* a failing cleanup is not a failure */
    fakefs u = {.path = true, .tmp = true, .bak = true, .fail_armed = true, .fail_step = FS_WS_DROP_OLD};
    r = fs_writeplan_run(true, true, fake_exec, &u);
    CHECK_EQ_INT(r.status, FS_WS_OK);
    /* first install: nothing to put back */
    fakefs v = {.tmp = true};
    r = fs_writeplan_run(false, false, fake_exec, &v);
    CHECK_EQ_INT(r.status, FS_WS_OK);
    CHECK(v.path);
}

int main(void)
{
    test_commit_shapes();
    test_old_backup_goes_last();
    test_undo();
    test_cleanup_flag();
    test_run();
    return CHECK_DONE();
}
