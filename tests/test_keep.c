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

/* ---- the plan ---- */

static fs_extras_scan *new_scan(void)
{
    static fs_extras_scan pool[32];
    static int next;
    fs_extras_scan *s = &pool[next++ % 32];
    memset(s, 0, sizeof(*s));
    return s;
}

static void add(fs_extras_scan *s, const char *rel, uint64_t size, uint8_t fill)
{
    fs_extra_file *f = &s->files[s->n++];
    snprintf(f->rel, sizeof(f->rel), "%s", rel);
    f->size = size;
    memset(f->sha256, fill, 32);
}

static fs_config_t *cfg_for(fs_app_entry_t a)
{
    static fs_config_t cfg;
    memset(&cfg, 0, sizeof(cfg));
    cfg.napps = 1;
    cfg.apps[0] = a;
    return &cfg;
}

static fs_state_t *new_state(void)
{
    static fs_state_t st;
    fs_state_init(&st);
    return &st;
}

static fs_keep_plan *new_plan(void)
{
    static fs_keep_plan p;
    memset(&p, 0x5a, sizeof(p));
    return &p;
}

static void test_plan_pairs(void)
{
    fs_extras_scan *e = new_scan(), *s = new_scan();
    add(s, "3ds/C/user.key", 10, 7);
    add(e, "3ds/C/user.key", 10, 7);
    fs_app_entry_t a = cloudpoint();
    strcpy(a.keep[0], "3ds/C/user.key");
    fs_keep_plan *p = new_plan();
    CHECK_EQ_INT(fs_keep_plan_build(cfg_for(a), new_state(), 0, e, s, FS_LANG_EN, p), FS_KEEP_PLAN_OK);
    CHECK_EQ_INT(p->n, 1);
    CHECK_EQ_INT(p->items[0].action, FS_KEEP_SAME);
    CHECK_EQ_INT(p->same, 1);
    CHECK_EQ_INT(p->saves + p->applies + p->conflicts, 0);
    CHECK(p->items[0].s_exists && p->items[0].e_exists);
    CHECK_EQ_INT(p->items[0].s_size, 10);
    CHECK_EQ_INT(p->items[0].e_sha[0], 7);
    CHECK_EQ_INT(p->items[0].s_sha[31], 7);
    CHECK(strcmp(p->items[0].rel, "3ds/C/user.key") == 0);
    CHECK_EQ_INT(p->error[0], 0);
}

static void test_plan_folder(void)
{
    fs_extras_scan *e = new_scan(), *s = new_scan();
    add(s, "red-viper/configs/c.ini", 5, 1);
    add(s, "red-viper/configs/a.ini", 3, 2);
    add(e, "red-viper/configs/c.ini", 5, 3);
    add(e, "red-viper/configs/b.ini", 4, 4);
    add(e, "unrelated.txt", 4, 4); /* a plain extra: not an item */
    add(s, "other/stuff.bin", 4, 4); /* not kept: ignored */
    fs_keep_plan *p = new_plan();
    CHECK_EQ_INT(fs_keep_plan_build(cfg_for(cloudpoint()), new_state(), 0, e, s, FS_LANG_EN, p), FS_KEEP_PLAN_OK);
    CHECK_EQ_INT(p->n, 3);
    CHECK(strcmp(p->items[0].rel, "red-viper/configs/a.ini") == 0);
    CHECK_EQ_INT(p->items[0].action, FS_KEEP_SAVE);
    CHECK(p->items[0].s_exists && !p->items[0].e_exists);
    CHECK_EQ_INT(p->items[0].s_size, 3);
    CHECK_EQ_INT(p->items[0].s_sha[0], 2);
    CHECK(strcmp(p->items[1].rel, "red-viper/configs/b.ini") == 0);
    CHECK_EQ_INT(p->items[1].action, FS_KEEP_APPLY);
    CHECK(!p->items[1].s_exists && p->items[1].e_exists);
    CHECK_EQ_INT(p->items[1].e_size, 4);
    CHECK_EQ_INT(p->items[1].e_sha[0], 4);
    CHECK(strcmp(p->items[2].rel, "red-viper/configs/c.ini") == 0);
    CHECK_EQ_INT(p->items[2].action, FS_KEEP_CONFLICT);
    CHECK_EQ_INT(p->saves, 1);
    CHECK_EQ_INT(p->applies, 1);
    CHECK_EQ_INT(p->conflicts, 1);
    CHECK_EQ_INT(p->same, 0);
}

