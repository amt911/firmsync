#include <stdlib.h>
#include <string.h>

#include "check.h"
#include "core/extras.h"

/* ---- a fake SD: files (with hashes) and folders that exist ---- */
typedef struct {
    const char *path;
    bool is_dir;
    uint8_t sha[FS_SHA256_SIZE];
} disk_entry;

typedef struct {
    disk_entry entries[16];
    size_t n;
    const char *unreadable; /* a path that cannot be read */
    int asked;
} fake_disk;

static void sha_of(const char *text, uint8_t out[FS_SHA256_SIZE])
{
    fs_sha256((const uint8_t *)text, strlen(text), out);
}

static void disk_add(fake_disk *d, const char *path, const char *content)
{
    d->entries[d->n].path = path;
    d->entries[d->n].is_dir = false;
    sha_of(content, d->entries[d->n].sha);
    d->n++;
}

static void disk_dir(fake_disk *d, const char *path)
{
    d->entries[d->n].path = path;
    d->entries[d->n].is_dir = true;
    d->n++;
}

static bool disk_fn(const char *path, bool want_hash, fs_extras_disk_info *info, void *ctx)
{
    fake_disk *d = ctx;
    d->asked++;
    if (d->unreadable != NULL && strcmp(path, d->unreadable) == 0) {
        return false;
    }
    memset(info, 0, sizeof(*info));
    const size_t un = strlen(path);
    if (d->unreadable != NULL && strncmp(d->unreadable, path, un) == 0 && d->unreadable[un] == '/') {
        info->exists = info->is_dir = true; /* the folder of a place that cannot be read */
    }
    for (size_t i = 0; i < d->n; i++) {
        size_t n = strlen(path);
        if (strncmp(d->entries[i].path, path, n) == 0 && d->entries[i].path[n] == '/') { /* a folder of something that exists exists */
            info->exists = info->is_dir = true;
        }
        if (strcmp(d->entries[i].path, path) == 0) {
            info->exists = true;
            info->is_dir = d->entries[i].is_dir;
            if (want_hash && !info->is_dir) {
                memcpy(info->sha256, d->entries[i].sha, FS_SHA256_SIZE);
            }
        }
    }
    return true;
}

static void scan_add(fs_extras_scan *s, const char *rel, const char *content)
{
    fs_extra_file *f = &s->files[s->n++];
    snprintf(f->rel, sizeof(f->rel), "%s", rel);
    f->size = strlen(content);
    sha_of(content, f->sha256);
}

static fs_config_t cfg;
static fs_state_t state;

static void setup(void)
{
    fs_config_defaults(&cfg);
    memset(&cfg.apps, 0, sizeof(cfg.apps));
    cfg.napps = 1;
    snprintf(cfg.apps[0].name, sizeof(cfg.apps[0].name), "Anemone3DS");
    snprintf(cfg.apps[0].path, sizeof(cfg.apps[0].path), "sdmc:/3ds/Anemone3DS.3dsx");
    cfg.apps[0].format = FS_APP_FMT_3DSX;
    fs_state_init(&state);
}

static void st_add_release(fs_state_t *st, const char *rel)
{
    snprintf(st->gm9_release[st->ngm9_release].path, sizeof(st->gm9_release[0].path), "%s", rel);
    st->ngm9_release++;
}

/* ---- destination rules ---- */
#define DEST(path, want)                                                                                \
    do {                                                                                                \
        fs_extras_dest_result got_ = fs_extras_dest_check(&cfg, &state, path);                                  \
        if (got_ != (want))                                                                             \
            fprintf(stderr, "  dest \"%s\": expected %d, got %d\n", (path) != NULL ? (path) : "(null)", (int)(want), (int)got_); \
        CHECK_EQ_INT(got_, want);                                                                       \
    } while (0)

static void test_dest_rules(void)
{
    setup();
    /* allowed: anywhere on the SD, including 3ds/, gm9/ and luma/plugins/ */
    DEST("sdmc:/3ds/Anemone3DS/config.json", FS_EXTRAS_DEST_OK);
    DEST("sdmc:/gm9/scripts/mine.gm9", FS_EXTRAS_DEST_OK);
    DEST("sdmc:/luma/plugins/00040000/game.3gx", FS_EXTRAS_DEST_OK);
    DEST("sdmc:/luma/config.ini.new", FS_EXTRAS_DEST_OK); /* not the file itself */
    DEST("sdmc:/boot.firm2", FS_EXTRAS_DEST_OK);
    DEST("sdmc:/3ds/firmsync2/x", FS_EXTRAS_DEST_OK);     /* a folder that only starts like FirmSync's */
    DEST("sdmc:/luma/payloads2/x", FS_EXTRAS_DEST_OK);
    DEST("sdmc:/Nintendo 3DS2/x", FS_EXTRAS_DEST_OK);
    DEST("sdmc:/3ds/Other.3dsx", FS_EXTRAS_DEST_OK);
    /* forbidden: the boot files */
    DEST("sdmc:/boot.firm", FS_EXTRAS_DEST_BOOT);
    DEST("sdmc:/BOOT.FIRM", FS_EXTRAS_DEST_BOOT); /* FAT is case-insensitive */
    DEST("sdmc:/boot.3dsx", FS_EXTRAS_DEST_BOOT);
    DEST("sdmc:/Boot.3dsx", FS_EXTRAS_DEST_BOOT);
    /* luma's config, payloads, FirmSync's folder, the console's data */
    DEST("sdmc:/luma/config.ini", FS_EXTRAS_DEST_LUMA_CONFIG);
    DEST("sdmc:/LUMA/Config.ini", FS_EXTRAS_DEST_LUMA_CONFIG);
    DEST("sdmc:/luma/payloads/GodMode9.firm", FS_EXTRAS_DEST_PAYLOADS);
    DEST("sdmc:/luma/PAYLOADS/x.firm", FS_EXTRAS_DEST_PAYLOADS);
    DEST("sdmc:/luma/payloads", FS_EXTRAS_DEST_PAYLOADS); /* a file named like the folder */
    DEST("sdmc:/3ds/firmsync/state.json", FS_EXTRAS_DEST_FIRMSYNC);
    DEST("sdmc:/3ds/FirmSync/extras/App/x", FS_EXTRAS_DEST_FIRMSYNC);
    DEST("sdmc:/3ds/firmsync", FS_EXTRAS_DEST_FIRMSYNC);
    DEST("sdmc:/Nintendo 3DS/ID0/ID1/title/x", FS_EXTRAS_DEST_NINTENDO);
    DEST("sdmc:/NINTENDO 3DS/x", FS_EXTRAS_DEST_NINTENDO);
    DEST("sdmc:/Nintendo 3DS", FS_EXTRAS_DEST_NINTENDO);
    /* what config.ini says Luma and GodMode9 own */
    DEST("sdmc:/config/ssl/cacert.pem", FS_EXTRAS_DEST_CONFIG_FILE);
    DEST("sdmc:/CONFIG/SSL/cacert.PEM", FS_EXTRAS_DEST_CONFIG_FILE);
    snprintf(cfg.luma.cacert_path, sizeof(cfg.luma.cacert_path), "sdmc:/ssl/mine.pem");
    DEST("sdmc:/ssl/mine.pem", FS_EXTRAS_DEST_CONFIG_FILE);
    DEST("sdmc:/config/ssl/cacert.pem", FS_EXTRAS_DEST_OK); /* only the configured one */
    snprintf(cfg.luma.boot3dsx_path, sizeof(cfg.luma.boot3dsx_path), "sdmc:/3ds/Menu.3dsx");
    DEST("sdmc:/3ds/Menu.3dsx", FS_EXTRAS_DEST_CONFIG_FILE);
    snprintf(cfg.luma.sd_path, sizeof(cfg.luma.sd_path), "sdmc:/alt/luma.firm");
    DEST("sdmc:/alt/luma.firm", FS_EXTRAS_DEST_CONFIG_FILE);
    snprintf(cfg.gm9.sd_payload_path, sizeof(cfg.gm9.sd_payload_path), "sdmc:/alt/gm9.firm");
    DEST("sdmc:/alt/gm9.firm", FS_EXTRAS_DEST_CONFIG_FILE);
    /* an app's install path: this app's own .3dsx and another app's, any case */
    DEST("sdmc:/3ds/Anemone3DS.3dsx", FS_EXTRAS_DEST_APP_PATH);
    DEST("sdmc:/3ds/ANEMONE3DS.3DSX", FS_EXTRAS_DEST_APP_PATH);
    cfg.napps = 2;
    snprintf(cfg.apps[1].name, sizeof(cfg.apps[1].name), "FBI");
    snprintf(cfg.apps[1].path, sizeof(cfg.apps[1].path), "sdmc:/3ds/FBI/FBI.3dsx");
    cfg.apps[1].format = FS_APP_FMT_BOTH;
    DEST("sdmc:/3ds/FBI/FBI.3dsx", FS_EXTRAS_DEST_APP_PATH);
    /* a CIA-only app has no .3dsx path: its (default) path is not reserved */
    snprintf(cfg.apps[1].path, sizeof(cfg.apps[1].path), "sdmc:/3ds/Cia.3dsx");
    cfg.apps[1].format = FS_APP_FMT_CIA;
    DEST("sdmc:/3ds/Cia.3dsx", FS_EXTRAS_DEST_OK);
    /* bad paths */
    DEST("/3ds/x", FS_EXTRAS_DEST_BAD_PATH);
    DEST("sdmc:/3ds/../boot.firm", FS_EXTRAS_DEST_BAD_PATH);
    DEST("", FS_EXTRAS_DEST_BAD_PATH);
    DEST(NULL, FS_EXTRAS_DEST_BAD_PATH);
    /* messages in both languages for every outcome */
    for (int r = 1; r <= FS_EXTRAS_DEST_GM9_FILE; r++) {
        CHECK(strlen(fs_extras_dest_message((fs_extras_dest_result)r, FS_LANG_EN)) > 8);
        CHECK(strcmp(fs_extras_dest_message((fs_extras_dest_result)r, FS_LANG_EN), fs_extras_dest_message((fs_extras_dest_result)r, FS_LANG_ES)) != 0);
    }
}

