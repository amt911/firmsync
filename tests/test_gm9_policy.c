#include <string.h>

#include "check.h"
#include "core/gm9_policy.h"

static const uint8_t OLD[32] = {0x01};  /* previous release */
static const uint8_t NEW_[32] = {0x02}; /* new release */
static const uint8_t USER[32] = {0x03}; /* edited by the user */
static const uint8_t LOW[32] = {0x00, 0x01}; /* edited, and below OLD byte-wise */

static fs_gm9_action decide(bool exists, const uint8_t *sd, const uint8_t *prev)
{
    fs_gm9_file_t f;
    memset(&f, 0xEE, sizeof(f));
    f.exists_on_sd = exists;
    if (sd) {
        memcpy(f.sd_hash, sd, 32);
    }
    f.prev_release_hash = prev;
    memcpy(f.new_hash, NEW_, 32);
    return fs_gm9_decide(&f);
}

static void test_spec_table(void)
{
    /* Row 1: not on the SD -> copy (with or without previous state). */
    CHECK_EQ_INT(decide(false, NULL, OLD), FS_GM9_COPY);
    CHECK_EQ_INT(decide(false, NULL, NULL), FS_GM9_COPY);
    /* Row 2: on the SD and equal to the previous release -> overwrite. */
    CHECK_EQ_INT(decide(true, OLD, OLD), FS_GM9_OVERWRITE);
    /* Row 3: on the SD and changed by the user -> .new + conflict. */
    CHECK_EQ_INT(decide(true, USER, OLD), FS_GM9_WRITE_NEW);
    /* Row 3: on the SD and no previous state -> .new + conflict. */
    CHECK_EQ_INT(decide(true, OLD, NULL), FS_GM9_WRITE_NEW);
    CHECK_EQ_INT(decide(true, USER, NULL), FS_GM9_WRITE_NEW);
    /* Row 4: already identical to the new release -> nothing. */
    CHECK_EQ_INT(decide(true, NEW_, OLD), FS_GM9_SKIP);
}

static void test_edges(void)
{
    /* Identical wins even when there is no previous state or the user's copy differs from it. */
    CHECK_EQ_INT(decide(true, NEW_, NULL), FS_GM9_SKIP);
    CHECK_EQ_INT(decide(true, NEW_, USER), FS_GM9_SKIP);
    /* A stale sd_hash is ignored when the file does not exist. */
    CHECK_EQ_INT(decide(false, NEW_, OLD), FS_GM9_COPY);
    /* Previous known, SD differs from both previous and new. */
    CHECK_EQ_INT(decide(true, USER, NEW_), FS_GM9_WRITE_NEW);
    /* An edited file compares below and above the previous hash: both must be conflicts. */
    CHECK_EQ_INT(decide(true, LOW, OLD), FS_GM9_WRITE_NEW);
    CHECK_EQ_INT(decide(true, LOW, NULL), FS_GM9_WRITE_NEW);
}

int main(void)
{
    test_spec_table();
    test_edges();
    return CHECK_DONE();
}