static void test_plan_base_record(void)
{
    fs_extras_scan *e = new_scan(), *s = new_scan();
    add(s, "3ds/Cloudpoint/user.key", 1, 1);
    add(e, "3ds/Cloudpoint/user.key", 1, 2);
    fs_state_t *st = new_state();
    uint8_t h[32];
    memset(h, 2, 32);
    CHECK(fs_state_set_kept(st, "sdmc:/3ds/cloudpoint/USER.KEY", h)); /* another spelling: the lookup is case-insensitive */
    fs_keep_plan *p = new_plan();
    CHECK_EQ_INT(fs_keep_plan_build(cfg_for(cloudpoint()), st, 0, e, s, FS_LANG_EN, p), FS_KEEP_PLAN_OK);
    CHECK_EQ_INT(p->items[0].action, FS_KEEP_SAVE); /* E = B */
    memset(h, 1, 32);
    CHECK(fs_state_set_kept(st, "sdmc:/3ds/Cloudpoint/user.key", h));
    CHECK_EQ_INT(fs_keep_plan_build(cfg_for(cloudpoint()), st, 0, e, s, FS_LANG_EN, p), FS_KEEP_PLAN_OK);
    CHECK_EQ_INT(p->items[0].action, FS_KEEP_APPLY); /* S = B */
}

static void test_plan_case(void)
{
    fs_extras_scan *e = new_scan(), *s = new_scan();
    add(s, "3ds/Cloudpoint/user.key", 10, 7);
    add(e, "3DS/CLOUDPOINT/USER.KEY", 10, 7);
    fs_app_entry_t a = cloudpoint();
    strcpy(a.keep[0], "3ds/cloudpoint/user.key");
    fs_keep_plan *p = new_plan();
    CHECK_EQ_INT(fs_keep_plan_build(cfg_for(a), new_state(), 0, e, s, FS_LANG_EN, p), FS_KEEP_PLAN_OK);
    CHECK_EQ_INT(p->n, 1);
    CHECK_EQ_INT(p->items[0].action, FS_KEEP_SAME);
    CHECK(strcmp(p->items[0].rel, "3ds/Cloudpoint/user.key") == 0); /* the SD spelling */
    e = new_scan();
    add(e, "3DS/CLOUDPOINT/USER.KEY", 10, 7);
    CHECK_EQ_INT(fs_keep_plan_build(cfg_for(a), new_state(), 0, e, new_scan(), FS_LANG_EN, p), FS_KEEP_PLAN_OK);
    CHECK(strcmp(p->items[0].rel, "3DS/CLOUDPOINT/USER.KEY") == 0); /* no S: the extras spelling */
}

static void test_plan_over_budget(void)
{
    fs_app_entry_t a = cloudpoint();
    fs_extras_scan *e = new_scan();
    for (int i = 0; i < 65; i++) {
        char r[40];
        snprintf(r, sizeof(r), "x/f%02d", i);
        add(e, r, 1, 1);
    }
    e->truncated = true;
    fs_keep_plan *p = new_plan();
    CHECK_EQ_INT(fs_keep_plan_build(cfg_for(a), new_state(), 0, e, new_scan(), FS_LANG_EN, p), FS_KEEP_PLAN_TOO_MANY);
    CHECK_EQ_INT(p->n, 0);
    CHECK_EQ_INT(p->saves + p->applies + p->conflicts + p->same, 0);
    CHECK(strstr(p->error, "64") != NULL);
    CHECK(p->detail[0] != 0);
    CHECK_EQ_INT(fs_keep_plan_build(cfg_for(a), new_state(), 0, e, new_scan(), FS_LANG_ES, p), FS_KEEP_PLAN_TOO_MANY);
    CHECK(strstr(p->error, "archivos") != NULL);
    /* the SD scan too */
    fs_extras_scan *s = new_scan();
    s->truncated = true;
    CHECK_EQ_INT(fs_keep_plan_build(cfg_for(a), new_state(), 0, new_scan(), s, FS_LANG_EN, p), FS_KEEP_PLAN_TOO_MANY);
    /* 65 entries without the flag */
    s = new_scan();
    for (int i = 0; i < 65; i++) {
        char r[40];
        snprintf(r, sizeof(r), "x/f%02d", i);
        add(s, r, 1, 1);
    }
    CHECK_EQ_INT(fs_keep_plan_build(cfg_for(a), new_state(), 0, new_scan(), s, FS_LANG_EN, p), FS_KEEP_PLAN_TOO_MANY);
}

