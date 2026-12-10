/* Release parsers for Codeberg, GitLab and Universal-DB, against trimmed real responses
 * (tests/fixtures/, docs/RESEARCH.md § Apps: fuentes) plus hand-made variants. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "check.h"
#include "core/github.h"
#include "fixture.h"

static fs_source_t src(fs_source_kind kind, const char *path)
{
    fs_source_t s;
    memset(&s, 0, sizeof(s));
    s.kind = kind;
    strcpy(s.path, path);
    return s;
}

/* The fixture text with the first `from` replaced by `to` (malloc'd). */
static char *fixture_with(const char *name, const char *from, const char *to)
{
    char *t = fixture_read(name, NULL);
    if (t == NULL) {
        return NULL;
    }
    char *at = strstr(t, from);
    if (at == NULL) {
        fprintf(stderr, "fixture %s has no \"%s\"\n", name, from);
        free(t);
        return NULL;
    }
    size_t n = strlen(t) + strlen(to) + 1;
    char *out = malloc(n);
    snprintf(out, n, "%.*s%s%s", (int)(at - t), t, to, at + strlen(from));
    free(t);
    return out;
}

/* ---- Codeberg ---- */

static fs_github_result codeberg(const char *json, const char *pattern, bool pre, fs_release_t *r)
{
    fs_source_t s = src(FS_SRC_CODEBERG, "FelixHomebrew/CtrAlarmo");
    return fs_forge_pick_release(json, &s, pattern, pre, r);
}

static void test_codeberg(void)
{
    fs_release_t r;
    char *json = fixture_read("codeberg-ctralarmo-releases.json", NULL);
    CHECK(json != NULL);
    CHECK_EQ_INT(codeberg(json, "*.3dsx", false, &r), FS_GH_OK);
    CHECK_EQ_STR(r.tag, "1.1.0");
    CHECK_EQ_STR(r.asset_name, "CtrAlarmo.3dsx");
    CHECK_EQ_STR(r.asset_url, "https://codeberg.org/FelixHomebrew/CtrAlarmo/releases/download/1.1.0/CtrAlarmo.3dsx");
    CHECK_EQ_INT(r.asset_size, 1263176);
    CHECK(r.has_size);
    CHECK(!r.has_digest); /* Codeberg gives sizes, no digest */
    CHECK(r.version_known);
    CHECK(!r.prerelease);
    CHECK_EQ_STR(r.updated, "");
    CHECK_EQ_INT(codeberg(json, "*.cia", false, &r), FS_GH_OK);
    CHECK_EQ_STR(r.asset_name, "CtrAlarmo.cia");
    CHECK_EQ_INT(r.asset_size, 1307584);
    CHECK_EQ_INT(codeberg(json, "*", false, &r), FS_GH_MANY_ASSETS);
    CHECK_EQ_INT(codeberg(json, "*.zip", false, &r), FS_GH_NO_ASSET);
    CHECK_EQ_INT(codeberg("not json", "*.3dsx", false, &r), FS_GH_BAD_JSON);
    CHECK_EQ_INT(codeberg("{}", "*.3dsx", false, &r), FS_GH_BAD_JSON);
    CHECK_EQ_INT(codeberg("[]", "*.3dsx", false, &r), FS_GH_NO_RELEASE);
    CHECK_EQ_INT(codeberg(NULL, "*.3dsx", false, &r), FS_GH_BAD_JSON);
    /* another repo's files are not this repo's */
    fs_source_t other = src(FS_SRC_CODEBERG, "Other/Repo");
    CHECK_EQ_INT(fs_forge_pick_release(json, &other, "*.3dsx", false, &r), FS_GH_BAD_ASSET);
    free(json);

    /* the newer release is a prerelease: only with include_prereleases */
    json = fixture_with("codeberg-ctralarmo-releases.json", "\"1.0.2-b1\"", "\"2.0.0\"");
    CHECK(json != NULL);
    CHECK_EQ_INT(codeberg(json, "*.3dsx", false, &r), FS_GH_OK);
    CHECK_EQ_STR(r.tag, "1.1.0");
    CHECK_EQ_INT(codeberg(json, "*.3dsx", true, &r), FS_GH_OK);
    CHECK_EQ_STR(r.tag, "2.0.0");
    CHECK(r.prerelease);
    CHECK_EQ_STR(r.asset_name, "CtrAlarm.3dsx");
    free(json);

    /* a draft is never offered */
    json = fixture_with("codeberg-ctralarmo-releases.json", "\"draft\": false", "\"draft\": true");
    CHECK(json != NULL);
    CHECK_EQ_INT(codeberg(json, "*.3dsx", true, &r), FS_GH_OK);
    CHECK_EQ_STR(r.tag, "1.0.2-b1");
    free(json);

    /* a download link that is not https, or not this repo's release files */
    json = fixture_with("codeberg-ctralarmo-releases.json",
                        "\"https://codeberg.org/FelixHomebrew/CtrAlarmo/releases/download/1.1.0/CtrAlarmo.3dsx\"",
                        "\"http://codeberg.org/FelixHomebrew/CtrAlarmo/releases/download/1.1.0/CtrAlarmo.3dsx\"");
    CHECK(json != NULL);
    CHECK_EQ_INT(codeberg(json, "*.3dsx", false, &r), FS_GH_BAD_ASSET);
    free(json);
    json = fixture_with("codeberg-ctralarmo-releases.json",
                        "\"https://codeberg.org/FelixHomebrew/CtrAlarmo/releases/download/1.1.0/CtrAlarmo.3dsx\"",
                        "\"https://evil.example/FelixHomebrew/CtrAlarmo/releases/download/1.1.0/CtrAlarmo.3dsx\"");
    CHECK(json != NULL);
    CHECK_EQ_INT(codeberg(json, "*.3dsx", false, &r), FS_GH_BAD_ASSET);
    free(json);
}

