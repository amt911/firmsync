#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "check.h"
#include "core/apps.h"
#include "core/hash.h"
#include "core/selfupdate.h"

#define REPO "amt911/firmsync"
#define DIG "sha256:c2b701143beaf4efd30794839d0802b58ea3d06355580485485bfe6806a0e2a3"

static char json[4096];

/* A release object; `assets` is a JSON array literal. */
static const char *release(const char *tag, const char *flags, const char *assets)
{
    snprintf(json, sizeof(json), "{\"tag_name\":\"%s\",%s\"assets\":%s}", tag, flags, assets);
    return json;
}

static char asset_buf[1024];
static const char *asset(const char *name, const char *size, const char *digest, const char *url_prefix)
{
    snprintf(asset_buf, sizeof(asset_buf), "[{\"name\":\"%s\",\"size\":%s,\"digest\":%s,\"browser_download_url\":\"%s%s\"}]", name, size, digest, url_prefix, name);
    return asset_buf;
}
#define DL "https://github.com/amt911/firmsync/releases/download/v0.2.0/"
#define Q(s) "\"" s "\""

static fs_self_check run(const char *running, bool cia, const char *j)
{
    fs_self_check c;
    memset(&c, 0xAB, sizeof(c));
    fs_self_decide(running, cia, REPO, j, &c);
    return c;
}

static void test_version_kinds(void)
{
    CHECK(fs_self_is_release_version("0.2.0"));
    CHECK(fs_self_is_release_version("1.0"));
    CHECK(fs_self_is_release_version("0.0.1"));
    CHECK(!fs_self_is_release_version("0.0.0"));
    CHECK(!fs_self_is_release_version("0.0"));
    CHECK(!fs_self_is_release_version("0.0.0-dev"));
    CHECK(!fs_self_is_release_version("1.2.3-rc1"));
    CHECK(!fs_self_is_release_version("1.2.3-dev"));
    CHECK(!fs_self_is_release_version(""));
    CHECK(!fs_self_is_release_version(NULL));
    CHECK(!fs_self_is_release_version("v1.2.3"));
    CHECK(!fs_self_is_release_version("abc1234"));
    /* the Makefile strips one leading v/V; the core never sees it. Metadata, extra parts and huge parts are not releases */
    CHECK(!fs_self_is_release_version("V1.2.3"));
    CHECK(!fs_self_is_release_version("0.0.0-dev+abc1234"));
    CHECK(!fs_self_is_release_version("1.2.3+meta"));
    CHECK(!fs_self_is_release_version("1.2.65536"));
    CHECK(!fs_self_is_release_version("v1.2.3.4"));
    CHECK(!fs_self_is_release_version("1.2.3.4"));
    CHECK(fs_self_is_release_version("1.2.65535"));
    CHECK(fs_self_is_release_version("01.2.3")); /* digits only: compared as numbers, 01.2.3 == 1.2.3 */
    CHECK_EQ_STR(fs_self_asset_name(false), "FirmSync.3dsx");
    CHECK_EQ_STR(fs_self_asset_name(true), "FirmSync.cia");
}

static void test_available(void)
{
    fs_self_check c = run("0.1.0", false, release("v0.2.0", "", asset("FirmSync.3dsx", "123456", Q(DIG), DL)));
    CHECK_EQ_INT(c.state, FS_SELF_AVAILABLE);
    CHECK(c.have_release);
    CHECK_EQ_STR(c.release.tag, "v0.2.0");
    CHECK_EQ_STR(c.release.asset_name, "FirmSync.3dsx");
    CHECK_EQ_INT(c.release.asset_size, 123456);
    CHECK(c.release.has_digest);
    CHECK_EQ_INT(c.release.asset_sha256[0], 0xc2);
    c = run("0.1.0", true, release("v0.2.0", "", asset("FirmSync.cia", "123456", Q(DIG), DL)));
    CHECK_EQ_INT(c.state, FS_SELF_AVAILABLE);
    CHECK_EQ_STR(c.release.asset_name, "FirmSync.cia");
    /* patch, minor and major steps; a 2-part tag */
    CHECK_EQ_INT(run("0.2.0", false, release("v0.2.1", "", asset("FirmSync.3dsx", "9", Q(DIG), DL))).state, FS_SELF_AVAILABLE);
    CHECK_EQ_INT(run("0.9.9", false, release("v1.0", "", asset("FirmSync.3dsx", "9", Q(DIG), DL))).state, FS_SELF_AVAILABLE);
    CHECK_EQ_INT(run("0.0.1", false, release("0.0.2", "", asset("FirmSync.3dsx", "9", Q(DIG), DL))).state, FS_SELF_AVAILABLE);
    /* the flag fields present and false are fine */
    CHECK_EQ_INT(run("0.1.0", false, release("v0.2.0", "\"draft\":false,\"prerelease\":false,", asset("FirmSync.3dsx", "9", Q(DIG), DL))).state, FS_SELF_AVAILABLE);
}