static void test_plan_too_big(void)
{
    fs_app_entry_t a = cloudpoint();
    fs_keep_plan *p = new_plan();
    fs_extras_scan *e = new_scan();
    add(e, "x/big", 4u * 1024 * 1024 + 1, 1);
    CHECK_EQ_INT(fs_keep_plan_build(cfg_for(a), new_state(), 0, e, new_scan(), FS_LANG_EN, p), FS_KEEP_PLAN_TOO_BIG);
    CHECK(strstr(p->error, "4 MiB") != NULL);
    CHECK_EQ_INT(p->n, 0);
    fs_extras_scan *s = new_scan();
    add(s, "3ds/Cloudpoint/user.key", 4u * 1024 * 1024 + 1, 1);
    CHECK_EQ_INT(fs_keep_plan_build(cfg_for(a), new_state(), 0, new_scan(), s, FS_LANG_EN, p), FS_KEEP_PLAN_TOO_BIG);
    s = new_scan();
    add(s, "3ds/Cloudpoint/user.key", 4u * 1024 * 1024, 1); /* exactly the limit is fine */
    CHECK_EQ_INT(fs_keep_plan_build(cfg_for(a), new_state(), 0, new_scan(), s, FS_LANG_EN, p), FS_KEEP_PLAN_OK);
    /* 17 MiB in five files of 4 MiB in the extras scan */
    e = new_scan();
    for (int i = 0; i < 5; i++) {
        char r[40];
        snprintf(r, sizeof(r), "x/f%d", i);
        add(e, r, 4u * 1024 * 1024 - (i == 4 ? 4 * 1024 * 1024 - 1 : 0), 1);
    }
    CHECK_EQ_INT(fs_keep_plan_build(cfg_for(a), new_state(), 0, e, new_scan(), FS_LANG_EN, p), FS_KEEP_PLAN_TOO_BIG); /* 16 MiB + 1 */
    CHECK(strstr(p->error, "16 MiB") != NULL);
    s = new_scan();
    for (int i = 0; i < 5; i++) {
        char r[40];
        snprintf(r, sizeof(r), "red-viper/configs/f%d", i);
        add(s, r, 4u * 1024 * 1024 - (i == 4 ? 4 * 1024 * 1024 - 1 : 0), 1);
    }
    CHECK_EQ_INT(fs_keep_plan_build(cfg_for(a), new_state(), 0, new_scan(), s, FS_LANG_ES, p), FS_KEEP_PLAN_TOO_BIG);
    CHECK(strstr(p->error, "16 MiB") != NULL);
}

static void test_plan_after_budget(void)
{
    fs_app_entry_t a = cloudpoint();
    fs_keep_plan *p = new_plan();
    /* 63 plain extras + 2 items = 65 after the plan */
    fs_extras_scan *e = new_scan(), *s = new_scan();
    for (int i = 0; i < 63; i++) {
        char r[40];
        snprintf(r, sizeof(r), "x/f%02d", i);
        add(e, r, 1, 1);
    }
    add(s, "red-viper/configs/a.ini", 1, 1);
    add(s, "red-viper/configs/b.ini", 1, 1);
    CHECK_EQ_INT(fs_keep_plan_build(cfg_for(a), new_state(), 0, e, s, FS_LANG_EN, p), FS_KEEP_PLAN_TOO_MANY);
    CHECK_EQ_INT(p->n, 0);
    /* with one item it is exactly 64 */
    s = new_scan();
    add(s, "red-viper/configs/a.ini", 1, 1);
    CHECK_EQ_INT(fs_keep_plan_build(cfg_for(a), new_state(), 0, e, s, FS_LANG_EN, p), FS_KEEP_PLAN_OK);
    CHECK_EQ_INT(p->n, 1);
    /* kept files already in extras are not counted twice */
    e = new_scan();
    for (int i = 0; i < 63; i++) {
        char r[40];
        snprintf(r, sizeof(r), "x/f%02d", i);
        add(e, r, 1, 1);
    }
    add(e, "red-viper/configs/a.ini", 1, 1);
    s = new_scan();
    add(s, "red-viper/configs/a.ini", 1, 1);
    CHECK_EQ_INT(fs_keep_plan_build(cfg_for(a), new_state(), 0, e, s, FS_LANG_EN, p), FS_KEEP_PLAN_OK);
    /* 128 items from two disjoint full scans */
    e = new_scan();
    s = new_scan();
    for (int i = 0; i < 64; i++) {
        char r[60];
        snprintf(r, sizeof(r), "red-viper/configs/e%02d", i);
        add(e, r, 1, 1);
        snprintf(r, sizeof(r), "red-viper/configs/s%02d", i);
        add(s, r, 1, 1);
    }
    CHECK_EQ_INT(fs_keep_plan_build(cfg_for(a), new_state(), 0, e, s, FS_LANG_EN, p), FS_KEEP_PLAN_TOO_MANY);
    /* bytes: 3 plain files of 4 MiB + an item of 4 MiB + 1 byte: over after the plan only because of the item's SD size */
    e = new_scan();
    s = new_scan();
    for (int i = 0; i < 4; i++) {
        char r[40];
        snprintf(r, sizeof(r), "x/f%d", i);
        add(e, r, 4u * 1024 * 1024, 1);
    }
    add(s, "red-viper/configs/a.ini", 1, 1);
    CHECK_EQ_INT(fs_keep_plan_build(cfg_for(a), new_state(), 0, e, s, FS_LANG_EN, p), FS_KEEP_PLAN_TOO_BIG); /* 16 MiB + 1 */
    /* an item on both sides counts the larger */
    e = new_scan();
    s = new_scan();
    for (int i = 0; i < 3; i++) {
        char r[40];
        snprintf(r, sizeof(r), "x/f%d", i);
        add(e, r, 4u * 1024 * 1024, 1);
    }
    add(e, "red-viper/configs/a.ini", 10, 1);
    add(s, "red-viper/configs/a.ini", 4u * 1024 * 1024, 2); /* conflict: max = 4 MiB, total 16 MiB: fine */
    CHECK_EQ_INT(fs_keep_plan_build(cfg_for(a), new_state(), 0, e, s, FS_LANG_EN, p), FS_KEEP_PLAN_OK);
    e->files[3].size = 4u * 1024 * 1024; /* extras side larger, same total */
    s->files[0].size = 10;
    CHECK_EQ_INT(fs_keep_plan_build(cfg_for(a), new_state(), 0, e, s, FS_LANG_EN, p), FS_KEEP_PLAN_OK);
    e->files[2].size += 1; /* but the extras scan alone is then 16 MiB + 1 */
    CHECK_EQ_INT(fs_keep_plan_build(cfg_for(a), new_state(), 0, e, s, FS_LANG_EN, p), FS_KEEP_PLAN_TOO_BIG);
}

