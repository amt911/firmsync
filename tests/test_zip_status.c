/* core/apps.c for zip apps and several-files sections: the status of a zip app, the title ID owner across sections,
 * and the "no silent pick" decision. */
#include <stdio.h>
#include <string.h>

#include "check.h"
#include "core/apps.h"

static fs_app_entry_t zip_app(const char *repo, const char *zip_asset)
{
    fs_app_entry_t e;
    memset(&e, 0, sizeof(e));
    snprintf(e.name, sizeof(e.name), "Nimbus");
    snprintf(e.repo, sizeof(e.repo), "%s", repo);
    fs_source_parse(repo, FS_LANG_EN, &e.source, NULL, 0);
    e.format = FS_APP_FMT_ZIP;
    snprintf(e.zip_asset, sizeof(e.zip_asset), "%s", zip_asset);
    e.enabled = true;
    return e;
}

static fs_release_t release(const char *tag)
{
    fs_release_t r;
    memset(&r, 0, sizeof(r));
    snprintf(r.tag, sizeof(r.tag), "%s", tag);
    r.version_known = fs_version_parse(tag, &r.version);
    return r;
}

static void test_zip_status(void)
{
    fs_app_entry_t e = zip_app("PretendoNetwork/nimbus", "cia.*.zip");
    fs_release_t latest = release("v2.2.0");
    fs_am_title am_in = {true, true, 5}, am_out = {true, false, 0}, am_none = {false, false, 0};
    fs_cia_record_t rec;
    memset(&rec, 0, sizeof(rec));
    rec.title_id = 0x0004000000123400ull;
    rec.title_version = 5;
    snprintf(rec.tag, sizeof(rec.tag), "v2.1.0");
    const char *tag = NULL;
    fs_zip_installed in;

    /* nothing recorded: not installed */
    memset(&in, 0, sizeof(in));
    in.am = &am_out;
    CHECK_EQ_INT(fs_zip_status_of(&e, &in, &latest, &tag), FS_APP_NOT_INSTALLED);
    CHECK_EQ_STR(tag, "");

    /* a CIA record: AM's answer and the recorded tag decide */
    in.cia = &rec;
    in.am = &am_in;
    CHECK_EQ_INT(fs_zip_status_of(&e, &in, &latest, &tag), FS_APP_UPDATE);
    CHECK_EQ_STR(tag, "v2.1.0");
    snprintf(rec.tag, sizeof(rec.tag), "v2.2.0");
    CHECK_EQ_INT(fs_zip_status_of(&e, &in, &latest, &tag), FS_APP_UP_TO_DATE);
    in.files_partial = true; /* the CIA went in, the files did not (none is recorded) */
    CHECK_EQ_INT(fs_zip_status_of(&e, &in, &latest, &tag), FS_APP_UNKNOWN_VERSION);
    CHECK_EQ_STR(tag, "");
    in.files_partial = false;
    in.am = &am_out; /* uninstalled behind FirmSync's back */
    CHECK_EQ_INT(fs_zip_status_of(&e, &in, &latest, &tag), FS_APP_NOT_INSTALLED);
    in.am = &am_none; /* AM could not be asked */
    CHECK_EQ_INT(fs_zip_status_of(&e, &in, &latest, &tag), FS_APP_UNKNOWN_VERSION);
    fs_am_title am_other = {true, true, 9}; /* another version than the record's */
    in.am = &am_other;
    CHECK_EQ_INT(fs_zip_status_of(&e, &in, &latest, &tag), FS_APP_UNKNOWN_VERSION);

    /* no CIA: the files' records, while every file still has its hash */
    memset(&in, 0, sizeof(in));
    in.am = &am_out;
    in.nfiles = 3;
    in.files_intact = true;
    in.files_tag = "v2.1.0";
    CHECK_EQ_INT(fs_zip_status_of(&e, &in, &latest, &tag), FS_APP_UPDATE);
    CHECK_EQ_STR(tag, "v2.1.0");
    in.files_tag = "v2.2.0";
    CHECK_EQ_INT(fs_zip_status_of(&e, &in, &latest, &tag), FS_APP_UP_TO_DATE);
    in.files_tag = "v2.3.0"; /* newer installed than the release: not an update */
    CHECK_EQ_INT(fs_zip_status_of(&e, &in, &latest, &tag), FS_APP_UP_TO_DATE);
    in.files_tag = "nightly"; /* a tag that cannot be ordered: offered */
    CHECK_EQ_INT(fs_zip_status_of(&e, &in, &latest, &tag), FS_APP_UPDATE);
    in.files_tag = "v2.2.0";
    in.files_partial = true; /* an install of it stopped half-way */
    CHECK_EQ_INT(fs_zip_status_of(&e, &in, &latest, &tag), FS_APP_UNKNOWN_VERSION);
    CHECK_EQ_STR(tag, "");
    in.files_tag = "v2.1.0"; /* an update stays an update */
    CHECK_EQ_INT(fs_zip_status_of(&e, &in, &latest, &tag), FS_APP_UPDATE);
    in.files_partial = false;
    in.files_intact = false; /* the user changed a recorded file */
    in.files_tag = "v2.2.0";
    CHECK_EQ_INT(fs_zip_status_of(&e, &in, &latest, &tag), FS_APP_UNKNOWN_VERSION);
    CHECK_EQ_STR(tag, "");
}

