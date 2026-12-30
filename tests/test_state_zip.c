/* state.json: the files a zip app wrote (zip_files) and the release file a CIA record came from (asset). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "check.h"
#include "core/state.h"

static const uint8_t H1[FS_SHA256_SIZE] = {0x11, 0x22};
static const uint8_t H2[FS_SHA256_SIZE] = {0x33, 0x44};

#define HX "\"1122000000000000000000000000000000000000000000000000000000000000\""

static void test_set_find_and_replace(void)
{
    static fs_state_t st;
    fs_state_init(&st);
    CHECK_EQ_INT(st.nzip, 0);
    CHECK(fs_state_find_zip_file(&st, "sdmc:/3ds/nimbus/update/a.ips") == NULL);
    CHECK(fs_state_set_zip_file(&st, "Nimbus", "sdmc:/3ds/nimbus/update/a.ips", H1, "2.2.0", NULL));
    CHECK(fs_state_set_zip_file(&st, "Nimbus", "sdmc:/3ds/nimbus/update/b.ips", H2, "2.2.0", NULL));
    CHECK_EQ_INT(st.nzip, 2);
    const fs_zip_file_record_t *r = fs_state_find_zip_file(&st, "sdmc:/3DS/Nimbus/update/A.IPS"); /* FAT: no case */
    CHECK(r != NULL);
    if (r != NULL) {
        CHECK_EQ_STR(r->app, "Nimbus");
        CHECK_EQ_STR(r->tag, "2.2.0");
        CHECK_EQ_MEM(r->sha256, H1, FS_SHA256_SIZE);
    }
    /* the same file again replaces its record, whoever wrote it */
    CHECK(fs_state_set_zip_file(&st, "Other", "sdmc:/3ds/nimbus/update/a.ips", H2, "9", NULL));
    CHECK_EQ_INT(st.nzip, 2);
    CHECK_EQ_STR(fs_state_find_zip_file(&st, "sdmc:/3ds/nimbus/update/a.ips")->app, "Other");
    CHECK_EQ_INT(fs_state_zip_count(&st, "nimbus"), 1); /* app names ignore case, as in apps.ini */
    CHECK_EQ_INT(fs_state_zip_count(&st, "Other"), 1);
    CHECK_EQ_INT(fs_state_zip_count(&st, "Nope"), 0);
}

static void test_updated(void)
{
    static fs_state_t st, back;
    char err[200];
    fs_state_init(&st);
    CHECK(fs_state_set_zip_file(&st, "N", "sdmc:/3ds/x", H1, "2.2.0", "2026-11-08T13:42:24Z"));
    CHECK_EQ_STR(st.zip[0].updated, "2026-11-08T13:42:24Z");
    CHECK(!fs_state_set_zip_file(&st, "N", "sdmc:/3ds/y", H1, "2.2.0", "0123456789012345678901234567890123456789"));
    char *json = fs_state_serialize(&st);
    CHECK(strstr(json, "updated") != NULL);
    CHECK(fs_state_parse(json, FS_LANG_EN, &back, err, sizeof(err)));
    CHECK_EQ_STR(back.zip[0].updated, "2026-11-08T13:42:24Z");
    free(json);
    CHECK(!fs_state_parse("{\"schema\":1,\"zip_files\":[{\"app\":\"N\",\"path\":\"sdmc:/x\",\"sha256\":" HX ",\"tag\":\"v\",\"updated\":5}]}", FS_LANG_EN, &back, err, sizeof(err)));
}

static void test_invalid_values_are_refused(void)
{
    static fs_state_t st;
    fs_state_init(&st);
    CHECK(!fs_state_set_zip_file(&st, "N", "3ds/x", H1, "v1", NULL));            /* not an SD path */
    CHECK(!fs_state_set_zip_file(&st, "N", "sdmc:/../x", H1, "v1", NULL));
    CHECK(!fs_state_set_zip_file(&st, "", "sdmc:/x", H1, "v1", NULL));           /* no app */
    CHECK(!fs_state_set_zip_file(&st, "0123456789012345678901234", "sdmc:/x", H1, "v1", NULL)); /* 25 chars: the name does not fit */
    CHECK(!fs_state_set_zip_file(&st, "N", "sdmc:/x", H1, "0123456789012345678901234567890123", NULL));
    CHECK(!fs_state_set_zip_file(&st, "N", "sdmc:/x", H1, NULL, NULL));
    CHECK_EQ_INT(st.nzip, 0);
}