static void test_plan_result_size(void)
{
    /* SAVE counts s_size, not the (absent) extras one; the folder grows past 16 MiB although neither scan does */
    fs_app_entry_t a = cloudpoint();
    fs_keep_plan *p = new_plan();
    fs_extras_scan *e = new_scan(), *s = new_scan();
    for (int i = 0; i < 3; i++) {
        char r[40];
        snprintf(r, sizeof(r), "x/f%d", i);
        add(e, r, 4u * 1024 * 1024, 1);
    }
    add(e, "x/g", 4u * 1024 * 1024 - 5, 1);
    add(s, "red-viper/configs/a.ini", 6, 1);
    CHECK_EQ_INT(fs_keep_plan_build(cfg_for(a), new_state(), 0, e, s, FS_LANG_EN, p), FS_KEEP_PLAN_TOO_BIG);
    s->files[0].size = 5;
    CHECK_EQ_INT(fs_keep_plan_build(cfg_for(a), new_state(), 0, e, s, FS_LANG_EN, p), FS_KEEP_PLAN_OK);
    /* APPLY counts e_size */
    e = new_scan();
    s = new_scan();
    for (int i = 0; i < 3; i++) {
        char r[40];
        snprintf(r, sizeof(r), "x/f%d", i);
        add(e, r, 4u * 1024 * 1024, 1);
    }
    add(e, "red-viper/configs/a.ini", 4u * 1024 * 1024, 1);
    CHECK_EQ_INT(fs_keep_plan_build(cfg_for(a), new_state(), 0, e, s, FS_LANG_EN, p), FS_KEEP_PLAN_OK);
}

static void test_plan_deep_odd(void)
{
    fs_app_entry_t a = cloudpoint();
    fs_keep_plan *p = new_plan();
    fs_extras_scan *e = new_scan();
    e->too_deep = true;
    strcpy(e->deep_dir, "a/b/c");
    CHECK_EQ_INT(fs_keep_plan_build(cfg_for(a), new_state(), 0, e, new_scan(), FS_LANG_EN, p), FS_KEEP_PLAN_TOO_DEEP);
    CHECK(strstr(p->error, "a/b/c") != NULL);
    CHECK_EQ_INT(p->n, 0);
    fs_extras_scan *s = new_scan();
    s->too_deep = true;
    CHECK_EQ_INT(fs_keep_plan_build(cfg_for(a), new_state(), 0, new_scan(), s, FS_LANG_ES, p), FS_KEEP_PLAN_TOO_DEEP);
    CHECK(strstr(p->error, "niveles") != NULL);
    s = new_scan();
    add(s, "red-viper/configs/1/2/3/4/5/6/7/8/f", 1, 1); /* 9 folders deep... */
    CHECK_EQ_INT(fs_keep_plan_build(cfg_for(a), new_state(), 0, new_scan(), s, FS_LANG_EN, p), FS_KEEP_PLAN_TOO_DEEP);
    s = new_scan();
    add(s, "red-viper/configs/1/2/3/4/5/f", 1, 1); /* 7 slashes */
    CHECK_EQ_INT(fs_keep_plan_build(cfg_for(a), new_state(), 0, new_scan(), s, FS_LANG_EN, p), FS_KEEP_PLAN_OK);
    e = new_scan();
    strcpy(e->odd_entry, "red-viper/configs/link");
    CHECK_EQ_INT(fs_keep_plan_build(cfg_for(a), new_state(), 0, e, new_scan(), FS_LANG_EN, p), FS_KEEP_PLAN_ODD_ENTRY);
    CHECK(strstr(p->error, "red-viper/configs/link") != NULL);
    CHECK_EQ_INT(p->n, 0);
    s = new_scan();
    strcpy(s->odd_entry, "3ds/Cloudpoint/user.key");
    CHECK_EQ_INT(fs_keep_plan_build(cfg_for(a), new_state(), 0, new_scan(), s, FS_LANG_ES, p), FS_KEEP_PLAN_ODD_ENTRY);
    CHECK(strstr(p->error, "3ds/Cloudpoint/user.key") != NULL);
}