/* Installed by another tool (or by FirmSync before it kept records): only AM and the head of the CIA in the zip know. */
static void test_zip_status_no_record(void)
{
    fs_app_entry_t e = zip_app("PretendoNetwork/nimbus", "cia.*.zip");
    fs_release_t latest = release("v2.2.0");
    fs_cia_head head = {true, 0x000400000d40d200ull, 2080};
    fs_am_title am = {true, true, 2080};
    fs_zip_installed in;
    memset(&in, 0, sizeof(in));
    in.am = &am;
    in.head = &head;
    const char *tag = NULL;
    CHECK_EQ_INT(fs_zip_status_of(&e, &in, &latest, &tag), FS_APP_UP_TO_DATE);
    CHECK_EQ_STR(tag, "v2.2.0");
    am.version = 2065; /* an older one */
    CHECK_EQ_INT(fs_zip_status_of(&e, &in, &latest, &tag), FS_APP_UPDATE);
    CHECK_EQ_STR(tag, "");
    am.installed = false;
    CHECK_EQ_INT(fs_zip_status_of(&e, &in, &latest, &tag), FS_APP_NOT_INSTALLED);
    am.queried = false; /* AM could not be asked: never "not installed" */
    CHECK_EQ_INT(fs_zip_status_of(&e, &in, &latest, &tag), FS_APP_UNKNOWN_VERSION);
    /* a head that is not known says nothing: the files decide, as before */
    head.known = false;
    am = (fs_am_title){true, true, 2080};
    CHECK_EQ_INT(fs_zip_status_of(&e, &in, &latest, &tag), FS_APP_NOT_INSTALLED);
    in.nfiles = 1;
    in.files_intact = true;
    in.files_tag = "v2.1.0";
    CHECK_EQ_INT(fs_zip_status_of(&e, &in, &latest, &tag), FS_APP_UPDATE);

    head.known = true; /* files FirmSync installed without a CIA: a CIA the new release brings does not make them "not installed" */
    am = (fs_am_title){true, false, 0};
    CHECK_EQ_INT(fs_zip_status_of(&e, &in, &latest, &tag), FS_APP_UPDATE);
    am = (fs_am_title){true, true, 2080};

    /* a record, and another tool updated the title since: the head tells which version that is */
    fs_cia_record_t rec;
    memset(&rec, 0, sizeof(rec));
    rec.title_id = 0x000400000d40d200ull;
    rec.title_version = 2065;
    snprintf(rec.tag, sizeof(rec.tag), "v2.1.1");
    in.cia = &rec;
    head.known = true;
    CHECK_EQ_INT(fs_zip_status_of(&e, &in, &latest, &tag), FS_APP_UP_TO_DATE);
}