/* ---- GitLab ---- */

static fs_github_result gitlab(const char *json, const char *pattern, fs_release_t *r)
{
    fs_source_t s = src(FS_SRC_GITLAB, "3ds-netpass/netpass");
    return fs_gitlab_pick_release(json, &s, pattern, r);
}

static void test_gitlab(void)
{
    fs_release_t r;
    char *json = fixture_read("gitlab-netpass-releases.json", NULL);
    CHECK(json != NULL);
    CHECK_EQ_INT(gitlab(json, "*.3dsx", &r), FS_GH_OK);
    CHECK_EQ_STR(r.tag, "v2.1.4"); /* newest tag, not list order */
    CHECK_EQ_STR(r.asset_name, "netpass.3dsx");
    CHECK_EQ_STR(r.asset_url,
                 "https://gitlab.com/3ds-netpass/netpass/-/raw/79cc4033b16a4c9772f9541fa4031159ebff9241/netpass.3dsx?inline=false");
    CHECK(!r.has_size); /* GitLab gives no size ... */
    CHECK(!r.has_digest); /* ... and no digest */
    CHECK(r.version_known);
    CHECK_EQ_INT(gitlab(json, "*.cia", &r), FS_GH_OK);
    CHECK_EQ_STR(r.asset_name, "netpass.cia");
    CHECK_EQ_INT(gitlab(json, "net*", &r), FS_GH_MANY_ASSETS);
    CHECK_EQ_INT(gitlab(json, "*.zip", &r), FS_GH_NO_ASSET);
    CHECK_EQ_INT(gitlab("nope", "*.3dsx", &r), FS_GH_BAD_JSON);
    CHECK_EQ_INT(gitlab("{}", "*.3dsx", &r), FS_GH_BAD_JSON);
    CHECK_EQ_INT(gitlab("[]", "*.3dsx", &r), FS_GH_NO_RELEASE);
    /* the auto-generated source archives are not release files */
    CHECK_EQ_INT(gitlab(json, "*.zip", &r), FS_GH_NO_ASSET);
    free(json);

    /* an upcoming release (dated in the future) is skipped, even when its tag is higher */
    json = fixture_read("gitlab-netpass-upcoming.json", NULL);
    CHECK(json != NULL);
    CHECK_EQ_INT(gitlab(json, "*.3dsx", &r), FS_GH_OK);
    CHECK_EQ_STR(r.tag, "v2.1.4");
    free(json);
    CHECK_EQ_INT(gitlab("[{\"tag_name\":\"v1\",\"upcoming_release\":true,\"assets\":{\"links\":[]}}]", "*", &r), FS_GH_NO_RELEASE);

    /* the link rules: https, GitLab's own host, a safe name */
    char *bad = fixture_with("gitlab-netpass-releases.json",
                             "\"direct_asset_url\": \"https://gitlab.com/3ds-netpass/netpass/-/raw/79cc4033b16a4c9772f9541fa4031159ebff9241/netpass.3dsx?inline=false\"",
                             "\"direct_asset_url\": \"http://gitlab.com/3ds-netpass/netpass/-/raw/79cc/netpass.3dsx\"");
    CHECK(bad != NULL);
    CHECK_EQ_INT(gitlab(bad, "*.3dsx", &r), FS_GH_BAD_ASSET);
    free(bad);
    bad = fixture_with("gitlab-netpass-releases.json",
                       "\"direct_asset_url\": \"https://gitlab.com/3ds-netpass/netpass/-/raw/79cc4033b16a4c9772f9541fa4031159ebff9241/netpass.3dsx?inline=false\"",
                       "\"direct_asset_url\": \"https://evil.example/netpass.3dsx\"");
    CHECK(bad != NULL);
    CHECK_EQ_INT(gitlab(bad, "*.3dsx", &r), FS_GH_BAD_ASSET);
    free(bad);
    CHECK_EQ_INT(gitlab("[{\"tag_name\":\"v1\",\"assets\":{\"links\":[{\"name\":\"../x.3dsx\",\"url\":\"https://gitlab.com/a/b/x\"}]}}]", "*.3dsx", &r),
                 FS_GH_BAD_ASSET);
    /* "url" is used when there is no direct_asset_url; none at all is refused */
    CHECK_EQ_INT(gitlab("[{\"tag_name\":\"v1\",\"assets\":{\"links\":[{\"name\":\"x.3dsx\",\"url\":\"https://gitlab.com/a/b/x.3dsx\"}]}}]", "*.3dsx", &r),
                 FS_GH_OK);
    CHECK_EQ_STR(r.asset_url, "https://gitlab.com/a/b/x.3dsx");
    CHECK_EQ_INT(gitlab("[{\"tag_name\":\"v1\",\"assets\":{\"links\":[{\"name\":\"x.3dsx\"}]}}]", "*.3dsx", &r), FS_GH_BAD_ASSET);
    CHECK_EQ_INT(gitlab("[{\"tag_name\":\"v1\",\"assets\":{}}]", "*.3dsx", &r), FS_GH_BAD_JSON);
}

