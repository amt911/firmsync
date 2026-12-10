#include <stdio.h>
#include <string.h>

#include "check.h"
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
    CHECK_EQ_INT((long)fs_self_title_id(me) == 0x000400000F5D1700L, 1);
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
    test_none_and_dev();
    test_own_title();
    return CHECK_DONE();
}