/* When is the whole zip worth downloading just to read the CIA inside? */
static void test_zip_head_wanted(void)
{
    fs_app_entry_t e = zip_app("PretendoNetwork/nimbus", "cia.*.zip");
    fs_release_t latest = release("v2.2.0");
    latest.has_size = true;
    latest.asset_size = FS_ZIP_HEAD_MAX;
    CHECK(fs_zip_head_wanted(&e, NULL, NULL, 0, 1, &latest));
    latest.asset_size = 7183395; /* Vapecord: 20 s on a console, in every check */
    CHECK(!fs_zip_head_wanted(&e, NULL, NULL, 0, 1, &latest));
    latest.asset_size = 1399862; /* Nimbus */
    CHECK(fs_zip_head_wanted(&e, NULL, NULL, 0, 1, &latest));
    latest.asset_size = FS_ZIP_HEAD_MAX + 1; /* too big for a check */
    CHECK(!fs_zip_head_wanted(&e, NULL, NULL, 0, 1, &latest));
    latest.asset_size = 1000;
    latest.has_size = false; /* size not stated */
    CHECK(!fs_zip_head_wanted(&e, NULL, NULL, 0, 1, &latest));
    latest.has_size = true;
    CHECK(!fs_zip_head_wanted(&e, NULL, NULL, 2, 1, &latest)); /* FirmSync wrote its files and no CIA: a zip without one */
    CHECK(!fs_zip_head_wanted(&e, NULL, NULL, 0, 2, &latest)); /* two sections share the repo's one cached head: they would download in turns, always */
    snprintf(e.payload, sizeof(e.payload), "x.firm"); /* a payload app */
    CHECK(!fs_zip_head_wanted(&e, NULL, NULL, 0, 1, &latest));
    e.payload[0] = '\0';
    fs_cia_record_t rec;
    memset(&rec, 0, sizeof(rec));
    rec.title_version = 5;
    fs_am_title am = {true, true, 5};
    CHECK(!fs_zip_head_wanted(&e, &rec, &am, 2, 1, &latest)); /* the record is enough */
    am.version = 6; /* changed outside FirmSync */
    CHECK(fs_zip_head_wanted(&e, &rec, &am, 2, 1, &latest));
}

static void test_zip_status_universal_db(void)
{
    fs_app_entry_t e = zip_app("https://db.universal-team.net/3ds/nimbus", "cia.*.zip");
    fs_release_t latest = release("2.2.0");
    snprintf(latest.updated, sizeof(latest.updated), "2026-11-08T13:42:24Z");
    fs_am_title am = {true, false, 0};
    fs_zip_installed in;
    memset(&in, 0, sizeof(in));
    in.am = &am;
    in.nfiles = 1;
    in.files_intact = true;
    in.files_tag = "2.2.0";
    in.files_updated = "2026-11-08T13:42:24Z";
    const char *tag;
    CHECK_EQ_INT(fs_zip_status_of(&e, &in, &latest, &tag), FS_APP_UP_TO_DATE);
    in.files_updated = "2026-10-01T00:00:00Z";
    CHECK_EQ_INT(fs_zip_status_of(&e, &in, &latest, &tag), FS_APP_UPDATE);
    in.files_updated = "";
    CHECK_EQ_INT(fs_zip_status_of(&e, &in, &latest, &tag), FS_APP_UPDATE);
}

/* ---- the title ID owner across sections ---- */

static void ftpd_cfg(fs_config_t *cfg)
{
    fs_config_defaults(cfg);
    cfg->napps = 2;
    const char *names[2] = {"ftpd", "ftpd-classic"}, *assets[2] = {"ftpd.cia", "ftpd-classic.cia"};
    for (int i = 0; i < 2; i++) {
        fs_app_entry_t *e = &cfg->apps[i];
        snprintf(e->name, sizeof(e->name), "%s", names[i]);
        snprintf(e->repo, sizeof(e->repo), "mtheall/ftpd");
        fs_source_parse(e->repo, FS_LANG_EN, &e->source, NULL, 0);
        e->format = FS_APP_FMT_CIA;
        snprintf(e->cia_asset, sizeof(e->cia_asset), "%s", assets[i]);
    }
}

static void test_title_owner(void)
{
    static fs_config_t cfg;
    static fs_state_t st;
    const uint64_t T = 0x000400000BEEF500ull;
    ftpd_cfg(&cfg);
    fs_state_init(&st);
    /* nothing installed: nobody owns the title */
    CHECK_EQ_INT(fs_apps_title_owner(&cfg, &st, 1, T), -1);
    CHECK(fs_state_set_cia(&st, T, 3105, "mtheall/ftpd", "v3.2.1", ""));
    /* a record without a file name (state.json from v0.2.x): it belongs to the first section of the repo, the one that
     * existed then (new sections are appended); the later one is refused, the first one updates its own title */
    CHECK_EQ_INT(fs_apps_title_owner(&cfg, &st, 1, T), 0);
    CHECK_EQ_INT(fs_apps_title_owner(&cfg, &st, 0, T), -1);
    CHECK(fs_state_set_cia_asset(&st, T, "ftpd.cia"));
    CHECK_EQ_INT(fs_apps_title_owner(&cfg, &st, 1, T), 0); /* [ftpd] installed it: [ftpd-classic] would replace it */
    CHECK_EQ_INT(fs_apps_title_owner(&cfg, &st, 0, T), -1);        /* its own update */
    /* when another section's pattern is what the record's file matches, that section owns the title */
    CHECK(fs_state_set_cia_asset(&st, T, "ftpd-classic.cia"));
    CHECK_EQ_INT(fs_apps_title_owner(&cfg, &st, 0, T), 1);
    /* the owner section was removed or edited: a stale record refuses nothing */
    cfg.napps = 1;
    CHECK_EQ_INT(fs_apps_title_owner(&cfg, &st, 0, T), -1);
    /* another title: no record */
    CHECK_EQ_INT(fs_apps_title_owner(&cfg, &st, 0, T + 1), -1);
    /* out of range / no state */
    CHECK_EQ_INT(fs_apps_title_owner(&cfg, &st, 5, T), -1);
    CHECK_EQ_INT(fs_apps_title_owner(&cfg, NULL, 0, T), -1);
}