static void test_cap_and_fits(void)
{
    static fs_state_t st;
    fs_state_init(&st);
    char path[64];
    for (int i = 0; i < FS_STATE_MAX_ZIPFILES; i++) {
        snprintf(path, sizeof(path), "sdmc:/3ds/a/f%03d", i);
        CHECK(fs_state_set_zip_file(&st, "A", path, H1, "v1", NULL));
    }
    CHECK_EQ_INT(st.nzip, FS_STATE_MAX_ZIPFILES);
    CHECK(!fs_state_set_zip_file(&st, "A", "sdmc:/3ds/a/one-more", H1, "v1", NULL)); /* a clear failure, nothing changed */
    CHECK_EQ_INT(st.nzip, FS_STATE_MAX_ZIPFILES);
    CHECK(fs_state_set_zip_file(&st, "A", "sdmc:/3ds/a/f000", H2, "v2", NULL));      /* replacing needs no room */
    /* fits: files that already have a record need no room */
    const char *old[] = {"sdmc:/3ds/a/f001", "sdmc:/3ds/a/f002"};
    const char *mixed[] = {"sdmc:/3ds/a/f001", "sdmc:/3ds/a/new"};
    CHECK(fs_state_zip_fits(&st, old, 2));
    CHECK(!fs_state_zip_fits(&st, mixed, 2));
    fs_state_init(&st);
    CHECK(fs_state_zip_fits(&st, mixed, 2));
    CHECK(fs_state_zip_fits(&st, NULL, 0));
}

static void test_json_round_trip_and_old_files(void)
{
    static fs_state_t st, back;
    char err[200];
    fs_state_init(&st);
    char *json = fs_state_serialize(&st);
    CHECK(strstr(json, "zip_files") == NULL); /* absent when empty: old readers are unaffected */
    CHECK(fs_state_parse(json, FS_LANG_EN, &back, err, sizeof(err))); /* and a file without it loads */
    CHECK_EQ_INT(back.nzip, 0);
    free(json);

    CHECK(fs_state_set_zip_file(&st, "Nimbus", "sdmc:/3ds/nimbus/update/a.ips", H1, "2.2.0", NULL));
    CHECK(fs_state_set_zip_file(&st, "Nimbus", "sdmc:/3ds/nimbus/update/nimbus.3gx", H2, "2.2.0", NULL));
    json = fs_state_serialize(&st);
    CHECK(strstr(json, "\"zip_files\"") != NULL);
    CHECK(fs_state_parse(json, FS_LANG_EN, &back, err, sizeof(err)));
    CHECK_EQ_INT(back.nzip, 2);
    CHECK_EQ_STR(back.zip[1].path, "sdmc:/3ds/nimbus/update/nimbus.3gx");
    CHECK_EQ_STR(back.zip[1].app, "Nimbus");
    CHECK_EQ_STR(back.zip[1].tag, "2.2.0");
    CHECK_EQ_MEM(back.zip[1].sha256, H2, FS_SHA256_SIZE);
    free(json);
}

#define ONE(extra) "{\"schema\":1,\"zip_files\":[{\"app\":\"N\",\"path\":\"sdmc:/x\",\"sha256\":" HX ",\"tag\":\"v1\"" extra "}]}"

