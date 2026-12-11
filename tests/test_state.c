#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "check.h"
#include "core/state.h"

static fs_state_t a, b, empty;

static void add(fs_file_hash_t *list, size_t *n, const char *path, uint8_t fill)
{
    strcpy(list[*n].path, path);
    memset(list[*n].sha256, fill, FS_SHA256_SIZE);
    (*n)++;
}

static void sample(fs_state_t *st)
{
    fs_state_init(st);
    strcpy(st->luma.tag, "v13.5");
    add(st->luma.files, &st->luma.nfiles, "sdmc:/boot.firm", 0x11);
    add(st->luma.files, &st->luma.nfiles, "/boot.firm", 0x11);
    add(st->luma.files, &st->luma.nfiles, "sdmc:/boot.3dsx", 0x12);
    strcpy(st->gm9.tag, "v2.2.3");
    add(st->gm9.files, &st->gm9.nfiles, "sdmc:/luma/payloads/GodMode9.firm", 0x21);
    add(st->gm9_release, &st->ngm9_release, "scripts/GM9Megascript.gm9", 0x31);
    add(st->gm9_release, &st->ngm9_release, "languages/es.trf", 0x32);
    uint8_t h[FS_SHA256_SIZE];
    memset(h, 0x41, sizeof(h));
    CHECK(fs_state_set_app(st, "sdmc:/3ds/Anemone3DS.3dsx", "astronautlevel2/Anemone3DS", "v3.0.1", h));
    memset(h, 0x42, sizeof(h));
    CHECK(fs_state_set_app(st, "sdmc:/3ds/FBI/FBI.3dsx", "Steveice10/FBI", "2.6.1", h));
}

static bool parse(const char *json, fs_state_t *st)
{
    char err[160];
    err[0] = '\0';
    bool ok = fs_state_parse(json, FS_LANG_EN, st, err, sizeof(err));
    if (!ok) {
        CHECK(err[0] != '\0'); /* a failure always says why */
    }
    return ok;
}

/* Must fail and leave the state empty. */
static void expect_reject(const char *json, const char *what)
{
    sample(&b); /* start from something non-empty */
    if (parse(json, &b)) {
        fprintf(stderr, "  accepted: %s\n", what);
        CHECK(false);
    }
    CHECK_EQ_MEM(&b, &empty, sizeof(empty));
}

static void test_round_trip(void)
{
    sample(&a);
    char *json = fs_state_serialize(&a);
    CHECK(json != NULL);
    if (!json) {
        return;
    }
    CHECK(strstr(json, "\"schema\"") != NULL);
    CHECK(strstr(json, "1111111111111111111111111111111111111111111111111111111111111111") != NULL);
    CHECK(parse(json, &b));
    CHECK_EQ_MEM(&a, &b, sizeof(a));
    free(json);

    fs_state_init(&b);
    json = fs_state_serialize(&b);
    CHECK(json != NULL);
    if (json) {
        CHECK(parse(json, &a));
        CHECK_EQ_MEM(&a, &empty, sizeof(empty));
        free(json);
    }
}

static void test_optional_parts(void)
{
    CHECK(parse("{\"schema\": 1}", &b));
    CHECK_EQ_MEM(&b, &empty, sizeof(empty));
    CHECK(parse("{\"schema\": 1, \"luma\": {\"tag\": \"v13.5\"}}", &b));
    CHECK_EQ_STR(b.luma.tag, "v13.5");
    CHECK_EQ_INT(b.luma.nfiles, 0);
    CHECK_EQ_INT(b.gm9.nfiles, 0);
}

static void test_rejects(void)
{
    const char *H = "\"1111111111111111111111111111111111111111111111111111111111111111\"";
    char buf[512];
    expect_reject("", "empty text");
    expect_reject("not json", "not JSON");
    expect_reject("[1, 2]", "array at top level");
    expect_reject("{}", "no schema");
    expect_reject("{\"schema\": 2}", "schema 2");
    expect_reject("{\"schema\": \"1\"}", "schema as string");
    expect_reject("{\"schema\": 1, \"schema\": 1}", "schema twice");
    expect_reject("{\"schema\": 1, \"extra\": {}}", "unknown top-level key");
    expect_reject("{\"schema\": 1, \"luma\": 3}", "component not an object");
    expect_reject("{\"schema\": 1, \"luma\": {\"tag\": 5}}", "tag not a string");
    expect_reject("{\"schema\": 1, \"luma\": {\"tag\": \"v1234567890123456789012345678901\"}}", "tag too long");
    expect_reject("{\"schema\": 1, \"luma\": {\"tag\": \"v1\", \"other\": 1}}", "unknown component key");
    snprintf(buf, sizeof(buf), "{\"schema\": 1, \"luma\": {\"files\": {\"sdmc:/boot.firm\": \"xyz\"}}}");
    expect_reject(buf, "bad hex");
    snprintf(buf, sizeof(buf), "{\"schema\": 1, \"luma\": {\"files\": {\"boot.firm\": %s}}}", H);
    expect_reject(buf, "relative path in files");
    snprintf(buf, sizeof(buf), "{\"schema\": 1, \"luma\": {\"files\": {\"/ro/sys/HWCAL0.dat\": %s}}}", H);
    expect_reject(buf, "CTRNAND path outside the whitelist");
    snprintf(buf, sizeof(buf), "{\"schema\": 1, \"godmode9\": {\"gm9_release\": {\"../x\": %s}}}", H);
    expect_reject(buf, "traversal in gm9_release");
    snprintf(buf, sizeof(buf), "{\"schema\": 1, \"godmode9\": {\"gm9_release\": {\"a\": %s, \"a\": %s}}}", H, H);
    expect_reject(buf, "duplicate gm9_release key");
    snprintf(buf, sizeof(buf), "{\"schema\": 1, \"luma\": {\"gm9_release\": {\"a\": %s}}}", H);
    expect_reject(buf, "gm9_release outside godmode9");

    /* Half of a valid file: what a power cut while writing leaves behind. */
    sample(&a);
    char *json = fs_state_serialize(&a);
    CHECK(json != NULL);
    if (json) {
        json[strlen(json) / 2] = '\0';
        expect_reject(json, "truncated file");
        free(json);
    }

    /* One file over the limit. */
    size_t cap = 64 + (FS_STATE_MAX_FILES + 1) * 100;
    char *big = malloc(cap);
    CHECK(big != NULL);
    if (big) {
        size_t n = (size_t)snprintf(big, cap, "{\"schema\": 1, \"godmode9\": {\"gm9_release\": {");
        for (int i = 0; i <= FS_STATE_MAX_FILES; i++) {
            n += (size_t)snprintf(big + n, cap - n, "%s\"f%d\": %s", i ? ", " : "", i, H);
        }
        snprintf(big + n, cap - n, "}}}");
        expect_reject(big, "129 files");
        free(big);
    }
}

static void test_lookup(void)
{
    sample(&a);
    const uint8_t *h = fs_state_gm9_release_hash(&a, "scripts/GM9Megascript.gm9");
    CHECK(h != NULL);
    if (h) {
        CHECK_EQ_INT(h[0], 0x31);
    }
    h = fs_state_gm9_release_hash(&a, "languages/es.trf");
    CHECK(h != NULL && h[31] == 0x32);
    CHECK(fs_state_gm9_release_hash(&a, "scripts/Other.gm9") == NULL);
    CHECK(fs_state_gm9_release_hash(&a, "SCRIPTS/GM9Megascript.gm9") == NULL);
    CHECK(fs_state_gm9_release_hash(&empty, "scripts/GM9Megascript.gm9") == NULL);
}

