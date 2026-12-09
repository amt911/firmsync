#include <stdlib.h>
#include <string.h>

#include "check.h"
#include "core/extras.h"

/* ---- a fake SD: the destinations that exist and their hashes ---- */
typedef struct {
    const char *dest;
    uint8_t sha[FS_SHA256_SIZE];
} disk_file;

typedef struct {
    disk_file files[8];
    size_t n;
    const char *unreadable; /* a destination that cannot be read */
    int asked;
} fake_disk;

static void sha_of(const char *text, uint8_t out[FS_SHA256_SIZE])
{
    fs_sha256((const uint8_t *)text, strlen(text), out);
}

static void disk_add(fake_disk *d, const char *dest, const char *content)
{
    d->files[d->n].dest = dest;
    sha_of(content, d->files[d->n].sha);
    d->n++;
}

static bool disk_fn(const char *dest, bool *exists, uint8_t sha[FS_SHA256_SIZE], void *ctx)
{
    fake_disk *d = ctx;
    d->asked++;
    if (d->unreadable != NULL && strcmp(dest, d->unreadable) == 0) {
        return false;
    }
    *exists = false;
    for (size_t i = 0; i < d->n; i++) {
        if (strcmp(d->files[i].dest, dest) == 0) {
            *exists = true;
            memcpy(sha, d->files[i].sha, FS_SHA256_SIZE);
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

static void setup(void)
{
    fs_config_defaults(&cfg);
    memset(&cfg.apps, 0, sizeof(cfg.apps));
    cfg.napps = 1;
    snprintf(cfg.apps[0].name, sizeof(cfg.apps[0].name), "Anemone3DS");
    snprintf(cfg.apps[0].path, sizeof(cfg.apps[0].path), "sdmc:/3ds/Anemone3DS.3dsx");
    cfg.apps[0].format = FS_APP_FMT_3DSX;
}

/* ---- destination rules ---- */
#define DEST(path, want)                                                                                \
    do {                                                                                                \
        fs_extras_dest_result got_ = fs_extras_dest_check(&cfg, path);                                  \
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
    for (int r = 1; r <= FS_EXTRAS_DEST_APP_PATH; r++) {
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
    fs_extras_result r = fs_extras_plan_build(&cfg, fresh, s, disk_fn, d, FS_LANG_EN, &plan);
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
    CHECK_EQ_INT(fs_extras_plan_build(&cfg, true, s, disk_fn, &d, FS_LANG_EN, &plan), FS_EXTRAS_OK);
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
    CHECK_EQ_INT(fs_extras_plan_build(&cfg, false, s, disk_fn, &d, FS_LANG_EN, &plan), FS_EXTRAS_OK);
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
    CHECK_EQ_INT(fs_extras_plan_build(&cfg, false, s, disk_fn, &d2, FS_LANG_EN, &plan), FS_EXTRAS_OK);
    CHECK_EQ_INT(plan.skipped, 3);
    CHECK_EQ_INT(fs_extras_to_write(&plan), 0);
    /* an empty folder: an empty plan */
    s->n = 0;
    CHECK_EQ_INT(fs_extras_plan_build(&cfg, true, s, disk_fn, &d2, FS_LANG_EN, &plan), FS_EXTRAS_OK);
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
    CHECK_EQ_INT(fs_extras_plan_build(&cfg, true, s, disk_fn, &d, FS_LANG_EN, &plan), FS_EXTRAS_OK);
    CHECK_EQ_INT(plan.n, FS_EXTRAS_MAX_FILES);
    /* 65 files: refused, nothing planned */
    scan_add(s, "3ds/A/one-more.txt", "x");
    expect_plan_error(s, true, FS_EXTRAS_TOO_MANY, "64", &d);
    s->n = FS_EXTRAS_MAX_FILES;
    s->truncated = true; /* the listing stopped early */
    expect_plan_error(s, true, FS_EXTRAS_TOO_MANY, "64", &d);
    free(s);

    /* size: 16 MiB in total is fine, one byte more is not */
    s = new_scan();
    scan_add(s, "3ds/A/a.bin", "x");
    scan_add(s, "3ds/A/b.bin", "x");
    s->files[0].size = FS_EXTRAS_MAX_BYTES - 5;
    s->files[1].size = 5;
    CHECK_EQ_INT(fs_extras_plan_build(&cfg, true, s, disk_fn, &d, FS_LANG_EN, &plan), FS_EXTRAS_OK);
    s->files[1].size = 6;
    expect_plan_error(s, true, FS_EXTRAS_TOO_BIG, "16 MiB", &d);
    s->files[0].size = (uint64_t)FS_EXTRAS_MAX_BYTES * 4000; /* sizes that would overflow a 32-bit sum */
    s->files[1].size = (uint64_t)1 << 63;
    expect_plan_error(s, true, FS_EXTRAS_TOO_BIG, "16 MiB", &d);
    s->files[0].size = 16;
    s->files[1].size = UINT64_MAX; /* 16 + UINT64_MAX wraps to 15: the sum alone would let it through */
    expect_plan_error(s, true, FS_EXTRAS_TOO_BIG, "16 MiB", &d);
    free(s);

    /* depth: 8 folders is fine, 9 is not */
    s = new_scan();
    scan_add(s, "a/b/c/d/e/f/g/h/file.txt", "x"); /* 8 folders */
    CHECK_EQ_INT(fs_extras_plan_build(&cfg, true, s, disk_fn, &d, FS_LANG_EN, &plan), FS_EXTRAS_OK);
    s->n = 0;
    scan_add(s, "a/b/c/d/e/f/g/h/i/file.txt", "x"); /* 9 */
    expect_plan_error(s, true, FS_EXTRAS_TOO_DEEP, "8", &d);
    s->n = 0;
    scan_add(s, "file.txt", "x");
    s->too_deep = true; /* the listing met a deeper folder */
    expect_plan_error(s, true, FS_EXTRAS_TOO_DEEP, "8", &d);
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
    CHECK_EQ_INT(fs_extras_plan_build(&cfg, true, s, disk_fn, &d, FS_LANG_EN, &plan), FS_EXTRAS_OK);
    s->n = 0;
    char longer[FS_PATH_MAX + 4];
    memset(longer, 'a', sizeof(longer));
    longer[FS_PATH_MAX - 6 - 8] = '\0'; /* one more: .bak.old no longer fits */
    scan_add(s, longer, "x");
    expect_plan_error(s, true, FS_EXTRAS_BAD_PATH, "too long", &d);
    free(s);
    /* UTF-8 names are fine, as in archive entries */
    s = new_scan();
    scan_add(s, "3ds/App/configuración.json", "x");
    CHECK_EQ_INT(fs_extras_plan_build(&cfg, true, s, disk_fn, &d, FS_LANG_EN, &plan), FS_EXTRAS_OK);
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
    CHECK_EQ_INT(fs_extras_plan_build(&cfg, true, s, disk_fn, &d, FS_LANG_ES, &plan), FS_EXTRAS_FORBIDDEN);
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
    /* unrelated names that merely share a prefix are fine */
    s = new_scan();
    scan_add(s, "3ds/A/x.txt", "1");
    scan_add(s, "3ds/A/x.txt2", "2");
    scan_add(s, "3ds/A/x.tm", "3");
    static fs_extras_plan plan;
    CHECK_EQ_INT(fs_extras_plan_build(&cfg, true, s, disk_fn, &d, FS_LANG_EN, &plan), FS_EXTRAS_OK);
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
    CHECK_EQ_INT(fs_extras_plan_build(&cfg, true, s, disk_fn, &d, FS_LANG_ES, &plan), FS_EXTRAS_TOO_MANY);
    CHECK_EQ_STR(plan.error, "Extras: más de 64 archivos; no se copia nada.");
    CHECK_EQ_INT(fs_extras_plan_build(&cfg, true, s, disk_fn, &d, FS_LANG_EN, &plan), FS_EXTRAS_TOO_MANY);
    CHECK_EQ_STR(plan.error, "Extras: more than 64 files; none copied.");
    free(s);
}

int main(void)
{
    test_dest_rules();
    test_install_plan();
    test_update_plan();
    test_limits();
    test_bad_paths();
    test_forbidden_in_plan();
    test_collisions();
    test_disk_error();
    test_messages();
    return CHECK_DONE();
}