static void test_json_rejections(void)
{
    static fs_state_t st;
    char err[200];
    CHECK(fs_state_parse(ONE(""), FS_LANG_EN, &st, err, sizeof(err)));
    CHECK_EQ_INT(st.nzip, 1);
    const char *bad[] = {
        "{\"schema\":1,\"zip_files\":{}}",                                                                     /* not an array */
        "{\"schema\":1,\"zip_files\":[5]}",                                                                    /* not an object */
        "{\"schema\":1,\"zip_files\":[{\"path\":\"sdmc:/x\",\"sha256\":" HX ",\"tag\":\"v\"}]}",                /* no app */
        "{\"schema\":1,\"zip_files\":[{\"app\":\"N\",\"sha256\":" HX ",\"tag\":\"v\"}]}",                       /* no path */
        "{\"schema\":1,\"zip_files\":[{\"app\":\"N\",\"path\":\"sdmc:/x\",\"tag\":\"v\"}]}",                    /* no hash */
        "{\"schema\":1,\"zip_files\":[{\"app\":\"N\",\"path\":\"sdmc:/x\",\"sha256\":" HX "}]}",                /* no tag */
        "{\"schema\":1,\"zip_files\":[{\"app\":\"N\",\"path\":\"sdmc:/x\",\"sha256\":\"zz\",\"tag\":\"v\"}]}",  /* bad hash */
        "{\"schema\":1,\"zip_files\":[{\"app\":\"N\",\"path\":\"/x\",\"sha256\":" HX ",\"tag\":\"v\"}]}",       /* not an SD path */
        "{\"schema\":1,\"zip_files\":[{\"app\":\"N\",\"path\":\"sdmc:/a/../x\",\"sha256\":" HX ",\"tag\":\"v\"}]}",
        "{\"schema\":1,\"zip_files\":[{\"app\":\"0123456789012345678901234\",\"path\":\"sdmc:/x\",\"sha256\":" HX ",\"tag\":\"v\"}]}",
        "{\"schema\":1,\"zip_files\":[{\"app\":\"N\",\"path\":\"sdmc:/x\",\"sha256\":" HX ",\"tag\":\"0123456789012345678901234567890123\"}]}",
        "{\"schema\":1,\"zip_files\":[{\"app\":5,\"path\":\"sdmc:/x\",\"sha256\":" HX ",\"tag\":\"v\"}]}",
        "{\"schema\":1,\"zip_files\":[{\"app\":\"N\",\"path\":\"sdmc:/x\",\"sha256\":" HX ",\"tag\":\"v\",\"x\":1}]}", /* unknown key */
        "{\"schema\":1,\"zip_files\":[{\"app\":\"N\",\"app\":\"M\",\"path\":\"sdmc:/x\",\"sha256\":" HX ",\"tag\":\"v\"}]}", /* repeated key */
        "{\"schema\":1,\"zip_files\":[],\"zip_files\":[]}",                                                    /* repeated section */
        "{\"schema\":1,\"zip_files\":[{\"app\":\"N\",\"path\":\"sdmc:/x\",\"sha256\":" HX ",\"tag\":\"v\"},"
        "{\"app\":\"N\",\"path\":\"SDMC:/X\",\"sha256\":" HX ",\"tag\":\"v\"}]}",                               /* the same file twice */
    };
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
        static fs_state_t s2;
        s2.nzip = 7;
        bool ok = fs_state_parse(bad[i], FS_LANG_EN, &s2, err, sizeof(err));
        if (ok) {
            fprintf(stderr, "accepted: %s\n", bad[i]);
        }
        CHECK(!ok);
        CHECK_EQ_INT(s2.nzip, 0); /* the state is left as init */
    }
    /* too many records */
    static char big[1200000];
    size_t n = (size_t)snprintf(big, sizeof(big), "{\"schema\":1,\"zip_files\":[");
    for (int i = 0; i <= FS_STATE_MAX_ZIPFILES; i++) {
        n += (size_t)snprintf(big + n, sizeof(big) - n, "%s{\"app\":\"N\",\"path\":\"sdmc:/f%d\",\"sha256\":" HX ",\"tag\":\"v\"}", i ? "," : "", i);
    }
    snprintf(big + n, sizeof(big) - n, "]}");
    CHECK(!fs_state_parse(big, FS_LANG_EN, &st, err, sizeof(err)));
    CHECK(strstr(err, "1024") != NULL);
}