static void test_plan_bad_path(void)
{
    fs_app_entry_t a = cloudpoint();
    fs_keep_plan *p = new_plan();
    fs_extras_scan *s = new_scan();
    add(s, "red-viper/configs/a:b", 1, 1);
    CHECK_EQ_INT(fs_keep_plan_build(cfg_for(a), new_state(), 0, new_scan(), s, FS_LANG_EN, p), FS_KEEP_PLAN_BAD_PATH);
    CHECK(strstr(p->error, "a:b") != NULL);
    CHECK_EQ_INT(p->n, 0);
    fs_extras_scan *e = new_scan();
    add(e, "red-viper/configs/\xC3\xA9", 1, 1);
    CHECK_EQ_INT(fs_keep_plan_build(cfg_for(a), new_state(), 0, e, new_scan(), FS_LANG_EN, p), FS_KEEP_PLAN_BAD_PATH);
}

static void test_plan_forbidden(void)
{
    fs_app_entry_t a = cloudpoint();
    strcpy(a.keep[1], "luma/");
    fs_keep_plan *p = new_plan();
    fs_extras_scan *s = new_scan();
    add(s, "luma/config.ini", 1, 1);
    CHECK_EQ_INT(fs_keep_plan_build(cfg_for(a), new_state(), 0, new_scan(), s, FS_LANG_EN, p), FS_KEEP_PLAN_FORBIDDEN);
    CHECK(strstr(p->error, "luma/config.ini") != NULL);
    CHECK_EQ_INT(p->n, 0);
    fs_extras_scan *e = new_scan();
    add(e, "luma/config.ini", 1, 1);
    CHECK_EQ_INT(fs_keep_plan_build(cfg_for(a), new_state(), 0, e, new_scan(), FS_LANG_ES, p), FS_KEEP_PLAN_FORBIDDEN);
    /* a broad folder keep relies on this check */
    strcpy(a.keep[1], "3ds/");
    s = new_scan();
    add(s, "3ds/firmsync/state.json", 1, 1);
    CHECK_EQ_INT(fs_keep_plan_build(cfg_for(a), new_state(), 0, new_scan(), s, FS_LANG_EN, p), FS_KEEP_PLAN_FORBIDDEN);
    s = new_scan();
    add(s, "3ds/other/ok.cfg", 1, 1);
    CHECK_EQ_INT(fs_keep_plan_build(cfg_for(a), new_state(), 0, new_scan(), s, FS_LANG_EN, p), FS_KEEP_PLAN_OK);
}

static void test_plan_records_full(void)
{
    fs_app_entry_t a = cloudpoint();
    fs_keep_plan *p = new_plan();
    fs_extras_scan *s = new_scan();
    add(s, "red-viper/configs/a.ini", 1, 1);
    fs_state_t *st = new_state();
    uint8_t h[32] = {0};
    for (int i = 0; i < 256; i++) {
        char path[60];
        snprintf(path, sizeof(path), "sdmc:/other/f%03d", i);
        CHECK(fs_state_set_kept(st, path, h));
    }
    CHECK_EQ_INT(st->nkept, 256);
    CHECK_EQ_INT(fs_keep_plan_build(cfg_for(a), st, 0, new_scan(), s, FS_LANG_EN, p), FS_KEEP_PLAN_RECORDS_FULL);
    CHECK_EQ_INT(p->n, 0);
    CHECK(p->error[0] != 0);
    CHECK(fs_state_drop_kept(st, "sdmc:/other/f000"));
    CHECK_EQ_INT(st->nkept, 255);
    CHECK_EQ_INT(fs_keep_plan_build(cfg_for(a), st, 0, new_scan(), s, FS_LANG_EN, p), FS_KEEP_PLAN_OK);
    /* a full table is fine when the item already has its record */
    CHECK(fs_state_set_kept(st, "sdmc:/RED-VIPER/configs/a.ini", h));
    CHECK_EQ_INT(st->nkept, 256);
    CHECK_EQ_INT(fs_keep_plan_build(cfg_for(a), st, 0, new_scan(), s, FS_LANG_ES, p), FS_KEEP_PLAN_OK);
    /* two new ones with 255 in use */
    CHECK(fs_state_drop_kept(st, "sdmc:/other/f001"));
    CHECK(fs_state_drop_kept(st, "sdmc:/RED-VIPER/configs/a.ini"));
    CHECK_EQ_INT(st->nkept, 254);
    add(s, "red-viper/configs/b.ini", 1, 1);
    CHECK_EQ_INT(fs_keep_plan_build(cfg_for(a), st, 0, new_scan(), s, FS_LANG_EN, p), FS_KEEP_PLAN_OK);
    CHECK(fs_state_set_kept(st, "sdmc:/other/zz", h));
    CHECK_EQ_INT(fs_keep_plan_build(cfg_for(a), st, 0, new_scan(), s, FS_LANG_EN, p), FS_KEEP_PLAN_RECORDS_FULL);
}

