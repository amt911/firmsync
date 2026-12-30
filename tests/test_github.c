#include <stdlib.h>
#include <string.h>

#include "check.h"
#include "core/i18n.h"
#include "core/github.h"
#include "fixture.h"

static fs_github_result latest(const char *json, const char *pattern, fs_release_t *r)
{
    memset(r, 0xAB, sizeof(*r));
    return fs_github_parse_release(json, pattern, r);
}

static void test_real_latest(void)
{
    fs_release_t r;
    char *json = fixture_read("github-Luma3DS-latest.json", NULL);
    CHECK(json != NULL);
    if (json) {
        CHECK_EQ_INT(latest(json, "Luma3DSv*.zip", &r), FS_GH_OK);
        CHECK_EQ_STR(r.tag, "v13.5");
        CHECK(r.version_known && r.version.major == 13 && r.version.minor == 5);
        CHECK_EQ_INT(r.prerelease, false);
        CHECK_EQ_STR(r.asset_name, "Luma3DSv13.5.zip");
        CHECK_EQ_STR(r.asset_url, "https://github.com/LumaTeam/Luma3DS/releases/download/v13.5/Luma3DSv13.5.zip");
        CHECK_EQ_INT(r.asset_size, 545619);
        CHECK(r.has_digest);
        CHECK_EQ_INT(r.asset_sha256[0], 0xc2);
        CHECK_EQ_INT(r.asset_sha256[31], 0xa3);
        CHECK_EQ_INT(latest(json, "GodMode9-*.zip", &r), FS_GH_NO_ASSET);
        free(json);
    }
    json = fixture_read("github-GodMode9-latest.json", NULL);
    CHECK(json != NULL);
    if (json) {
        CHECK_EQ_INT(latest(json, "GodMode9-*.zip", &r), FS_GH_OK);
        CHECK_EQ_STR(r.tag, "v2.2.3");
        CHECK_EQ_STR(r.asset_name, "GodMode9-v2.2.3-20260331144941.zip");
        CHECK_EQ_INT(r.asset_size, 3493133);
        CHECK_EQ_INT(r.asset_sha256[0], 0x36);
        CHECK_EQ_INT(r.asset_sha256[31], 0xca);
        free(json);
    }
}

/* One release object, with `assets` given as a JSON array literal. */
static fs_github_result one(const char *tag, const char *flags, const char *assets, fs_release_t *r)
{
    char json[2048];
    snprintf(json, sizeof(json), "{\"tag_name\":\"%s\",%s\"assets\":%s}", tag, flags, assets);
    return latest(json, "Luma3DSv*.zip", r);
}

#define OK_ASSET(name, size, digest)                                                                   \
    "{\"name\":\"" name "\",\"size\":" #size ",\"digest\":" digest                                     \
    ",\"browser_download_url\":\"https://github.com/LumaTeam/Luma3DS/releases/download/v1/" name "\"}"
#define D_OK "\"sha256:c2b701143beaf4efd30794839d0802b58ea3d06355580485485bfe6806a0e2a3\""

static void test_bad_inputs(void)
{
    fs_release_t r;
    CHECK_EQ_INT(latest("not json", "x", &r), FS_GH_BAD_JSON);
    CHECK_EQ_INT(latest("[]", "x", &r), FS_GH_BAD_JSON);
    CHECK_EQ_INT(latest("{\"assets\":[]}", "x", &r), FS_GH_BAD_JSON); /* no tag_name */
    CHECK_EQ_INT(latest(NULL, "x", &r), FS_GH_BAD_JSON);
    CHECK_EQ_INT(one("v13.5", "\"draft\":true,", "[" OK_ASSET("Luma3DSv13.5.zip", 10, D_OK) "]", &r), FS_GH_NO_RELEASE);
    CHECK_EQ_INT(one("v13.5", "", "[]", &r), FS_GH_NO_ASSET);
    CHECK_EQ_INT(one("v13.5", "", "{}", &r), FS_GH_BAD_JSON); /* assets not an array */
    CHECK_EQ_INT(one("v13.5", "", "[" OK_ASSET("Luma3DSv13.5.zip", 10, D_OK) "," OK_ASSET("Luma3DSv13.5b.zip", 10, D_OK) "]", &r),
                 FS_GH_MANY_ASSETS);
    /* The tag alone being odd is not an error: the UI asks. */
    CHECK_EQ_INT(one("v1.9.3pre1", "\"prerelease\":true,", "[" OK_ASSET("Luma3DSv1.zip", 10, D_OK) "]", &r), FS_GH_OK);
    CHECK_EQ_INT(r.version_known, false);
    CHECK_EQ_INT(r.prerelease, true);
    char long_tag[64];
    memset(long_tag, '1', sizeof(long_tag) - 1);
    long_tag[sizeof(long_tag) - 1] = '\0';
    CHECK_EQ_INT(one(long_tag, "", "[" OK_ASSET("Luma3DSv1.zip", 10, D_OK) "]", &r), FS_GH_BAD_JSON);
}