static void test_not_newer(void)
{
    const char *a = asset("FirmSync.3dsx", "9", Q(DIG), DL);
    CHECK_EQ_INT(run("0.2.0", false, release("v0.2.0", "", a)).state, FS_SELF_UP_TO_DATE);
    CHECK_EQ_INT(run("0.2.0", false, release("v0.1.9", "", a)).state, FS_SELF_UP_TO_DATE);
    CHECK_EQ_INT(run("1.0.0", false, release("v0.9.9", "", a)).state, FS_SELF_UP_TO_DATE);
    CHECK_EQ_INT(run("0.2", false, release("v0.2.0", "", a)).state, FS_SELF_UP_TO_DATE); /* 0.2 == 0.2.0 */
    /* an older release without our asset is still just "up to date" */
    CHECK_EQ_INT(run("0.2.0", false, release("v0.1.0", "", "[]")).state, FS_SELF_UP_TO_DATE);
    fs_self_check c = run("0.2.0", false, release("v0.2.0", "", a));
    CHECK(c.have_release);
    /* an older or equal prerelease is not newer: up to date, not a refusal (the compare comes first) */
    CHECK_EQ_INT(run("0.2.0", false, release("v0.1.0", "\"prerelease\":true,", a)).state, FS_SELF_UP_TO_DATE);
    CHECK_EQ_INT(run("0.2.0", false, release("v0.2.0", "\"prerelease\":true,", a)).state, FS_SELF_UP_TO_DATE);
    CHECK_EQ_INT(run("0.2.0", false, release("v0.2.0", "\"prerelease\":true,", "[]")).state, FS_SELF_UP_TO_DATE);
    c = run("0.2.0", false, release("v0.2.1", "\"prerelease\":true,", a));
    CHECK_EQ_INT(c.state, FS_SELF_REFUSED);
    CHECK_EQ_INT(c.why, FS_SELF_WHY_PRERELEASE);
    /* numeric compare: leading zeros do not make a tag newer */
    CHECK_EQ_INT(run("1.2.3", false, release("v01.2.3", "", a)).state, FS_SELF_UP_TO_DATE);
    /* a tag part above 65535 is not a version: refused for a release build, never "newer" */
    c = run("1.2.3", false, release("v1.2.65536", "", a));
    CHECK_EQ_INT(c.state, FS_SELF_REFUSED);
    CHECK_EQ_INT(c.why, FS_SELF_WHY_TAG);
    c = run("1.2.3", false, release("V1.2.4", "", a)); /* only a lowercase v is a prefix */
    CHECK_EQ_INT(c.why, FS_SELF_WHY_TAG);
    c = run("1.2.3", false, release("v1.2.4.1", "", a));
    CHECK_EQ_INT(c.why, FS_SELF_WHY_TAG);
}

static void test_publishing(void)
{
    /* a newer release whose files CI has not attached yet is not an error: wait a few minutes */
    fs_self_check c = run("0.1.0", false, release("v0.2.0", "", "[]"));
    CHECK_EQ_INT(c.state, FS_SELF_PUBLISHING);
    CHECK_EQ_INT(c.why, FS_SELF_WHY_NO_ASSET);
    CHECK(c.have_release);
    CHECK_EQ_STR(c.release.tag, "v0.2.0");
    c = run("0.1.0", true, release("v0.2.0", "", asset("FirmSync.3dsx", "9", Q(DIG), DL))); /* only the other kind is there */
    CHECK_EQ_INT(c.state, FS_SELF_PUBLISHING);
    /* the rest stays refused: two files, a bad digest, a prerelease without files */
    CHECK_EQ_INT(run("0.1.0", false, release("v0.2.0", "", asset("FirmSync.3dsx", "9", "\"junk\"", DL))).state, FS_SELF_REFUSED);
    CHECK_EQ_INT(run("0.1.0", false, release("v0.2.0", "\"prerelease\":true,", "[]")).state, FS_SELF_REFUSED);
    /* a dev build and an older release are not told to wait */
    CHECK_EQ_INT(run("0.0.0-dev", false, release("v0.2.0", "", "[]")).state, FS_SELF_DEV);
    CHECK_EQ_INT(run("0.3.0", false, release("v0.2.0", "", "[]")).state, FS_SELF_UP_TO_DATE);
}

