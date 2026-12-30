/* `payload = <file>.firm` of a zip app (docs/superpowers/specs/2026-12-29-payload-apps-design.md): the one way an app may write
 * into sdmc:/luma/payloads/. apps.ini rules, the archive's entry, the destination rule (at plan time and before the write). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "check.h"
#include "core/config.h"
#include "core/extras.h"
#include "core/ui_view.h"
#include "core/zipapp.h"

#define AGB "[agb]\nrepo = profi200/open_agb_firm\nformat = zip\nzip_asset = open_agb_firm_*.7z\npayload = open_agb_firm.firm\n"
#define DEST "sdmc:/luma/payloads/open_agb_firm.firm"

static fs_config_t cfg;
static fs_state_t st;
static fs_config_error_t err;

static bool parse(const char *apps)
{
    fs_config_defaults(&cfg);
    return fs_config_parse_apps(apps, strlen(apps), FS_LANG_EN, &cfg, &err);
}

static void bad(const char *apps, const char *want)
{
    CHECK(!parse(apps));
    CHECK(strstr(err.message, want) != NULL);
}

static void test_config(void)
{
    CHECK(parse(AGB));
    CHECK_EQ_STR(cfg.apps[0].payload, "open_agb_firm.firm");
    CHECK_EQ_STR(cfg.apps[0].zip_asset, "open_agb_firm_*.7z");
    CHECK(parse("[n]\nrepo = a/b\nformat = zip\n"));
    CHECK_EQ_STR(cfg.apps[0].payload, ""); /* none unless asked for */
    /* only with format = zip, in any order */
    bad("[a]\nrepo = a/b\npayload = x.firm\n", "[a]: format = both ignores payload");
    bad("[a]\nrepo = a/b\npayload = x.firm\nformat = cia\n", "[a]: format = cia ignores payload");
#define Z "[a]\nrepo = a/b\nformat = zip\npayload = "
    bad(Z "x.bin\n", "must end in .firm");
    bad(Z "*.firm\n", "exact");
    bad(Z "sub/x.firm\n", "asset name");
    bad(Z "../x.firm\n", "asset name");
    bad(Z ".x.firm\n", "asset name"); /* Luma skips names that start with a dot */
    bad(Z ".firm\n", "asset name");
    /* Luma's menu skips names over 52 characters */
    CHECK(parse(Z "a123456789a123456789a123456789a123456789a123456.firm\n"));
    CHECK_EQ_INT(strlen(cfg.apps[0].payload), 52);
    bad(Z "a123456789a123456789a123456789a123456789a1234567.firm\n", "exact");
    /* never the file GodMode9's own update writes, and one owner per payload (no silent last one wins); case ignored */
    bad(Z "godmode9.FIRM\n", "[godmode9] sd_payload_path");
    bad(AGB "[b]\nrepo = c/d\nformat = zip\npayload = OPEN_agb_firm.firm\n", "[agb] and [b]");
    CHECK(parse(AGB "[b]\nrepo = c/d\nformat = zip\npayload = other.firm\n"));
}

#define F(name, size) {name, size, false}
static fs_zipapp_list list;
/* open_agb_firm_beta_20241224.7z: its real entries and sizes */
static const fs_archive_entry AGB_7Z[] = {
    F("3ds/open_agb_firm/gba_db.bin", 82012), F("LICENSE.txt", 35141), F("README.md", 13232), F("LICENSE_inih.txt", 1510),
    F("LICENSE_libn3ds.txt", 35141), F("LICENSE_FatFs.txt", 1913), F("open_agb_firm.firm", 112128),
};

/* mGBA-0.11.0-3ds.7z (some of its entries): one folder named after the version, and a CIA in it */
static const fs_archive_entry MGBA_7Z[] = {
    F("mGBA-0.11.0-3ds/3dsx/mgba.3dsx", 1542176), F("mGBA-0.11.0-3ds/README.md", 12571), F("mGBA-0.11.0-3ds/cia/mgba.cia", 1285056),
};