/* ---- Universal-DB ---- */

static fs_github_result udb(const char *json, const char *slug, const char *pattern, fs_release_t *r)
{
    fs_source_t s = src(FS_SRC_UDB, slug);
    return fs_udb_find_release(json, &s, pattern, r);
}

static void test_udb(void)
{
    fs_release_t r;
    char *json = fixture_read("udb-full.json", NULL);
    CHECK(json != NULL);
    CHECK_EQ_INT(udb(json, "anemone3ds", "*.3dsx", &r), FS_GH_OK);
    CHECK_EQ_STR(r.tag, "v3.0.1");
    CHECK_EQ_STR(r.updated, "2024-06-18T00:21:50Z");
    CHECK_EQ_STR(r.asset_name, "Anemone3DS.3dsx");
    CHECK_EQ_STR(r.asset_url, "https://github.com/astronautlevel2/Anemone3DS/releases/download/v3.0.1/Anemone3DS.3dsx");
    CHECK_EQ_INT(r.asset_size, 1723908);
    CHECK(r.has_size);
    CHECK(!r.has_digest);
    CHECK(r.version_known);
    CHECK(!r.prerelease);
    CHECK_EQ_INT(udb(json, "anemone3ds", "*.cia", &r), FS_GH_OK);
    CHECK_EQ_INT(r.asset_size, 1733568);
    CHECK_EQ_INT(udb(json, "fbi-nh", "*.3dsx", &r), FS_GH_OK);
    CHECK_EQ_STR(r.tag, "2.6.1");
    CHECK_EQ_STR(r.updated, "2021-05-18T05:59:19Z");
    CHECK_EQ_INT(r.asset_size, 1185720);
    CHECK_EQ_INT(udb(json, "fbi-nh", "*", &r), FS_GH_MANY_ASSETS);
    CHECK_EQ_INT(udb(json, "fbi-nh", "*.7z", &r), FS_GH_NO_ASSET);
    CHECK_EQ_INT(udb(json, "netpass", "*.3dsx", &r), FS_GH_OK); /* hosted on GitLab */
    CHECK_EQ_INT(r.asset_size, 8276192);
    CHECK_EQ_INT(udb(json, "ctr-alarmo", "*.3dsx", &r), FS_GH_OK); /* hosted on Codeberg */
    CHECK_EQ_STR(r.tag, "1.1.0");
    CHECK_EQ_INT(udb(json, "checkpoint", "Checkpoint.3dsx", &r), FS_GH_OK);
    CHECK_EQ_INT(r.asset_size, 3652156);
    /* not there, and not for the 3DS */
    CHECK_EQ_INT(udb(json, "no-such-app", "*.3dsx", &r), FS_GH_NO_ENTRY);
    CHECK_EQ_INT(udb(json, "Anemone3DS", "*.3dsx", &r), FS_GH_NO_ENTRY); /* slugs are exact */
    CHECK_EQ_INT(udb(json, "ntr-launcher", "*.zip", &r), FS_GH_NOT_3DS);
    CHECK_EQ_INT(udb(json, "lolsnes", "*.7z", &r), FS_GH_NOT_3DS);
    CHECK_EQ_INT(udb("not json", "anemone3ds", "*.3dsx", &r), FS_GH_BAD_JSON);
    CHECK_EQ_INT(udb("{}", "anemone3ds", "*.3dsx", &r), FS_GH_BAD_JSON);
    CHECK_EQ_INT(udb(NULL, "anemone3ds", "*.3dsx", &r), FS_GH_BAD_JSON);
    CHECK_EQ_INT(udb("[]", "anemone3ds", "*.3dsx", &r), FS_GH_NO_ENTRY);
    free(json);

    /* "systems" is compared without case: the real data has one entry written "3ds" */
    json = fixture_with("udb-full.json", "\"3DS\"", "\"3ds\"");
    CHECK(json != NULL);
    CHECK_EQ_INT(udb(json, "netpass", "*.3dsx", &r), FS_GH_OK);
    free(json);

    /* a plain http:// download is refused; any other https host is fine (the DB is curated) */
    json = fixture_with("udb-full.json", "\"https://github.com/astronautlevel2/Anemone3DS/releases/download/v3.0.1/Anemone3DS.3dsx\"",
                        "\"http://github.com/astronautlevel2/Anemone3DS/releases/download/v3.0.1/Anemone3DS.3dsx\"");
    CHECK(json != NULL);
    CHECK_EQ_INT(udb(json, "anemone3ds", "*.3dsx", &r), FS_GH_BAD_ASSET);
    CHECK_EQ_INT(udb(json, "anemone3ds", "*.cia", &r), FS_GH_OK); /* only the chosen file is judged */
    free(json);
    json = fixture_with("udb-full.json", "\"https://github.com/astronautlevel2/Anemone3DS/releases/download/v3.0.1/Anemone3DS.3dsx\"",
                        "\"https://cdn.classicube.net:7777/x/Anemone3DS.3dsx\"");
    CHECK(json != NULL);
    CHECK_EQ_INT(udb(json, "anemone3ds", "*.3dsx", &r), FS_GH_OK);
    CHECK_EQ_STR(r.asset_url, "https://cdn.classicube.net:7777/x/Anemone3DS.3dsx");
    free(json);

    /* sizes: present, positive, under the cap */
    json = fixture_with("udb-full.json", "\"size\": 1723908", "\"size\": 0");
    CHECK(json != NULL);
    CHECK_EQ_INT(udb(json, "anemone3ds", "*.3dsx", &r), FS_GH_BAD_ASSET);
    free(json);
    json = fixture_with("udb-full.json", "\"size\": 1723908", "\"size\": 99999999999");
    CHECK(json != NULL);
    CHECK_EQ_INT(udb(json, "anemone3ds", "*.3dsx", &r), FS_GH_BAD_ASSET);
    free(json);
    json = fixture_with("udb-full.json", "\"size\": 1723908", "\"size\": \"1 MiB\"");
    CHECK(json != NULL);
    CHECK_EQ_INT(udb(json, "anemone3ds", "*.3dsx", &r), FS_GH_BAD_ASSET);
    free(json);

    /* missing or null `version` and `updated` still give a release: the tag is "?", updated "" */
    const char *bare = "[{\"slug\":\"x\",\"systems\":[\"3DS\"],\"version\":null,"
                       "\"downloads\":{\"x.3dsx\":{\"url\":\"https://example.org/x.3dsx\",\"size\":5}}}]";
    CHECK_EQ_INT(udb(bare, "x", "*.3dsx", &r), FS_GH_OK);
    CHECK_EQ_STR(r.tag, "?");
    CHECK(!r.version_known);
    CHECK_EQ_STR(r.updated, "");
    /* "git" (a rolling build) is a tag that does not parse, kept as it is */
    CHECK_EQ_INT(udb("[{\"slug\":\"x\",\"systems\":[\"3DS\"],\"version\":\"git\",\"updated\":\"2026-01-01T00:00:00Z\","
                     "\"downloads\":{\"x.3dsx\":{\"url\":\"https://example.org/x.3dsx\",\"size\":5}}}]",
                     "x", "*.3dsx", &r),
                 FS_GH_OK);
    CHECK_EQ_STR(r.tag, "git");
    CHECK(!r.version_known);
    CHECK_EQ_STR(r.updated, "2026-01-01T00:00:00Z");
    /* a version or date too long for the records is refused */
    CHECK_EQ_INT(udb("[{\"slug\":\"x\",\"systems\":[\"3DS\"],\"version\":\"v123456789012345678901234567890123\","
                     "\"downloads\":{\"x.3dsx\":{\"url\":\"https://example.org/x.3dsx\",\"size\":5}}}]",
                     "x", "*.3dsx", &r),
                 FS_GH_BAD_JSON);
    CHECK_EQ_INT(udb("[{\"slug\":\"x\",\"systems\":[\"3DS\"],\"updated\":\"2026-01-01T00:00:00Z-and-then-some-more\","
                     "\"downloads\":{\"x.3dsx\":{\"url\":\"https://example.org/x.3dsx\",\"size\":5}}}]",
                     "x", "*.3dsx", &r),
                 FS_GH_BAD_JSON);
    /* no downloads, or no systems */
    CHECK_EQ_INT(udb("[{\"slug\":\"x\",\"systems\":[\"3DS\"]}]", "x", "*.3dsx", &r), FS_GH_NO_ASSET);
    CHECK_EQ_INT(udb("[{\"slug\":\"x\",\"downloads\":{}}]", "x", "*.3dsx", &r), FS_GH_NOT_3DS);
    /* an unsafe file name */
    CHECK_EQ_INT(udb("[{\"slug\":\"x\",\"systems\":[\"3DS\"],\"downloads\":{\"../x.3dsx\":{\"url\":\"https://example.org/x\",\"size\":5}}}]",
                     "x", "*.3dsx", &r),
                 FS_GH_BAD_ASSET);
}