static void test_download_url(void)
{
    static const char *const bad[] = {
        "https://github.com/amt911/firmsync/releases/download/v0.2.0/../FirmSync.3dsx",
        "https://github.com/amt911/firmsync/releases/download/../v0.2.0/FirmSync.3dsx",
        "https://github.com/amt911/firmsync/releases/download/%2e%2e/v0.2.0/FirmSync.3dsx",
        "https://github.com/amt911/firmsync/releases/download/v0.2.0%2fx/FirmSync.3dsx",
        "https://github.com/amt911/firmsync/releases/download/v0.2.0/FirmSync.3dsx?x",
        "https://github.com/amt911/firmsync/releases/download/v0.2.0/FirmSync.3dsx#x",
        "https://github.com/amt911/firmsync/releases/download/v0.2.0?x/FirmSync.3dsx",
        "https://github.com/amt911/firmsync/releases/download/v0.2.0/Other.3dsx",
        "https://github.com/amt911/firmsync/releases/download/v0.2.0/FirmSync.3dsx.exe",
        "https://github.com/amt911/firmsync/releases/download/v0.2.0/xFirmSync.3dsx",
        "https://github.com/amt911/firmsync/releases/download/v0.2.0/firmsync.3dsx",
        "http://github.com/amt911/firmsync/releases/download/v0.2.0/FirmSync.3dsx",
        "https://github.com/amt911/firmsync/releases/download/v0.2.0/extra/FirmSync.3dsx",
        "https://github.com/amt911/firmsync/releases/download//FirmSync.3dsx",
        "https://github.com/amt911/firmsync/releases/download/v0.2.0//FirmSync.3dsx",
        "https://github.com/amt911/firmsync/releases/download/v0.2.0\\\\FirmSync.3dsx",
        "https://github.com/amt911/firmsync/releases/download/v0.2.0/FirmSync.3dsx/",
        "https://github.com/amt911/firmsync/releases/download/FirmSync.3dsx",
        "https://github.com/amt911/firmsync/releases/download/./FirmSync.3dsx",
        "https://github.com/amt911/firmsync/releases/download/v0.2.0/ FirmSync.3dsx",
        "https://github.com/amt911/firmsync/releases/download/v0.2.0/FirmSync.3dsx\\n",
        "https://github.com/amt911/firmsync/releases/download/v0.2.0",
    };
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
        char a[600];
        snprintf(a, sizeof(a), "[{\"name\":\"FirmSync.3dsx\",\"size\":9,\"digest\":\"" DIG "\",\"browser_download_url\":\"%s\"}]", bad[i]);
        /* the whole decision refuses it (the source's own rules may catch it first: any refusal will do) ... */
        fs_self_check c = run("0.1.0", false, release("v0.2.0", "", a));
        if (c.state != FS_SELF_REFUSED) {
            fprintf(stderr, "  url accepted: %s (state %d why %d)\n", bad[i], c.state, c.why);
            CHECK(false);
        }
        /* ... and this rule alone does too (JSON escapes undone for the two that need them) */
        char raw[300];
        snprintf(raw, sizeof(raw), "%s", bad[i]);
        for (char *q = strstr(raw, "\\\\"); q != NULL; q = strstr(q, "\\\\")) {
            memmove(q, q + 1, strlen(q));
        }
        for (char *q = strstr(raw, "\\n"); q != NULL; q = strstr(q + 1, "\\n")) {
            q[0] = '\n';
            memmove(q + 1, q + 2, strlen(q + 1));
        }
        if (fs_self_url_ok(raw, REPO, "FirmSync.3dsx")) {
            fprintf(stderr, "  fs_self_url_ok accepted: %s\n", bad[i]);
            CHECK(false);
        }
    }
    CHECK(fs_self_url_ok("https://github.com/amt911/firmsync/releases/download/v0.2.0/FirmSync.3dsx", REPO, "FirmSync.3dsx"));
    CHECK(fs_self_url_ok("HTTPS://GITHUB.COM/AMT911/FIRMSYNC/RELEASES/DOWNLOAD/v0.2.0/FirmSync.3dsx", REPO, "FirmSync.3dsx"));
    CHECK(!fs_self_url_ok("https://github.com/amt911/firmsync/releases/download/v0.2.0/FirmSync.cia", REPO, "FirmSync.3dsx"));
    CHECK(!fs_self_url_ok(NULL, REPO, "FirmSync.3dsx"));
    CHECK(!fs_self_url_ok("https://github.com/amt911/firmsync/releases/download/v0.2.0/FirmSync.3dsx", NULL, "FirmSync.3dsx"));
    CHECK(!fs_self_url_ok("https://github.com/amt911/firmsync/releases/download/v0.2.0/FirmSync.3dsx", REPO, NULL));
    /* each character rule on its own, inside the tag segment (the asset name at the end is already exact) */
    static const char *const bad_tags[] = {"..", "v0.2..0", "v0..2", "v0.2.0#x", "v0.2.0\\x", "v0.2.0%2e", "v0.2.0?x", "v0.2.0 x", "v0.2.0\tx", "v0.2.0\x01x",
                                           "v0.2.0\x7f", "v0.2.\x80", "v0.2.\xc3\xa9", "."};
    for (size_t i = 0; i < sizeof(bad_tags) / sizeof(bad_tags[0]); i++) {
        char u[300];
        snprintf(u, sizeof(u), "https://github.com/amt911/firmsync/releases/download/%s/FirmSync.3dsx", bad_tags[i]);
        if (fs_self_url_ok(u, REPO, "FirmSync.3dsx")) {
            fprintf(stderr, "  fs_self_url_ok accepted tag \"%s\"\n", bad_tags[i]);
            CHECK(false);
        }
    }
    /* an asset name with a slash in it (never ours) cannot smuggle a second segment past the one-tag rule */
    CHECK(!fs_self_url_ok("https://github.com/amt911/firmsync/releases/download/v0.2.0/x/FirmSync.3dsx", REPO, "x/FirmSync.3dsx"));
    CHECK(fs_self_url_ok("https://github.com/amt911/firmsync/releases/download/v0.2.0/FirmSync.3dsx", REPO, "FirmSync.3dsx"));
    /* the one good shape, for both assets, any tag segment */
    CHECK_EQ_INT(run("0.1.0", false, release("v0.2.0", "", asset("FirmSync.3dsx", "9", Q(DIG), "https://github.com/amt911/firmsync/releases/download/v0.2.0/"))).state, FS_SELF_AVAILABLE);
    CHECK_EQ_INT(run("0.1.0", true, release("v0.2.0", "", asset("FirmSync.cia", "9", Q(DIG), "https://github.com/amt911/firmsync/releases/download/v0.2.0/"))).state, FS_SELF_AVAILABLE);
    CHECK_EQ_INT(run("0.1.0", false, release("0.2.0", "", asset("FirmSync.3dsx", "9", Q(DIG), "https://github.com/amt911/firmsync/releases/download/0.2.0/"))).state, FS_SELF_AVAILABLE);
}