static void test_only_cia(void)
{
    CHECK_EQ_INT(fs_zipapp_list_build(MGBA_7Z, 3, "", &list), FS_ZIPAPP_OK);
    CHECK_EQ_INT(list.nfiles, 2);
    CHECK_EQ_INT(fs_zipapp_only_cia(&list), FS_ZIPAPP_OK);
    CHECK_EQ_INT(list.nfiles, 0);
    CHECK_EQ_INT(list.nleft_out, 2);
    CHECK_EQ_INT(list.cia_index, 2);
    /* no CIA in the archive: refused, not an install of nothing */
    CHECK_EQ_INT(fs_zipapp_list_build(MGBA_7Z, 2, "", &list), FS_ZIPAPP_OK);
    CHECK_EQ_INT(fs_zipapp_only_cia(&list), FS_ZIPAPP_NO_CIA);
    CHECK_EQ_INT(list.nfiles, 0);
    CHECK(strcmp(fs_zipapp_result_message(FS_ZIPAPP_NO_CIA, FS_LANG_EN), fs_zipapp_result_message(FS_ZIPAPP_NOTHING, FS_LANG_EN)) != 0);

    CHECK(parse("[m]\nrepo = a/b\nformat = zip\n"));
    CHECK(!cfg.apps[0].only_cia);
    CHECK(parse("[m]\nrepo = a/b\nformat = zip\nonly_cia = true\n"));
    CHECK(cfg.apps[0].only_cia);
    bad("[m]\nrepo = a/b\nformat = cia\nonly_cia = true\n", "only_cia");
    bad("[m]\nrepo = a/b\nformat = zip\nonly_cia = true\npayload = x.firm\n", "only_cia");
}

static void test_entries(void)
{
    CHECK_EQ_INT(fs_zipapp_list_build(AGB_7Z, 7, "open_agb_firm.firm", &list), FS_ZIPAPP_OK);
    CHECK_EQ_INT(list.nfiles, 2); /* the loose texts of the archive's root stay out of the SD's root */
    CHECK_EQ_INT(list.nleft_out, 5);
    CHECK_EQ_STR(list.rel[0], "3ds/open_agb_firm/gba_db.bin");
    CHECK_EQ_INT(list.file_index[0], 0);
    CHECK_EQ_STR(list.rel[1], "luma/payloads/open_agb_firm.firm");
    CHECK_EQ_INT(list.file_index[1], 6);
    CHECK_EQ_INT(list.payload, 1);
    /* the name on the SD is the one of apps.ini, whatever case the archive uses */
    CHECK_EQ_INT(fs_zipapp_list_build(AGB_7Z, 7, "Open_AGB_firm.firm", &list), FS_ZIPAPP_OK);
    CHECK_EQ_STR(list.rel[1], "luma/payloads/Open_AGB_firm.firm");
    /* without the key nothing changes: every file mirrored, none is a payload */
    CHECK_EQ_INT(fs_zipapp_list_build(AGB_7Z, 7, "", &list), FS_ZIPAPP_OK);
    CHECK_EQ_INT(list.nfiles, 7);
    CHECK_EQ_INT(list.nleft_out, 0);
    CHECK_EQ_INT(list.payload, -1);
    /* it must be there, at the root, and a file */
    CHECK_EQ_INT(fs_zipapp_list_build(AGB_7Z, 6, "open_agb_firm.firm", &list), FS_ZIPAPP_NO_PAYLOAD);
    CHECK_EQ_INT(list.nfiles, 0);
    CHECK_EQ_INT(list.payload, -1);
    CHECK_EQ_STR(list.detail, "open_agb_firm.firm");
    const fs_archive_entry deeper[] = {F("sub/open_agb_firm.firm", 9)};
    CHECK_EQ_INT(fs_zipapp_list_build(deeper, 1, "open_agb_firm.firm", &list), FS_ZIPAPP_NO_PAYLOAD);
    const fs_archive_entry dir[] = {{"open_agb_firm.firm/", 0, true}, F("3ds/a", 1)};
    CHECK_EQ_INT(fs_zipapp_list_build(dir, 2, "open_agb_firm.firm", &list), FS_ZIPAPP_NO_PAYLOAD);
    CHECK(fs_zipapp_result_message(FS_ZIPAPP_NO_PAYLOAD, FS_LANG_EN)[0] != '\0');
    CHECK(strcmp(fs_zipapp_result_message(FS_ZIPAPP_NO_PAYLOAD, FS_LANG_EN), fs_zipapp_result_message(FS_ZIPAPP_NO_PAYLOAD, FS_LANG_ES)) != 0);
    /* a refusal elsewhere is not hidden by the payload */
    const fs_archive_entry slip[] = {F("open_agb_firm.firm", 9), F("../boot.firm", 9)};
    CHECK_EQ_INT(fs_zipapp_list_build(slip, 2, "open_agb_firm.firm", &list), FS_ZIPAPP_UNSAFE_ENTRY);
}