static const char *const ONE_DL = "\"downloads\":{\"x.3dsx\":{\"url\":\"https://example.org/x.3dsx\",\"size\":5}}";

static char *udb_entry_json(const char *fields)
{
    static char buf[2048];
    snprintf(buf, sizeof(buf), "[{\"slug\":\"x\",%s,%s}]", fields, ONE_DL);
    return buf;
}

static void test_udb_more_cases(void)
{
    fs_release_t r;
    /* `version` that is not text, `updated` over 31 bytes (31 is fine), systems missing */
    CHECK_EQ_INT(udb(udb_entry_json("\"systems\":[\"3DS\"],\"version\":5"), "x", "*.3dsx", &r), FS_GH_BAD_JSON);
    CHECK_EQ_INT(udb(udb_entry_json("\"systems\":[\"3DS\"],\"version\":[\"v1\"]"), "x", "*.3dsx", &r), FS_GH_BAD_JSON);
    CHECK_EQ_INT(udb(udb_entry_json("\"systems\":[\"3DS\"],\"updated\":7"), "x", "*.3dsx", &r), FS_GH_BAD_JSON);
    CHECK_EQ_INT(udb(udb_entry_json("\"systems\":[\"3DS\"],\"updated\":\"0123456789012345678901234567890\""), "x", "*.3dsx", &r),
                 FS_GH_OK); /* 31 bytes */
    CHECK_EQ_STR(r.updated, "0123456789012345678901234567890");
    CHECK_EQ_INT(udb(udb_entry_json("\"systems\":[\"3DS\"],\"updated\":\"01234567890123456789012345678901\""), "x", "*.3dsx", &r),
                 FS_GH_BAD_JSON); /* 32 bytes */
    CHECK_EQ_INT(udb(udb_entry_json("\"version\":\"v1\""), "x", "*.3dsx", &r), FS_GH_NOT_3DS); /* no systems */
    CHECK_EQ_INT(udb(udb_entry_json("\"systems\":\"3DS\""), "x", "*.3dsx", &r), FS_GH_NOT_3DS); /* not a list */
    CHECK_EQ_INT(udb(udb_entry_json("\"systems\":[\"3ds\"]"), "x", "*.3dsx", &r), FS_GH_OK);
    CHECK_EQ_INT(udb(udb_entry_json("\"systems\":[\"DS\",\"3DS\"]"), "x", "*.3dsx", &r), FS_GH_OK);
    CHECK_EQ_INT(udb(udb_entry_json("\"systems\":[\"3DSX\"]"), "x", "*.3dsx", &r), FS_GH_NOT_3DS);
    /* size: missing, negative, fractional zero */
    CHECK_EQ_INT(udb("[{\"slug\":\"x\",\"systems\":[\"3DS\"],\"downloads\":{\"x.3dsx\":{\"url\":\"https://example.org/x.3dsx\"}}}]", "x", "*.3dsx", &r),
                 FS_GH_BAD_ASSET);
    CHECK_EQ_INT(udb("[{\"slug\":\"x\",\"systems\":[\"3DS\"],\"downloads\":{\"x.3dsx\":{\"url\":\"https://example.org/x.3dsx\",\"size\":-5}}}]", "x", "*.3dsx", &r),
                 FS_GH_BAD_ASSET);
    CHECK_EQ_INT(udb("[{\"slug\":\"x\",\"systems\":[\"3DS\"],\"downloads\":{\"x.3dsx\":{\"size\":5}}}]", "x", "*.3dsx", &r), FS_GH_BAD_ASSET);
    CHECK_EQ_INT(udb("[{\"slug\":\"x\",\"systems\":[\"3DS\"],\"downloads\":{\"x.3dsx\":5}}]", "x", "*.3dsx", &r), FS_GH_BAD_ASSET);
    /* a very long URL */
    char json[1500], url[700];
    memset(url, 'a', sizeof(url));
    url[600] = '\0';
    snprintf(json, sizeof(json), "[{\"slug\":\"x\",\"systems\":[\"3DS\"],\"downloads\":{\"x.3dsx\":{\"url\":\"https://example.org/%s\",\"size\":5}}}]", url);
    CHECK_EQ_INT(udb(json, "x", "*.3dsx", &r), FS_GH_BAD_ASSET);
    url[100] = '\0';
    snprintf(json, sizeof(json), "[{\"slug\":\"x\",\"systems\":[\"3DS\"],\"downloads\":{\"x.3dsx\":{\"url\":\"https://example.org/%s\",\"size\":5}}}]", url);
    CHECK_EQ_INT(udb(json, "x", "*.3dsx", &r), FS_GH_OK);
    /* a path-walking download link is refused like any other */
    CHECK_EQ_INT(udb("[{\"slug\":\"x\",\"systems\":[\"3DS\"],\"downloads\":{\"x.3dsx\":{\"url\":\"https://example.org/a/../x.3dsx\",\"size\":5}}}]", "x", "*.3dsx", &r),
                 FS_GH_BAD_ASSET);
    CHECK_EQ_INT(udb("[{\"slug\":\"x\",\"systems\":[\"3DS\"],\"downloads\":{\"x.3dsx\":{\"url\":\"https://localhost/x.3dsx\",\"size\":5}}}]", "x", "*.3dsx", &r),
                 FS_GH_BAD_ASSET);
}