/* ---- plans ---- */
static fs_extras_scan *new_scan(void)
{
    fs_extras_scan *s = calloc(1, sizeof(*s));
    CHECK(s != NULL);
    return s;
}

static void expect_plan_error(const fs_extras_scan *s, bool fresh, fs_extras_result want, const char *needle, fake_disk *d)
{
    static fs_extras_plan plan;
    memset(&plan, 0, sizeof(plan));
    fs_extras_result r = fs_extras_plan_build(&cfg, &state, fresh, s, disk_fn, d, FS_LANG_EN, &plan);
    if (r != want) {
        fprintf(stderr, "  expected result %d, got %d (%s)\n", (int)want, (int)r, plan.error);
    }
    CHECK_EQ_INT(r, want);
    CHECK_EQ_INT(plan.n, 0); /* nothing is planned when refused */
    CHECK_EQ_INT(fs_extras_to_write(&plan), 0);
    if (needle != NULL && strstr(plan.detail, needle) == NULL) {
        fprintf(stderr, "  detail \"%s\" does not mention \"%s\"\n", plan.detail, needle);
        CHECK(false);
    }
    CHECK(strlen(plan.error) < sizeof(plan.error)); /* a short line, cut to its buffer */
    CHECK(strstr(plan.detail, plan.error) == plan.detail);
}

static void test_install_plan(void)
{
    setup();
    fs_extras_scan *s = new_scan();
    scan_add(s, "3ds/Anemone3DS/config.json", "cfg-v2");
    scan_add(s, "gm9/scripts/mine.gm9", "script");
    scan_add(s, "3ds/Anemone3DS/themes.txt", "same");
    scan_add(s, "luma/plugins/p.3gx", "plugin");
    fake_disk d = {0};
    disk_add(&d, "sdmc:/3ds/Anemone3DS/config.json", "cfg-v1"); /* differs */
    disk_add(&d, "sdmc:/3ds/Anemone3DS/themes.txt", "same");    /* identical */
    static fs_extras_plan plan;
    CHECK_EQ_INT(fs_extras_plan_build(&cfg, &state, true, s, disk_fn, &d, FS_LANG_EN, &plan), FS_EXTRAS_OK);
    CHECK_EQ_INT(plan.n, 4);
    /* install: written, replaced, skipped, written -- in scan order */
    CHECK_EQ_INT(plan.items[0].action, FS_EXTRA_REPLACE);
    CHECK_EQ_STR(plan.items[0].dest, "sdmc:/3ds/Anemone3DS/config.json");
    CHECK_EQ_STR(plan.items[0].target, "sdmc:/3ds/Anemone3DS/config.json");
    CHECK_EQ_INT(plan.items[1].action, FS_EXTRA_WRITE);
    CHECK_EQ_STR(plan.items[1].target, "sdmc:/gm9/scripts/mine.gm9");
    CHECK_EQ_INT(plan.items[2].action, FS_EXTRA_SKIP);
    CHECK_EQ_STR(plan.items[2].target, "");
    CHECK_EQ_INT(plan.items[3].action, FS_EXTRA_WRITE);
    CHECK_EQ_INT(plan.writes, 2);
    CHECK_EQ_INT(plan.replaced, 1);
    CHECK_EQ_INT(plan.conflicts, 0);
    CHECK_EQ_INT(plan.skipped, 1);
    CHECK_EQ_INT(fs_extras_to_write(&plan), 3);
    CHECK_EQ_INT(plan.items[0].size, 6);
    CHECK_EQ_MEM(plan.items[0].sha256, s->files[0].sha256, FS_SHA256_SIZE);
    CHECK_EQ_STR(plan.error, "");
    free(s);
}

