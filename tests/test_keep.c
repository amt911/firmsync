/* Kept settings: the decision table, the keep path rules, the extras-side target check, record pruning. */
#include <stdio.h>
#include <string.h>

#include "check.h"
#include "core/keep.h"

#define EX "sdmc:/3ds/firmsync/extras/"

static void test_decide_table(void)
{
    uint8_t a[32], b[32], c[32];
    memset(a, 0x11, 32);
    memset(b, 0x22, 32);
    memset(c, 0x33, 32);
    CHECK_EQ_INT(fs_keep_decide(false, a, false, b, NULL), FS_KEEP_NONE);
    CHECK_EQ_INT(fs_keep_decide(true, a, false, b, NULL), FS_KEEP_SAVE);
    CHECK_EQ_INT(fs_keep_decide(false, a, true, b, NULL), FS_KEEP_APPLY);
    CHECK_EQ_INT(fs_keep_decide(true, a, true, a, NULL), FS_KEEP_SAME);
    CHECK_EQ_INT(fs_keep_decide(true, a, true, a, c), FS_KEEP_SAME); /* equal wins over any record */
    CHECK_EQ_INT(fs_keep_decide(true, a, true, b, b), FS_KEEP_SAVE); /* E = B, S changed */
    CHECK_EQ_INT(fs_keep_decide(true, a, true, b, a), FS_KEEP_APPLY); /* S = B, E changed */
    CHECK_EQ_INT(fs_keep_decide(true, a, false, b, c), FS_KEEP_SAVE); /* a record does not matter when one side is gone */
    CHECK_EQ_INT(fs_keep_decide(false, a, true, b, c), FS_KEEP_APPLY);
}

static void test_decide_both_changed(void)
{
    uint8_t a[32], b[32], c[32];
    memset(a, 0x11, 32);
    memset(b, 0x22, 32);
    memset(c, 0x33, 32);
    CHECK_EQ_INT(fs_keep_decide(true, a, true, b, c), FS_KEEP_CONFLICT);
    CHECK_EQ_INT(fs_keep_decide(true, a, true, b, NULL), FS_KEEP_CONFLICT);
}

static void test_path_ok(void)
{
    CHECK(fs_keep_path_ok("3ds/Cloudpoint/user.key"));
    CHECK(fs_keep_path_ok("red-viper/configs/"));
    CHECK(fs_keep_path_ok("config/ftpd/ftpd.cfg"));
    CHECK(fs_keep_path_ok("a.b/.hidden/~x"));
    CHECK(!fs_keep_path_ok(""));
    CHECK(!fs_keep_path_ok("/"));
    CHECK(!fs_keep_path_ok("/3ds/a"));
    CHECK(!fs_keep_path_ok("sdmc:/a"));
    CHECK(!fs_keep_path_ok("3ds/../a"));
    CHECK(!fs_keep_path_ok("../a"));
    CHECK(!fs_keep_path_ok("3ds/.."));
    CHECK(!fs_keep_path_ok("./a"));
    CHECK(!fs_keep_path_ok("a/./b"));
    CHECK(!fs_keep_path_ok("a\\b"));
    CHECK(!fs_keep_path_ok("a:b"));
    CHECK(!fs_keep_path_ok("a,b"));
    CHECK(!fs_keep_path_ok("3ds/ a"));
    CHECK(!fs_keep_path_ok(" a"));
    CHECK(!fs_keep_path_ok("3ds/~1x"));
    CHECK(!fs_keep_path_ok("3ds/x~1")); /* a short-name alias, not only at the start of a component */
    CHECK(fs_keep_path_ok("3ds/x~y"));
    CHECK(!fs_keep_path_ok("3ds/\xC3\xA9"));
    CHECK(!fs_keep_path_ok("a//b"));
    CHECK(!fs_keep_path_ok("a*b"));
    CHECK(!fs_keep_path_ok("a\tb"));
    char longp[300];
    memset(longp, 'a', sizeof(longp));
    longp[299] = '\0';
    CHECK(!fs_keep_path_ok(longp));
}

static fs_app_entry_t cloudpoint(void)
{
    fs_app_entry_t a;
    memset(&a, 0, sizeof(a));
    strcpy(a.name, "cloudpoint");
    a.nkeep = 2;
    strcpy(a.keep[0], "3ds/Cloudpoint/user.key");
    strcpy(a.keep[1], "red-viper/configs/");
    return a;
}