static void test_verify(void)
{
    fs_release_t r;
    memset(&r, 0, sizeof(r));
    const uint8_t data[] = "FirmSync test payload";
    r.asset_size = (uint32_t)(sizeof(data) - 1);
    fs_sha256(data, sizeof(data) - 1, r.asset_sha256);
    r.has_size = r.has_digest = true;
    CHECK_EQ_INT(fs_self_verify_buffer(data, sizeof(data) - 1, &r), FS_SELF_VERIFY_OK);
    CHECK_EQ_INT(fs_self_verify_buffer(data, sizeof(data) - 2, &r), FS_SELF_VERIFY_SIZE);
    uint8_t other[sizeof(data)];
    memcpy(other, data, sizeof(data));
    other[3] ^= 1; /* same size, one bit off */
    CHECK_EQ_INT(fs_self_verify_buffer(other, sizeof(data) - 1, &r), FS_SELF_VERIFY_DIGEST);
    CHECK_EQ_INT(fs_self_verify_buffer(data, 0, &r), FS_SELF_VERIFY_SIZE);
    CHECK_EQ_INT(fs_self_verify_buffer(NULL, 0, &r), FS_SELF_VERIFY_SIZE);
    /* size is judged before the digest: a wrong size with a matching-looking digest still fails as SIZE */
    uint8_t d[FS_SHA256_SIZE];
    fs_sha256(data, sizeof(data) - 1, d);
    CHECK_EQ_INT(fs_self_verify_digest(sizeof(data) - 1, d, &r), FS_SELF_VERIFY_OK);
    CHECK_EQ_INT(fs_self_verify_digest(sizeof(data), d, &r), FS_SELF_VERIFY_SIZE);
    d[31] ^= 0x80;
    CHECK_EQ_INT(fs_self_verify_digest(sizeof(data) - 1, d, &r), FS_SELF_VERIFY_DIGEST);
    CHECK_EQ_INT(fs_self_verify_digest((uint64_t)r.asset_size + 0x100000000ull, d, &r), FS_SELF_VERIFY_SIZE); /* no 32-bit wrap */
    /* a release without a digest never verifies */
    r.has_digest = false;
    fs_sha256(data, sizeof(data) - 1, d);
    CHECK_EQ_INT(fs_self_verify_digest(sizeof(data) - 1, d, &r), FS_SELF_VERIFY_DIGEST);
    r.has_digest = true;
    r.has_size = false;
    CHECK_EQ_INT(fs_self_verify_digest(sizeof(data) - 1, d, &r), FS_SELF_VERIFY_SIZE);
    for (int k = 1; k <= 2; k++) {
        CHECK(strlen(fs_self_verify_message((fs_self_verify_result)k, FS_LANG_EN)) > 10);
        CHECK(strcmp(fs_self_verify_message((fs_self_verify_result)k, FS_LANG_EN), fs_self_verify_message((fs_self_verify_result)k, FS_LANG_ES)) != 0);
    }
    /* the download cap is the verified size, never above the generic cap */
    fs_release_t c3;
    memset(&c3, 0, sizeof(c3));
    snprintf(c3.asset_name, sizeof(c3.asset_name), "FirmSync.3dsx");
    c3.asset_size = 123456;
    c3.has_size = true;
    CHECK_EQ_INT(fs_self_download_cap(&c3), 123456);
    c3.asset_size = 16u * 1024 * 1024 + 1;
    CHECK_EQ_INT(fs_self_download_cap(&c3), 16u * 1024 * 1024);
    snprintf(c3.asset_name, sizeof(c3.asset_name), "FirmSync.cia");
    c3.asset_size = 3 * 1024 * 1024;
    CHECK_EQ_INT(fs_self_download_cap(&c3), 3 * 1024 * 1024);
    c3.asset_size = 70u * 1024 * 1024;
    CHECK_EQ_INT(fs_self_download_cap(&c3), 64u * 1024 * 1024);
    c3.has_size = false;
    CHECK_EQ_INT(fs_self_download_cap(&c3), 64u * 1024 * 1024);
}

static void test_status_line(void)
{
    char out[240];
    fs_self_check c;
    const char *a = asset("FirmSync.3dsx", "9", Q(DIG), DL);
    /* a failed check is an error that names itself: never "up to date" */
    memset(&c, 0, sizeof(c));
    CHECK_EQ_INT(fs_self_status_line(true, false, "rate limited until 12:00", true, "", &c, FS_LANG_EN, out, sizeof(out)), FS_SELF_LINE_ERROR);
    CHECK_EQ_STR(out, "FirmSync: could not check (rate limited until 12:00).");
    CHECK_EQ_INT(fs_self_status_line(true, false, "sin red", true, "", &c, FS_LANG_ES, out, sizeof(out)), FS_SELF_LINE_ERROR);
    CHECK_EQ_STR(out, "FirmSync: no se pudo comprobar (sin red).");
    CHECK_EQ_INT(fs_self_status_line(true, false, "", true, "", &c, FS_LANG_EN, out, sizeof(out)), FS_SELF_LINE_ERROR);
    CHECK(strstr(out, "could not check") != NULL);
    /* not asked at all (bad repository, GitHub already limited): nothing to say here */
    CHECK_EQ_INT(fs_self_status_line(false, false, "", false, "off", &c, FS_LANG_EN, out, sizeof(out)), FS_SELF_LINE_NONE);
    CHECK_EQ_STR(out, "");
    /* checked: refused is an error, publishing is neutral, up to date and available say nothing */
    c = run("0.1.0", false, release("v0.2.0", "\"prerelease\":true,", a));
    CHECK_EQ_INT(fs_self_status_line(true, true, "", true, "", &c, FS_LANG_EN, out, sizeof(out)), FS_SELF_LINE_ERROR);
    CHECK(strstr(out, "v0.2.0") != NULL && strstr(out, "prerelease") != NULL);
    c = run("0.1.0", false, release("v0.2.0", "", "[]"));
    CHECK_EQ_INT(fs_self_status_line(true, true, "", true, "", &c, FS_LANG_EN, out, sizeof(out)), FS_SELF_LINE_NEUTRAL);
    CHECK_EQ_STR(out, "FirmSync v0.2.0 is being published; try again in a few minutes.");
    CHECK_EQ_INT(fs_self_status_line(true, true, "", true, "", &c, FS_LANG_ES, out, sizeof(out)), FS_SELF_LINE_NEUTRAL);
    CHECK_EQ_STR(out, "FirmSync v0.2.0 se está publicando; inténtalo de nuevo en unos minutos.");
    c = run("0.2.0", false, release("v0.2.0", "", a));
    CHECK_EQ_INT(fs_self_status_line(true, true, "", true, "", &c, FS_LANG_EN, out, sizeof(out)), FS_SELF_LINE_NONE);
    c = run("0.1.0", false, release("v0.2.0", "", a));
    CHECK_EQ_INT(fs_self_status_line(true, true, "", true, "", &c, FS_LANG_EN, out, sizeof(out)), FS_SELF_LINE_NONE); /* counted as an update */
    /* available but self-update is off here: say so, with the reason */
    CHECK_EQ_INT(fs_self_status_line(true, true, "", false, "it runs from boot.3dsx", &c, FS_LANG_EN, out, sizeof(out)), FS_SELF_LINE_NEUTRAL);
    CHECK_EQ_STR(out, "FirmSync v0.2.0 is available, but self-update is off: it runs from boot.3dsx.");
    c = run("0.0.0-dev", false, release("v0.2.0", "", a));
    CHECK_EQ_INT(fs_self_status_line(true, true, "", true, "", &c, FS_LANG_EN, out, sizeof(out)), FS_SELF_LINE_NONE);
    CHECK_EQ_INT(fs_self_status_line(true, true, "", true, "", NULL, FS_LANG_EN, out, 0), FS_SELF_LINE_NONE);
}