#define HX "\"4141414141414141414141414141414141414141414141414141414141414141\""

/* {"schema": 1, "apps": {<entries>}} */
static const char *apps_json(const char *entries)
{
    static char buf[4096];
    snprintf(buf, sizeof(buf), "{\"schema\": 1, \"apps\": {%s}}", entries);
    return buf;
}

static void test_app_updated_and_sources(void)
{
    static fs_state_t a2, b2;
    fs_state_init(&a2);
    uint8_t h[FS_SHA256_SIZE];
    memset(h, 0x41, sizeof(h));
    CHECK(fs_state_set_app_updated(&a2, "sdmc:/3ds/Checkpoint.3dsx", "https://db.universal-team.net/3ds/checkpoint", "v5.3.0",
                                   "2026-10-13T19:22:44Z", h));
    CHECK(fs_state_set_app(&a2, "sdmc:/3ds/NetPass.3dsx", "https://gitlab.com/3ds-netpass/netpass", "v2.1.4", h));
    CHECK(fs_state_set_app(&a2, "sdmc:/3ds/CtrAlarmo.3dsx", "https://codeberg.org/FelixHomebrew/CtrAlarmo", "1.1.0", h));
    CHECK_EQ_STR(a2.apps[0].updated, "2026-10-13T19:22:44Z");
    CHECK_EQ_STR(a2.apps[1].updated, "");
    char *json = fs_state_serialize(&a2);
    CHECK(json != NULL);
    if (json) {
        CHECK(strstr(json, "\"updated\":\t\"2026-10-13T19:22:44Z\"") != NULL);
        CHECK(strstr(json, "\"https://gitlab.com/3ds-netpass/netpass\"") != NULL);
        /* records without a date write no "updated" key: old files stay as they were */
        const char *first = strstr(json, "updated");
        CHECK(first != NULL && strstr(first + 1, "updated") == NULL);
        CHECK(parse(json, &b2));
        CHECK_EQ_MEM(&a2, &b2, sizeof(a2));
        free(json);
    }
    /* an existing record without "updated" still loads (the field is optional) */
    CHECK(parse(apps_json("\"sdmc:/3ds/A.3dsx\": {\"repo\": \"a/b\", \"tag\": \"v1\", \"sha256\": " HX "}"), &b2));
    CHECK_EQ_STR(b2.apps[0].updated, "");
    CHECK(parse(apps_json("\"sdmc:/3ds/A.3dsx\": {\"repo\": \"https://codeberg.org/a/b\", \"tag\": \"v1\", "
                          "\"updated\": \"2024-06-18T00:21:50Z\", \"sha256\": " HX "}"), &b2));
    CHECK_EQ_STR(b2.apps[0].repo, "https://codeberg.org/a/b");
    CHECK_EQ_STR(b2.apps[0].updated, "2024-06-18T00:21:50Z");
    /* what does not load back is refused */
    expect_reject(apps_json("\"sdmc:/3ds/A.3dsx\": {\"repo\": \"a/b\", \"tag\": \"v1\", \"updated\": 5, \"sha256\": " HX "}"), "updated not text");
    expect_reject(apps_json("\"sdmc:/3ds/A.3dsx\": {\"repo\": \"a/b\", \"tag\": \"v1\", "
                            "\"updated\": \"2024-06-18T00:21:50Z-and-more-and-more-and-more\", \"sha256\": " HX "}"), "updated too long");
    expect_reject(apps_json("\"sdmc:/3ds/A.3dsx\": {\"repo\": \"a/b\", \"tag\": \"v1\", \"updated\": \"x\", \"updated\": \"y\", "
                            "\"sha256\": " HX "}"), "updated twice");
    expect_reject(apps_json("\"sdmc:/3ds/A.3dsx\": {\"repo\": \"https://evil.example/a/b\", \"tag\": \"v1\", \"sha256\": " HX "}"), "other host");
    expect_reject(apps_json("\"sdmc:/3ds/A.3dsx\": {\"repo\": \"http://codeberg.org/a/b\", \"tag\": \"v1\", \"sha256\": " HX "}"), "http");
    CHECK(!fs_state_set_app(&a2, "sdmc:/3ds/Z.3dsx", "https://evil.example/a/b", "v1", h));
    CHECK(!fs_state_set_app(&a2, "sdmc:/3ds/Z.3dsx", "http://gitlab.com/a/b", "v1", h));
    CHECK(!fs_state_set_app_updated(&a2, "sdmc:/3ds/Z.3dsx", "a/b", "v1", "2024-06-18T00:21:50Z-and-more-and-more-and-more", h));
    CHECK(fs_state_set_app_updated(&a2, "sdmc:/3ds/Z.3dsx", "a/b", "v1", NULL, h)); /* NULL = no date */
}

static void test_apps(void)
{
    sample(&a);
    CHECK_EQ_INT(a.napps, 2);
    CHECK_EQ_STR(a.apps[0].path, "sdmc:/3ds/Anemone3DS.3dsx");
    CHECK_EQ_STR(a.apps[0].repo, "astronautlevel2/Anemone3DS");
    CHECK_EQ_STR(a.apps[0].tag, "v3.0.1");
    CHECK_EQ_INT(a.apps[1].sha256[31], 0x42);
    char *json = fs_state_serialize(&a);
    CHECK(json != NULL);
    if (json) {
        CHECK(strstr(json, "\"apps\"") != NULL);
        CHECK(strstr(json, "\"astronautlevel2/Anemone3DS\"") != NULL);
        CHECK(parse(json, &b));
        CHECK_EQ_MEM(&a, &b, sizeof(a));
        free(json);
    }

    CHECK(parse(apps_json("\"sdmc:/3ds/A.3dsx\": {\"repo\": \"a/b\", \"tag\": \"v1.0\", \"sha256\": " HX "}"), &b));
    CHECK_EQ_INT(b.napps, 1);
    CHECK_EQ_STR(b.apps[0].path, "sdmc:/3ds/A.3dsx");
    CHECK_EQ_STR(b.apps[0].repo, "a/b");
    CHECK_EQ_STR(b.apps[0].tag, "v1.0");
    CHECK_EQ_INT(b.apps[0].sha256[0], 0x41);
    CHECK(parse("{\"schema\": 1, \"apps\": {}}", &b));
    CHECK_EQ_INT(b.napps, 0);

    /* find: FAT paths are case-insensitive */
    const fs_app_record_t *r = fs_state_find_app(&a, "SDMC:/3DS/fbi/fbi.3DSX");
    CHECK(r != NULL && strcmp(r->repo, "Steveice10/FBI") == 0);
    CHECK(fs_state_find_app(&a, "sdmc:/3ds/Other.3dsx") == NULL);
    CHECK(fs_state_find_app(&empty, "sdmc:/3ds/Anemone3DS.3dsx") == NULL);

    /* set replaces the record of the same file, in place */
    uint8_t h[FS_SHA256_SIZE];
    memset(h, 0x43, sizeof(h));
    CHECK(fs_state_set_app(&a, "sdmc:/3ds/anemone3ds.3dsx", "astronautlevel2/Anemone3DS", "v3.1", h));
    CHECK_EQ_INT(a.napps, 2);
    CHECK_EQ_STR(a.apps[0].tag, "v3.1");
    CHECK_EQ_STR(a.apps[0].path, "sdmc:/3ds/anemone3ds.3dsx");
    CHECK_EQ_INT(a.apps[0].sha256[0], 0x43);
    CHECK_EQ_STR(a.apps[1].tag, "2.6.1");

    /* set refuses what parse would refuse, and leaves the state as it was */
    memcpy(&b, &a, sizeof(a));
    CHECK(!fs_state_set_app(&a, "/3ds/a.3dsx", "a/b", "v1", h));
    CHECK(!fs_state_set_app(&a, "sdmc:/3ds/a.cia", "a/b", "v1", h));
    CHECK(!fs_state_set_app(&a, "sdmc:/3ds/a.3dsx", "a", "v1", h));
    CHECK(!fs_state_set_app(&a, "sdmc:/3ds/a.3dsx", "a/b", "v1234567890123456789012345678901", h));
    CHECK_EQ_MEM(&a, &b, sizeof(a));

    /* full: no 17th record */
    fs_state_init(&b);
    for (int i = 0; i < FS_APPS_MAX; i++) {
        char p[64];
        snprintf(p, sizeof(p), "sdmc:/3ds/a%d.3dsx", i);
        CHECK(fs_state_set_app(&b, p, "a/b", "v1", h));
    }
    CHECK_EQ_INT(b.napps, FS_APPS_MAX);
    CHECK(!fs_state_set_app(&b, "sdmc:/3ds/extra.3dsx", "a/b", "v1", h));
    CHECK(fs_state_set_app(&b, "sdmc:/3ds/a7.3dsx", "a/b", "v2", h)); /* replacing still works */
    CHECK_EQ_INT(b.napps, FS_APPS_MAX);
}