/* A state.json with every zip record taken, at the longest path, tag and `updated`, is still read back. */
static void test_a_full_state_can_be_read(void)
{
    static fs_state_t st, back;
    fs_state_init(&st);
    char path[256], err[200];
    for (int i = 0; i < FS_STATE_MAX_ZIPFILES; i++) {
        memset(path, 'p', sizeof(path));
        int n = snprintf(path, sizeof(path), "sdmc:/%04d", i);
        path[n] = 'p';
        path[255] = '\0';
        CHECK(fs_state_set_zip_file(&st, "012345678901234567890123", path, H1, "0123456789012345678901234567890", "0123456789012345678901234567890"));
    }
    char *json = fs_state_serialize(&st);
    CHECK(json != NULL);
    CHECK(strlen(json) < FS_STATE_FILE_MAX / 4 * 3); /* room for the other lists */
    CHECK(fs_state_parse(json, FS_LANG_EN, &back, err, sizeof(err)));
    CHECK_EQ_INT(back.nzip, 1024);
    free(json);
}

/* A half-done install is known as such, also after a reload, until a whole one ends. */
static void test_partial(void)
{
    static fs_state_t st, back;
    char err[200];
    fs_state_init(&st);
    CHECK(fs_state_set_zip_file(&st, "Other", "sdmc:/o", H1, "", ""));
    CHECK(fs_state_set_zip_file(&st, "Vape", "sdmc:/a", H1, "v1", ""));
    CHECK(!fs_state_zip_partial(&st, "Vape"));
    CHECK(fs_state_set_zip_file(&st, "Vape", "sdmc:/b", H1, "", ""));
    CHECK(fs_state_zip_partial(&st, "vape"));
    char *json = fs_state_serialize(&st);
    CHECK(json != NULL && fs_state_parse(json, FS_LANG_EN, &back, err, sizeof(err)));
    free(json);
    CHECK(fs_state_zip_partial(&back, "Vape"));
    const char *const shipped[] = {"sdmc:/A", "sdmc:/b"}; /* FAT: no case */
    fs_state_zip_complete(&back, "vape", "v2", "2026-12-29", shipped, 2);
    CHECK(!fs_state_zip_partial(&back, "Vape"));
    CHECK_EQ_INT(back.nzip, 3);
    CHECK_EQ_STR(fs_state_find_zip_file(&back, "sdmc:/b")->tag, "v2");
    CHECK_EQ_STR(fs_state_find_zip_file(&back, "sdmc:/b")->updated, "2026-12-29");
    CHECK_EQ_STR(fs_state_find_zip_file(&back, "sdmc:/a")->tag, "v2"); /* one release per app, also for a file left as the user's */
    CHECK(fs_state_zip_partial(&back, "Other"));
}

/* A whole install forgets the files its release no longer has: the first record gives the installed release. */
static void test_complete_drops(void)
{
    static fs_state_t st;
    fs_state_init(&st);
    CHECK(fs_state_set_zip_file(&st, "Vape", "sdmc:/gone", H1, "v1", ""));
    CHECK(fs_state_set_zip_file(&st, "Other", "sdmc:/o", H1, "v7", ""));
    CHECK(fs_state_set_zip_file(&st, "Vape", "sdmc:/b", H2, "v2", ""));
    const char *const shipped[] = {"sdmc:/b", "sdmc:/o"};
    fs_state_zip_complete(&st, "Vape", "v2", "", shipped, 2);
    CHECK_EQ_INT(st.nzip, 2);
    CHECK(fs_state_find_zip_file(&st, "sdmc:/gone") == NULL);
    CHECK_EQ_STR(fs_state_find_zip_file(&st, "sdmc:/o")->tag, "v7"); /* another section's: not touched */
    CHECK_EQ_MEM(fs_state_find_zip_file(&st, "sdmc:/b")->sha256, H2, FS_SHA256_SIZE);
    CHECK(st.zip[2].path[0] == '\0'); /* the freed slot is zeroed */
    fs_state_zip_complete(&st, "Vape", "v3", "", NULL, 0); /* a release with nothing but its CIA */
    CHECK_EQ_INT(st.nzip, 1);
    CHECK_EQ_STR(st.zip[0].app, "Other");
}