static void test_destination(void)
{
    CHECK(parse(AGB));
    fs_state_init(&st);
    CHECK_EQ_INT(fs_extras_payload_check(&cfg, &st, DEST), FS_EXTRAS_DEST_OK);
    CHECK_EQ_INT(fs_extras_payload_check(&cfg, NULL, DEST), FS_EXTRAS_DEST_OK);
    /* that exact file, nothing else */
    static const char *const no[] = {"sdmc:/luma/payloads/other.firm", "sdmc:/luma/payloads/GodMode9.firm", "sdmc:/luma/payloads/open_agb_firm.firm.new",
                                     "sdmc:/luma/payloads", "sdmc:/boot.firm", "sdmc:/3ds/open_agb_firm.firm", "sdmc:/luma/open_agb_firm.firm"};
    for (size_t i = 0; i < sizeof(no) / sizeof(no[0]); i++)
        CHECK_EQ_INT(fs_extras_payload_check(&cfg, &st, no[i]), FS_EXTRAS_DEST_PAYLOADS);
    static const char *const odd[] = {"/rw/luma/payloads/open_agb_firm.firm", "nand:/rw/luma/payloads/open_agb_firm.firm", "sdmc:/luma/payloads/../payloads/open_agb_firm.firm"};
    for (size_t i = 0; i < sizeof(odd) / sizeof(odd[0]); i++)
        CHECK_EQ_INT(fs_extras_payload_check(&cfg, &st, odd[i]), FS_EXTRAS_DEST_BAD_PATH);
    CHECK_EQ_INT(fs_extras_payload_check(&cfg, &st, NULL), FS_EXTRAS_DEST_BAD_PATH);
    /* an ordinary extra never gets there, not even to a configured payload */
    CHECK_EQ_INT(fs_extras_dest_check(&cfg, &st, DEST), FS_EXTRAS_DEST_PAYLOADS);
    /* the section must install zips */
    cfg.apps[0].format = FS_APP_FMT_CIA;
    CHECK_EQ_INT(fs_extras_payload_check(&cfg, &st, DEST), FS_EXTRAS_DEST_PAYLOADS);
    cfg.apps[0].format = FS_APP_FMT_ZIP;
    /* asked again with the live config: GodMode9's payload moved onto it, a file its record names */
    strcpy(cfg.gm9.sd_payload_path, "sdmc:/luma/payloads/OPEN_agb_firm.firm");
    CHECK_EQ_INT(fs_extras_payload_check(&cfg, &st, DEST), FS_EXTRAS_DEST_CONFIG_FILE);
    fs_config_defaults(&cfg);
    CHECK(parse(AGB));
    st.gm9.nfiles = 1;
    strcpy(st.gm9.files[0].path, DEST);
    CHECK_EQ_INT(fs_extras_payload_check(&cfg, &st, DEST), FS_EXTRAS_DEST_GM9_FILE);
    fs_state_init(&st);
}

static const char *on_sd; /* what DEST holds, NULL = absent */
static bool disk_fn(const char *path, bool want_hash, fs_extras_disk_info *info, void *ctx)
{
    (void)ctx;
    memset(info, 0, sizeof(*info));
    const size_t n = strlen(path);
    if (on_sd != NULL && strncmp(DEST, path, n) == 0 && DEST[n] == '/') { /* a folder of a file that exists exists */
        info->exists = info->is_dir = true;
    }
    if (on_sd != NULL && strcmp(path, DEST) == 0) {
        info->exists = true;
        if (want_hash)
            fs_sha256((const uint8_t *)on_sd, strlen(on_sd), info->sha256);
    }
    return true;
}
static const uint8_t *no_record(const char *dest, void *ctx)
{
    (void)dest, (void)ctx;
    return NULL;
}

static fs_extras_scan scan;
static fs_extras_plan plan;