static void test_prune_apps(void)
{
    static fs_config_t cfg;
    fs_config_defaults(&cfg);
    cfg.napps = 1;
    strcpy(cfg.apps[0].path, "SDMC:/3ds/fbi/FBI.3dsx");
    sample(&a);
    fs_state_prune_apps(&a, &cfg);
    CHECK_EQ_INT(a.napps, 1);
    CHECK_EQ_STR(a.apps[0].path, "sdmc:/3ds/FBI/FBI.3dsx");
    CHECK_EQ_STR(a.apps[0].tag, "2.6.1");
    /* the freed slot is cleared, so the struct compares equal to a fresh parse */
    static fs_app_record_t zero;
    CHECK_EQ_MEM(&a.apps[1], &zero, sizeof(zero));
    cfg.napps = 0;
    fs_state_prune_apps(&a, &cfg);
    CHECK_EQ_INT(a.napps, 0);
    CHECK_EQ_MEM(&a.apps[0], &zero, sizeof(zero));
}

static void test_app_rejects(void)
{
    expect_reject("{\"schema\": 1, \"apps\": []}", "apps not an object");
    expect_reject("{\"schema\": 1, \"apps\": {}, \"apps\": {}}", "apps twice");
    expect_reject(apps_json("\"sdmc:/3ds/a.3dsx\": 1"), "entry not an object");
    expect_reject(apps_json("\"/3ds/a.3dsx\": {\"repo\": \"a/b\", \"tag\": \"v1\", \"sha256\": " HX "}"), "not an SD path");
    expect_reject(apps_json("\"sdmc:/3ds/a.cia\": {\"repo\": \"a/b\", \"tag\": \"v1\", \"sha256\": " HX "}"), "not a .3dsx");
    expect_reject(apps_json("\"sdmc:/3ds/a.3dsx\": {\"repo\": \"a/b\", \"tag\": \"v1\", \"sha256\": " HX "}, "
                            "\"sdmc:/3ds/A.3dsx\": {\"repo\": \"a/b\", \"tag\": \"v1\", \"sha256\": " HX "}"),
                  "same file twice");
    expect_reject(apps_json("\"sdmc:/3ds/a.3dsx\": {\"tag\": \"v1\", \"sha256\": " HX "}"), "no repo");
    expect_reject(apps_json("\"sdmc:/3ds/a.3dsx\": {\"repo\": \"a/b\", \"sha256\": " HX "}"), "no tag");
    expect_reject(apps_json("\"sdmc:/3ds/a.3dsx\": {\"repo\": \"a/b\", \"tag\": \"v1\"}"), "no sha256");
    expect_reject(apps_json("\"sdmc:/3ds/a.3dsx\": {\"repo\": \"a\", \"tag\": \"v1\", \"sha256\": " HX "}"), "bad repo");
    expect_reject(apps_json("\"sdmc:/3ds/a.3dsx\": {\"repo\": 5, \"tag\": \"v1\", \"sha256\": " HX "}"), "repo not text");
    expect_reject(apps_json("\"sdmc:/3ds/a.3dsx\": {\"repo\": \"a/b\", \"tag\": 1, \"sha256\": " HX "}"), "tag not text");
    expect_reject(apps_json("\"sdmc:/3ds/a.3dsx\": {\"repo\": \"a/b\", \"tag\": \"v1234567890123456789012345678901\", "
                            "\"sha256\": " HX "}"),
                  "tag too long");
    expect_reject(apps_json("\"sdmc:/3ds/a.3dsx\": {\"repo\": \"a/b\", \"tag\": \"v1\", \"sha256\": \"41\"}"), "bad hash");
    expect_reject(apps_json("\"sdmc:/3ds/a.3dsx\": {\"repo\": \"a/b\", \"tag\": \"v1\", \"sha256\": " HX ", \"x\": 1}"),
                  "unknown key");
    expect_reject(apps_json("\"sdmc:/3ds/a.3dsx\": {\"repo\": \"a/b\", \"tag\": \"v1\", \"tag\": \"v2\", \"sha256\": " HX "}"),
                  "tag twice");
    static char many[16384];
    size_t n = 0;
    for (int i = 0; i <= FS_APPS_MAX; i++) {
        n += (size_t)snprintf(many + n, sizeof(many) - n, "%s\"sdmc:/a%d.3dsx\": {\"repo\": \"a/b\", \"tag\": \"v1\", \"sha256\": " HX "}",
                              i ? ", " : "", i);
    }
    expect_reject(apps_json(many), "one app too many");
}