static void test_title_owner_other_repo_and_zip(void)
{
    static fs_config_t cfg;
    static fs_state_t st;
    const uint64_t T = 0x0004000000123400ull;
    fs_config_defaults(&cfg);
    cfg.napps = 2;
    cfg.apps[0] = zip_app("PretendoNetwork/nimbus", "cia.2.2.0.zip");
    snprintf(cfg.apps[0].name, sizeof(cfg.apps[0].name), "Nimbus");
    cfg.apps[1] = zip_app("fork/nimbus", "cia.2.2.0.zip"); /* a fork that publishes the same title */
    snprintf(cfg.apps[1].name, sizeof(cfg.apps[1].name), "Fork");
    fs_state_init(&st);
    CHECK(fs_state_set_cia(&st, T, 1, "PretendoNetwork/nimbus", "v2.2.0", ""));
    CHECK(fs_state_set_cia_asset(&st, T, "cia.2.2.0.zip")); /* a zip app records the zip's name */
    CHECK_EQ_INT(fs_apps_title_owner(&cfg, &st, 1, T), 0); /* same file name, another repo: still another section's title */
    CHECK_EQ_INT(fs_apps_title_owner(&cfg, &st, 0, T), -1);
}

static void test_cia_sections_of_a_repo(void)
{
    static fs_config_t cfg;
    ftpd_cfg(&cfg);
    CHECK_EQ_INT(fs_apps_cia_sections(&cfg, "mtheall/ftpd"), 2);
    CHECK_EQ_INT(fs_apps_cia_sections(&cfg, "MTHEALL/FTPD"), 2); /* without case */
    CHECK_EQ_INT(fs_apps_cia_sections(&cfg, "other/repo"), 0);
    cfg.apps[1].format = FS_APP_FMT_3DSX; /* a .3dsx-only section installs no CIA */
    CHECK_EQ_INT(fs_apps_cia_sections(&cfg, "mtheall/ftpd"), 1);
    cfg.napps = 0;
    CHECK_EQ_INT(fs_apps_cia_sections(&cfg, "mtheall/ftpd"), 0);
}

static void test_pick_decision(void)
{
    CHECK_EQ_INT(fs_pick_decide(FS_GH_MANY_ASSETS, true), FS_PICK_ASK);
    CHECK_EQ_INT(fs_pick_decide(FS_GH_MANY_ASSETS, false), FS_PICK_SKIP); /* no screen to ask on: never a guess */
    const fs_github_result others[] = {FS_GH_OK, FS_GH_BAD_JSON, FS_GH_NO_RELEASE, FS_GH_NO_ASSET, FS_GH_BAD_ASSET, FS_GH_NO_ENTRY, FS_GH_NOT_3DS, FS_GH_DUP_ENTRY};
    for (size_t i = 0; i < sizeof(others) / sizeof(others[0]); i++) {
        CHECK_EQ_INT(fs_pick_decide(others[i], true), FS_PICK_NONE);
        CHECK_EQ_INT(fs_pick_decide(others[i], false), FS_PICK_NONE);
    }
    CHECK(strlen(fs_pick_needed_message(FS_LANG_EN)) > 10);
    CHECK(strcmp(fs_pick_needed_message(FS_LANG_EN), fs_pick_needed_message(FS_LANG_ES)) != 0);
    CHECK(strstr(fs_pick_needed_message(FS_LANG_EN), "Choose a file first") != NULL);
}

int main(void)
{
    test_zip_status();
    test_zip_status_no_record();
    test_zip_head_wanted();
    test_zip_status_universal_db();
    test_title_owner();
    test_title_owner_other_repo_and_zip();
    test_cia_sections_of_a_repo();
    test_pick_decision();
    return CHECK_DONE();
}
