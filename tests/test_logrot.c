#include "check.h"
#include "core/logrot.h"

int main(void)
{
    CHECK(!fs_logrot_needed(-1, FS_LOG_CAP_BYTES));
    CHECK(!fs_logrot_needed(0, FS_LOG_CAP_BYTES));
    CHECK(!fs_logrot_needed(FS_LOG_CAP_BYTES - 1, FS_LOG_CAP_BYTES));
    CHECK(fs_logrot_needed(FS_LOG_CAP_BYTES, FS_LOG_CAP_BYTES));
    CHECK(fs_logrot_needed(10 * (int64_t)FS_LOG_CAP_BYTES, FS_LOG_CAP_BYTES));
    CHECK(!fs_logrot_needed(100, 0)); /* a zero cap never rotates (no rotate-every-time loop) */
    CHECK_EQ_INT(FS_LOG_CAP_BYTES, 262144);
    /* the tail across a rotation */
    char *old[5] = {"o1", "o2", "o3", "o4", "o5"};
    char *cur[5] = {"c1", "c2", "c3", "c4", "c5"};
    char *out[8];
    /* just rotated: 2 lines in log.txt, 5 in log.old.txt, room for 6 -> the 4 newest old ones then the 2 new */
    int n = fs_logtail_merge(old, 5, cur, 2, 6, out);
    CHECK_EQ_INT(n, 6);
    CHECK_EQ_STR(out[0], "o2");
    CHECK_EQ_STR(out[3], "o5");
    CHECK_EQ_STR(out[4], "c1");
    CHECK_EQ_STR(out[5], "c2");
    /* near the cap: log.txt alone fills the page, the old log adds nothing */
    n = fs_logtail_merge(old, 5, cur, 5, 5, out);
    CHECK_EQ_INT(n, 5);
    CHECK_EQ_STR(out[0], "c1");
    CHECK_EQ_STR(out[4], "c5");
    /* one line short: exactly one old line comes in, the newest */
    n = fs_logtail_merge(old, 5, cur, 4, 5, out);
    CHECK_EQ_INT(n, 5);
    CHECK_EQ_STR(out[0], "o5");
    CHECK_EQ_STR(out[1], "c1");
    /* no old log, no current log, bad max */
    n = fs_logtail_merge(old, 0, cur, 3, 8, out);
    CHECK_EQ_INT(n, 3);
    CHECK_EQ_STR(out[0], "c1");
    CHECK_EQ_INT(fs_logtail_merge(old, 5, cur, 0, 8, out), 5);
    CHECK_EQ_INT(fs_logtail_merge(old, 0, cur, 0, 8, out), 0);
    CHECK_EQ_INT(fs_logtail_merge(old, 5, cur, 5, 0, out), 0);
    return CHECK_DONE();
}