/* The mark of an install that started: on disk before anything is written, whatever stops it. */
static void test_begin(void)
{
    static fs_state_t st, back;
    char err[200];
    fs_state_init(&st);
    char *json = fs_state_serialize(&st);
    CHECK(json != NULL && strstr(json, "zip_pending") == NULL); /* absent when empty: v0.10.0 reads the file */
    free(json);
    CHECK(fs_state_zip_begin(&st, "Nimbus"));
    CHECK(fs_state_zip_begin(&st, "nimbus")); /* again: one mark */
    CHECK(fs_state_zip_begin(&st, "Other"));
    CHECK_EQ_INT(st.nzip_pending, 2);
    CHECK(fs_state_zip_partial(&st, "NIMBUS")); /* with no file recorded */
    json = fs_state_serialize(&st);
    CHECK(json != NULL && fs_state_parse(json, FS_LANG_EN, &back, err, sizeof(err)));
    free(json);
    CHECK(fs_state_zip_partial(&back, "Nimbus"));
    fs_state_zip_complete(&back, "nimbus", "v2", "", NULL, 0);
    CHECK(!fs_state_zip_partial(&back, "Nimbus"));
    CHECK(fs_state_zip_partial(&back, "Other"));
    CHECK_EQ_INT(back.nzip_pending, 1);
    fs_state_zip_cancel(&back, "OTHER"); /* it ended with nothing changed */
    CHECK_EQ_INT(back.nzip_pending, 0);
    fs_state_zip_cancel(&back, "Other");
    CHECK_EQ_INT(back.nzip_pending, 0);

    CHECK(!fs_state_zip_begin(&st, ""));
    CHECK(!fs_state_zip_begin(&st, NULL));
    char big[FS_APP_NAME_MAX + 1];
    memset(big, 'x', sizeof(big) - 1);
    big[sizeof(big) - 1] = '\0';
    CHECK(!fs_state_zip_begin(&st, big)); /* one too long */
    big[FS_APP_NAME_MAX - 1] = '\0';
    CHECK(fs_state_zip_begin(&st, big));
    CHECK_EQ_INT(st.nzip_pending, 3);
    for (int i = 3; i < FS_APPS_MAX; i++) {
        char name[16];
        snprintf(name, sizeof(name), "a%d", i);
        CHECK(fs_state_zip_begin(&st, name));
    }
    CHECK(!fs_state_zip_begin(&st, "one more"));
    CHECK(fs_state_zip_begin(&st, "Nimbus")); /* full, but it has its mark */
    CHECK_EQ_INT(st.nzip_pending, FS_APPS_MAX);
    json = fs_state_serialize(&st);
    CHECK(json != NULL && fs_state_parse(json, FS_LANG_EN, &back, err, sizeof(err)));
    free(json);
    CHECK_EQ_INT(back.nzip_pending, FS_APPS_MAX);

    static const char *const bad[] = {
        "{\"schema\": 1, \"zip_pending\": {}}",
        "{\"schema\": 1, \"zip_pending\": [1]}",
        "{\"schema\": 1, \"zip_pending\": [\"\"]}",
        "{\"schema\": 1, \"zip_pending\": [\"a\", \"A\"]}",
        "{\"schema\": 1, \"zip_pending\": [\"a\"], \"zip_pending\": [\"b\"]}",
    };
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
        err[0] = '\0';
        CHECK(!fs_state_parse(bad[i], FS_LANG_EN, &back, err, sizeof(err)));
        CHECK(strstr(err, "zip_pending") != NULL);
    }
}