static void test_argv0_and_mode(void)
{
    char n[FS_PATH_MAX];
    CHECK(fs_self_normalize_argv0("sdmc:/3ds/FirmSync.3dsx", n, sizeof(n)));
    CHECK_EQ_STR(n, "sdmc:/3ds/FirmSync.3dsx");
    CHECK(fs_self_normalize_argv0("SDMC:/3ds/FirmSync.3DSX", n, sizeof(n)));
    CHECK_EQ_STR(n, "sdmc:/3ds/FirmSync.3DSX"); /* only the prefix is lowered: the file name keeps its case */
    CHECK(fs_self_normalize_argv0("Sdmc:/3ds/a.3dsx", n, sizeof(n)));
    CHECK_EQ_STR(n, "sdmc:/3ds/a.3dsx");
    CHECK(fs_self_normalize_argv0("sdmc:/", n, sizeof(n)));
    CHECK(!fs_self_normalize_argv0("", n, sizeof(n)));
    CHECK_EQ_STR(n, "");
    CHECK(!fs_self_normalize_argv0(NULL, n, sizeof(n)));
    CHECK(!fs_self_normalize_argv0("/3ds/a.3dsx", n, sizeof(n)));
    CHECK(!fs_self_normalize_argv0("romfs:/a.3dsx", n, sizeof(n)));
    CHECK(!fs_self_normalize_argv0("sdmc:3ds/a.3dsx", n, sizeof(n)));
    CHECK(!fs_self_normalize_argv0("sdmc", n, sizeof(n)));
    CHECK(!fs_self_normalize_argv0("sdmc:/3ds/FirmSync.3dsx", n, 8)); /* does not fit: no cut-off path */
    CHECK_EQ_STR(n, "");

    const uint32_t me = 0xF5D17;
    const uint64_t mine = 0x000400000F5D1700ull;
    /* the own title ID is the only proof of a CIA; otherwise a .3dsx path; otherwise nothing */
    CHECK_EQ_INT(fs_self_pick_mode(true, mine, me, ""), FS_SELF_MODE_CIA);
    CHECK_EQ_INT(fs_self_pick_mode(true, mine, me, "sdmc:/3ds/a.3dsx"), FS_SELF_MODE_CIA);
    CHECK_EQ_INT(fs_self_pick_mode(true, 0x000400000BCFFF00ull, me, "sdmc:/3ds/a.3dsx"), FS_SELF_MODE_3DSX);
    CHECK_EQ_INT(fs_self_pick_mode(true, 0x0004000000123400ull, me, ""), FS_SELF_MODE_NONE);
    CHECK_EQ_INT(fs_self_pick_mode(true, 0, me, "sdmc:/3ds/a.3DSX"), FS_SELF_MODE_3DSX);
    CHECK_EQ_INT(fs_self_pick_mode(false, mine, me, "sdmc:/3ds/a.3dsx"), FS_SELF_MODE_3DSX); /* a title ID that was not read is no proof */
    CHECK_EQ_INT(fs_self_pick_mode(false, mine, me, ""), FS_SELF_MODE_NONE);
    CHECK_EQ_INT(fs_self_pick_mode(false, 0, me, "sdmc:/3ds/a.cia"), FS_SELF_MODE_NONE);
    CHECK_EQ_INT(fs_self_pick_mode(true, 0x000400000F5D1701ull, me, ""), FS_SELF_MODE_NONE);
    CHECK_EQ_INT(fs_self_pick_mode(false, 0, me, NULL), FS_SELF_MODE_NONE);
    CHECK(strlen(fs_self_no_mode_message(FS_LANG_EN)) > 20);
    CHECK(strlen(fs_self_no_mode_message(FS_LANG_ES)) < 36 && strlen(fs_self_no_mode_message(FS_LANG_EN)) < 36); /* fits the pill */
    CHECK(strcmp(fs_self_no_mode_message(FS_LANG_EN), fs_self_no_mode_message(FS_LANG_ES)) != 0);
}

