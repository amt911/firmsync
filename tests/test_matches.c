/* fs_release_list_matches / fs_udb_list_matches: which files a pattern matches in the release a check chose
 * (the candidates of the "several files: ask" picker). */
#include <stdio.h>
#include <string.h>

#include "check.h"
#include "core/github.h"

#define GH(n, size) "{\"name\":\"" n "\",\"size\":" #size ",\"browser_download_url\":\"https://github.com/o/r/releases/download/v1/" n "\"}"

static fs_source_t gh_src(void)
{
    fs_source_t s = {FS_SRC_GITHUB, "o/r"};
    return s;
}

static void test_github_latest(void)
{
    const char *json = "{\"tag_name\":\"v1\",\"assets\":[" GH("ftpd.cia", 100) "," GH("ftpd-classic.cia", 200) "," GH("ftpd.3dsx", 300) "]}";
    fs_source_t s = gh_src();
    fs_asset_choices c;
    memset(&c, 0, sizeof(c));
    CHECK_EQ_INT(fs_release_list_matches(json, &s, false, false, "*.cia", &c), FS_GH_OK);
    CHECK_EQ_INT(c.n, 2);
    CHECK_EQ_STR(c.items[0].name, "ftpd.cia");
    CHECK_EQ_INT(c.items[0].size, 100);
    CHECK(c.items[0].has_size);
    CHECK_EQ_STR(c.items[1].name, "ftpd-classic.cia");
    CHECK_EQ_INT(c.items[1].size, 200);
    CHECK(!c.more);
    /* the second call appends */
    CHECK_EQ_INT(fs_release_list_matches(json, &s, false, false, "*.3dsx", &c), FS_GH_OK);
    CHECK_EQ_INT(c.n, 3);
    CHECK_EQ_STR(c.items[2].name, "ftpd.3dsx");
    /* no match: nothing added, no error */
    CHECK_EQ_INT(fs_release_list_matches(json, &s, false, false, "*.zip", &c), FS_GH_OK);
    CHECK_EQ_INT(c.n, 3);
}

static void test_bad_input(void)
{
    fs_source_t s = gh_src();
    fs_asset_choices c;
    memset(&c, 0, sizeof(c));
    CHECK_EQ_INT(fs_release_list_matches(NULL, &s, false, false, "*", &c), FS_GH_BAD_JSON);
    CHECK_EQ_INT(fs_release_list_matches("[]", &s, false, false, "*", &c), FS_GH_BAD_JSON);
    CHECK_EQ_INT(fs_release_list_matches("{\"tag_name\":\"v1\"}", &s, false, false, "*", &c), FS_GH_BAD_JSON);
    CHECK_EQ_INT(fs_release_list_matches("[]", &s, true, false, "*", &c), FS_GH_NO_RELEASE);
    CHECK_EQ_INT(c.n, 0);
}

static void test_unsafe_names_are_not_offered(void)
{
    const char *json = "{\"tag_name\":\"v1\",\"assets\":[" GH("a.cia", 1) ",{\"name\":\"../x.cia\",\"size\":5,\"browser_download_url\":\"https://github.com/o/r/releases/download/v1/x\"}," GH("b.cia", 2) "]}";
    fs_source_t s = gh_src();
    fs_asset_choices c;
    memset(&c, 0, sizeof(c));
    CHECK_EQ_INT(fs_release_list_matches(json, &s, false, false, "*.cia", &c), FS_GH_OK);
    CHECK_EQ_INT(c.n, 2);
    CHECK_EQ_STR(c.items[1].name, "b.cia");
}

static void test_cap_sets_more(void)
{
    char json[8192] = "{\"tag_name\":\"v1\",\"assets\":[";
    for (int i = 0; i < FS_CHOICES_MAX + 3; i++) {
        char one[300];
        snprintf(one, sizeof(one), "%s{\"name\":\"f%02d.zip\",\"size\":%d,\"browser_download_url\":\"https://github.com/o/r/releases/download/v1/f%02d.zip\"}",
                 i ? "," : "", i, i + 1, i);
        strcat(json, one);
    }
    strcat(json, "]}");
    fs_source_t s = gh_src();
    fs_asset_choices c;
    memset(&c, 0, sizeof(c));
    CHECK_EQ_INT(fs_release_list_matches(json, &s, false, false, "*.zip", &c), FS_GH_OK);
    CHECK_EQ_INT(c.n, FS_CHOICES_MAX);
    CHECK(c.more);
    CHECK_EQ_STR(c.items[FS_CHOICES_MAX - 1].name, "f15.zip");
}