static void test_cias(void)
{
    static fs_state_t st, back;
    char err[200];
    fs_state_init(&st);
    CHECK_EQ_INT(st.ncias, 0);
    CHECK(fs_state_find_cia(&st, 0x000400000F800100ull) == NULL);
    CHECK(fs_state_set_cia(&st, 0x000400000F800100ull, 2145, "https://codeberg.org/FelixHomebrew/CtrAlarmo", "1.1.0", ""));
    CHECK(fs_state_set_cia(&st, 0x000400000BCFFF00ull, 5168, "https://db.universal-team.net/3ds/checkpoint", "v5.3.0", "2026-01-01T00:00:00Z"));
    CHECK_EQ_INT(st.ncias, 2);
    CHECK(fs_state_set_cia(&st, 0x000400000F800100ull, 2146, "https://codeberg.org/FelixHomebrew/CtrAlarmo", "1.1.1", NULL)); /* replaces */
    CHECK_EQ_INT(st.ncias, 2);
    const fs_cia_record_t *r = fs_state_find_cia(&st, 0x000400000F800100ull);
    CHECK(r != NULL);
    CHECK_EQ_INT(r->title_version, 2146);
    CHECK_EQ_STR(r->tag, "1.1.1");
    CHECK(fs_state_find_cia_by_repo(&st, "https://codeberg.org/felixhomebrew/ctralarmo") == r); /* repo without case */
    CHECK(fs_state_find_cia_by_repo(&st, "a/b") == NULL);

    char *json = fs_state_serialize(&st);
    CHECK(json != NULL);
    CHECK(strstr(json, "\"000400000f800100\"") != NULL); /* lower-case 16 digits as the key */
    CHECK(strstr(json, "\"title_version\":\t2146") != NULL);
    CHECK(fs_state_parse(json, FS_LANG_EN, &back, err, sizeof(err)));
    CHECK_EQ_INT(back.ncias, 2);
    CHECK_EQ_INT(fs_state_find_cia(&back, 0x000400000BCFFF00ull)->title_version, 5168);
    CHECK_EQ_STR(fs_state_find_cia(&back, 0x000400000BCFFF00ull)->updated, "2026-01-01T00:00:00Z");
    CHECK_EQ_STR(fs_state_find_cia(&back, 0x000400000F800100ull)->updated, "");
    free(json);

    /* no CIA records: the key is not written, and a file without it loads (files from before CIAs) */
    fs_state_init(&st);
    json = fs_state_serialize(&st);
    CHECK(strstr(json, "cias") == NULL);
    CHECK(fs_state_parse(json, FS_LANG_EN, &back, err, sizeof(err)));
    CHECK_EQ_INT(back.ncias, 0);
    free(json);

    /* rejected, with the state left as init */
    static const char *const bad[] = {
        "{\"schema\":1,\"cias\":[]}",
        "{\"schema\":1,\"cias\":{\"F800100\":{\"repo\":\"a/b\",\"tag\":\"v\",\"title_version\":1}}}",
        "{\"schema\":1,\"cias\":{\"000400000F800100\":{\"repo\":\"a/b\",\"tag\":\"v\",\"title_version\":1}}}", /* upper case */
        "{\"schema\":1,\"cias\":{\"000400000f800100\":5}}",
        "{\"schema\":1,\"cias\":{\"000400000f800100\":{\"repo\":\"https://example.com/a\",\"tag\":\"v\",\"title_version\":1}}}",
        "{\"schema\":1,\"cias\":{\"000400000f800100\":{\"repo\":\"a/b\",\"title_version\":1}}}",
        "{\"schema\":1,\"cias\":{\"000400000f800100\":{\"repo\":\"a/b\",\"tag\":\"v\"}}}",
        "{\"schema\":1,\"cias\":{\"000400000f800100\":{\"tag\":\"v\",\"title_version\":1}}}",
        "{\"schema\":1,\"cias\":{\"000400000f800100\":{\"repo\":\"a/b\",\"tag\":\"v\",\"title_version\":65536}}}",
        "{\"schema\":1,\"cias\":{\"000400000f800100\":{\"repo\":\"a/b\",\"tag\":\"v\",\"title_version\":-1}}}",
        "{\"schema\":1,\"cias\":{\"000400000f800100\":{\"repo\":\"a/b\",\"tag\":\"v\",\"title_version\":1.5}}}",
        "{\"schema\":1,\"cias\":{\"000400000f800100\":{\"repo\":\"a/b\",\"tag\":\"v\",\"title_version\":\"1\"}}}",
        "{\"schema\":1,\"cias\":{\"000400000f800100\":{\"repo\":\"a/b\",\"tag\":\"v\",\"title_version\":1,\"x\":1}}}",
        "{\"schema\":1,\"cias\":{\"000400000f800100\":{\"repo\":\"a/b\",\"tag\":\"v\",\"title_version\":1,\"title_version\":2}}}",
        "{\"schema\":1,\"cias\":{\"000400000f800100\":{\"repo\":\"a/b\",\"tag\":\"v\",\"title_version\":1}},\"cias\":{}}",
        "{\"schema\":1,\"cias\":{\"000400000f800100\":{\"repo\":\"a/b\",\"tag\":\"v\",\"title_version\":1},\"000400000f800100\":{\"repo\":\"a/b\",\"tag\":\"v\",\"title_version\":1}}}",
        "{\"schema\":1,\"cias\":{\"000400000f800100\":{\"repo\":\"a/b\",\"tag\":\"v\",\"title_version\":1,\"updated\":5}}}",
        "{\"schema\":1,\"cias\":{\"000400000f800100\":{\"repo\":\"a/b\",\"tag\":\"0123456789012345678901234567890123\",\"title_version\":1}}}",
    };
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
        back.ncias = 7;
        if (fs_state_parse(bad[i], FS_LANG_EN, &back, err, sizeof(err))) {
            fprintf(stderr, "  accepted: %s\n", bad[i]);
        }
        CHECK(!fs_state_parse(bad[i], FS_LANG_EN, &back, err, sizeof(err)));
        CHECK_EQ_INT(back.ncias, 0);
    }
    /* setters refuse what would not load back */
    fs_state_init(&st);
    CHECK(!fs_state_set_cia(&st, 1, 1, "https://example.com/a", "v", ""));
    CHECK(!fs_state_set_cia(&st, 1, 1, "a/b", "0123456789012345678901234567890123", ""));
    CHECK(!fs_state_set_cia(&st, 1, 1, "a/b", "v", "0123456789012345678901234567890123456789"));
    CHECK_EQ_INT(st.ncias, 0);
    for (int i = 0; i < FS_APPS_MAX; i++) {
        char repo[16];
        snprintf(repo, sizeof(repo), "a/r%d", i);
        CHECK(fs_state_set_cia(&st, 0x0004000000000000ull + ((uint64_t)(0x300 + i) << 8), 1, repo, "v", ""));
    }
    CHECK(!fs_state_set_cia(&st, 0x0004000000FFFF00ull, 1, "a/new", "v", "")); /* full */
    CHECK(fs_state_set_cia(&st, 0x0004000000030000ull, 9, "a/r0", "v", ""));   /* but a replacement still works */

    /* the same repo under another title ID replaces the old record */
    fs_state_init(&st);
    CHECK(fs_state_set_cia(&st, 0x000400000F800100ull, 1, "a/b", "v1", ""));
    CHECK(fs_state_set_cia(&st, 0x000400000BCFFF00ull, 1, "c/d", "v1", ""));
    CHECK(fs_state_set_cia(&st, 0x000400000BAFE000ull, 2, "A/B", "v2", ""));
    CHECK_EQ_INT(st.ncias, 2);
    CHECK(fs_state_find_cia(&st, 0x000400000F800100ull) == NULL);
    CHECK_EQ_STR(fs_state_find_cia_by_repo(&st, "a/b")->tag, "v2");
    CHECK(fs_state_find_cia(&st, 0x000400000BCFFF00ull) != NULL);

    /* prune: kept only for an app that installs CIAs, by repo */
    static fs_config_t cfg;
    fs_config_defaults(&cfg);
    fs_state_init(&st);
    CHECK(fs_state_set_cia(&st, 0x000400000F800100ull, 1, "a/b", "v", ""));
    CHECK(fs_state_set_cia(&st, 0x000400000BCFFF00ull, 1, "c/d", "v", ""));
    CHECK(fs_state_set_cia(&st, 0x000400000BAFE000ull, 1, "e/f", "v", ""));
    cfg.napps = 3;
    strcpy(cfg.apps[0].repo, "A/B"); /* case ignored */
    cfg.apps[0].format = FS_APP_FMT_CIA;
    strcpy(cfg.apps[1].repo, "c/d");
    cfg.apps[1].format = FS_APP_FMT_3DSX; /* no longer installs a CIA */
    strcpy(cfg.apps[2].repo, "e/f");
    cfg.apps[2].format = FS_APP_FMT_BOTH;
    fs_state_prune_cias(&st, &cfg);
    CHECK_EQ_INT(st.ncias, 2);
    CHECK(fs_state_find_cia(&st, 0x000400000F800100ull) != NULL);
    CHECK(fs_state_find_cia(&st, 0x000400000BCFFF00ull) == NULL);
    CHECK(fs_state_find_cia(&st, 0x000400000BAFE000ull) != NULL);
    CHECK_EQ_INT(st.cias[2].title_id, 0); /* the freed slot is zeroed */
}