static void test_bad_assets(void)
{
    fs_release_t r;
    /* null digest: fine, has_digest false */
    CHECK_EQ_INT(one("v13.5", "", "[" OK_ASSET("Luma3DSv13.5.zip", 10, "null") "]", &r), FS_GH_OK);
    CHECK_EQ_INT(r.has_digest, false);
    /* unknown digest format, size 0, size over the cap, missing size */
    CHECK_EQ_INT(one("v13.5", "", "[" OK_ASSET("Luma3DSv13.5.zip", 10, "\"md5:abcd\"") "]", &r), FS_GH_BAD_ASSET);
    CHECK_EQ_INT(one("v13.5", "", "[" OK_ASSET("Luma3DSv13.5.zip", 0, D_OK) "]", &r), FS_GH_BAD_ASSET);
    CHECK_EQ_INT(one("v13.5", "", "[" OK_ASSET("Luma3DSv13.5.zip", 16777217, D_OK) "]", &r), FS_GH_BAD_ASSET);
    CHECK_EQ_INT(one("v13.5", "", "[{\"name\":\"Luma3DSv13.5.zip\",\"browser_download_url\":\"https://github.com/x\"}]", &r),
                 FS_GH_BAD_ASSET);
    /* URL not on github.com over https */
    CHECK_EQ_INT(one("v13.5", "",
                     "[{\"name\":\"Luma3DSv13.5.zip\",\"size\":10,\"digest\":null,"
                     "\"browser_download_url\":\"http://github.com/x.zip\"}]", &r),
                 FS_GH_BAD_ASSET);
    CHECK_EQ_INT(one("v13.5", "",
                     "[{\"name\":\"Luma3DSv13.5.zip\",\"size\":10,\"digest\":null,"
                     "\"browser_download_url\":\"https://github.com.evil.example/x.zip\"}]", &r),
                 FS_GH_BAD_ASSET);
    /* A name that would be a bad file name */
    CHECK_EQ_INT(one("v13.5", "", "[" OK_ASSET("Luma3DSv../x.zip", 10, D_OK) "]", &r), FS_GH_BAD_ASSET);
}

static fs_github_result pick(const char *json, bool pre, fs_release_t *r)
{
    memset(r, 0xAB, sizeof(*r));
    return fs_github_pick_release(json, "GodMode9-*.zip", pre, r);
}

#define GA(tag) "\"assets\":[{\"name\":\"GodMode9-" tag ".zip\",\"size\":5,\"digest\":null," \
                "\"browser_download_url\":\"https://github.com/d0k3/GodMode9/releases/download/" tag "/x.zip\"}]"