static void test_update_plan(void)
{
    setup();
    fs_extras_scan *s = new_scan();
    scan_add(s, "3ds/Anemone3DS/config.json", "cfg-v2");
    scan_add(s, "gm9/scripts/mine.gm9", "script");
    scan_add(s, "3ds/Anemone3DS/themes.txt", "same");
    fake_disk d = {0};
    disk_add(&d, "sdmc:/3ds/Anemone3DS/config.json", "cfg-user-edited"); /* differs: kept, extra goes to .new */
    disk_add(&d, "sdmc:/3ds/Anemone3DS/themes.txt", "same");
    static fs_extras_plan plan;
    CHECK_EQ_INT(fs_extras_plan_build(&cfg, &state, false, s, disk_fn, &d, FS_LANG_EN, &plan), FS_EXTRAS_OK);
    CHECK_EQ_INT(plan.n, 3);
    CHECK_EQ_INT(plan.items[0].action, FS_EXTRA_NEW);
    CHECK_EQ_STR(plan.items[0].dest, "sdmc:/3ds/Anemone3DS/config.json");
    CHECK_EQ_STR(plan.items[0].target, "sdmc:/3ds/Anemone3DS/config.json.new");
    CHECK_EQ_INT(plan.items[1].action, FS_EXTRA_WRITE); /* missing: written */
    CHECK_EQ_STR(plan.items[1].target, "sdmc:/gm9/scripts/mine.gm9");
    CHECK_EQ_INT(plan.items[2].action, FS_EXTRA_SKIP);
    CHECK_EQ_INT(plan.writes, 1);
    CHECK_EQ_INT(plan.replaced, 0); /* an update never replaces */
    CHECK_EQ_INT(plan.conflicts, 1);
    CHECK_EQ_INT(plan.skipped, 1);
    CHECK_EQ_INT(fs_extras_to_write(&plan), 2);
    /* an update where nothing differs and nothing is missing */
    fake_disk d2 = {0};
    disk_add(&d2, "sdmc:/3ds/Anemone3DS/config.json", "cfg-v2");
    disk_add(&d2, "sdmc:/gm9/scripts/mine.gm9", "script");
    disk_add(&d2, "sdmc:/3ds/Anemone3DS/themes.txt", "same");
    CHECK_EQ_INT(fs_extras_plan_build(&cfg, &state, false, s, disk_fn, &d2, FS_LANG_EN, &plan), FS_EXTRAS_OK);
    CHECK_EQ_INT(plan.skipped, 3);
    CHECK_EQ_INT(fs_extras_to_write(&plan), 0);
    /* an empty folder: an empty plan */
    s->n = 0;
    CHECK_EQ_INT(fs_extras_plan_build(&cfg, &state, true, s, disk_fn, &d2, FS_LANG_EN, &plan), FS_EXTRAS_OK);
    CHECK_EQ_INT(plan.n, 0);
    free(s);
}

static void test_limits(void)
{
    setup();
    fake_disk d = {0};
    fs_extras_scan *s = new_scan();
    static fs_extras_plan plan;
    /* exactly 64 files: fine */
    for (int i = 0; i < FS_EXTRAS_MAX_FILES; i++) {
        char rel[40];
        snprintf(rel, sizeof(rel), "3ds/A/f%d.txt", i);
        scan_add(s, rel, "x");
    }
    CHECK_EQ_INT(fs_extras_plan_build(&cfg, &state, true, s, disk_fn, &d, FS_LANG_EN, &plan), FS_EXTRAS_OK);
    CHECK_EQ_INT(plan.n, FS_EXTRAS_MAX_FILES);
    /* 65 files: refused, nothing planned */
    scan_add(s, "3ds/A/one-more.txt", "x");
    expect_plan_error(s, true, FS_EXTRAS_TOO_MANY, "64", &d);
    s->n = FS_EXTRAS_MAX_FILES;
    s->truncated = true; /* the listing stopped early */
    expect_plan_error(s, true, FS_EXTRAS_TOO_MANY, "64", &d);
    free(s);

    /* size: 16 MiB in total is fine, one byte more is not; one file may be 4 MiB, not a byte more */
    s = new_scan();
    for (int i = 0; i < 5; i++) {
        char rel[24];
        snprintf(rel, sizeof(rel), "3ds/A/f%d.bin", i);
        scan_add(s, rel, "x");
    }
    for (int i = 0; i < 4; i++) {
        s->files[i].size = FS_EXTRAS_MAX_FILE_BYTES;
    }
    s->files[3].size = FS_EXTRAS_MAX_FILE_BYTES - 5;
    s->files[4].size = 5;
    CHECK_EQ_INT(fs_extras_plan_build(&cfg, &state, true, s, disk_fn, &d, FS_LANG_EN, &plan), FS_EXTRAS_OK);
    s->files[4].size = 6;
    expect_plan_error(s, true, FS_EXTRAS_TOO_BIG, "16 MiB", &d);
    s->n = 1;
    s->files[0].size = FS_EXTRAS_MAX_FILE_BYTES;
    CHECK_EQ_INT(fs_extras_plan_build(&cfg, &state, true, s, disk_fn, &d, FS_LANG_EN, &plan), FS_EXTRAS_OK);
    s->files[0].size = FS_EXTRAS_MAX_FILE_BYTES + 1;
    expect_plan_error(s, true, FS_EXTRAS_TOO_BIG, "4 MiB", &d);
    s->n = 2;
    s->files[0].size = 16;
    s->files[1].size = UINT64_MAX; /* a single huge size never wraps a sum into range */
    expect_plan_error(s, true, FS_EXTRAS_TOO_BIG, "4 MiB", &d);
    s->files[0].size = (uint64_t)1 << 63;
    s->files[1].size = 1;
    expect_plan_error(s, true, FS_EXTRAS_TOO_BIG, "4 MiB", &d);
    /* the Spanish line */
    s->files[0].size = FS_EXTRAS_MAX_FILE_BYTES + 1;
    CHECK_EQ_INT(fs_extras_plan_build(&cfg, &state, true, s, disk_fn, &d, FS_LANG_ES, &plan), FS_EXTRAS_TOO_BIG);
    CHECK_EQ_STR(plan.error, "Extras: un archivo pasa de 4 MiB; no se copia nada.");
    free(s);

    /* depth: 8 folders is fine, 9 is not */
    s = new_scan();
    scan_add(s, "a/b/c/d/e/f/g/h/file.txt", "x"); /* 8 folders */
    CHECK_EQ_INT(fs_extras_plan_build(&cfg, &state, true, s, disk_fn, &d, FS_LANG_EN, &plan), FS_EXTRAS_OK);
    s->n = 0;
    scan_add(s, "a/b/c/d/e/f/g/h/i/file.txt", "x"); /* 9 */
    expect_plan_error(s, true, FS_EXTRAS_TOO_DEEP, "8", &d);
    s->n = 0;
    scan_add(s, "file.txt", "x");
    s->too_deep = true; /* the listing met a deeper folder */
    expect_plan_error(s, true, FS_EXTRAS_TOO_DEEP, "8", &d);
    free(s);
}

static const uint8_t *no_record(const char *dest, void *ctx)
{
    (void)dest;
    (void)ctx;
    return NULL;
}

static fs_extras_result zip_plan(const fs_extras_scan *s, fake_disk *d, fs_extras_plan *plan)
{
    return fs_extras_plan_build_ex(&cfg, &state, true, s, disk_fn, d, no_record, NULL, FS_LANG_EN, plan);
}