static void test_plan(void)
{
    fs_config_t *cfg = malloc(sizeof(*cfg));
    fs_config_defaults(cfg);
    const uint64_t mine = 0x000400000F5D1700ull;
    fs_self_plan p;
    /* .3dsx under 3ds/: enabled, destination is the normalised path */
    fs_self_plan_make(&p, REPO, false, 0, 0xF5D17, "SDMC:/3ds/Tools/FirmSync.3dsx", cfg, FS_LANG_EN);
    CHECK(p.enabled);
    CHECK_EQ_INT(p.mode, FS_SELF_MODE_3DSX);
    CHECK_EQ_STR(p.dest, "sdmc:/3ds/Tools/FirmSync.3dsx");
    CHECK_EQ_STR(p.off, "");
    /* CIA: no destination, config not needed */
    fs_self_plan_make(&p, REPO, true, mine, 0xF5D17, "", NULL, FS_LANG_EN);
    CHECK(p.enabled);
    CHECK_EQ_INT(p.mode, FS_SELF_MODE_CIA);
    CHECK_EQ_STR(p.dest, "");
    /* a CIA never needs an argv[0], and a stray .3dsx name cannot turn it off or into .3dsx mode */
    fs_self_plan_make(&p, REPO, true, mine, 0xF5D17, "sdmc:/3ds/x.3dsx", cfg, FS_LANG_EN);
    CHECK_EQ_INT(p.mode, FS_SELF_MODE_CIA);
    /* off, with the reason shown: no proof of either kind, a bad repository, a config that did not load, a bad place */
    fs_self_plan_make(&p, REPO, false, 0, 0xF5D17, "", cfg, FS_LANG_EN);
    CHECK(!p.enabled);
    CHECK_EQ_INT(p.mode, FS_SELF_MODE_NONE);
    CHECK(strlen(p.off) > 20);
    fs_self_plan_make(&p, REPO, true, 0x000400000BCFFF00ull, 0xF5D17, "", cfg, FS_LANG_EN); /* another title: not a CIA of ours */
    CHECK(!p.enabled);
    fs_self_plan_make(&p, "bad repo", true, mine, 0xF5D17, "", cfg, FS_LANG_EN);
    CHECK(!p.enabled);
    CHECK(strlen(p.off) > 10);
    fs_self_plan_make(&p, NULL, true, mine, 0xF5D17, "", cfg, FS_LANG_EN);
    CHECK(!p.enabled);
    fs_self_plan_make(&p, "a..b/c", true, mine, 0xF5D17, "", cfg, FS_LANG_EN);
    CHECK(!p.enabled);
    fs_self_plan_make(&p, REPO, false, 0, 0xF5D17, "sdmc:/3ds/FirmSync.3dsx", NULL, FS_LANG_EN);
    CHECK(!p.enabled);
    CHECK(strstr(p.off, "config.ini") != NULL);
    fs_self_plan_make(&p, REPO, false, 0, 0xF5D17, "sdmc:/boot.3dsx", cfg, FS_LANG_EN);
    CHECK(!p.enabled);
    CHECK_EQ_INT(p.mode, FS_SELF_MODE_3DSX);
    CHECK(strlen(p.off) > 10);
    fs_self_plan_make(&p, REPO, false, 0, 0xF5D17, "sdmc:/3ds/firmsync/tmp/FirmSync.3dsx", cfg, FS_LANG_ES);
    CHECK(!p.enabled);
    fs_self_plan_make(&p, REPO, false, 0, 0xF5D17, "sdmc:/3ds/firmsync/FirmSync.3dsx", cfg, FS_LANG_EN);
    CHECK(p.enabled);
    /* an apps.ini entry equal to argv[0]: the apps list still refuses to install over it, and self-update still accepts its own path */
    {
        const char *self_path = "sdmc:/3ds/FirmSync.3dsx";
        char norm[FS_PATH_MAX];
        CHECK(fs_self_normalize_argv0("SDMC:/3ds/FirmSync.3dsx", norm, sizeof(norm)));
        CHECK(fs_app_is_running_binary(self_path, norm));
        CHECK(fs_app_is_running_binary("SDMC:/3DS/FIRMSYNC.3DSX", norm));
        fs_self_plan_make(&p, REPO, false, 0, 0xF5D17, "SDMC:/3ds/FirmSync.3dsx", cfg, FS_LANG_EN);
        CHECK(p.enabled);
        CHECK_EQ_STR(p.dest, self_path);
    }
    /* the Spanish reason differs */
    fs_self_plan_make(&p, REPO, false, 0, 0xF5D17, "", cfg, FS_LANG_ES);
    char es[260];
    snprintf(es, sizeof(es), "%s", p.off);
    fs_self_plan_make(&p, REPO, false, 0, 0xF5D17, "", cfg, FS_LANG_EN);
    CHECK(strcmp(es, p.off) != 0);
    free(cfg);
}