static void test_pick(void)
{
    fs_release_t r;
    char *json = fixture_read("github-GodMode9-list.json", NULL);
    CHECK(json != NULL);
    if (json) {
        CHECK_EQ_INT(pick(json, false, &r), FS_GH_OK);
        CHECK_EQ_STR(r.tag, "v2.2.3");
        CHECK_EQ_INT(pick(json, true, &r), FS_GH_OK); /* v2.2.0 pre is older, despite its date */
        CHECK_EQ_STR(r.tag, "v2.2.3");
        free(json);
    }
    static const char newer_pre[] =
        "[{\"tag_name\":\"v2.2.3\",\"prerelease\":false," GA("v2.2.3") "},"
        " {\"tag_name\":\"v2.3.0\",\"prerelease\":true," GA("v2.3.0") "},"
        " {\"tag_name\":\"v9.9.9\",\"draft\":true," GA("v9.9.9") "}]";
    CHECK_EQ_INT(pick(newer_pre, false, &r), FS_GH_OK);
    CHECK_EQ_STR(r.tag, "v2.2.3");
    CHECK_EQ_INT(pick(newer_pre, true, &r), FS_GH_OK);
    CHECK_EQ_STR(r.tag, "v2.3.0");
    CHECK_EQ_INT(r.prerelease, true);

    static const char unparseable[] = "[{\"tag_name\":\"nightly\",\"prerelease\":true," GA("n") "}]";
    CHECK_EQ_INT(pick(unparseable, true, &r), FS_GH_OK);
    CHECK_EQ_STR(r.tag, "nightly");
    CHECK_EQ_INT(r.version_known, false);
    CHECK_EQ_INT(pick(unparseable, false, &r), FS_GH_NO_RELEASE);

    static const char parseable_wins[] =
        "[{\"tag_name\":\"nightly\",\"prerelease\":true," GA("n") "},"
        " {\"tag_name\":\"v2.2.1\"," GA("v2.2.1") "}]";
    CHECK_EQ_INT(pick(parseable_wins, true, &r), FS_GH_OK);
    CHECK_EQ_STR(r.tag, "v2.2.1");

    CHECK_EQ_INT(pick("[]", true, &r), FS_GH_NO_RELEASE);
    CHECK_EQ_INT(pick("{}", true, &r), FS_GH_BAD_JSON);
    /* the newest release has no matching asset: that is an error, not a silent fallback */
    static const char no_asset[] =
        "[{\"tag_name\":\"v2.3.0\",\"assets\":[]}, {\"tag_name\":\"v2.2.3\"," GA("v2.2.3") "}]";
    CHECK_EQ_INT(pick(no_asset, false, &r), FS_GH_NO_ASSET);
}

static void test_glob_and_digest(void)
{
    CHECK(fs_glob_match("Luma3DSv*.zip", "Luma3DSv13.5.zip"));
    CHECK(fs_glob_match("GodMode9-*.zip", "GodMode9-v2.2.3-20260331144941.zip"));
    CHECK(fs_glob_match("*", ""));
    CHECK(fs_glob_match("a*b*c", "aXXbYYc"));
    CHECK(fs_glob_match("abc", "abc"));
    CHECK(!fs_glob_match("Luma3DSv*.zip", "Luma3DSv13.5.7z"));
    CHECK(!fs_glob_match("Luma3DSv*.zip", "xLuma3DSv13.5.zip"));
    CHECK(!fs_glob_match("abc", "abcd"));
    CHECK(!fs_glob_match("a*b", "a"));

    uint8_t d[32];
    CHECK(fs_digest_parse("sha256:c2b701143beaf4efd30794839d0802b58ea3d06355580485485bfe6806a0e2a3", d));
    CHECK_EQ_INT(d[0], 0xc2);
    CHECK(!fs_digest_parse("sha256:c2b7", d));
    CHECK(!fs_digest_parse("sha1:c2b701143beaf4efd30794839d0802b58ea3d06355580485485bfe6806a0e2a3", d));
    CHECK(!fs_digest_parse("c2b701143beaf4efd30794839d0802b58ea3d06355580485485bfe6806a0e2a3", d));
    CHECK(!fs_digest_parse(NULL, d));
}