/* A zip app's files have their own limits: 480 files, 8 MiB each, 32 MiB together. */
static void test_zip_limits(void)
{
    setup();
    fake_disk d = {0};
    static fs_extras_plan plan;
    fs_extras_scan *s = new_scan();
    for (int i = 0; i < 480; i++) {
        char rel[40];
        snprintf(rel, sizeof(rel), "Vapecord/f%d.bin", i);
        scan_add(s, rel, "x");
    }
    CHECK_EQ_INT(zip_plan(s, &d, &plan), FS_EXTRAS_OK);
    CHECK_EQ_INT(plan.n, 480);
    CHECK_EQ_INT(plan.writes, 480);
    scan_add(s, "Vapecord/one-more.bin", "x");
    CHECK_EQ_INT(zip_plan(s, &d, &plan), FS_EXTRAS_TOO_MANY);
    CHECK_EQ_INT(plan.n, 0);
    s->n = 5;
    s->truncated = true;
    CHECK_EQ_INT(zip_plan(s, &d, &plan), FS_EXTRAS_TOO_MANY);
    s->truncated = false;
    for (int i = 0; i < 4; i++) {
        s->files[i].size = 8388608;
    }
    s->n = 4;
    CHECK_EQ_INT(zip_plan(s, &d, &plan), FS_EXTRAS_OK); /* exactly 32 MiB */
    s->n = 5;
    CHECK_EQ_INT(zip_plan(s, &d, &plan), FS_EXTRAS_TOO_BIG); /* one byte more */
    CHECK(strstr(plan.detail, "32 MiB") != NULL);
    s->n = 1;
    s->files[0].size = 8388609;
    CHECK_EQ_INT(zip_plan(s, &d, &plan), FS_EXTRAS_TOO_BIG);
    s->n = 2;
    s->files[0].size = UINT64_MAX;
    CHECK_EQ_INT(zip_plan(s, &d, &plan), FS_EXTRAS_TOO_BIG);
    free(s);
}

/* The lowercase letters of Latin-1 are accepted in a zip; their capitals (FAT may fold them) and everything else are not. */
static void test_zip_names(void)
{
    setup();
    fake_disk d = {0};
    static fs_extras_plan plan;
    static const char *const good[] = {"a/Pav\xc3\xa9 Series.inv", "a/\xc3\xa0", "a/\xc3\xbe", "\xc3\xb1/x"};
    static const char *const bad[] = {"a/Pav\xc3\x89.inv",  "a/\xc3\xb7",     "a/\xc3\xbf", "a/\xc3\x9f", "a/\xc4\xb1", "a/\xc3",
                                      "a/\xe9",          "luma/conf\xc4\xb1g.ini", "a/e\xcc\x81", "a/\xc3\xa9~1", "\xc3\xa9/ x", "a/\xc3\xa9\x80"};
    for (size_t i = 0; i < sizeof(good) / sizeof(good[0]); i++) {
        fs_extras_scan *s = new_scan();
        scan_add(s, good[i], "x");
        CHECK_EQ_INT(zip_plan(s, &d, &plan), FS_EXTRAS_OK);
        free(s);
    }
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
        fs_extras_scan *s = new_scan();
        scan_add(s, bad[i], "x");
        CHECK_EQ_INT(zip_plan(s, &d, &plan), FS_EXTRAS_BAD_PATH);
        free(s);
    }
}

/* In a folder that does not exist nothing else is looked for; what is in one that exists is always seen. */
static void test_a_missing_folder_saves_the_looks_inside_it(void)
{
    setup();
    static fs_extras_plan plan;
    fake_disk d = {0};
    disk_dir(&d, "sdmc:/a");
    disk_dir(&d, "sdmc:/a/old");
    disk_add(&d, "sdmc:/a/old/1", "theirs");
    fs_extras_scan *s = new_scan();
    scan_add(s, "a/new/1", "x");
    scan_add(s, "a/new/2", "x");
    CHECK_EQ_INT(zip_plan(s, &d, &plan), FS_EXTRAS_OK);
    CHECK_EQ_INT(plan.writes, 2);
    CHECK_EQ_INT(d.asked, 2); /* a, a/new */
    scan_add(s, "a/old/1", "x");
    CHECK_EQ_INT(zip_plan(s, &d, &plan), FS_EXTRAS_OK);
    CHECK_EQ_INT(plan.writes, 2);
    CHECK_EQ_INT(plan.conflicts, 1); /* not taken for missing after a missing folder */
    free(s);
}

/* A folder is looked at once for the files in a row that live in it, and again after a file from elsewhere. */
static void test_a_file_where_a_folder_goes_is_seen_in_every_order(void)
{
    setup();
    static fs_extras_plan plan;
    static const char *const rels[3][3] = {{"a/b/1", "a/b/2", "a/c/3"}, {"a/c/3", "a/b/1", "a/b/2"}, {"a/1", "a/c/3", "a/b/2"}};
    for (int k = 0; k < 3; k++) {
        fake_disk d = {0};
        disk_add(&d, "sdmc:/a/c", "a file");
        fs_extras_scan *s = new_scan();
        for (int i = 0; i < 3; i++) {
            scan_add(s, rels[k][i], "x");
        }
        CHECK_EQ_INT(zip_plan(s, &d, &plan), FS_EXTRAS_BLOCKED);
        free(s);
    }
    fake_disk d = {0};
    disk_dir(&d, "sdmc:/a");
    disk_dir(&d, "sdmc:/a/b");
    fs_extras_scan *s = new_scan();
    scan_add(s, "a/b/1", "x");
    CHECK_EQ_INT(zip_plan(s, &d, &plan), FS_EXTRAS_OK);
    int one = d.asked;
    d.asked = 0;
    scan_add(s, "a/b/2", "x");
    CHECK_EQ_INT(zip_plan(s, &d, &plan), FS_EXTRAS_OK);
    CHECK_EQ_INT(d.asked, one + one - 2); /* the second one asks for everything but its two folders */
    free(s);
}

static void test_bad_paths(void)
{
    setup();
    fake_disk d = {0};
    static const char *const bad[] = {
        "3ds/../boot.firm", "../x", "/abs/x", "a//b", "a/./b", "3ds/App/", "a\\b", "3ds/a:b", "a/b*c", "", "3ds/a ", "3ds/a.",
    };
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
        fs_extras_scan *s = new_scan();
        scan_add(s, "3ds/ok.txt", "x");
        scan_add(s, bad[i], "x");
        expect_plan_error(s, true, FS_EXTRAS_BAD_PATH, bad[i][0] != '\0' ? bad[i] : "empty", &d);
        free(s);
    }
    /* a name too long for the safe write's .bak.old next to it */
    fs_extras_scan *s = new_scan();
    char longrel[FS_PATH_MAX];
    memset(longrel, 'a', sizeof(longrel));
    longrel[FS_PATH_MAX - 1 - 6 - 8] = '\0'; /* "sdmc:/" + rel + ".bak.old" == 255: fits */
    scan_add(s, longrel, "x");
    static fs_extras_plan plan;
    CHECK_EQ_INT(fs_extras_plan_build(&cfg, &state, true, s, disk_fn, &d, FS_LANG_EN, &plan), FS_EXTRAS_OK);
    s->n = 0;
    char longer[FS_PATH_MAX + 4];
    memset(longer, 'a', sizeof(longer));
    longer[FS_PATH_MAX - 6 - 8] = '\0'; /* one more: .bak.old no longer fits */
    scan_add(s, longer, "x");
    expect_plan_error(s, true, FS_EXTRAS_BAD_PATH, "too long", &d);
    free(s);
    /* FAT folds non-ASCII letters its own way: only ASCII names are copied */
    static const char *const odd[] = {"3ds/App/configuración.json", "3ds/App/\xc3\xa9", "3ds/\xff/x", "3ds/App/x\x80"};
    for (size_t i = 0; i < sizeof(odd) / sizeof(odd[0]); i++) {
        s = new_scan();
        scan_add(s, odd[i], "x");
        expect_plan_error(s, true, FS_EXTRAS_BAD_PATH, "ASCII", &d);
        free(s);
    }
    /* ~ followed by a digit in any component may be a short-name alias (NINTEN~1) */
    static const char *const tilde[] = {"3ds/NINTEN~1/x", "3ds/App/CONFIG~2.JSO", "3ds/~1", "3ds/a~9b/x", "~0/x"};
    for (size_t i = 0; i < sizeof(tilde) / sizeof(tilde[0]); i++) {
        s = new_scan();
        scan_add(s, tilde[i], "x");
        expect_plan_error(s, false, FS_EXTRAS_BAD_PATH, "~", &d);
        free(s);
    }
    /* ~ alone or before a letter is an ordinary character */
    s = new_scan();
    scan_add(s, "3ds/App/a~b.txt", "x");
    scan_add(s, "3ds/App/tilde~", "x");
    scan_add(s, "3ds/App/~x", "x");
    CHECK_EQ_INT(fs_extras_plan_build(&cfg, &state, true, s, disk_fn, &d, FS_LANG_EN, &plan), FS_EXTRAS_OK);
    free(s);
    /* a leading space in any component: FAT drops it */
    static const char *const space[] = {" 3ds/x", "3ds/ App/x", "3ds/App/ x.txt"};
    for (size_t i = 0; i < sizeof(space) / sizeof(space[0]); i++) {
        s = new_scan();
        scan_add(s, space[i], "x");
        expect_plan_error(s, true, FS_EXTRAS_BAD_PATH, "space", &d);
        free(s);
    }
    s = new_scan();
    scan_add(s, "3ds/My App/a b.txt", "x"); /* inner spaces are fine */
    CHECK_EQ_INT(fs_extras_plan_build(&cfg, &state, true, s, disk_fn, &d, FS_LANG_EN, &plan), FS_EXTRAS_OK);
    free(s);
    s = new_scan();
    scan_add(s, "3ds/App/\xc3\xa9", "x");
    CHECK_EQ_INT(fs_extras_plan_build(&cfg, &state, true, s, disk_fn, &d, FS_LANG_ES, &plan), FS_EXTRAS_BAD_PATH);
    CHECK(strstr(plan.detail, "ASCII sencillos") != NULL);
    free(s);
}