/* "cia_heads": what the head of a release's .cia said (title ID and version), so it is fetched once per release, not on
 * every check. Valid only for the same repo, asset, tag and `updated`. */
static void test_cia_heads(void)
{
    static fs_state_t st, back;
    char err[200];
    fs_state_init(&st);
    CHECK_EQ_INT(st.ncia_heads, 0);
    CHECK(fs_state_find_cia_head(&st, "a/b", "x.cia", "v1", "") == NULL);
    CHECK(fs_state_set_cia_head(&st, "a/b", "x.cia", "v1", NULL, 0x000400000F800100ull, 2145)); /* NULL = "" */
    CHECK(fs_state_set_cia_head(&st, "https://db.universal-team.net/3ds/checkpoint", "Checkpoint.cia", "v5.3.0", "2026-01-01T00:00:00Z",
                                0x000400000BCFFF00ull, 5168));
    CHECK_EQ_INT(st.ncia_heads, 2);
    const fs_cia_head_record_t *h = fs_state_find_cia_head(&st, "A/B", "x.cia", "v1", NULL); /* repo without case; NULL = "" */
    CHECK(h != NULL);
    CHECK(h->title_id == 0x000400000F800100ull);
    CHECK_EQ_INT(h->title_version, 2145);
    /* another asset, tag or date: not this release */
    CHECK(fs_state_find_cia_head(&st, "a/b", "y.cia", "v1", "") == NULL);
    CHECK(fs_state_find_cia_head(&st, "a/b", "X.cia", "v1", "") == NULL);
    CHECK(fs_state_find_cia_head(&st, "a/b", "x.cia", "v2", "") == NULL);
    CHECK(fs_state_find_cia_head(&st, "a/b", "x.cia", "v1", "2026-01-01T00:00:00Z") == NULL);
    CHECK(fs_state_find_cia_head(&st, "c/d", "x.cia", "v1", "") == NULL);
    /* one per repo: a new release replaces it */
    CHECK(fs_state_set_cia_head(&st, "a/B", "x.cia", "v2", "", 0x000400000F800100ull, 2146));
    CHECK_EQ_INT(st.ncia_heads, 2);
    CHECK(fs_state_find_cia_head(&st, "a/b", "x.cia", "v1", "") == NULL);
    CHECK_EQ_INT(fs_state_find_cia_head(&st, "a/b", "x.cia", "v2", "")->title_version, 2146);

    char *json = fs_state_serialize(&st);
    CHECK(json != NULL);
    CHECK(strstr(json, "\"cia_heads\"") != NULL);
    CHECK(strstr(json, "\"title_id\":\t\"000400000f800100\"") != NULL);
    CHECK(fs_state_parse(json, FS_LANG_EN, &back, err, sizeof(err)));
    CHECK_EQ_INT(back.ncia_heads, 2);
    h = fs_state_find_cia_head(&back, "https://db.universal-team.net/3ds/checkpoint", "Checkpoint.cia", "v5.3.0", "2026-01-01T00:00:00Z");
    CHECK(h != NULL);
    CHECK(h->title_id == 0x000400000BCFFF00ull);
    CHECK_EQ_INT(h->title_version, 5168);
    CHECK(fs_state_find_cia_head(&back, "a/b", "x.cia", "v2", "") != NULL);
    free(json);

    /* none: the key is not written (older FirmSync versions load the file) */
    fs_state_init(&st);
    json = fs_state_serialize(&st);
    CHECK(strstr(json, "cia_heads") == NULL);
    free(json);

    static const char *const bad[] = {
        "{\"schema\":1,\"cia_heads\":[]}",
        "{\"schema\":1,\"cia_heads\":{\"a/b\":5}}",
        "{\"schema\":1,\"cia_heads\":{\"https://example.com/a\":{\"asset\":\"x.cia\",\"tag\":\"v\",\"title_id\":\"000400000f800100\",\"title_version\":1}}}",
        "{\"schema\":1,\"cia_heads\":{\"a/b\":{\"tag\":\"v\",\"title_id\":\"000400000f800100\",\"title_version\":1}}}",
        "{\"schema\":1,\"cia_heads\":{\"a/b\":{\"asset\":\"\",\"tag\":\"v\",\"title_id\":\"000400000f800100\",\"title_version\":1}}}",
        "{\"schema\":1,\"cia_heads\":{\"a/b\":{\"asset\":\"x.cia\",\"title_id\":\"000400000f800100\",\"title_version\":1}}}",
        "{\"schema\":1,\"cia_heads\":{\"a/b\":{\"asset\":\"x.cia\",\"tag\":\"v\",\"title_version\":1}}}",
        "{\"schema\":1,\"cia_heads\":{\"a/b\":{\"asset\":\"x.cia\",\"tag\":\"v\",\"title_id\":\"000400000f800100\"}}}",
        "{\"schema\":1,\"cia_heads\":{\"a/b\":{\"asset\":\"x.cia\",\"tag\":\"v\",\"title_id\":\"F800100\",\"title_version\":1}}}",
        "{\"schema\":1,\"cia_heads\":{\"a/b\":{\"asset\":\"x.cia\",\"tag\":\"v\",\"title_id\":\"000400000F800100\",\"title_version\":1}}}",
        "{\"schema\":1,\"cia_heads\":{\"a/b\":{\"asset\":\"x.cia\",\"tag\":\"v\",\"title_id\":5,\"title_version\":1}}}",
        "{\"schema\":1,\"cia_heads\":{\"a/b\":{\"asset\":\"x.cia\",\"tag\":\"v\",\"title_id\":\"000400000f800100\",\"title_version\":65536}}}",
        "{\"schema\":1,\"cia_heads\":{\"a/b\":{\"asset\":\"x.cia\",\"tag\":\"v\",\"title_id\":\"000400000f800100\",\"title_version\":1.5}}}",
        "{\"schema\":1,\"cia_heads\":{\"a/b\":{\"asset\":\"x.cia\",\"tag\":\"v\",\"title_id\":\"000400000f800100\",\"title_version\":1,\"x\":1}}}",
        "{\"schema\":1,\"cia_heads\":{\"a/b\":{\"asset\":\"x.cia\",\"asset\":\"y.cia\",\"tag\":\"v\",\"title_id\":\"000400000f800100\",\"title_version\":1}}}",
        "{\"schema\":1,\"cia_heads\":{\"a/b\":{\"asset\":\"x.cia\",\"tag\":\"v\",\"title_id\":\"000400000f800100\",\"title_version\":1,\"updated\":5}}}",
        "{\"schema\":1,\"cia_heads\":{\"a/b\":{\"asset\":\"x.cia\",\"tag\":\"0123456789012345678901234567890123\",\"title_id\":\"000400000f800100\",\"title_version\":1}}}",
        "{\"schema\":1,\"cia_heads\":{\"a/b\":{\"asset\":\"x.cia\",\"tag\":\"v\",\"title_id\":\"000400000f800100\",\"title_version\":1},\"A/B\":{\"asset\":\"x.cia\",\"tag\":\"v\",\"title_id\":\"000400000f800100\",\"title_version\":1}}}",
        "{\"schema\":1,\"cia_heads\":{},\"cia_heads\":{}}",
    };
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
        back.ncia_heads = 7;
        if (fs_state_parse(bad[i], FS_LANG_EN, &back, err, sizeof(err))) {
            fprintf(stderr, "  accepted: %s\n", bad[i]);
        }
        CHECK(!fs_state_parse(bad[i], FS_LANG_EN, &back, err, sizeof(err)));
        CHECK_EQ_INT(back.ncia_heads, 0);
    }
    /* setters refuse what would not load back */
    fs_state_init(&st);
    CHECK(!fs_state_set_cia_head(&st, "https://example.com/a", "x.cia", "v", "", 1, 1));
    CHECK(!fs_state_set_cia_head(&st, "a/b", "", "v", "", 1, 1));
    CHECK(!fs_state_set_cia_head(&st, "a/b", "x.cia", "0123456789012345678901234567890123", "", 1, 1));
    CHECK(!fs_state_set_cia_head(&st, "a/b", "x.cia", "v", "0123456789012345678901234567890123456789", 1, 1));
    char longname[FS_ASSET_NAME_MAX + 1];
    memset(longname, 'a', FS_ASSET_NAME_MAX);
    longname[FS_ASSET_NAME_MAX] = '\0';
    CHECK(!fs_state_set_cia_head(&st, "a/b", longname, "v", "", 1, 1));
    longname[FS_ASSET_NAME_MAX - 1] = '\0';
    CHECK(fs_state_set_cia_head(&st, "a/b", longname, "v", "", 1, 1)); /* the longest name that fits */
    fs_state_init(&st);
    for (int i = 0; i < FS_APPS_MAX; i++) {
        char repo[16];
        snprintf(repo, sizeof(repo), "a/r%d", i);
        CHECK(fs_state_set_cia_head(&st, repo, "x.cia", "v", "", 1, 1));
    }
    CHECK(!fs_state_set_cia_head(&st, "a/new", "x.cia", "v", "", 1, 1)); /* full */
    CHECK(fs_state_set_cia_head(&st, "a/r0", "x.cia", "v2", "", 1, 2));  /* but a replacement still works */
    CHECK_EQ_INT(st.ncia_heads, FS_APPS_MAX);

    /* prune: kept only for an app that installs CIAs, by repo */
    static fs_config_t cfg;
    fs_config_defaults(&cfg);
    fs_state_init(&st);
    CHECK(fs_state_set_cia_head(&st, "a/b", "x.cia", "v", "", 1, 1));
    CHECK(fs_state_set_cia_head(&st, "c/d", "x.cia", "v", "", 2, 1));
    CHECK(fs_state_set_cia_head(&st, "e/f", "x.cia", "v", "", 3, 1));
    cfg.napps = 3;
    strcpy(cfg.apps[0].repo, "A/B");
    cfg.apps[0].format = FS_APP_FMT_CIA;
    strcpy(cfg.apps[1].repo, "c/d");
    cfg.apps[1].format = FS_APP_FMT_3DSX;
    strcpy(cfg.apps[2].repo, "e/f");
    cfg.apps[2].format = FS_APP_FMT_BOTH;
    fs_state_prune_cia_heads(&st, &cfg);
    CHECK_EQ_INT(st.ncia_heads, 2);
    CHECK(fs_state_find_cia_head(&st, "a/b", "x.cia", "v", "") != NULL);
    CHECK(fs_state_find_cia_head(&st, "c/d", "x.cia", "v", "") == NULL);
    CHECK(fs_state_find_cia_head(&st, "e/f", "x.cia", "v", "") != NULL);
    CHECK(st.cia_heads[2].title_id == 0); /* the freed slot is zeroed */
}