static void test_messages(void)
{
    for (int l = FS_LANG_EN; l <= FS_LANG_ES; l++) {
        const char *unknown = fs_github_result_message((fs_github_result)99, (fs_lang)l);
        CHECK(unknown != NULL && unknown[0] != '\0');
        for (int r = FS_GH_OK; r <= FS_GH_BAD_ASSET; r++) {
            const char *m = fs_github_result_message((fs_github_result)r, (fs_lang)l);
            CHECK(m != NULL && m[0] != '\0');
            CHECK(strcmp(m, unknown) != 0);
            CHECK(strcmp(m, fs_github_result_message((fs_github_result)r, (fs_lang)(1 - l))) != 0); /* really translated */
            for (int q = FS_GH_OK; q < r; q++) {
                CHECK(strcmp(m, fs_github_result_message((fs_github_result)q, (fs_lang)l)) != 0);
            }
        }
    }
    CHECK_EQ_STR(fs_github_result_message(FS_GH_NO_ASSET, FS_LANG_EN), "The release does not have the expected file.");
}

static void test_repo_and_pattern(void)
{
    CHECK(fs_github_repo_valid("astronautlevel2/Anemone3DS"));
    CHECK(fs_github_repo_valid("Universal-Team/Universal-Updater"));
    CHECK(fs_github_repo_valid("a/b"));
    CHECK(fs_github_repo_valid("a/.github"));
    CHECK(fs_github_repo_valid("a-1/b_c.d-e"));
    char owner39[64], owner40[64], name100[128], name101[128];
    memset(owner39, 'o', 39);
    strcpy(owner39 + 39, "/x");
    memset(owner40, 'o', 40);
    strcpy(owner40 + 40, "/x");
    strcpy(name100, "x/");
    memset(name100 + 2, 'n', 100);
    name100[102] = '\0';
    strcpy(name101, "x/");
    memset(name101 + 2, 'n', 101);
    name101[103] = '\0';
    CHECK(fs_github_repo_valid(owner39));
    CHECK(!fs_github_repo_valid(owner40));
    CHECK(fs_github_repo_valid(name100));
    CHECK(!fs_github_repo_valid(name101));
    CHECK(!fs_github_repo_valid(NULL));
    CHECK(!fs_github_repo_valid(""));
    CHECK(!fs_github_repo_valid("Anemone3DS"));
    CHECK(!fs_github_repo_valid("/x"));
    CHECK(!fs_github_repo_valid("x/"));
    CHECK(!fs_github_repo_valid("a/b/c"));
    CHECK(!fs_github_repo_valid("a/."));
    CHECK(!fs_github_repo_valid("a/.."));
    CHECK(!fs_github_repo_valid("../b"));
    CHECK(!fs_github_repo_valid("a_b/c")); /* owners have no '_' or '.' */
    CHECK(!fs_github_repo_valid("a.b/c"));
    CHECK(!fs_github_repo_valid("a/b?x=1"));
    CHECK(!fs_github_repo_valid("a/b#"));
    CHECK(!fs_github_repo_valid("a/b c"));
    CHECK(!fs_github_repo_valid("a/b%2e"));
    CHECK(!fs_github_repo_valid("a/b\n"));
    CHECK(!fs_github_repo_valid("a/\xc3\xa9"));

    CHECK(fs_github_asset_pattern_valid("Anemone3DS.3dsx"));
    CHECK(fs_github_asset_pattern_valid("*.3dsx"));
    CHECK(fs_github_asset_pattern_valid("ftpd-classic_v*.3dsx"));
    char p127[160], p128[160];
    memset(p127, 'a', 127);
    p127[127] = '\0';
    memset(p128, 'a', 128);
    p128[128] = '\0';
    CHECK(fs_github_asset_pattern_valid(p127));
    CHECK(!fs_github_asset_pattern_valid(p128));
    CHECK(!fs_github_asset_pattern_valid(NULL));
    CHECK(!fs_github_asset_pattern_valid(""));
    CHECK(!fs_github_asset_pattern_valid(".hidden.3dsx"));
    CHECK(!fs_github_asset_pattern_valid("a/b.3dsx"));
    CHECK(!fs_github_asset_pattern_valid("a\\b.3dsx"));
    CHECK(!fs_github_asset_pattern_valid("a b.3dsx"));
    CHECK(!fs_github_asset_pattern_valid("a?.3dsx"));
    CHECK(!fs_github_asset_pattern_valid("a:b.3dsx"));
    CHECK(!fs_github_asset_pattern_valid("a..b.3dsx"));
    CHECK(!fs_github_asset_pattern_valid("\xc3\xa9.3dsx"));
}