static void test_refusals(void)
{
    fs_self_check c;
    c = run("0.1.0", false, release("v0.2.0", "\"prerelease\":true,", asset("FirmSync.3dsx", "9", Q(DIG), DL)));
    CHECK_EQ_INT(c.state, FS_SELF_REFUSED);
    CHECK_EQ_INT(c.why, FS_SELF_WHY_PRERELEASE);
    c = run("0.1.0", false, release("v0.2.0", "\"draft\":true,", asset("FirmSync.3dsx", "9", Q(DIG), DL)));
    CHECK_EQ_INT(c.state, FS_SELF_NO_RELEASE);
    c = run("0.1.0", false, release("nightly", "", asset("FirmSync.3dsx", "9", Q(DIG), DL)));
    CHECK_EQ_INT(c.state, FS_SELF_REFUSED);
    CHECK_EQ_INT(c.why, FS_SELF_WHY_TAG);
    c = run("0.1.0", false, release("v0.2.0-rc1", "", asset("FirmSync.3dsx", "9", Q(DIG), DL)));
    CHECK_EQ_INT(c.why, FS_SELF_WHY_TAG);
    /* no digest at all, null digest, malformed digests */
    c = run("0.1.0", false, release("v0.2.0", "", asset("FirmSync.3dsx", "9", "null", DL)));
    CHECK_EQ_INT(c.state, FS_SELF_REFUSED);
    CHECK_EQ_INT(c.why, FS_SELF_WHY_NO_DIGEST);
    c = run("0.1.0", false, release("v0.2.0", "", "[{\"name\":\"FirmSync.3dsx\",\"size\":9,\"browser_download_url\":\"" DL "FirmSync.3dsx\"}]"));
    CHECK_EQ_INT(c.why, FS_SELF_WHY_NO_DIGEST);
    static const char *bad[] = {"\"sha256:abc\"", "\"md5:c2b701143beaf4efd30794839d0802b58ea3d06355580485485bfe6806a0e2a3\"",
                                "\"sha256:zzb701143beaf4efd30794839d0802b58ea3d06355580485485bfe6806a0e2a3\"", "\"\"", "12"};
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
        c = run("0.1.0", false, release("v0.2.0", "", asset("FirmSync.3dsx", "9", bad[i], DL)));
        CHECK_EQ_INT(c.state, FS_SELF_REFUSED);
        CHECK_EQ_INT(c.why, FS_SELF_WHY_BAD_ASSET);
    }
    /* the asset: exact name only, for the running kind only */
    c = run("0.1.0", false, release("v0.2.0", "", asset("FirmSync.cia", "9", Q(DIG), DL)));
    CHECK_EQ_INT(c.why, FS_SELF_WHY_NO_ASSET);
    c = run("0.1.0", true, release("v0.2.0", "", asset("FirmSync.3dsx", "9", Q(DIG), DL)));
    CHECK_EQ_INT(c.why, FS_SELF_WHY_NO_ASSET);
    c = run("0.1.0", false, release("v0.2.0", "", asset("firmsync.3dsx", "9", Q(DIG), DL)));
    CHECK_EQ_INT(c.why, FS_SELF_WHY_NO_ASSET);
    c = run("0.1.0", false, release("v0.2.0", "", asset("FirmSync-v0.2.0.3dsx", "9", Q(DIG), DL)));
    CHECK_EQ_INT(c.why, FS_SELF_WHY_NO_ASSET);
    c = run("0.1.0", false, release("v0.2.0", "", asset("FirmSync.3dsx.zip", "9", Q(DIG), DL)));
    CHECK_EQ_INT(c.why, FS_SELF_WHY_NO_ASSET);
    c = run("0.1.0", false, release("v0.2.0", "", "[]"));
    CHECK_EQ_INT(c.why, FS_SELF_WHY_NO_ASSET);
    /* size caps: 16 MiB for the .3dsx, 64 MiB for the .cia, and a size of 0 */
    c = run("0.1.0", false, release("v0.2.0", "", asset("FirmSync.3dsx", "16777216", Q(DIG), DL)));
    CHECK_EQ_INT(c.state, FS_SELF_AVAILABLE);
    c = run("0.1.0", false, release("v0.2.0", "", asset("FirmSync.3dsx", "16777217", Q(DIG), DL)));
    CHECK_EQ_INT(c.why, FS_SELF_WHY_BAD_ASSET);
    c = run("0.1.0", true, release("v0.2.0", "", asset("FirmSync.cia", "67108864", Q(DIG), DL)));
    CHECK_EQ_INT(c.state, FS_SELF_AVAILABLE);
    c = run("0.1.0", true, release("v0.2.0", "", asset("FirmSync.cia", "67108865", Q(DIG), DL)));
    CHECK_EQ_INT(c.why, FS_SELF_WHY_BAD_ASSET);
    c = run("0.1.0", false, release("v0.2.0", "", asset("FirmSync.3dsx", "0", Q(DIG), DL)));
    CHECK_EQ_INT(c.why, FS_SELF_WHY_BAD_ASSET);
    /* two files with the name: no guessing */
    c = run("0.1.0", false, release("v0.2.0", "", "[{\"name\":\"FirmSync.3dsx\",\"size\":9,\"digest\":\"" DIG "\",\"browser_download_url\":\"" DL "FirmSync.3dsx\"},"
                                                 "{\"name\":\"FirmSync.3dsx\",\"size\":9,\"digest\":\"" DIG "\",\"browser_download_url\":\"" DL "FirmSync.3dsx\"}]"));
    CHECK_EQ_INT(c.why, FS_SELF_WHY_MANY_ASSETS);
    /* the address must be this repository's release download */
    c = run("0.1.0", false, release("v0.2.0", "", asset("FirmSync.3dsx", "9", Q(DIG), "https://github.com/evil/firmsync/releases/download/v0.2.0/")));
    CHECK_EQ_INT(c.state, FS_SELF_REFUSED);
    CHECK_EQ_INT(c.why, FS_SELF_WHY_BAD_URL);
    c = run("0.1.0", false, release("v0.2.0", "", asset("FirmSync.3dsx", "9", Q(DIG), "https://github.com/amt911/firmsync-evil/releases/download/v0.2.0/")));
    CHECK_EQ_INT(c.why, FS_SELF_WHY_BAD_URL);
    c = run("0.1.0", false, release("v0.2.0", "", asset("FirmSync.3dsx", "9", Q(DIG), "https://github.com/amt911/firmsync/archive/")));
    CHECK_EQ_INT(c.why, FS_SELF_WHY_BAD_URL);
    c = run("0.1.0", false, release("v0.2.0", "", asset("FirmSync.3dsx", "9", Q(DIG), "https://github.com/AMT911/FirmSync/releases/download/v0.2.0/")));
    CHECK_EQ_INT(c.state, FS_SELF_AVAILABLE); /* GitHub ignores the case of a repository name */
    /* not JSON, not an object */
    CHECK_EQ_INT(run("0.1.0", false, "not json").why, FS_SELF_WHY_BAD_JSON);
    CHECK_EQ_INT(run("0.1.0", false, "[]").state, FS_SELF_REFUSED);
    for (int i = 1; i <= FS_SELF_WHY_BAD_URL; i++) {
        CHECK(strlen(fs_self_why_message((fs_self_why)i, FS_LANG_EN)) > 0);
        CHECK(strcmp(fs_self_why_message((fs_self_why)i, FS_LANG_EN), fs_self_why_message((fs_self_why)i, FS_LANG_ES)) != 0);
    }
}