/* A .cia may weigh up to 64 MiB, everything else 16 MiB; Universal-DB's unique_ids give the title ID. */
static void test_cia_assets_and_unique_ids(void)
{
    fs_release_t r;
    char json[900];
    const char *fmt = "[{\"slug\":\"x\",\"systems\":[\"3DS\"],%s\"downloads\":{\"%s\":{\"url\":\"https://example.org/%s\",\"size\":%u}}}]";
    snprintf(json, sizeof(json), fmt, "", "x.cia", "x.cia", 20u * 1024 * 1024);
    CHECK_EQ_INT(udb(json, "x", "*.cia", &r), FS_GH_OK);
    CHECK_EQ_INT(r.asset_size, 20u * 1024 * 1024);
    snprintf(json, sizeof(json), fmt, "", "x.CIA", "x.CIA", 64u * 1024 * 1024);
    CHECK_EQ_INT(udb(json, "x", "*.CIA", &r), FS_GH_OK); /* exactly the cap */
    snprintf(json, sizeof(json), fmt, "", "x.cia", "x.cia", 64u * 1024 * 1024 + 1);
    CHECK_EQ_INT(udb(json, "x", "*.cia", &r), FS_GH_BAD_ASSET);
    snprintf(json, sizeof(json), fmt, "", "x.3dsx", "x.3dsx", 20u * 1024 * 1024);
    CHECK_EQ_INT(udb(json, "x", "*.3dsx", &r), FS_GH_BAD_ASSET);
    snprintf(json, sizeof(json), fmt, "", "x.3dsx", "x.3dsx", 16u * 1024 * 1024);
    CHECK_EQ_INT(udb(json, "x", "*.3dsx", &r), FS_GH_OK);
    CHECK_EQ_INT(fs_asset_size_cap("a.cia"), 64u * 1024 * 1024);
    CHECK_EQ_INT(fs_asset_size_cap("a.3dsx"), 16u * 1024 * 1024);
    CHECK_EQ_INT(fs_asset_size_cap("cia"), 16u * 1024 * 1024);
    CHECK_EQ_INT(fs_asset_size_cap(NULL), 16u * 1024 * 1024);
    /* the same cap for the forges' releases */
    fs_source_t cb = src(FS_SRC_CODEBERG, "FelixHomebrew/CtrAlarmo");
    char rel[700];
    snprintf(rel, sizeof(rel), "[{\"tag_name\":\"1.0\",\"draft\":false,\"prerelease\":false,\"assets\":[{\"name\":\"a.cia\","
             "\"size\":%u,\"browser_download_url\":\"https://codeberg.org/FelixHomebrew/CtrAlarmo/releases/download/1.0/a.cia\"}]}]",
             30u * 1024 * 1024);
    CHECK_EQ_INT(fs_forge_pick_release(rel, &cb, "*.cia", false, &r), FS_GH_OK);
    snprintf(rel, sizeof(rel), "[{\"tag_name\":\"1.0\",\"draft\":false,\"prerelease\":false,\"assets\":[{\"name\":\"a.3dsx\","
             "\"size\":%u,\"browser_download_url\":\"https://codeberg.org/FelixHomebrew/CtrAlarmo/releases/download/1.0/a.3dsx\"}]}]",
             30u * 1024 * 1024);
    CHECK_EQ_INT(fs_forge_pick_release(rel, &cb, "*.3dsx", false, &r), FS_GH_BAD_ASSET);

    /* unique_ids: exactly one number */
    snprintf(json, sizeof(json), fmt, "\"unique_ids\":[774143],", "x.cia", "x.cia", 100u);
    CHECK_EQ_INT(udb(json, "x", "*.cia", &r), FS_GH_OK);
    CHECK(r.has_unique_id);
    CHECK_EQ_INT(r.unique_id, 774143);
    snprintf(json, sizeof(json), fmt, "\"unique_ids\":[774143,774144],", "x.cia", "x.cia", 100u);
    CHECK_EQ_INT(udb(json, "x", "*.cia", &r), FS_GH_OK);
    CHECK(!r.has_unique_id); /* two: which one is this CIA's is not known */
    snprintf(json, sizeof(json), fmt, "\"unique_ids\":[],", "x.cia", "x.cia", 100u);
    CHECK_EQ_INT(udb(json, "x", "*.cia", &r), FS_GH_OK);
    CHECK(!r.has_unique_id);
    snprintf(json, sizeof(json), fmt, "\"unique_ids\":[16777216],", "x.cia", "x.cia", 100u); /* over 24 bits */
    CHECK_EQ_INT(udb(json, "x", "*.cia", &r), FS_GH_OK);
    CHECK(!r.has_unique_id);
    snprintf(json, sizeof(json), fmt, "\"unique_ids\":[16777215],", "x.cia", "x.cia", 100u);
    CHECK_EQ_INT(udb(json, "x", "*.cia", &r), FS_GH_OK);
    CHECK(r.has_unique_id);
    CHECK_EQ_INT(r.unique_id, 16777215);
    snprintf(json, sizeof(json), fmt, "\"unique_ids\":[-1],", "x.cia", "x.cia", 100u);
    CHECK_EQ_INT(udb(json, "x", "*.cia", &r), FS_GH_OK);
    CHECK(!r.has_unique_id);
    snprintf(json, sizeof(json), fmt, "\"unique_ids\":[1.5],", "x.cia", "x.cia", 100u);
    CHECK_EQ_INT(udb(json, "x", "*.cia", &r), FS_GH_OK);
    CHECK(!r.has_unique_id);
    snprintf(json, sizeof(json), fmt, "\"unique_ids\":[\"7\"],", "x.cia", "x.cia", 100u);
    CHECK_EQ_INT(udb(json, "x", "*.cia", &r), FS_GH_OK);
    CHECK(!r.has_unique_id);
    snprintf(json, sizeof(json), fmt, "", "x.cia", "x.cia", 100u);
    CHECK_EQ_INT(udb(json, "x", "*.cia", &r), FS_GH_OK);
    CHECK(!r.has_unique_id);
    /* the real file: Checkpoint's and FBI's */
    char *full = fixture_read("udb-full.json", NULL);
    CHECK(full != NULL);
    CHECK_EQ_INT(udb(full, "checkpoint", "*.cia", &r), FS_GH_OK);
    CHECK(r.has_unique_id);
    CHECK_EQ_INT(r.unique_id, 774143);
    free(full);
}