static fs_extras_result build(bool payload)
{
    memset(&scan, 0, sizeof(scan));
    scan.n = 1;
    strcpy(scan.files[0].rel, "luma/payloads/open_agb_firm.firm");
    scan.files[0].size = 3;
    scan.files[0].payload = payload;
    fs_sha256((const uint8_t *)"new", 3, scan.files[0].sha256);
    return fs_extras_plan_build_ex(&cfg, &st, false, &scan, disk_fn, NULL, no_record, NULL, FS_LANG_EN, &plan);
}

static void test_plan(void)
{
    fs_extras_dest_result why;
    CHECK(parse(AGB));
    on_sd = NULL;
    CHECK_EQ_INT(build(false), FS_EXTRAS_FORBIDDEN); /* an entry that only has the path is still refused */
    cfg.apps[0].payload[0] = '\0';
    CHECK_EQ_INT(build(true), FS_EXTRAS_FORBIDDEN); /* nor one that apps.ini does not name */
    CHECK_EQ_INT(plan.n, 0);
    CHECK(parse(AGB));
    CHECK_EQ_INT(build(true), FS_EXTRAS_OK);
    CHECK_EQ_INT(plan.items[0].action, FS_EXTRA_WRITE);
    CHECK(plan.items[0].payload);
    CHECK_EQ_INT(fs_extras_prewrite(&cfg, &st, &plan.items[0], disk_fn, NULL, &why), FS_EXTRAS_PRE_OK);
    /* one copied by hand before FirmSync: replaced (the safe write keeps the .bak); a .new would never be started by Luma */
    on_sd = "by hand";
    CHECK_EQ_INT(build(true), FS_EXTRAS_OK);
    CHECK_EQ_INT(plan.items[0].action, FS_EXTRA_REPLACE);
    CHECK_EQ_STR(plan.items[0].target, DEST);
    CHECK_EQ_INT(plan.replaced, 1);
    CHECK_EQ_INT(plan.conflicts, 0);
    on_sd = "new";
    CHECK_EQ_INT(build(true), FS_EXTRAS_OK);
    CHECK_EQ_INT(plan.items[0].action, FS_EXTRA_SKIP);
    /* right before the write the rule is asked again, with the flag and without it */
    on_sd = "by hand";
    CHECK_EQ_INT(build(true), FS_EXTRAS_OK);
    fs_extra_item it = plan.items[0];
    it.payload = false;
    CHECK_EQ_INT(fs_extras_prewrite(&cfg, &st, &it, disk_fn, NULL, &why), FS_EXTRAS_PRE_FORBIDDEN);
    CHECK_EQ_INT(why, FS_EXTRAS_DEST_PAYLOADS);
    cfg.apps[0].payload[0] = '\0';
    CHECK_EQ_INT(fs_extras_prewrite(&cfg, &st, &plan.items[0], disk_fn, NULL, &why), FS_EXTRAS_PRE_FORBIDDEN);
}

static void test_confirm(void)
{
    char title[48], lines[FS_UI_CONFIRM_MAX_LINES][FS_UI_CONFIRM_LINE_MAX];
    fs_ui_zip_confirm c = {0};
    c.name = "agb";
    c.tag = "beta_2024-12-24";
    c.site = "GitHub";
    c.integrity = FS_UI_INTEGRITY_SIZE;
    c.nwrite = 2;
    c.first_dest = "sdmc:/3ds/open_agb_firm/gba_db.bin";
    c.payload = "open_agb_firm.firm";
    int n = fs_ui_build_zip_confirm(FS_LANG_EN, &c, title, sizeof(title), lines);
    CHECK(n <= FS_UI_CONFIRM_MAX_LINES);
    CHECK_EQ_STR(lines[1], "FIRM (valid): SD luma/payloads/open_agb_firm.firm");
    CHECK_EQ_STR(lines[n - 1], "Hold START at boot to choose a payload");
    n = fs_ui_build_zip_confirm(FS_LANG_ES, &c, title, sizeof(title), lines);
    CHECK_EQ_STR(lines[1], "FIRM (válido): SD luma/payloads/open_agb_firm.firm");
    CHECK_EQ_STR(lines[n - 1], "Mantén START al arrancar para elegir payload");
}

int main(void)
{
    test_config();
    test_entries();
    test_only_cia();
    test_destination();
    test_plan();
    test_confirm();
    return CHECK_DONE();
}