static void test_plan_side_files(void)
{
    fs_app_entry_t a = cloudpoint();
    fs_keep_plan *p = new_plan();
    fs_extras_scan *e = new_scan(), *s = new_scan();
    add(e, "3ds/Cloudpoint/user.key", 1, 1);
    add(e, "3ds/Cloudpoint/user.key.bak", 1, 1);
    add(e, "3ds/Cloudpoint/user.key.tmp", 1, 1);
    add(e, "red-viper/configs/a.ini.bak.old", 1, 1);
    add(e, "red-viper/configs/a.ini", 1, 1);
    add(s, "3ds/Cloudpoint/USER.KEY.BAK", 1, 1);
    add(s, "red-viper/configs/a.ini.tmp", 1, 1);
    add(s, "red-viper/configs/a.ini", 1, 1);
    CHECK_EQ_INT(fs_keep_plan_build(cfg_for(a), new_state(), 0, e, s, FS_LANG_EN, p), FS_KEEP_PLAN_OK);
    CHECK_EQ_INT(p->n, 2);
    CHECK(strcmp(p->items[0].rel, "3ds/Cloudpoint/user.key") == 0);
    CHECK(strcmp(p->items[1].rel, "red-viper/configs/a.ini") == 0);
    /* side files do not count for the post-plan limit: 61 plain + 3 side in the extras (64 entries), 2 SD-only items.
     * Right: 61 + 2 = 63. If the side files were counted: 64 + 2 = 66. */
    e = new_scan();
    s = new_scan();
    for (int i = 0; i < 61; i++) {
        char r[40];
        snprintf(r, sizeof(r), "x/f%02d", i);
        add(e, r, 1, 1);
    }
    add(e, "3ds/Cloudpoint/user.key.bak", 1, 1);
    add(e, "3ds/Cloudpoint/user.key.tmp", 1, 1);
    add(e, "3ds/Cloudpoint/user.key.bak.old", 1, 1);
    CHECK_EQ_INT(e->n, 64);
    add(s, "red-viper/configs/a.ini", 1, 1);
    add(s, "red-viper/configs/b.ini", 1, 1);
    CHECK_EQ_INT(fs_keep_plan_build(cfg_for(a), new_state(), 0, e, s, FS_LANG_EN, p), FS_KEEP_PLAN_OK);
    CHECK_EQ_INT(p->n, 2);
    /* bytes: 3 plain of 4 MiB + a side file of 4 MiB (16 MiB in the scan) + an SD-only item of 1 byte.
     * Right: 12 MiB + 1; with the side file counted: 16 MiB + 1. */
    e = new_scan();
    s = new_scan();
    for (int i = 0; i < 3; i++) {
        char r[40];
        snprintf(r, sizeof(r), "x/f%d", i);
        add(e, r, 4u * 1024 * 1024, 1);
    }
    add(e, "3ds/Cloudpoint/user.key.bak", 4u * 1024 * 1024, 1);
    add(s, "3ds/Cloudpoint/user.key", 1, 1);
    CHECK_EQ_INT(fs_keep_plan_build(cfg_for(a), new_state(), 0, e, s, FS_LANG_EN, p), FS_KEEP_PLAN_OK);
    CHECK_EQ_INT(p->n, 1);
    /* a side file of a file that is not kept is a plain extra */
    e = new_scan();
    add(e, "x/y.bak", 1, 1);
    CHECK_EQ_INT(fs_keep_plan_build(cfg_for(a), new_state(), 0, e, new_scan(), FS_LANG_EN, p), FS_KEEP_PLAN_OK);
    CHECK_EQ_INT(p->n, 0);
}