static void test_forbidden_in_plan(void)
{
    setup();
    fake_disk d = {0};
    static const struct {
        const char *rel;
        const char *needle;
    } cases[] = {
        {"boot.firm", "boot"},
        {"Boot.3dsx", "boot"},
        {"luma/config.ini", "luma/config.ini"},
        {"luma/payloads/x.firm", "payloads"},
        {"3ds/firmsync/state.json", "FirmSync"},
        {"Nintendo 3DS/x", "Nintendo 3DS"},
        {"config/ssl/cacert.pem", "config.ini"},
        {"3ds/Anemone3DS.3dsx", "install path"},
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        fs_extras_scan *s = new_scan();
        scan_add(s, "3ds/App/fine.txt", "x"); /* the good ones are not copied either */
        scan_add(s, cases[i].rel, "x");
        expect_plan_error(s, true, FS_EXTRAS_FORBIDDEN, cases[i].rel, &d);
        expect_plan_error(s, false, FS_EXTRAS_FORBIDDEN, cases[i].needle, &d);
        free(s);
    }
    /* Spanish message */
    fs_extras_scan *s = new_scan();
    scan_add(s, "boot.firm", "x");
    static fs_extras_plan plan;
    CHECK_EQ_INT(fs_extras_plan_build(&cfg, &state, true, s, disk_fn, &d, FS_LANG_ES, &plan), FS_EXTRAS_FORBIDDEN);
    CHECK(strstr(plan.error, "no permitido") != NULL);
    CHECK(strstr(plan.detail, "no se sobrescriben") != NULL);
    free(s);
}

static void test_collisions(void)
{
    setup();
    fake_disk d = {0};
    fs_extras_scan *s = new_scan();
    scan_add(s, "3ds/A/x.txt", "1");
    scan_add(s, "3ds/a/X.TXT", "2"); /* the same file on a FAT card */
    expect_plan_error(s, true, FS_EXTRAS_COLLISION, "x.txt", &d);
    free(s);
    static const char *const suffixes[] = {".tmp", ".bak", ".bak.old", ".new"};
    for (size_t i = 0; i < 4; i++) {
        s = new_scan();
        char rel[64];
        scan_add(s, "3ds/A/x.txt", "1");
        snprintf(rel, sizeof(rel), "3ds/A/x.txt%s", suffixes[i]);
        scan_add(s, rel, "2");
        expect_plan_error(s, true, FS_EXTRAS_COLLISION, suffixes[i], &d);
        free(s);
        s = new_scan(); /* the other way round */
        scan_add(s, rel, "2");
        scan_add(s, "3ds/A/x.txt", "1");
        expect_plan_error(s, false, FS_EXTRAS_COLLISION, suffixes[i], &d);
        free(s);
    }
    /* the rule does not depend on what is on the SD: x skipped as identical, its work-file names stay refused */
    for (size_t i = 0; i < 4; i++) {
        char rel[64];
        snprintf(rel, sizeof(rel), "3ds/A/x.txt%s", suffixes[i]);
        s = new_scan();
        scan_add(s, "3ds/A/x.txt", "1");
        scan_add(s, rel, "2");
        fake_disk same = {0};
        disk_add(&same, "sdmc:/3ds/A/x.txt", "1");
        expect_plan_error(s, false, FS_EXTRAS_COLLISION, suffixes[i], &same);
        free(s);
    }
    /* unrelated names that merely share a prefix are fine */
    s = new_scan();
    scan_add(s, "3ds/A/x.txt", "1");
    scan_add(s, "3ds/A/x.txt2", "2");
    scan_add(s, "3ds/A/x.tm", "3");
    static fs_extras_plan plan;
    CHECK_EQ_INT(fs_extras_plan_build(&cfg, &state, true, s, disk_fn, &d, FS_LANG_EN, &plan), FS_EXTRAS_OK);
    free(s);
}

static void test_disk_error(void)
{
    setup();
    fake_disk d = {0};
    d.unreadable = "sdmc:/3ds/A/x.txt";
    fs_extras_scan *s = new_scan();
    scan_add(s, "3ds/A/x.txt", "1");
    expect_plan_error(s, true, FS_EXTRAS_DISK, "x.txt", &d);
    free(s);
    /* the disk is only asked about destinations the rules allow */
    fake_disk d2 = {0};
    s = new_scan();
    scan_add(s, "boot.firm", "1");
    expect_plan_error(s, true, FS_EXTRAS_FORBIDDEN, "boot.firm", &d2);
    CHECK_EQ_INT(d2.asked, 0);
    free(s);
}

static void test_messages(void)
{
    setup();
    fake_disk d = {0};
    fs_extras_scan *s = new_scan();
    static fs_extras_plan plan;
    for (int i = 0; i < FS_EXTRAS_MAX_FILES + 1; i++) {
        char rel[40];
        snprintf(rel, sizeof(rel), "f%d", i);
        scan_add(s, rel, "x");
    }
    CHECK_EQ_INT(fs_extras_plan_build(&cfg, &state, true, s, disk_fn, &d, FS_LANG_ES, &plan), FS_EXTRAS_TOO_MANY);
    CHECK_EQ_STR(plan.error, "Extras: más de 64 archivos; no se copia nada.");
    CHECK_EQ_INT(fs_extras_plan_build(&cfg, &state, true, s, disk_fn, &d, FS_LANG_EN, &plan), FS_EXTRAS_TOO_MANY);
    CHECK_EQ_STR(plan.error, "Extras: more than 64 files; none copied.");
    free(s);
}

