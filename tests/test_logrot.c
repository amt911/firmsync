#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "check.h"
#include "core/logrot.h"

/* n malloc'd lines "<prefix>1".."<prefix>n" (a prefix that already ends in a digit gives just that one text) */
static void fill(char **a, int n, const char *prefix)
{
    for (int i = 0; i < n; i++) {
        char buf[16];
        snprintf(buf, sizeof(buf), strlen(prefix) > 1 ? "%s" : "%s%d", prefix, i + 1);
        a[i] = malloc(strlen(buf) + 1);
        strcpy(a[i], buf);
    }
}

static void freeall(char **a, int n)
{
    for (int i = 0; i < n; i++) {
        free(a[i]);
    }
}

int main(void)
{
    CHECK(!fs_logrot_needed(-1, FS_LOG_CAP_BYTES));
    CHECK(!fs_logrot_needed(0, FS_LOG_CAP_BYTES));
    CHECK(!fs_logrot_needed(FS_LOG_CAP_BYTES - 1, FS_LOG_CAP_BYTES));
    CHECK(fs_logrot_needed(FS_LOG_CAP_BYTES, FS_LOG_CAP_BYTES));
    CHECK(fs_logrot_needed(10 * (int64_t)FS_LOG_CAP_BYTES, FS_LOG_CAP_BYTES));
    CHECK(!fs_logrot_needed(100, 0)); /* a zero cap never rotates (no rotate-every-time loop) */
    CHECK_EQ_INT(FS_LOG_CAP_BYTES, 262144);
    /* the tail across a rotation; the lines are malloc'd, so the sanitizer sees any leak or double free */
    CHECK_EQ_INT(fs_logtail_old_wanted(2, 6), 4);
    CHECK_EQ_INT(fs_logtail_old_wanted(6, 6), 0);
    CHECK_EQ_INT(fs_logtail_old_wanted(9, 6), 0);
    CHECK_EQ_INT(fs_logtail_old_wanted(0, 6), 6);
    CHECK_EQ_INT(fs_logtail_old_wanted(3, 0), 0);
    char *old[5], *cur[5], *out[8];
    /* just rotated: 2 lines in log.txt, 5 in log.old.txt, room for 6 (so 4 were read from the old one) */
    fill(old, 5, "o");
    fill(cur, 2, "c");
    int n = fs_logtail_merge(old + 1, 4, cur, 2, 6, out); /* the caller reads only the newest 4 of the old log */
    CHECK_EQ_INT(n, 6);
    CHECK_EQ_STR(out[0], "o2");
    CHECK_EQ_STR(out[3], "o5");
    CHECK_EQ_STR(out[4], "c1");
    CHECK_EQ_STR(out[5], "c2");
    freeall(out, n);
    free(old[0]); /* the line the caller did not hand over */
    /* near the cap: log.txt alone fills the page, the old log adds nothing (and is freed) */
    fill(old, 5, "o");
    fill(cur, 5, "c");
    n = fs_logtail_merge(old, 0, cur, 5, 5, out);
    CHECK_EQ_INT(n, 5);
    CHECK_EQ_STR(out[0], "c1");
    CHECK_EQ_STR(out[4], "c5");
    freeall(out, n);
    freeall(old, 5);
    /* one line short: exactly one old line comes in, the newest */
    fill(old, 1, "o5");
    fill(cur, 4, "c");
    n = fs_logtail_merge(old, 1, cur, 4, 5, out);
    CHECK_EQ_INT(n, 5);
    CHECK_EQ_STR(out[0], "o5");
    CHECK_EQ_STR(out[1], "c1");
    freeall(out, n);
    /* more than fits: the oldest are dropped and freed */
    fill(old, 5, "o");
    fill(cur, 3, "c");
    n = fs_logtail_merge(old, 5, cur, 3, 4, out);
    CHECK_EQ_INT(n, 4);
    CHECK_EQ_STR(out[0], "o5");
    CHECK_EQ_STR(out[3], "c3");
    freeall(out, n);
    /* no old log, no current log, max 0 (everything is freed) */
    fill(cur, 3, "c");
    n = fs_logtail_merge(old, 0, cur, 3, 8, out);
    CHECK_EQ_INT(n, 3);
    freeall(out, n);
    CHECK_EQ_INT(fs_logtail_merge(old, 0, cur, 0, 8, out), 0);
    fill(old, 2, "o");
    fill(cur, 2, "c");
    CHECK_EQ_INT(fs_logtail_merge(old, 2, cur, 2, 0, out), 0);
    /* a cut line ends in "..." at a character boundary */
    char cutbuf[16] = "abcdefghij";
    fs_logline_mark_cut(cutbuf);
    CHECK_EQ_STR(cutbuf, "abcdefg...");
    char mb[16] = "abcde\xC3\xA9\xC3\xA9"; /* ends in two 2-byte characters: the last three bytes are \xA9\xC3\xA9 */
    fs_logline_mark_cut(mb);
    CHECK_EQ_STR(mb, "abcde...");
    char mb2[16] = "abcd\xC3\xA9xyz"; /* the cut lands after the é: nothing to move */
    fs_logline_mark_cut(mb2);
    CHECK_EQ_STR(mb2, "abcd\xC3\xA9...");
    char tiny[8] = "ab";
    fs_logline_mark_cut(tiny);
    CHECK_EQ_STR(tiny, "...");
    return CHECK_DONE();
}