static void test_plan_no_items(void)
{
    fs_keep_plan *p = new_plan();
    CHECK_EQ_INT(fs_keep_plan_build(cfg_for(cloudpoint()), new_state(), 0, new_scan(), new_scan(), FS_LANG_EN, p), FS_KEEP_PLAN_OK);
    CHECK_EQ_INT(p->n, 0);
    CHECK_EQ_INT(p->saves + p->applies + p->conflicts + p->same, 0);
    CHECK_EQ_INT(p->error[0], 0);
    CHECK_EQ_INT(p->detail[0], 0);
}

static void test_filter_hides_side_files(void)
{
    fs_app_entry_t a = cloudpoint();
    strcpy(a.keep[0], "3ds/C/user.key");
    fs_extras_scan *e = new_scan();
    add(e, "other.txt", 9, 9);
    add(e, "3ds/C/user.key", 1, 1);
    add(e, "3ds/C/user.key.bak", 1, 1);
    add(e, "3ds/C/user.key.tmp", 1, 1);
    add(e, "keep/me.txt", 3, 3);
    add(e, "red-viper/configs/x/y.ini.bak.old", 1, 1);
    add(e, "3ds/C/user.keyx", 1, 1);
    e->truncated = true;
    CHECK_EQ_INT(fs_keep_filter_scan(&a, e), 4);
    CHECK_EQ_INT(e->n, 3);
    CHECK(strcmp(e->files[0].rel, "other.txt") == 0);
    CHECK_EQ_INT(e->files[0].size, 9);
    CHECK_EQ_INT(e->files[0].sha256[0], 9);
    CHECK(strcmp(e->files[1].rel, "keep/me.txt") == 0);
    CHECK_EQ_INT(e->files[1].size, 3);
    CHECK(strcmp(e->files[2].rel, "3ds/C/user.keyx") == 0);
    CHECK(e->truncated);
    CHECK_EQ_INT(fs_keep_filter_scan(&a, e), 0);
    CHECK_EQ_INT(e->n, 3);
}

static void test_zip_skips(void)
{
    fs_app_entry_t a = cloudpoint();
    CHECK(fs_keep_zip_skips(&a, "3ds/Cloudpoint/user.key", true, false));
    CHECK(fs_keep_zip_skips(&a, "3ds/Cloudpoint/user.key", false, true));
    CHECK(fs_keep_zip_skips(&a, "red-viper/configs/a.ini", true, true));
    CHECK(!fs_keep_zip_skips(&a, "3ds/Cloudpoint/user.key", false, false));
    CHECK(!fs_keep_zip_skips(&a, "3ds/Cloudpoint/other", true, true));
}

static void test_effective_action(void)
{
    const fs_keep_choice ch[3] = {FS_KEEP_CHOICE_NONE, FS_KEEP_CHOICE_SAVED, FS_KEEP_CHOICE_CONSOLE};
    for (int c = 0; c < 3; c++) {
        CHECK_EQ_INT(fs_keep_effective_action(FS_KEEP_NONE, ch[c]), FS_KEEP_NONE);
        CHECK_EQ_INT(fs_keep_effective_action(FS_KEEP_SAME, ch[c]), FS_KEEP_NONE);
        CHECK_EQ_INT(fs_keep_effective_action(FS_KEEP_SAVE, ch[c]), FS_KEEP_SAVE);
        CHECK_EQ_INT(fs_keep_effective_action(FS_KEEP_APPLY, ch[c]), FS_KEEP_APPLY);
    }
    CHECK_EQ_INT(fs_keep_effective_action(FS_KEEP_CONFLICT, FS_KEEP_CHOICE_NONE), FS_KEEP_NONE);
    CHECK_EQ_INT(fs_keep_effective_action(FS_KEEP_CONFLICT, FS_KEEP_CHOICE_SAVED), FS_KEEP_APPLY);   /* saved copy wins: extras -> SD */
    CHECK_EQ_INT(fs_keep_effective_action(FS_KEEP_CONFLICT, FS_KEEP_CHOICE_CONSOLE), FS_KEEP_SAVE);  /* this console wins: SD -> extras */
}

static void test_record_sha(void)
{
    fs_keep_item it;
    memset(&it, 0, sizeof(it));
    memset(it.s_sha, 0x11, 32);
    memset(it.e_sha, 0x22, 32);
    const fs_keep_choice ch[3] = {FS_KEEP_CHOICE_NONE, FS_KEEP_CHOICE_SAVED, FS_KEEP_CHOICE_CONSOLE};
    for (int c = 0; c < 3; c++) {
        for (int done = 0; done < 2; done++) {
            it.action = FS_KEEP_SAME; /* always the SD hash, written or not */
            CHECK(fs_keep_record_sha(&it, ch[c], done) == it.s_sha);
            it.action = FS_KEEP_NONE;
            CHECK(fs_keep_record_sha(&it, ch[c], done) == NULL);
            it.action = FS_KEEP_SAVE;
            CHECK(fs_keep_record_sha(&it, ch[c], done) == (done ? it.s_sha : NULL));
            it.action = FS_KEEP_APPLY;
            CHECK(fs_keep_record_sha(&it, ch[c], done) == (done ? it.e_sha : NULL));
            it.action = FS_KEEP_CONFLICT;
            const uint8_t *want = !done ? NULL : ch[c] == FS_KEEP_CHOICE_SAVED ? it.e_sha : ch[c] == FS_KEEP_CHOICE_CONSOLE ? it.s_sha : NULL;
            CHECK(fs_keep_record_sha(&it, ch[c], done) == want);
        }
    }
}