/* ---- under gm9/: never replace a different file, never touch what GodMode9's release tracks ---- */
static void test_gm9_policy(void)
{
    setup();
    fs_extras_scan *s = new_scan();
    scan_add(s, "gm9/scripts/mine.gm9", "new");
    scan_add(s, "gm9/other.gm9", "same");
    scan_add(s, "gm9/gone.gm9", "fresh");
    scan_add(s, "3ds/App/c.json", "new");
    fake_disk d = {0};
    disk_add(&d, "sdmc:/gm9/scripts/mine.gm9", "mine-edited");
    disk_add(&d, "sdmc:/gm9/other.gm9", "same");
    disk_add(&d, "sdmc:/3ds/App/c.json", "old");
    static fs_extras_plan plan;
    /* an install replaces a different file outside gm9/, never inside it */
    CHECK_EQ_INT(fs_extras_plan_build(&cfg, &state, true, s, disk_fn, &d, FS_LANG_EN, &plan), FS_EXTRAS_OK);
    CHECK_EQ_INT(plan.items[0].action, FS_EXTRA_NEW);
    CHECK_EQ_STR(plan.items[0].target, "sdmc:/gm9/scripts/mine.gm9.new");
    CHECK_EQ_INT(plan.items[1].action, FS_EXTRA_SKIP);
    CHECK_EQ_INT(plan.items[2].action, FS_EXTRA_WRITE);
    CHECK_EQ_INT(plan.items[3].action, FS_EXTRA_REPLACE);
    CHECK_EQ_INT(plan.conflicts, 1);
    CHECK_EQ_INT(plan.replaced, 1);
    /* the folder is the configured one, with any case */
    snprintf(cfg.gm9.gm9_folder_path, sizeof(cfg.gm9.gm9_folder_path), "sdmc:/GM9x/");
    s->n = 0;
    scan_add(s, "gm9x/a.gm9", "new");
    fake_disk d2 = {0};
    disk_add(&d2, "sdmc:/gm9x/a.gm9", "old");
    CHECK_EQ_INT(fs_extras_plan_build(&cfg, &state, true, s, disk_fn, &d2, FS_LANG_EN, &plan), FS_EXTRAS_OK);
    CHECK_EQ_INT(plan.items[0].action, FS_EXTRA_NEW);
    setup();
    /* a folder that only starts like gm9/ is not gm9/ */
    s->n = 0;
    scan_add(s, "gm9x/a.gm9", "new");
    CHECK_EQ_INT(fs_extras_plan_build(&cfg, &state, true, s, disk_fn, &d2, FS_LANG_EN, &plan), FS_EXTRAS_OK);
    CHECK_EQ_INT(plan.items[0].action, FS_EXTRA_REPLACE);

    /* a destination GodMode9's release tracks is refused, whatever is on the SD */
    setup();
    st_add_release(&state, "scripts/PackGM9.gm9");
    DEST("sdmc:/gm9/scripts/PackGM9.gm9", FS_EXTRAS_DEST_GM9_FILE);
    DEST("sdmc:/GM9/SCRIPTS/packgm9.GM9", FS_EXTRAS_DEST_GM9_FILE); /* FAT: any case */
    DEST("sdmc:/gm9/scripts/other.gm9", FS_EXTRAS_DEST_OK);
    DEST("sdmc:/gm9/PackGM9.gm9", FS_EXTRAS_DEST_OK);
    DEST("sdmc:/other/scripts/PackGM9.gm9", FS_EXTRAS_DEST_OK);
    CHECK_EQ_INT(fs_extras_dest_check(&cfg, NULL, "sdmc:/gm9/scripts/PackGM9.gm9"), FS_EXTRAS_DEST_OK); /* no state: nothing tracked */
    /* the files FirmSync wrote (absolute paths in state.json) too */
    snprintf(state.gm9.files[0].path, sizeof(state.gm9.files[0].path), "sdmc:/gm9/written.gm9");
    state.gm9.nfiles = 1;
    DEST("sdmc:/gm9/WRITTEN.gm9", FS_EXTRAS_DEST_GM9_FILE);
    /* in a plan: refused as forbidden, with the reason in both languages */
    s->n = 0;
    scan_add(s, "gm9/scripts/PackGM9.gm9", "mine");
    expect_plan_error(s, true, FS_EXTRAS_FORBIDDEN, "GodMode9's file", &d2);
    expect_plan_error(s, false, FS_EXTRAS_FORBIDDEN, "GodMode9's file", &d2);
    CHECK_EQ_INT(fs_extras_plan_build(&cfg, &state, true, s, disk_fn, &d2, FS_LANG_ES, &plan), FS_EXTRAS_FORBIDDEN);
    CHECK(strstr(plan.detail, "archivo de GodMode9") != NULL);
    free(s);
}

/* ---- a .new needs room for .new.bak.old ---- */
static void test_new_budget(void)
{
    setup();
    fake_disk d = {0};
    char rel[FS_PATH_MAX], dest[FS_PATH_MAX + 8];
    static fs_extras_plan plan;
    /* dest is "sdmc:/" + rel; dest.new.bak.old must stay under 256 bytes: rel up to 255 - 6 - 12 = 237 */
    for (int len = 237; len <= 238; len++) {
        memset(rel, 'a', sizeof(rel));
        rel[len] = '\0';
        snprintf(dest, sizeof(dest), "sdmc:/%s", rel);
        fs_extras_scan *s = new_scan();
        scan_add(s, rel, "new");
        fake_disk dd = {0};
        disk_add(&dd, dest, "old");
        fs_extras_result r = fs_extras_plan_build(&cfg, &state, false, s, disk_fn, &dd, FS_LANG_EN, &plan);
        if (len == 237) {
            CHECK_EQ_INT(r, FS_EXTRAS_OK);
            CHECK_EQ_INT(plan.items[0].action, FS_EXTRA_NEW);
            CHECK_EQ_INT(strlen(plan.items[0].target) + 8, 255);
        } else {
            CHECK_EQ_INT(r, FS_EXTRAS_BAD_PATH);
            CHECK(strstr(plan.detail, ".new") != NULL);
            CHECK_EQ_INT(plan.n, 0);
        }
        /* an install of the same name replaces it in place and fits (no .new) */
        CHECK_EQ_INT(fs_extras_plan_build(&cfg, &state, true, s, disk_fn, &dd, FS_LANG_EN, &plan), FS_EXTRAS_OK);
        CHECK_EQ_INT(plan.items[0].action, FS_EXTRA_REPLACE);
        /* and an update that only writes a missing file fits too */
        CHECK_EQ_INT(fs_extras_plan_build(&cfg, &state, false, s, disk_fn, &d, FS_LANG_EN, &plan), FS_EXTRAS_OK);
        CHECK_EQ_INT(plan.items[0].action, FS_EXTRA_WRITE);
        free(s);
    }
}