/* A slug listed twice is an error, wherever the copies are: no silent first-wins. */
static void test_udb_duplicate_slug(void)
{
    fs_release_t r;
    const char *dl = "\"downloads\":{\"x.3dsx\":{\"url\":\"https://example.org/x.3dsx\",\"size\":5}}";
    char json[1200];
    snprintf(json, sizeof(json), "[{\"slug\":\"x\",\"systems\":[\"3DS\"],%s},{\"slug\":\"x\",\"systems\":[\"3DS\"],%s}]", dl, dl);
    CHECK_EQ_INT(udb(json, "x", "*.3dsx", &r), FS_GH_DUP_ENTRY);
    /* a DS entry and a 3DS entry with one slug */
    snprintf(json, sizeof(json), "[{\"slug\":\"x\",\"systems\":[\"DS\"],%s},{\"slug\":\"x\",\"systems\":[\"3DS\"],%s}]", dl, dl);
    CHECK_EQ_INT(udb(json, "x", "*.3dsx", &r), FS_GH_DUP_ENTRY);
    snprintf(json, sizeof(json), "[{\"slug\":\"x\",\"systems\":[\"3DS\"],%s},{\"slug\":\"x\",\"systems\":[\"DS\"],%s}]", dl, dl);
    CHECK_EQ_INT(udb(json, "x", "*.3dsx", &r), FS_GH_DUP_ENTRY);
    /* the second copy is far down the list, behind other entries */
    snprintf(json, sizeof(json), "[{\"slug\":\"x\",\"systems\":[\"3DS\"],%s},{\"slug\":\"y\"},{\"slug\":\"z\"},{\"slug\":\"x\"}]", dl);
    CHECK_EQ_INT(udb(json, "x", "*.3dsx", &r), FS_GH_DUP_ENTRY);
    /* other slugs repeated do not matter to this app */
    snprintf(json, sizeof(json), "[{\"slug\":\"x\",\"systems\":[\"3DS\"],%s},{\"slug\":\"y\"},{\"slug\":\"y\"}]", dl);
    CHECK_EQ_INT(udb(json, "x", "*.3dsx", &r), FS_GH_OK);
    CHECK_EQ_STR(fs_source_result_message(FS_GH_DUP_ENTRY, FS_SRC_UDB, FS_LANG_EN), "Universal-DB lists that name more than once.");
    CHECK_EQ_STR(fs_source_result_message(FS_GH_DUP_ENTRY, FS_SRC_UDB, FS_LANG_ES), "Universal-DB lista ese nombre más de una vez.");
}