static void test_conflicts_match(void)
{
    static fs_keep_plan p;
    memset(&p, 0, sizeof(p));
    const char *names[6] = {"a", "b", "c", "d", "e", "f"};
    p.n = 6;
    for (size_t k = 0; k < 6; k++) {
        strcpy(p.items[k].rel, names[k]);
        p.items[k].action = FS_KEEP_SAVE;
    }
    p.items[1].action = p.items[3].action = FS_KEEP_CONFLICT; /* conflicts: b, d */
    char asked[4][96];
    memset(asked, 0, sizeof(asked));
    strcpy(asked[0], "b");
    strcpy(asked[1], "d");
    CHECK(fs_keep_conflicts_match(&p, 2, asked, 2));
    strcpy(asked[0], "d");
    strcpy(asked[1], "b");
    CHECK(fs_keep_conflicts_match(&p, 2, asked, 2)); /* order does not matter */
    CHECK(!fs_keep_conflicts_match(&p, 3, asked, 3)); /* another count */
    CHECK(!fs_keep_conflicts_match(&p, 1, asked, 1)); /* another count */
    strcpy(asked[1], "c");
    CHECK(!fs_keep_conflicts_match(&p, 2, asked, 2)); /* a listed name is no longer a conflict */
    strcpy(asked[1], "b");
    strcpy(asked[0], "x");
    CHECK(!fs_keep_conflicts_match(&p, 2, asked, 2)); /* a conflict was not on the list */
    p.items[1].action = FS_KEEP_SAVE;
    strcpy(asked[0], "d");
    CHECK(fs_keep_conflicts_match(&p, 1, asked, 1)); /* one conflict, d, listed */
    p.items[1].action = FS_KEEP_CONFLICT;
    /* more than four asked: only the first four are known, the count and those four must hold */
    for (size_t k = 0; k < 6; k++) {
        p.items[k].action = FS_KEEP_CONFLICT;
    }
    strcpy(asked[0], "a");
    strcpy(asked[1], "b");
    strcpy(asked[2], "c");
    strcpy(asked[3], "d");
    CHECK(fs_keep_conflicts_match(&p, 6, asked, 4));
    CHECK(!fs_keep_conflicts_match(&p, 5, asked, 4));
    strcpy(asked[3], "zz");
    CHECK(!fs_keep_conflicts_match(&p, 6, asked, 4));
    /* a name cut at 95 bytes still matches its full spelling */
    memset(&p, 0, sizeof(p));
    p.n = 1;
    p.items[0].action = FS_KEEP_CONFLICT;
    memset(p.items[0].rel, 'q', 120);
    memset(asked[0], 0, sizeof(asked[0]));
    memset(asked[0], 'q', 95);
    CHECK(fs_keep_conflicts_match(&p, 1, asked, 1));
    asked[0][94] = 'r';
    CHECK(!fs_keep_conflicts_match(&p, 1, asked, 1));
}

static void test_extras_target_case(void)
{
    static fs_config_t cfg;
    memset(&cfg, 0, sizeof(cfg));
    cfg.napps = 1;
    cfg.apps[0] = cloudpoint();
    CHECK(fs_keep_extras_target_ok(&cfg, 0, EX "CloudPoint/3ds/Cloudpoint/user.key")); /* FAT: the section's case does not matter */
}

int main(void)
{
    test_decide_table();
    test_decide_both_changed();
    test_path_ok();
    test_covers();
    test_extras_target();
    test_extras_target_case();
    test_effective_action();
    test_record_sha();
    test_conflicts_match();
    test_prune_records();
    test_plan_pairs();
    test_plan_folder();
    test_plan_base_record();
    test_plan_case();
    test_plan_over_budget();
    test_plan_too_big();
    test_plan_after_budget();
    test_plan_result_size();
    test_plan_deep_odd();
    test_plan_bad_path();
    test_plan_forbidden();
    test_plan_records_full();
    test_plan_side_files();
    test_plan_no_items();
    test_filter_hides_side_files();
    test_zip_skips();
    return CHECK_DONE();
}