/* ---- the work files of a target belong to nobody else ---- */
static void test_side_collisions(void)
{
    setup();
    static fs_extras_plan plan;
    /* x.new.bak next to x: the .new of a conflicting x uses it as its .bak */
    fs_extras_scan *s = new_scan();
    scan_add(s, "3ds/A/x", "new");
    scan_add(s, "3ds/A/x.new.bak", "other");
    fake_disk d = {0};
    disk_add(&d, "sdmc:/3ds/A/x", "edited");
    expect_plan_error(s, false, FS_EXTRAS_COLLISION, "work file", &d);
    /* the same names are fine while x is not written as a .new (x is absent: no .new) */
    fake_disk empty = {0};
    CHECK_EQ_INT(fs_extras_plan_build(&cfg, &state, false, s, disk_fn, &empty, FS_LANG_EN, &plan), FS_EXTRAS_OK);
    /* ... or while the install replaces x in place */
    CHECK_EQ_INT(fs_extras_plan_build(&cfg, &state, true, s, disk_fn, &d, FS_LANG_EN, &plan), FS_EXTRAS_OK);
    free(s);
    /* every side of the .new, either order, even when the colliding extra itself would be skipped */
    static const char *const sides[] = {".new.tmp", ".new.bak", ".new.bak.old"};
    for (size_t i = 0; i < 3; i++) {
        char rel[64];
        snprintf(rel, sizeof(rel), "3ds/A/x%s", sides[i]);
        char dest[80];
        snprintf(dest, sizeof(dest), "sdmc:/%s", rel);
        for (int order = 0; order < 2; order++) {
            s = new_scan();
            if (order == 0) {
                scan_add(s, "3ds/A/x", "new");
                scan_add(s, rel, "other");
            } else {
                scan_add(s, rel, "other");
                scan_add(s, "3ds/A/x", "new");
            }
            fake_disk d3 = {0};
            disk_add(&d3, "sdmc:/3ds/A/x", "edited");
            disk_add(&d3, dest, "other"); /* identical: would be skipped, still in the way */
            expect_plan_error(s, false, FS_EXTRAS_COLLISION, sides[i], &d3);
            free(s);
        }
    }
    /* the .new case matters only for the file that is written there; the other file's own side files collide as before */
    s = new_scan();
    scan_add(s, "3ds/A/y", "new");
    scan_add(s, "3ds/A/y.new2", "other"); /* not a side file of y.new */
    fake_disk d4 = {0};
    disk_add(&d4, "sdmc:/3ds/A/y", "edited");
    CHECK_EQ_INT(fs_extras_plan_build(&cfg, &state, false, s, disk_fn, &d4, FS_LANG_EN, &plan), FS_EXTRAS_OK);
    free(s);
}

/* ---- the plan looks at what is in the way ---- */
static void test_probes(void)
{
    setup();
    static fs_extras_plan plan;
    fs_extras_scan *s = new_scan();
    scan_add(s, "3ds/A/x.txt", "new");
    /* a folder where the file goes */
    fake_disk d = {0};
    disk_dir(&d, "sdmc:/3ds/A/x.txt");
    expect_plan_error(s, true, FS_EXTRAS_BLOCKED, "folder", &d);
    expect_plan_error(s, false, FS_EXTRAS_BLOCKED, "folder", &d);
    /* a folder where a side file goes */
    static const char *const sides[] = {".tmp", ".bak", ".bak.old"};
    for (size_t i = 0; i < 3; i++) {
        char path[64];
        snprintf(path, sizeof(path), "sdmc:/3ds/A/x.txt%s", sides[i]);
        fake_disk ds = {0};
        disk_dir(&ds, path);
        expect_plan_error(s, true, FS_EXTRAS_BLOCKED, "work file", &ds);
    }
    /* a file with a side-file name is fine (the safe write rotates it) */
    fake_disk df = {0};
    disk_add(&df, "sdmc:/3ds/A/x.txt.bak", "old backup");
    disk_add(&df, "sdmc:/3ds/A/x.txt.tmp", "leftover");
    CHECK_EQ_INT(fs_extras_plan_build(&cfg, &state, true, s, disk_fn, &df, FS_LANG_EN, &plan), FS_EXTRAS_OK);
    /* a file where a parent folder goes, at any depth */
    fake_disk dp = {0};
    disk_add(&dp, "sdmc:/3ds/A", "i am a file");
    expect_plan_error(s, true, FS_EXTRAS_BLOCKED, "folder of this path", &dp);
    fake_disk dq = {0};
    disk_add(&dq, "sdmc:/3ds", "i am a file");
    expect_plan_error(s, false, FS_EXTRAS_BLOCKED, "folder of this path", &dq);
    /* the folders are fine */
    fake_disk dok = {0};
    disk_dir(&dok, "sdmc:/3ds");
    disk_dir(&dok, "sdmc:/3ds/A");
    CHECK_EQ_INT(fs_extras_plan_build(&cfg, &state, true, s, disk_fn, &dok, FS_LANG_EN, &plan), FS_EXTRAS_OK);
    /* a .new target and its side files are looked at too */
    fake_disk dn = {0};
    disk_add(&dn, "sdmc:/3ds/A/x.txt", "edited");
    disk_dir(&dn, "sdmc:/3ds/A/x.txt.new");
    expect_plan_error(s, false, FS_EXTRAS_BLOCKED, "folder", &dn);
    fake_disk dn2 = {0};
    disk_add(&dn2, "sdmc:/3ds/A/x.txt", "edited");
    disk_dir(&dn2, "sdmc:/3ds/A/x.txt.new.bak");
    expect_plan_error(s, false, FS_EXTRAS_BLOCKED, "work file", &dn2);
    /* the side files of a skipped extra are not asked about */
    fake_disk dskip = {0};
    disk_add(&dskip, "sdmc:/3ds/A/x.txt", "new");
    disk_dir(&dskip, "sdmc:/3ds/A/x.txt.bak");
    /* (the dest itself is looked at: its side files too, so a folder there still refuses) */
    expect_plan_error(s, false, FS_EXTRAS_BLOCKED, "work file", &dskip);
    /* a read error on a side file or a parent */
    fake_disk de = {0};
    de.unreadable = "sdmc:/3ds/A/x.txt.bak";
    expect_plan_error(s, true, FS_EXTRAS_DISK, "x.txt", &de);
    fake_disk de2 = {0};
    de2.unreadable = "sdmc:/3ds/A";
    expect_plan_error(s, true, FS_EXTRAS_DISK, "folder above", &de2);
    fake_disk de3 = {0};
    disk_add(&de3, "sdmc:/3ds/A/x.txt", "edited");
    de3.unreadable = "sdmc:/3ds/A/x.txt.new";
    expect_plan_error(s, false, FS_EXTRAS_DISK, "x.txt", &de3);
    /* Spanish */
    CHECK_EQ_INT(fs_extras_plan_build(&cfg, &state, true, s, disk_fn, &dp, FS_LANG_ES, &plan), FS_EXTRAS_BLOCKED);
    CHECK(strstr(plan.error, "bloqueado") != NULL);
    free(s);
}