static void test_prune(void)
{
    static fs_state_t st;
    static fs_config_t cfg;
    fs_state_init(&st);
    fs_config_defaults(&cfg);
    CHECK(fs_state_set_zip_file(&st, "Nimbus", "sdmc:/3ds/a", H1, "1", NULL));
    CHECK(fs_state_set_zip_file(&st, "Gone", "sdmc:/3ds/b", H1, "1", NULL));
    CHECK(fs_state_set_zip_file(&st, "Plain", "sdmc:/3ds/c", H1, "1", NULL));
    cfg.napps = 2;
    snprintf(cfg.apps[0].name, sizeof(cfg.apps[0].name), "nimbus"); /* ignores case */
    cfg.apps[0].format = FS_APP_FMT_ZIP;
    snprintf(cfg.apps[1].name, sizeof(cfg.apps[1].name), "Plain");
    cfg.apps[1].format = FS_APP_FMT_3DSX; /* a section that is not a zip app keeps no zip records */
    CHECK(fs_state_zip_begin(&st, "Gone") && fs_state_zip_begin(&st, "Nimbus") && fs_state_zip_begin(&st, "Plain"));
    fs_state_prune_zip(&st, &cfg);
    CHECK_EQ_INT(st.nzip_pending, 1);
    CHECK(fs_state_zip_partial(&st, "Nimbus"));
    CHECK_EQ_INT(st.nzip, 1);
    CHECK_EQ_STR(st.zip[0].path, "sdmc:/3ds/a");
    CHECK(st.zip[1].path[0] == '\0'); /* the freed slots are zeroed */
}

static void test_cia_asset(void)
{
    static fs_state_t st, back;
    char err[200];
    fs_state_init(&st);
    CHECK(fs_state_set_cia(&st, 0x000400000BEEF500ull, 3105, "mtheall/ftpd", "v3.2.1", ""));
    CHECK_EQ_STR(fs_state_find_cia(&st, 0x000400000BEEF500ull)->asset, ""); /* the old call: owner unknown */
    CHECK(fs_state_set_cia_asset(&st, 0x000400000BEEF500ull, "ftpd-classic.cia"));
    CHECK_EQ_STR(fs_state_find_cia(&st, 0x000400000BEEF500ull)->asset, "ftpd-classic.cia");
    CHECK(!fs_state_set_cia_asset(&st, 0x000400000BEEF501ull, "x.cia")); /* no such record */
    CHECK(!fs_state_set_cia_asset(&st, 0x000400000BEEF500ull, "../x.cia"));
    CHECK(!fs_state_set_cia_asset(&st, 0x000400000BEEF500ull, ""));
    CHECK_EQ_STR(fs_state_find_cia(&st, 0x000400000BEEF500ull)->asset, "ftpd-classic.cia"); /* unchanged by the refusals */
    char *json = fs_state_serialize(&st);
    CHECK(strstr(json, "\"asset\":\t\"ftpd-classic.cia\"") != NULL);
    CHECK(fs_state_parse(json, FS_LANG_EN, &back, err, sizeof(err)));
    CHECK_EQ_STR(fs_state_find_cia(&back, 0x000400000BEEF500ull)->asset, "ftpd-classic.cia");
    free(json);
    /* installing again through set_cia forgets the old asset until it is set again */
    CHECK(fs_state_set_cia(&st, 0x000400000BEEF500ull, 3106, "mtheall/ftpd", "v3.2.2", ""));
    CHECK_EQ_STR(fs_state_find_cia(&st, 0x000400000BEEF500ull)->asset, "");
    json = fs_state_serialize(&st);
    CHECK(strstr(json, "asset") == NULL);
    free(json);
    CHECK(!fs_state_parse("{\"schema\":1,\"cias\":{\"000400000beef500\":{\"repo\":\"a/b\",\"tag\":\"v\",\"title_version\":1,\"asset\":\"a/b\"}}}", FS_LANG_EN, &back, err, sizeof(err)));
    CHECK(!fs_state_parse("{\"schema\":1,\"cias\":{\"000400000beef500\":{\"repo\":\"a/b\",\"tag\":\"v\",\"title_version\":1,\"asset\":5}}}", FS_LANG_EN, &back, err, sizeof(err)));
    CHECK(!fs_state_parse("{\"schema\":1,\"cias\":{\"000400000beef500\":{\"repo\":\"a/b\",\"tag\":\"v\",\"title_version\":1,\"asset\":\"x.cia\",\"asset\":\"y.cia\"}}}", FS_LANG_EN, &back, err, sizeof(err)));
    /* the lookup that keeps two sections of one repo apart */
    fs_state_init(&st);
    CHECK(fs_state_set_cia(&st, 0x000400000BEEF500ull, 3105, "mtheall/ftpd", "v3.2.1", ""));
    CHECK(fs_state_set_cia_asset(&st, 0x000400000BEEF500ull, "ftpd.cia"));
    CHECK(fs_state_find_cia_for(&st, "mtheall/ftpd", "ftpd.cia", true) != NULL);
    CHECK(fs_state_find_cia_for(&st, "mtheall/ftpd", "ftpd-*.cia", true) == NULL);
    CHECK(fs_state_find_cia_for(&st, "mtheall/ftpd", "*.cia", true) != NULL);
    CHECK(fs_state_find_cia_for(&st, "other/ftpd", "ftpd.cia", true) == NULL);
    CHECK(fs_state_find_cia_for(&st, "MTHEALL/FTPD", "ftpd.cia", true) != NULL);
    /* a record without asset (older state) belongs to whichever section of the repo asks */
    CHECK(fs_state_set_cia(&st, 0x000400000BEEF500ull, 3105, "mtheall/ftpd", "v3.2.1", ""));
    CHECK(fs_state_find_cia_for(&st, "mtheall/ftpd", "ftpd-classic.cia", true) != NULL);
    /* with two CIA sections on the repo the owner of such a record is unknown: neither reads it */
    CHECK(fs_state_find_cia_for(&st, "mtheall/ftpd", "ftpd-classic.cia", false) == NULL);
    CHECK(fs_state_find_cia_for(&st, "mtheall/ftpd", "ftpd.cia", false) == NULL);
    /* a record that names its file is not affected */
    CHECK(fs_state_set_cia_asset(&st, 0x000400000BEEF500ull, "ftpd.cia"));
    CHECK(fs_state_find_cia_for(&st, "mtheall/ftpd", "ftpd.cia", false) != NULL);
}