static void test_ctrnand_files(void)
{
    fs_component_state_t c;
    memset(&c, 0, sizeof(c));
    uint8_t h1[FS_SHA256_SIZE], h2[FS_SHA256_SIZE];
    memset(h1, 0x51, sizeof(h1));
    memset(h2, 0x52, sizeof(h2));
    /* a synced file is recorded under its CTRNAND path; a second sync of the same path replaces the hash */
    CHECK(fs_state_set_ctrnand_file(&c, "/boot.firm", h1));
    CHECK_EQ_INT(c.nfiles, 1);
    CHECK_EQ_STR(c.files[0].path, "/boot.firm");
    CHECK_EQ_MEM(c.files[0].sha256, h1, FS_SHA256_SIZE);
    CHECK(fs_state_set_ctrnand_file(&c, "/boot.firm", h2));
    CHECK_EQ_INT(c.nfiles, 1);
    CHECK_EQ_MEM(c.files[0].sha256, h2, FS_SHA256_SIZE);
    /* other entries (the SD files) are left alone */
    strcpy(c.files[c.nfiles].path, "sdmc:/boot.firm");
    memset(c.files[c.nfiles].sha256, 0x11, FS_SHA256_SIZE);
    c.nfiles++;
    CHECK(fs_state_set_ctrnand_file(&c, "/rw/luma/payloads/GodMode9.firm", h1));
    CHECK_EQ_INT(c.nfiles, 3);
    CHECK_EQ_STR(c.files[1].path, "sdmc:/boot.firm");
    /* only whitelisted CTRNAND paths are recorded; nothing changes on a refusal */
    CHECK(!fs_state_set_ctrnand_file(&c, "/boot.firm.bak", h1));
    CHECK(!fs_state_set_ctrnand_file(&c, "/rw/sys/x", h1));
    CHECK(!fs_state_set_ctrnand_file(&c, "sdmc:/boot.firm", h1));
    CHECK(!fs_state_set_ctrnand_file(&c, "/rw/luma/../x", h1));
    CHECK_EQ_INT(c.nfiles, 3);
    /* a full list refuses a new path but still replaces an existing one */
    while (c.nfiles < FS_STATE_MAX_FILES) {
        strcpy(c.files[c.nfiles].path, "sdmc:/x");
        c.nfiles++;
    }
    CHECK(!fs_state_set_ctrnand_file(&c, "/rw/luma/payloads/Other.firm", h1));
    CHECK_EQ_INT(c.nfiles, FS_STATE_MAX_FILES);
    CHECK(fs_state_set_ctrnand_file(&c, "/boot.firm", h1));
    CHECK_EQ_MEM(c.files[0].sha256, h1, FS_SHA256_SIZE);
    /* and it survives the JSON round trip */
    fs_state_t st, back;
    fs_state_init(&st);
    CHECK(fs_state_set_ctrnand_file(&st.luma, "/boot.firm", h1));
    char *json = fs_state_serialize(&st);
    char err[160];
    CHECK(json != NULL && fs_state_parse(json, FS_LANG_EN, &back, err, sizeof(err)));
    CHECK_EQ_INT(back.luma.nfiles, 1);
    CHECK_EQ_STR(back.luma.files[0].path, "/boot.firm");
    free(json);
}

