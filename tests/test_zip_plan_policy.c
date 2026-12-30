/* fs_extras_plan_build_ex: the actions a zip app's files get, decided by fs_gm9_decide against the hashes FirmSync
 * wrote last time (docs/superpowers/specs/2026-12-10-zip-apps-design.md, table "File on the SD"). */
#include <stdio.h>
#include <string.h>

#include "check.h"
#include "core/extras.h"

typedef struct {
    const char *path;
    const char *content;
} sd_file;

typedef struct {
    sd_file files[8];
    size_t n;
} fake_sd;

static void sha_of(const char *t, uint8_t out[FS_SHA256_SIZE])
{
    fs_sha256((const uint8_t *)t, strlen(t), out);
}

static bool disk_fn(const char *path, bool want_hash, fs_extras_disk_info *info, void *ctx)
{
    const fake_sd *d = ctx;
    memset(info, 0, sizeof(*info));
    for (size_t i = 0; i < d->n; i++) {
        const size_t n = strlen(path);
        if (strncmp(d->files[i].path, path, n) == 0 && d->files[i].path[n] == '/') { /* a folder of a file that exists exists */
            info->exists = info->is_dir = true;
        }
        if (strcmp(d->files[i].path, path) == 0) {
            info->exists = true;
            if (want_hash) {
                sha_of(d->files[i].content, info->sha256);
            }
        }
    }
    return true;
}

typedef struct {
    const char *path;
    const char *content; /* what FirmSync wrote there last time */
    uint8_t sha[FS_SHA256_SIZE];
} prev_rec;

typedef struct {
    prev_rec recs[4];
    size_t n;
} prev_set;

static const uint8_t *prev_fn(const char *dest, void *ctx)
{
    prev_set *p = ctx;
    for (size_t i = 0; i < p->n; i++) {
        if (strcmp(p->recs[i].path, dest) == 0) {
            sha_of(p->recs[i].content, p->recs[i].sha);
            return p->recs[i].sha;
        }
    }
    return NULL;
}

static fs_config_t cfg;
static fs_state_t st;
static fs_extras_scan scan;
static fs_extras_plan plan;

static void begin(void)
{
    fs_config_defaults(&cfg);
    fs_state_init(&st);
    memset(&scan, 0, sizeof(scan));
}

static void add(const char *rel, const char *content)
{
    fs_extra_file *f = &scan.files[scan.n++];
    snprintf(f->rel, sizeof(f->rel), "%s", rel);
    f->size = strlen(content);
    sha_of(content, f->sha256);
}

static void test_each_row_of_the_table(void)
{
    begin();
    add("3ds/nimbus/update/missing.ips", "new");
    add("3ds/nimbus/update/same.ips", "same");
    add("3ds/nimbus/update/mine.ips", "v2");
    add("3ds/nimbus/update/edited.ips", "v2");
    add("3ds/nimbus/update/before.ips", "v2");
    fake_sd sd = {{{"sdmc:/3ds/nimbus/update/same.ips", "same"},
                   {"sdmc:/3ds/nimbus/update/mine.ips", "v1"},
                   {"sdmc:/3ds/nimbus/update/edited.ips", "user edit"},
                   {"sdmc:/3ds/nimbus/update/before.ips", "something else"}},
                  4};
    /* FirmSync wrote v1 at mine.ips and edited.ips; nothing at before.ips */
    prev_set rec = {{{"sdmc:/3ds/nimbus/update/mine.ips", "v1", {0}}, {"sdmc:/3ds/nimbus/update/edited.ips", "v1", {0}}}, 2};
    CHECK_EQ_INT(fs_extras_plan_build_ex(&cfg, &st, false, &scan, disk_fn, &sd, prev_fn, &rec, FS_LANG_EN, &plan), FS_EXTRAS_OK);
    CHECK_EQ_INT(plan.n, 5);
    CHECK_EQ_INT(plan.items[0].action, FS_EXTRA_WRITE);   /* missing -> copy */
    CHECK_EQ_INT(plan.items[1].action, FS_EXTRA_SKIP);    /* identical -> skip */
    CHECK_EQ_INT(plan.items[2].action, FS_EXTRA_REPLACE); /* unchanged since FirmSync wrote it -> overwrite (.bak) */
    CHECK_EQ_STR(plan.items[2].target, "sdmc:/3ds/nimbus/update/mine.ips");
    CHECK_EQ_INT(plan.items[3].action, FS_EXTRA_NEW);     /* the user changed it -> .new */
    CHECK_EQ_STR(plan.items[3].target, "sdmc:/3ds/nimbus/update/edited.ips.new");
    CHECK_EQ_INT(plan.items[4].action, FS_EXTRA_NEW);     /* there before FirmSync and different -> .new */
    CHECK_EQ_INT(plan.writes, 1);
    CHECK_EQ_INT(plan.replaced, 1);
    CHECK_EQ_INT(plan.conflicts, 2);
    CHECK_EQ_INT(plan.skipped, 1);
}

static void test_the_record_belongs_to_the_destination(void)
{
    begin();
    add("3ds/a/x.bin", "v2");
    fake_sd sd = {{{"sdmc:/3ds/a/x.bin", "v1"}}, 1};
    /* a record for ANOTHER path says nothing about this file */
    prev_set rec = {{{"sdmc:/3ds/a/y.bin", "v1", {0}}}, 1};
    CHECK_EQ_INT(fs_extras_plan_build_ex(&cfg, &st, false, &scan, disk_fn, &sd, prev_fn, &rec, FS_LANG_EN, &plan), FS_EXTRAS_OK);
    CHECK_EQ_INT(plan.items[0].action, FS_EXTRA_NEW);
}

static void test_fresh_does_not_override_the_policy_in_prev_mode(void)
{
    begin();
    add("3ds/a/x.bin", "v2");
    fake_sd sd = {{{"sdmc:/3ds/a/x.bin", "v1"}}, 1};
    prev_set rec = {{{"sdmc:/3ds/a/other", "x", {0}}}, 1};
    /* `fresh` is the extras' rule ("an install replaces"); a zip app never uses it */
    CHECK_EQ_INT(fs_extras_plan_build_ex(&cfg, &st, true, &scan, disk_fn, &sd, prev_fn, &rec, FS_LANG_EN, &plan), FS_EXTRAS_OK);
    CHECK_EQ_INT(plan.items[0].action, FS_EXTRA_NEW);
}

static void test_without_a_lookup_the_old_rules_hold(void)
{
    begin();
    add("3ds/a/x.bin", "v2");
    fake_sd sd = {{{"sdmc:/3ds/a/x.bin", "v1"}}, 1};
    CHECK_EQ_INT(fs_extras_plan_build_ex(&cfg, &st, true, &scan, disk_fn, &sd, NULL, NULL, FS_LANG_EN, &plan), FS_EXTRAS_OK);
    CHECK_EQ_INT(plan.items[0].action, FS_EXTRA_REPLACE);
    CHECK_EQ_INT(fs_extras_plan_build(&cfg, &st, false, &scan, disk_fn, &sd, FS_LANG_EN, &plan), FS_EXTRAS_OK);
    CHECK_EQ_INT(plan.items[0].action, FS_EXTRA_NEW);
}

int main(void)
{
    test_each_row_of_the_table();
    test_the_record_belongs_to_the_destination();
    test_fresh_does_not_override_the_policy_in_prev_mode();
    test_without_a_lookup_the_old_rules_hold();
    return CHECK_DONE();
}