static void test_none_and_dev(void)
{
    fs_self_check c = run("0.1.0", false, NULL);
    CHECK_EQ_INT(c.state, FS_SELF_NO_RELEASE);
    CHECK(!c.have_release);
    /* a development build never updates, whatever the release is; it still shows what is there */
    const char *a = asset("FirmSync.3dsx", "9", Q(DIG), DL);
    c = run("0.0.0-dev", false, release("v9.9.9", "", a));
    CHECK_EQ_INT(c.state, FS_SELF_DEV);
    CHECK(c.have_release);
    CHECK_EQ_STR(c.release.tag, "v9.9.9");
    c = run("0.0.0", false, release("v0.0.1", "", a));
    CHECK_EQ_INT(c.state, FS_SELF_DEV);
    c = run("1.2.3-rc1", true, release("v9.9.9", "", a));
    CHECK_EQ_INT(c.state, FS_SELF_DEV);
    c = run("0.0.0-dev", false, NULL);
    CHECK_EQ_INT(c.state, FS_SELF_DEV);
    CHECK(!c.have_release);
    c = run("0.0.0-dev", false, release("v1.0.0", "", "[]")); /* even a release with no asset is shown */
    CHECK_EQ_INT(c.state, FS_SELF_DEV);
    CHECK(c.have_release);
    c = run("0.0.0-dev", false, release("v1.0.0", "\"draft\":true,", a));
    CHECK_EQ_INT(c.state, FS_SELF_DEV);
    CHECK(!c.have_release);
    c = run(NULL, false, release("v1.0.0", "", a));
    CHECK_EQ_INT(c.state, FS_SELF_DEV);
}

static void test_own_title(void)
{
    const uint32_t me = 0xF5D17;
    CHECK(fs_self_title_id(me) == 0x000400000F5D1700ull);
    CHECK_EQ_INT(fs_self_cia_check(0x000400000F5D1700ull, me), FS_CIA_ALLOWED);
    /* nothing else passes: another app, the neighbours, a variation, system and non-application classes */
    CHECK(fs_self_cia_check(0x000400000F5D1800ull, me) != FS_CIA_ALLOWED);
    CHECK(fs_self_cia_check(0x000400000F5D1600ull, me) != FS_CIA_ALLOWED);
    CHECK(fs_self_cia_check(0x000400000F5D1701ull, me) != FS_CIA_ALLOWED);
    CHECK(fs_self_cia_check(0x000400000BCFFF00ull, me) != FS_CIA_ALLOWED); /* Checkpoint */
    CHECK(fs_self_cia_check(0x0004001000021000ull, me) != FS_CIA_ALLOWED);
    CHECK(fs_self_cia_check(0x00040138F5D17000ull, me) != FS_CIA_ALLOWED);
    CHECK(fs_self_cia_check(0x000400000002FF00ull, me) != FS_CIA_ALLOWED);
    CHECK_EQ_INT(fs_self_cia_check(0x000400000BCFFF00ull, me), FS_CIA_NOT_OWN);
    /* a self unique ID in the system range does not open it */
    CHECK(fs_self_cia_check(0x0004000000010000ull, 0x100) != FS_CIA_ALLOWED);
    /* the apps path is unchanged: FirmSync's own title is refused there, others pass */
    CHECK_EQ_INT(fs_cia_title_allowed(0x000400000F5D1700ull, me, false), FS_CIA_SELF);
    CHECK_EQ_INT(fs_cia_title_allowed(0x000400000BCFFF00ull, me, false), FS_CIA_ALLOWED);
    CHECK_EQ_INT(fs_cia_title_check(0x000400000F5D1700ull, me, false), FS_CIA_SELF);
    CHECK_EQ_INT(fs_cia_title_check(0x000400000BCFFF00ull, me, false), FS_CIA_ALLOWED);
    CHECK_EQ_INT(fs_cia_title_check(0x000400000F5D1700ull, me, true), FS_CIA_ALLOWED);
    CHECK_EQ_INT(fs_cia_title_check(0x000400000BCFFF00ull, me, true), FS_CIA_NOT_OWN);
    /* a self-update is never delete-first; an app's reinstall still can be */
    {
        uint8_t a[32], b[32];
        memset(a, 7, 32);
        memcpy(b, a, 32);
        CHECK(fs_cia_whole_digest_ok(NULL, a)); /* the source gave none: nothing to compare */
        CHECK(fs_cia_whole_digest_ok(b, a));
        b[31] ^= 1;
        CHECK(!fs_cia_whole_digest_ok(b, a));
        b[31] ^= 1;
        b[0] ^= 0x80;
        CHECK(!fs_cia_whole_digest_ok(b, a));
    }
    CHECK(!fs_cia_install_mode_ok(true, true));
    CHECK(fs_cia_install_mode_ok(true, false));
    CHECK(fs_cia_install_mode_ok(false, true));
    CHECK(fs_cia_install_mode_ok(false, false));
    CHECK(strlen(fs_cia_refusal_message(FS_CIA_NOT_OWN, 0x000400000BCFFF00ull, FS_LANG_EN)) > 10);
    CHECK(strcmp(fs_cia_refusal_message(FS_CIA_NOT_OWN, 1, FS_LANG_EN), fs_cia_refusal_message(FS_CIA_NOT_OWN, 1, FS_LANG_ES)) != 0);
}

int main(void)
{
    test_version_kinds();
    test_available();
    test_not_newer();
    test_refusals();
    test_publishing();
    test_download_url();
    test_verify();
    test_status_line();
    test_argv0_and_mode();
    test_plan();
    test_none_and_dev();
    test_own_title();
    return CHECK_DONE();
}