static void test_covers(void)
{
    fs_app_entry_t a = cloudpoint();
    CHECK(fs_keep_covers(&a, "3DS/cloudpoint/USER.KEY"));
    CHECK(fs_keep_covers(&a, "red-viper/configs/game.ini"));
    CHECK(fs_keep_covers(&a, "red-viper/configs/sub/x.ini"));
    CHECK(!fs_keep_covers(&a, "red-viper/configs.ini"));
    CHECK(!fs_keep_covers(&a, "red-viper/configs")); /* the folder itself is not a file */
    CHECK(!fs_keep_covers(&a, "3ds/Cloudpoint/settings.ini"));
    CHECK(!fs_keep_covers(&a, "3ds/Cloudpoint/user.key.bak")); /* a file entry matches that file only */
    CHECK(!fs_keep_covers(&a, "3ds/Cloudpoint/user.ke"));
    a.nkeep = 1; /* entries past nkeep are not read */
    CHECK(!fs_keep_covers(&a, "red-viper/configs/game.ini"));
}

static void test_extras_target(void)
{
    static fs_config_t cfg;
    memset(&cfg, 0, sizeof(cfg));
    cfg.napps = 2;
    cfg.apps[0] = cloudpoint();
    strcpy(cfg.apps[1].name, "other");
    CHECK(fs_keep_extras_target_ok(&cfg, 0, EX "cloudpoint/3ds/Cloudpoint/user.key"));
    CHECK(fs_keep_extras_target_ok(&cfg, 0, EX "cloudpoint/red-viper/configs/g.ini")); /* under a kept folder */
    CHECK(!fs_keep_extras_target_ok(&cfg, 1, EX "cloudpoint/3ds/Cloudpoint/user.key"));
    CHECK(!fs_keep_extras_target_ok(&cfg, 0, EX "other/3ds/Cloudpoint/user.key"));
    CHECK(!fs_keep_extras_target_ok(&cfg, 0, EX "cloudpoint/3ds/Cloudpoint/other"));
    CHECK(!fs_keep_extras_target_ok(&cfg, 0, EX "cloudpoint/../x"));
    CHECK(!fs_keep_extras_target_ok(&cfg, 0, EX "cloudpoint/red-viper/configs/")); /* trailing slash */
    CHECK(!fs_keep_extras_target_ok(&cfg, 0, EX "cloudpoint/red-viper/configs/../../x"));
    CHECK(!fs_keep_extras_target_ok(&cfg, 0, EX "cloudpoint"));
    CHECK(!fs_keep_extras_target_ok(&cfg, 0, EX "cloudpointx/3ds/Cloudpoint/user.key"));
    CHECK(!fs_keep_extras_target_ok(&cfg, 0, "sdmc:/3ds/Cloudpoint/user.key"));
    CHECK(!fs_keep_extras_target_ok(&cfg, 5, EX "cloudpoint/3ds/Cloudpoint/user.key")); /* no such app */
    CHECK(!fs_keep_extras_target_ok(&cfg, 0, NULL));
}

static void test_prune_records(void)
{
    static fs_config_t cfg;
    static fs_state_t st;
    uint8_t h[32];
    memset(h, 0x11, 32);
    memset(&cfg, 0, sizeof(cfg));
    cfg.napps = 1;
    cfg.apps[0] = cloudpoint();
    cfg.apps[0].enabled = false; /* a disabled app still keeps its records */
    fs_state_init(&st);
    CHECK(fs_state_set_kept(&st, "sdmc:/3ds/Cloudpoint/user.key", h));
    CHECK(fs_state_set_kept(&st, "sdmc:/old/gone.cfg", h));
    CHECK(fs_state_set_kept(&st, "sdmc:/red-viper/configs/a.ini", h));
    CHECK_EQ_INT(fs_keep_prune_records(&st, &cfg), 1);
    CHECK_EQ_INT(st.nkept, 2);
    CHECK(fs_state_kept_hash(&st, "sdmc:/3ds/Cloudpoint/user.key") != NULL);
    CHECK(fs_state_kept_hash(&st, "sdmc:/red-viper/configs/a.ini") != NULL);
    CHECK(fs_state_kept_hash(&st, "sdmc:/old/gone.cfg") == NULL);
    CHECK_EQ_INT(fs_keep_prune_records(&st, &cfg), 0);
    cfg.napps = 0; /* no app keeps anything */
    CHECK_EQ_INT(fs_keep_prune_records(&st, &cfg), 2);
    CHECK_EQ_INT(st.nkept, 0);
}

int main(void)
{
    test_decide_table();
    test_decide_both_changed();
    test_path_ok();
    test_covers();
    test_extras_target();
    test_prune_records();
    return CHECK_DONE();
}