/* GodMode9's SD records (gm9.tag, gm9.files, gm9_release) and milestone 6's CTRNAND records (files by CTRNAND path, in the
 * same gm9 component) live in one state.json: neither clobbers the other and both survive serialize + parse. */
static void test_gm9_and_ctrnand_share_state(void)
{
    fs_state_t st, back;
    sample(&st);
    uint8_t h[FS_SHA256_SIZE];
    memset(h, 0x61, sizeof(h));
    CHECK(fs_state_set_ctrnand_file(&st.gm9, "/rw/luma/payloads/GodMode9.firm", h));
    CHECK_EQ_INT(st.gm9.nfiles, 2);
    CHECK_EQ_INT(st.ngm9_release, 2);
    char *json = fs_state_serialize(&st);
    char err[160];
    CHECK(json != NULL && fs_state_parse(json, FS_LANG_EN, &back, err, sizeof(err)));
    CHECK_EQ_STR(back.gm9.tag, "v2.2.3");
    CHECK_EQ_INT(back.gm9.nfiles, 2);
    CHECK_EQ_STR(back.gm9.files[0].path, "sdmc:/luma/payloads/GodMode9.firm");
    CHECK_EQ_MEM(back.gm9.files[0].sha256, st.gm9.files[0].sha256, FS_SHA256_SIZE);
    CHECK_EQ_STR(back.gm9.files[1].path, "/rw/luma/payloads/GodMode9.firm");
    CHECK_EQ_MEM(back.gm9.files[1].sha256, h, FS_SHA256_SIZE);
    CHECK_EQ_INT(back.ngm9_release, 2);
    CHECK(fs_state_gm9_release_hash(&back, "scripts/GM9Megascript.gm9") != NULL);
    CHECK(fs_state_gm9_release_hash(&back, "languages/es.trf") != NULL);
    /* the other direction: a new SD record keeps the CTRNAND one when the caller keeps the list */
    CHECK(fs_state_set_ctrnand_file(&back.gm9, "/rw/luma/payloads/GodMode9.firm", st.gm9.files[0].sha256));
    CHECK_EQ_INT(back.gm9.nfiles, 2);
    CHECK_EQ_INT(back.ngm9_release, 2);
    free(json);
}

/* "gm9_aux": the .bak and .new files FirmSync made in gm9/, by absolute SD path. */
static void test_gm9_aux(void)
{
    fs_state_t st, back;
    fs_state_init(&st);
    uint8_t h1[FS_SHA256_SIZE], h2[FS_SHA256_SIZE];
    memset(h1, 0x71, sizeof(h1));
    memset(h2, 0x72, sizeof(h2));
    CHECK(fs_state_gm9_aux_hash(&st, "sdmc:/gm9/a.gm9.bak") == NULL);
    CHECK(fs_state_set_gm9_aux(&st, "sdmc:/gm9/a.gm9.bak", h1));
    CHECK(fs_state_set_gm9_aux(&st, "sdmc:/gm9/a.gm9.new", h2));
    CHECK_EQ_INT(st.ngm9_aux, 2);
    CHECK_EQ_MEM(fs_state_gm9_aux_hash(&st, "sdmc:/gm9/a.gm9.bak"), h1, FS_SHA256_SIZE);
    /* FAT: the same file under another case is the same entry, and replacing keeps one entry */
    CHECK_EQ_MEM(fs_state_gm9_aux_hash(&st, "sdmc:/GM9/A.gm9.BAK"), h1, FS_SHA256_SIZE);
    CHECK(fs_state_set_gm9_aux(&st, "sdmc:/GM9/A.gm9.bak", h2));
    CHECK_EQ_INT(st.ngm9_aux, 2);
    CHECK_EQ_MEM(fs_state_gm9_aux_hash(&st, "sdmc:/gm9/a.gm9.bak"), h2, FS_SHA256_SIZE);
    CHECK(fs_state_gm9_aux_hash(&st, "sdmc:/gm9/other.bak") == NULL);
    /* only plain SD paths */
    CHECK(!fs_state_set_gm9_aux(&st, "/rw/luma/x", h1));
    CHECK(!fs_state_set_gm9_aux(&st, "sdmc:/gm9/../x.bak", h1));
    CHECK(!fs_state_set_gm9_aux(&st, "scripts/a.bak", h1));
    CHECK_EQ_INT(st.ngm9_aux, 2);
    /* it survives serialize + parse, and the other lists stay as they were */
    sample(&a);
    CHECK(fs_state_set_gm9_aux(&a, "sdmc:/gm9/a.gm9.new", h1));
    char *json = fs_state_serialize(&a);
    char err[160];
    CHECK(json != NULL && fs_state_parse(json, FS_LANG_EN, &back, err, sizeof(err)));
    CHECK_EQ_INT(back.ngm9_aux, 1);
    CHECK_EQ_MEM(fs_state_gm9_aux_hash(&back, "sdmc:/gm9/a.gm9.new"), h1, FS_SHA256_SIZE);
    CHECK_EQ_INT(back.ngm9_release, 2);
    CHECK_EQ_INT(back.gm9.nfiles, 1);
    free(json);
    /* an empty list is not written at all, so older readers are unaffected */
    sample(&a);
    json = fs_state_serialize(&a);
    CHECK(json != NULL && strstr(json, "gm9_aux") == NULL);
    free(json);
    /* a full list refuses a new path but replaces an old one */
    for (size_t i = 0; st.ngm9_aux < FS_STATE_MAX_FILES; i++) {
        char path[64];
        snprintf(path, sizeof(path), "sdmc:/gm9/f%zu.bak", i);
        CHECK(fs_state_set_gm9_aux(&st, path, h1));
    }
    CHECK(!fs_state_set_gm9_aux(&st, "sdmc:/gm9/one-more.bak", h1));
    CHECK(fs_state_set_gm9_aux(&st, "sdmc:/gm9/f0.bak", h2));
    CHECK_EQ_INT(st.ngm9_aux, FS_STATE_MAX_FILES);
    /* a damaged list is refused as the other lists are */
    const char *bad_path = "{\"schema\":1,\"luma\":{\"tag\":\"\",\"files\":{}},\"godmode9\":{\"tag\":\"\",\"files\":{},"
                           "\"gm9_aux\":{\"scripts/a.bak\":\"%s\"}},\"apps\":{}}";
    char hex[FS_SHA256_HEX_SIZE], text[512];
    fs_sha256_to_hex(h1, hex);
    snprintf(text, sizeof(text), bad_path, hex);
    CHECK(!fs_state_parse(text, FS_LANG_EN, &back, err, sizeof(err)));
    CHECK_EQ_STR(err, "gm9_aux: invalid path: scripts/a.bak");
    CHECK_EQ_INT(back.ngm9_aux, 0);
}