/* The tree is built once and asked for each app. */
static void test_udb_parse_once(void)
{
    fs_release_t r;
    char *json = fixture_read("udb-full.json", NULL);
    CHECK(json != NULL);
    fs_udb_t *db = fs_udb_parse(json);
    CHECK(db != NULL);
    fs_source_t a = src(FS_SRC_UDB, "anemone3ds"), c = src(FS_SRC_UDB, "checkpoint"), n = src(FS_SRC_UDB, "ntr-launcher");
    CHECK_EQ_INT(fs_udb_lookup(db, &a, "*.3dsx", &r), FS_GH_OK);
    CHECK_EQ_STR(r.tag, "v3.0.1");
    CHECK_EQ_INT(fs_udb_lookup(db, &c, "*.cia", &r), FS_GH_OK);
    CHECK_EQ_INT(r.asset_size, 2646976);
    CHECK_EQ_INT(fs_udb_lookup(db, &n, "*.zip", &r), FS_GH_NOT_3DS);
    CHECK_EQ_INT(fs_udb_lookup(db, &a, "*.3dsx", &r), FS_GH_OK); /* again, same tree */
    fs_udb_free(db);
    fs_udb_free(NULL);
    CHECK(fs_udb_parse("not json") == NULL);
    CHECK(fs_udb_parse("{}") == NULL);
    CHECK(fs_udb_parse(NULL) == NULL);
    free(json);
}