static void test_repo_equal(void)
{
    CHECK(fs_github_repo_equal("astronautlevel2/Anemone3DS", "astronautlevel2/Anemone3DS"));
    CHECK(fs_github_repo_equal("AstronautLevel2/anemone3ds", "astronautlevel2/Anemone3DS"));
    CHECK(!fs_github_repo_equal("astronautlevel2/Anemone3DS", "astronautlevel2/Anemone3D"));
    CHECK(!fs_github_repo_equal("astronautlevel2/Anemone3D", "astronautlevel2/Anemone3DS"));
    CHECK(!fs_github_repo_equal("a/b", "a/c"));
    CHECK(!fs_github_repo_equal(NULL, "a/b"));
    CHECK(!fs_github_repo_equal("a/b", NULL));
}

static void notes_are(fs_notes n, const char *expect)
{
    CHECK_EQ_STR(n.text != NULL ? n.text : "(none)", expect);
    fs_notes_free(&n);
}

static void test_notes(void)
{
    const fs_source_t gh = {FS_SRC_GITHUB, "a/b"}, gl = {FS_SRC_GITLAB, "a/b"}, cb = {FS_SRC_CODEBERG, "a/b"}, udb = {FS_SRC_UDB, "x"},
                      other = {FS_SRC_UDB, "none"};
    notes_are(fs_release_notes("{\"tag_name\":\"v1\",\"body\":\"one\"}", &gh, false, false), "one");
    notes_are(fs_release_notes("{\"tag_name\":\"v1\",\"body\":null}", &gh, false, false), "(none)");
    notes_are(fs_release_notes("{\"tag_name\":\"v1\",\"body\":\"\"}", &gh, false, false), "(none)");
    notes_are(fs_release_notes("{\"tag_name\":\"v1\"}", &gh, false, false), "(none)");
    /* the notes of the release that would be installed: the newest tag, not the first of the list, and a prerelease only when asked for */
    const char *list = "[{\"tag_name\":\"v1.0\",\"body\":\"old\"},{\"tag_name\":\"v3.0\",\"prerelease\":true,\"body\":\"pre\"},"
                       "{\"tag_name\":\"v2.0\",\"body\":\"new\"}]";
    notes_are(fs_release_notes(list, &gh, true, false), "new");
    notes_are(fs_release_notes(list, &gh, true, true), "pre");
    notes_are(fs_release_notes(list, &cb, true, false), "new");
    notes_are(fs_release_notes("[{\"tag_name\":\"v1\",\"body\":\"no\",\"description\":\"lab\"}]", &gl, true, false), "lab");
    /* bad answers */
    notes_are(fs_release_notes(NULL, &gh, true, false), "(none)");
    notes_are(fs_release_notes("{", &gh, true, false), "(none)");
    notes_are(fs_release_notes("[]", &gh, true, false), "(none)");
    notes_are(fs_release_notes("{}", &gh, true, false), "(none)");
    notes_are(fs_release_notes(list, &gh, false, false), "(none)");
    fs_udb_t *db = fs_udb_parse("[{\"slug\":\"y\",\"update_notes_md\":\"other\"},{\"slug\":\"x\",\"update_notes_md\":\"mine\"}]");
    CHECK(db != NULL);
    if (db != NULL) {
        notes_are(fs_udb_notes(db, &udb), "mine");
        notes_are(fs_udb_notes(db, &other), "(none)");
    }
    fs_udb_free(db);
}

int main(void)
{
    test_real_latest();
    test_bad_inputs();
    test_bad_assets();
    test_pick();
    test_glob_and_digest();
    test_messages();
    test_repo_and_pattern();
    test_repo_equal();
    test_notes();
    return CHECK_DONE();
}