static void test_messages(void)
{
    char err[160];
    CHECK(!fs_state_parse("{}", FS_LANG_EN, &b, err, sizeof(err)));
    CHECK_EQ_STR(err, "state.json does not say its version (schema)");
    CHECK(!fs_state_parse("{}", FS_LANG_ES, &b, err, sizeof(err)));
    CHECK_EQ_STR(err, "state.json no dice su versión (schema)");
    CHECK(!fs_state_parse(apps_json("\"sdmc:/3ds/a.3dsx\": {\"tag\": \"v1\", \"sha256\": " HX "}"), FS_LANG_EN, &b, err,
                          sizeof(err)));
    CHECK_EQ_STR(err, "apps: sdmc:/3ds/a.3dsx: repo is missing");
    CHECK(!fs_state_parse(apps_json("\"sdmc:/3ds/a.3dsx\": {\"tag\": \"v1\", \"sha256\": " HX "}"), FS_LANG_ES, &b, err,
                          sizeof(err)));
    CHECK_EQ_STR(err, "apps: sdmc:/3ds/a.3dsx: falta repo");
}

static void test_state_kept_roundtrip(void)
{
    static fs_state_t a, back;
    uint8_t h1[FS_SHA256_SIZE], h2[FS_SHA256_SIZE];
    memset(h1, 0x41, sizeof(h1));
    memset(h2, 0x42, sizeof(h2));
    fs_state_init(&a);
    CHECK(fs_state_kept_hash(&a, "sdmc:/3ds/x/user.key") == NULL);
    CHECK(fs_state_set_kept(&a, "sdmc:/3ds/x/user.key", h1));
    CHECK(fs_state_set_kept(&a, "sdmc:/cfg/y.ini", h2));
    CHECK_EQ_INT(a.nkept, 2);
    CHECK(fs_state_set_kept(&a, "sdmc:/CFG/Y.ini", h1)); /* same file on FAT: replaced, not added */
    CHECK_EQ_INT(a.nkept, 2);
    CHECK(!fs_state_set_kept(&a, "/3ds/x", h1)); /* not an SD path */
    CHECK(!fs_state_set_kept(&a, "sdmc:/a/../b", h1));
    CHECK_EQ_INT(a.nkept, 2);
    CHECK(fs_state_set_kept(&a, "sdmc:/cfg/y.ini", h2));
    char *json = fs_state_serialize(&a);
    char err[160];
    CHECK(json != NULL && fs_state_parse(json, FS_LANG_EN, &back, err, sizeof(err)));
    CHECK_EQ_INT(back.nkept, 2);
    CHECK_EQ_MEM(fs_state_kept_hash(&back, "sdmc:/3DS/X/USER.KEY"), h1, FS_SHA256_SIZE);
    CHECK_EQ_MEM(fs_state_kept_hash(&back, "sdmc:/CFG/y.ini"), h2, FS_SHA256_SIZE);
    CHECK(fs_state_kept_hash(&back, "sdmc:/other") == NULL);
    free(json);
    CHECK(fs_state_drop_kept(&a, "sdmc:/3ds/X/user.key"));
    CHECK(!fs_state_drop_kept(&a, "sdmc:/3ds/x/user.key"));
    CHECK_EQ_INT(a.nkept, 1);
    CHECK_EQ_MEM(fs_state_kept_hash(&a, "sdmc:/cfg/y.ini"), h2, FS_SHA256_SIZE);
}

static void test_state_without_kept_loads(void)
{
    static fs_state_t st;
    char err[160];
    st.nkept = 7;
    CHECK(fs_state_parse("{\"schema\": 1}", FS_LANG_EN, &st, err, sizeof(err)));
    CHECK_EQ_INT(st.nkept, 0);
    fs_state_init(&st);
    char *json = fs_state_serialize(&st);
    CHECK(json != NULL && strstr(json, "kept") == NULL); /* absent when empty */
    free(json);
}

static void test_state_kept_full(void)
{
    static fs_state_t st;
    uint8_t h[FS_SHA256_SIZE];
    memset(h, 0x43, sizeof(h));
    fs_state_init(&st);
    for (int i = 0; i < FS_STATE_MAX_KEPT; i++) {
        char p[64];
        snprintf(p, sizeof(p), "sdmc:/k/%d.ini", i);
        CHECK(fs_state_set_kept(&st, p, h));
    }
    CHECK_EQ_INT(st.nkept, 256);
    CHECK(!fs_state_set_kept(&st, "sdmc:/k/one-more.ini", h)); /* the 257th */
    CHECK_EQ_INT(st.nkept, 256);
    CHECK(fs_state_set_kept(&st, "sdmc:/k/0.ini", h)); /* replacing needs no room */
}

static void test_state_kept_rejects(void)
{
    static fs_state_t st;
    char err[200], json[700];
#define SHA "\"sha256\": \"4141414141414141414141414141414141414141414141414141414141414141\""
    const char *bodies[] = {
        "[{\"path\": \"sdmc:/a/b\", \"sha256\": \"zz\"}]",                                  /* bad hex */
        "[{\"path\": \"/a/b\", " SHA "}]",                                                      /* not an SD path */
        "[{\"path\": \"sdmc:/a\", " SHA "}, {\"path\": \"sdmc:/A\", " SHA "}]",                     /* same file twice */
        "[{\"path\": \"sdmc:/a\"}]",                                                        /* no hash */
        "[{" SHA "}]",                                                                       /* no path */
        "[{\"path\": \"sdmc:/a\", " SHA ", \"extra\": 1}]",                                     /* unknown key */
        "[{\"path\": \"sdmc:/a\", \"path\": \"sdmc:/b\", " SHA "}]",                            /* repeated key */
        "[1]",                                                                              /* not an object */
        "{}",                                                                               /* not a list */
    };
    for (size_t i = 0; i < sizeof(bodies) / sizeof(bodies[0]); i++) {
        const char *body = bodies[i];
        snprintf(json, sizeof(json), "{\"schema\": 1, \"kept\": %s}", body);
        err[0] = '\0';
        CHECK(!fs_state_parse(json, i % 2 ? FS_LANG_ES : FS_LANG_EN, &st, err, sizeof(err)));
        CHECK(strstr(err, "kept") != NULL);
        CHECK_EQ_INT(st.nkept, 0);
    }
#undef SHA
    snprintf(json, sizeof(json), "{\"schema\": 1, \"kept\": [], \"kept\": []}"); /* repeated top-level key */
    CHECK(!fs_state_parse(json, FS_LANG_EN, &st, err, sizeof(err)));
}

int main(void)
{
    fs_state_init(&empty);
    test_round_trip();
    test_optional_parts();
    test_rejects();
    test_lookup();
    test_apps();
    test_app_updated_and_sources();
    test_prune_apps();
    test_app_rejects();
    test_cias();
    test_cia_heads();
    test_ctrnand_files();
    test_gm9_and_ctrnand_share_state();
    test_gm9_aux();
    test_state_kept_roundtrip();
    test_state_without_kept_loads();
    test_state_kept_full();
    test_state_kept_rejects();
    test_messages();
    return CHECK_DONE();
}