static void test_list_picks_by_version_and_skips_prereleases(void)
{
    const char *json = "[{\"tag_name\":\"v2.0\",\"prerelease\":true,\"assets\":[" GH("pre.cia", 1) "]},"
                       "{\"tag_name\":\"v1.5\",\"assets\":[" GH("a.cia", 1) "," GH("b.cia", 2) "]},"
                       "{\"tag_name\":\"v1.0\",\"assets\":[" GH("old.cia", 3) "]}]";
    fs_source_t s = gh_src();
    fs_asset_choices c;
    memset(&c, 0, sizeof(c));
    CHECK_EQ_INT(fs_release_list_matches(json, &s, true, false, "*.cia", &c), FS_GH_OK);
    CHECK_EQ_INT(c.n, 2);
    CHECK_EQ_STR(c.items[0].name, "a.cia");
    memset(&c, 0, sizeof(c));
    CHECK_EQ_INT(fs_release_list_matches(json, &s, true, true, "*.cia", &c), FS_GH_OK);
    CHECK_EQ_INT(c.n, 1);
    CHECK_EQ_STR(c.items[0].name, "pre.cia");
}

static void test_gitlab_and_codeberg(void)
{
    const char *gl = "[{\"tag_name\":\"v1\",\"assets\":{\"links\":[{\"name\":\"a.3dsx\",\"direct_asset_url\":\"https://gitlab.com/g/p/-/a\"},{\"name\":\"b.3dsx\",\"url\":\"https://gitlab.com/g/p/-/b\"}]}}]";
    fs_source_t g = {FS_SRC_GITLAB, "g/p"};
    fs_asset_choices c;
    memset(&c, 0, sizeof(c));
    CHECK_EQ_INT(fs_release_list_matches(gl, &g, true, false, "*.3dsx", &c), FS_GH_OK);
    CHECK_EQ_INT(c.n, 2);
    CHECK(!c.items[0].has_size);
    CHECK_EQ_STR(c.items[1].name, "b.3dsx");
    const char *cb = "[{\"tag_name\":\"v1\",\"assets\":[{\"name\":\"a.cia\",\"size\":9,\"browser_download_url\":\"https://codeberg.org/o/r/releases/download/v1/a.cia\"}]}]";
    fs_source_t k = {FS_SRC_CODEBERG, "o/r"};
    memset(&c, 0, sizeof(c));
    CHECK_EQ_INT(fs_release_list_matches(cb, &k, true, false, "*.cia", &c), FS_GH_OK);
    CHECK_EQ_INT(c.n, 1);
    CHECK_EQ_INT(c.items[0].size, 9);
}

static void test_udb(void)
{
    const char *json = "[{\"slug\":\"nimbus\",\"systems\":[\"3DS\"],\"version\":\"2.2.0\",\"downloads\":{"
                       "\"3dsx.2.2.0.zip\":{\"url\":\"https://x.example/a\",\"size\":10},"
                       "\"cia.2.2.0.zip\":{\"url\":\"https://x.example/b\",\"size\":20},"
                       "\"combined.2.2.0.zip\":{\"url\":\"https://x.example/c\",\"size\":30}}}]";
    fs_udb_t *db = fs_udb_parse(json);
    CHECK(db != NULL);
    if (db == NULL) {
        return;
    }
    fs_source_t s = {FS_SRC_UDB, "nimbus"};
    fs_asset_choices c;
    memset(&c, 0, sizeof(c));
    CHECK_EQ_INT(fs_udb_list_matches(db, &s, "*.zip", &c), FS_GH_OK);
    CHECK_EQ_INT(c.n, 3);
    CHECK_EQ_STR(c.items[1].name, "cia.2.2.0.zip");
    CHECK_EQ_INT(c.items[1].size, 20);
    fs_source_t none = {FS_SRC_UDB, "nope"};
    CHECK_EQ_INT(fs_udb_list_matches(db, &none, "*.zip", &c), FS_GH_NO_ENTRY);
    fs_udb_free(db);
}

int main(void)
{
    test_github_latest();
    test_bad_input();
    test_unsafe_names_are_not_offered();
    test_cap_sets_more();
    test_list_picks_by_version_and_skips_prereleases();
    test_gitlab_and_codeberg();
    test_udb();
    return CHECK_DONE();
}