/* cJSON is built with a nesting limit of 64: a hostile body cannot run the stack down. */
static void test_nesting_limit(void)
{
    static char deep[400], deepo[1600];
    fs_release_t r;
    memset(deep, '[', 100); /* complete, valid JSON: only its depth is wrong */
    memset(deep + 100, ']', 100);
    deep[200] = '\0';
    deepo[0] = '\0';
    for (int i = 0; i < 100; i++) {
        strcat(deepo, "{\"a\":");
    }
    strcat(deepo, "1");
    for (int i = 0; i < 100; i++) {
        strcat(deepo, "}");
    }
    fs_source_t cb = src(FS_SRC_CODEBERG, "a/b"), gl = src(FS_SRC_GITLAB, "a/b"), db = src(FS_SRC_UDB, "x");
    CHECK_EQ_INT(fs_github_pick_release(deep, "*", true, &r), FS_GH_BAD_JSON);
    CHECK_EQ_INT(fs_github_parse_release(deep, "*", &r), FS_GH_BAD_JSON);
    CHECK_EQ_INT(fs_forge_pick_release(deep, &cb, "*", true, &r), FS_GH_BAD_JSON);
    CHECK_EQ_INT(fs_gitlab_pick_release(deep, &gl, "*", &r), FS_GH_BAD_JSON);
    CHECK_EQ_INT(fs_udb_find_release(deep, &db, "*", &r), FS_GH_BAD_JSON);
    CHECK(fs_udb_parse(deep) == NULL);
    CHECK_EQ_INT(fs_github_parse_release(deepo, "*", &r), FS_GH_BAD_JSON);
    CHECK_EQ_INT(fs_udb_find_release(deepo, &db, "*", &r), FS_GH_BAD_JSON);
    /* inside the limit it still parses: 60 deep is an array of arrays, so "no release", not a bad body */
    static char ok[200];
    memset(ok, '[', 60);
    memset(ok + 60, ']', 60);
    ok[120] = '\0';
    CHECK_EQ_INT(fs_github_pick_release(ok, "*", true, &r), FS_GH_NO_RELEASE);
}

/* ---- messages ---- */

static void test_messages(void)
{
    CHECK_EQ_STR(fs_source_result_message(FS_GH_NOT_3DS, FS_SRC_UDB, FS_LANG_EN), "This Universal-DB entry is not for the 3DS.");
    CHECK_EQ_STR(fs_source_result_message(FS_GH_NOT_3DS, FS_SRC_UDB, FS_LANG_ES), "Esta entrada de Universal-DB no es para la 3DS.");
    CHECK_EQ_STR(fs_source_result_message(FS_GH_NO_ENTRY, FS_SRC_UDB, FS_LANG_EN), "Universal-DB has no entry with that name.");
    CHECK_EQ_STR(fs_source_result_message(FS_GH_NO_ENTRY, FS_SRC_UDB, FS_LANG_ES), "Universal-DB no tiene ninguna entrada con ese nombre.");
    CHECK_EQ_STR(fs_source_result_message(FS_GH_NO_ASSET, FS_SRC_GITLAB, FS_LANG_EN), "The release does not have the expected file.");
    CHECK_EQ_STR(fs_source_result_message(FS_GH_BAD_JSON, FS_SRC_CODEBERG, FS_LANG_EN), "Codeberg sent a response that cannot be understood. Try again later.");
    CHECK_EQ_STR(fs_source_result_message(FS_GH_BAD_JSON, FS_SRC_GITLAB, FS_LANG_ES), "GitLab ha devuelto una respuesta que no se entiende. Inténtalo más tarde.");
    CHECK_EQ_STR(fs_source_result_message(FS_GH_BAD_JSON, FS_SRC_UDB, FS_LANG_EN), "Universal-DB sent a response that cannot be understood. Try again later.");
    CHECK_EQ_STR(fs_source_result_message(FS_GH_BAD_JSON, FS_SRC_GITHUB, FS_LANG_EN), fs_github_result_message(FS_GH_BAD_JSON, FS_LANG_EN));
    CHECK(strlen(fs_github_result_message(FS_GH_NOT_3DS, FS_LANG_EN)) > 5);
    CHECK(strlen(fs_github_result_message(FS_GH_NO_ENTRY, FS_LANG_ES)) > 5);
}

int main(void)
{
    test_codeberg();
    test_gitlab();
    test_udb();
    test_udb_more_cases();
    test_cia_assets_and_unique_ids();
    test_udb_duplicate_slug();
    test_udb_parse_once();
    test_nesting_limit();
    test_messages();
    return CHECK_DONE();
}