/* Two sections of one repo with different titles must not drop each other's record. */
static void test_set_cia_for_keeps_other_files_records(void)
{
    static fs_state_t st;
    fs_state_init(&st);
    CHECK(fs_state_set_cia(&st, 0x0004000000000001ull, 1, "a/app", "v1", ""));
    CHECK(fs_state_set_cia_asset(&st, 0x0004000000000001ull, "one.cia"));
    /* another file of the repo, another title: the first record stays */
    CHECK(fs_state_set_cia_for(&st, 0x0004000000000002ull, 2, "a/app", "v1", "", "two.cia"));
    CHECK(fs_state_set_cia_asset(&st, 0x0004000000000002ull, "two.cia"));
    CHECK_EQ_INT(st.ncias, 2);
    /* the same file under a new title ID: the record of the old one goes (the pattern matches its asset) */
    CHECK(fs_state_set_cia_for(&st, 0x0004000000000003ull, 3, "a/app", "v2", "", "two.cia"));
    CHECK_EQ_INT(st.ncias, 2);
    CHECK(fs_state_find_cia(&st, 0x0004000000000002ull) == NULL);
    CHECK(fs_state_find_cia(&st, 0x0004000000000001ull) != NULL);
    CHECK(fs_state_find_cia(&st, 0x0004000000000003ull) != NULL);
    /* a record with no asset (an older state.json) is stale for any pattern */
    fs_state_init(&st);
    CHECK(fs_state_set_cia(&st, 0x0004000000000001ull, 1, "a/app", "v1", ""));
    CHECK(fs_state_set_cia_for(&st, 0x0004000000000002ull, 2, "a/app", "v1", "", "two-*.cia"));
    CHECK_EQ_INT(st.ncias, 1);
    CHECK(fs_state_find_cia(&st, 0x0004000000000002ull) != NULL);
    /* the NULL pattern is fs_state_set_cia: one record per repo */
    CHECK(fs_state_set_cia_for(&st, 0x0004000000000009ull, 9, "a/app", "v1", "", NULL));
    CHECK_EQ_INT(st.ncias, 1);
}

int main(void)
{
    test_set_find_and_replace();
    test_updated();
    test_invalid_values_are_refused();
    test_cap_and_fits();
    test_json_round_trip_and_old_files();
    test_json_rejections();
    test_a_full_state_can_be_read();
    test_partial();
    test_complete_drops();
    test_begin();
    test_prune();
    test_cia_asset();
    test_set_cia_for_keeps_other_files_records();
    return CHECK_DONE();
}