/* ---- an earlier .new with the same bytes is not rewritten, not a conflict ---- */
static void test_new_identical(void)
{
    setup();
    static fs_extras_plan plan;
    fs_extras_scan *s = new_scan();
    scan_add(s, "3ds/A/c.json", "extra-v2");
    fake_disk d = {0};
    disk_add(&d, "sdmc:/3ds/A/c.json", "user-edited");
    disk_add(&d, "sdmc:/3ds/A/c.json.new", "extra-v2");
    CHECK_EQ_INT(fs_extras_plan_build(&cfg, &state, false, s, disk_fn, &d, FS_LANG_EN, &plan), FS_EXTRAS_OK);
    CHECK_EQ_INT(plan.items[0].action, FS_EXTRA_SKIP);
    CHECK_EQ_STR(plan.items[0].target, "");
    CHECK_EQ_INT(plan.skipped, 1);
    CHECK_EQ_INT(plan.conflicts, 0);
    CHECK_EQ_INT(fs_extras_to_write(&plan), 0);
    /* a .new with other bytes is a conflict again, rewritten (the safe write keeps the old one as .bak) */
    fake_disk d2 = {0};
    disk_add(&d2, "sdmc:/3ds/A/c.json", "user-edited");
    disk_add(&d2, "sdmc:/3ds/A/c.json.new", "extra-v1");
    CHECK_EQ_INT(fs_extras_plan_build(&cfg, &state, false, s, disk_fn, &d2, FS_LANG_EN, &plan), FS_EXTRAS_OK);
    CHECK_EQ_INT(plan.items[0].action, FS_EXTRA_NEW);
    CHECK_EQ_INT(plan.conflicts, 1);
    CHECK(plan.items[0].target_exists);
    free(s);
}

/* ---- what the plan saw is what apply checks ---- */
static void test_state_changed(void)
{
    setup();
    static fs_extras_plan plan;
    fs_extras_scan *s = new_scan();
    scan_add(s, "3ds/A/a", "extra");
    scan_add(s, "3ds/A/b", "extra");
    scan_add(s, "3ds/A/c", "extra");
    fake_disk d = {0};
    disk_add(&d, "sdmc:/3ds/A/b", "old-b");
    disk_add(&d, "sdmc:/3ds/A/c", "old-c");
    disk_add(&d, "sdmc:/3ds/A/c.new", "older-c-extra");
    CHECK_EQ_INT(fs_extras_plan_build(&cfg, &state, true, s, disk_fn, &d, FS_LANG_EN, &plan), FS_EXTRAS_OK);
    const fs_extra_item *a = &plan.items[0], *b = &plan.items[1];
    uint8_t none[FS_SHA256_SIZE] = {0}, oldb[FS_SHA256_SIZE], other[FS_SHA256_SIZE];
    sha_of("old-b", oldb);
    sha_of("someone else", other);
    CHECK_EQ_INT(a->action, FS_EXTRA_WRITE);
    CHECK(!a->dest_exists);
    CHECK(!fs_extras_state_changed(a, false, none, false, none)); /* still absent */
    CHECK(fs_extras_state_changed(a, true, other, true, other));  /* someone created it */
    CHECK(fs_extras_state_changed(a, true, none, false, none));   /* even with empty-looking bytes */
    CHECK_EQ_INT(b->action, FS_EXTRA_REPLACE);
    CHECK(b->dest_exists);
    CHECK_EQ_MEM(b->dest_sha, oldb, FS_SHA256_SIZE);
    CHECK(!fs_extras_state_changed(b, true, oldb, true, oldb));   /* unchanged */
    CHECK(fs_extras_state_changed(b, true, other, true, other));  /* replaced bytes: REPLACE must not clobber them */
    CHECK(fs_extras_state_changed(b, false, none, false, none));  /* removed */
    /* an update's .new: dest and target both count */
    s->n = 3;
    CHECK_EQ_INT(fs_extras_plan_build(&cfg, &state, false, s, disk_fn, &d, FS_LANG_EN, &plan), FS_EXTRAS_OK);
    const fs_extra_item *c = &plan.items[2];
    uint8_t oldc[FS_SHA256_SIZE], older[FS_SHA256_SIZE];
    sha_of("old-c", oldc);
    sha_of("older-c-extra", older);
    CHECK_EQ_INT(c->action, FS_EXTRA_NEW);
    CHECK(!fs_extras_state_changed(c, true, oldc, true, older));
    CHECK(fs_extras_state_changed(c, true, other, true, older));   /* the user edited it again */
    CHECK(fs_extras_state_changed(c, true, oldc, true, other));    /* the .new changed */
    CHECK(fs_extras_state_changed(c, true, oldc, false, none));    /* the .new went away */
    CHECK(fs_extras_state_changed(c, false, none, true, older));   /* dest went away */
    /* a WRITE's target is its dest: the target args are ignored */
    CHECK(!fs_extras_state_changed(a, false, none, true, other));
    free(s);
}

/* ---- the listing's own findings refuse the plan ---- */
static void test_listing_findings(void)
{
    setup();
    fake_disk d = {0};
    static fs_extras_plan plan;
    fs_extras_scan *s = new_scan();
    scan_add(s, "3ds/A/fine.txt", "x");
    snprintf(s->odd_entry, sizeof(s->odd_entry), "3ds/A/link");
    expect_plan_error(s, true, FS_EXTRAS_ODD_ENTRY, "never followed", &d);
    CHECK_EQ_INT(fs_extras_plan_build(&cfg, &state, true, s, disk_fn, &d, FS_LANG_EN, &plan), FS_EXTRAS_ODD_ENTRY);
    CHECK_EQ_STR(plan.error, "Extras: 3ds/A/link is not a plain file or folder; none copied.");
    CHECK_EQ_INT(fs_extras_plan_build(&cfg, &state, true, s, disk_fn, &d, FS_LANG_ES, &plan), FS_EXTRAS_ODD_ENTRY);
    CHECK_EQ_STR(plan.error, "Extras: 3ds/A/link no es un archivo ni una carpeta normal; no se copia nada.");
    s->odd_entry[0] = '\0';
    /* a folder too deep, even when empty: the message names it */
    s->too_deep = true;
    snprintf(s->deep_dir, sizeof(s->deep_dir), "a/b/c/d/e/f/g/h/i");
    expect_plan_error(s, true, FS_EXTRAS_TOO_DEEP, "8 levels", &d);
    CHECK_EQ_INT(fs_extras_plan_build(&cfg, &state, true, s, disk_fn, &d, FS_LANG_EN, &plan), FS_EXTRAS_TOO_DEEP);
    CHECK_EQ_STR(plan.error, "Extras: folder a/b/c/d/e/f/g/h/i is over 8 deep; none copied.");
    CHECK_EQ_INT(fs_extras_plan_build(&cfg, &state, true, s, disk_fn, &d, FS_LANG_ES, &plan), FS_EXTRAS_TOO_DEEP);
    CHECK_EQ_STR(plan.error, "Extras: la carpeta a/b/c/d/e/f/g/h/i pasa de 8 niveles; no se copia nada.");
    /* without the name (an older listing): the general line */
    s->deep_dir[0] = '\0';
    CHECK_EQ_INT(fs_extras_plan_build(&cfg, &state, true, s, disk_fn, &d, FS_LANG_EN, &plan), FS_EXTRAS_TOO_DEEP);
    CHECK_EQ_STR(plan.error, "Extras: folders over 8 deep; none copied.");
    free(s);
}

int main(void)
{
    test_dest_rules();
    test_install_plan();
    test_update_plan();
    test_limits();
    test_zip_limits();
    test_zip_names();
    test_a_missing_folder_saves_the_looks_inside_it();
    test_a_file_where_a_folder_goes_is_seen_in_every_order();
    test_bad_paths();
    test_forbidden_in_plan();
    test_collisions();
    test_disk_error();
    test_messages();
    test_gm9_policy();
    test_new_budget();
    test_side_collisions();
    test_probes();
    test_new_identical();
    test_state_changed();
    test_listing_findings();
    return CHECK_DONE();
}
