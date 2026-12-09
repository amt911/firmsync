#include <stdio.h>
#include <string.h>

#include "check.h"
#include "core/apps.h"

static fs_config_t cfg;
static fs_state_t st;
static uint8_t file_hash[FS_SHA256_SIZE];  /* the .3dsx on the SD */
static uint8_t other_hash[FS_SHA256_SIZE];

static fs_release_t release(const char *tag, bool with_digest, const uint8_t *digest)
{
    fs_release_t r;
    memset(&r, 0, sizeof(r));
    strcpy(r.tag, tag);
    r.version_known = fs_version_parse(tag, &r.version);
    strcpy(r.asset_name, "Anemone3DS.3dsx");
    r.has_digest = with_digest;
    if (with_digest) {
        memcpy(r.asset_sha256, digest, FS_SHA256_SIZE);
    }
    return r;
}

static void setup(void)
{
    fs_config_defaults(&cfg);
    cfg.napps = 1;
    strcpy(cfg.apps[0].name, "Anemone3DS");
    cfg.apps[0].enabled = true;
    strcpy(cfg.apps[0].repo, "astronautlevel2/Anemone3DS");
    strcpy(cfg.apps[0].asset, "Anemone3DS.3dsx");
    strcpy(cfg.apps[0].path, "sdmc:/3ds/Anemone3DS.3dsx");
    fs_state_init(&st);
    memset(file_hash, 0xAA, sizeof(file_hash));
    memset(other_hash, 0xBB, sizeof(other_hash));
}

/* What FirmSync wrote last time: tag `tag`, file hash `h`. */
static void record(const char *path, const char *repo, const char *tag, const uint8_t *h)
{
    CHECK(fs_state_set_app(&st, path, repo, tag, h));
}

static void expect(fs_app_status s, const char *installed, const fs_release_t *latest, bool present)
{
    const char *tag = "unset";
    fs_app_status got = fs_app_status_of(&cfg.apps[0], present, file_hash, &st, latest, &tag);
    CHECK_EQ_INT(got, s);
    CHECK_EQ_STR(tag, installed);
}

static void test_not_installed(void)
{
    setup();
    fs_release_t latest = release("v3.0.1", true, file_hash);
    record("sdmc:/3ds/Anemone3DS.3dsx", "astronautlevel2/Anemone3DS", "v3.0.1", file_hash);
    /* Only an updater: no file, nothing to offer, whatever the state or the release say. */
    expect(FS_APP_NOT_INSTALLED, "", &latest, false);
}

static void test_digest(void)
{
    setup();
    fs_release_t latest = release("v5.3.0", true, file_hash);
    expect(FS_APP_UP_TO_DATE, "v5.3.0", &latest, true); /* no record needed */
    record("sdmc:/3ds/Anemone3DS.3dsx", "astronautlevel2/Anemone3DS", "v5.2.0", other_hash);
    expect(FS_APP_UP_TO_DATE, "v5.3.0", &latest, true); /* the bytes win over an old record */
    latest = release("v5.3.0", true, other_hash);
    setup();
    expect(FS_APP_UNKNOWN_VERSION, "", &latest, true); /* digest differs, no record */
}

static void test_record(void)
{
    fs_release_t latest = release("v3.0.1", false, NULL);

    setup();
    record("sdmc:/3ds/Anemone3DS.3dsx", "astronautlevel2/Anemone3DS", "v3.0.1", file_hash);
    expect(FS_APP_UP_TO_DATE, "v3.0.1", &latest, true);

    setup(); /* paths (FAT) and repos (GitHub) compare without case */
    record("sdmc:/3DS/anemone3ds.3dsx", "AstronautLevel2/anemone3ds", "v3.0.1", file_hash);
    expect(FS_APP_UP_TO_DATE, "v3.0.1", &latest, true);

    setup();
    record("sdmc:/3ds/Anemone3DS.3dsx", "astronautlevel2/Anemone3DS", "v3.0.0", file_hash);
    expect(FS_APP_UPDATE, "v3.0.0", &latest, true);

    setup(); /* installed newer than the latest (a prerelease, say): nothing to do */
    record("sdmc:/3ds/Anemone3DS.3dsx", "astronautlevel2/Anemone3DS", "v3.0.2", file_hash);
    expect(FS_APP_UP_TO_DATE, "v3.0.2", &latest, true);

    setup(); /* "3.0" and "3.0.0" are the same version */
    fs_release_t three = release("v3.0.0", false, NULL);
    record("sdmc:/3ds/Anemone3DS.3dsx", "astronautlevel2/Anemone3DS", "3.0", file_hash);
    expect(FS_APP_UP_TO_DATE, "3.0", &three, true);

    setup(); /* tags that cannot be ordered: offer it, the screen says the version is unclear */
    record("sdmc:/3ds/Anemone3DS.3dsx", "astronautlevel2/Anemone3DS", "nightly-7", file_hash);
    expect(FS_APP_UPDATE, "nightly-7", &latest, true);
    fs_release_t odd = release("nightly-8", false, NULL);
    setup();
    record("sdmc:/3ds/Anemone3DS.3dsx", "astronautlevel2/Anemone3DS", "v3.0.1", file_hash);
    expect(FS_APP_UPDATE, "v3.0.1", &odd, true);

    setup(); /* same tag, but GitHub's digest says the asset changed since */
    fs_release_t reuploaded = release("v3.0.1", true, other_hash);
    record("sdmc:/3ds/Anemone3DS.3dsx", "astronautlevel2/Anemone3DS", "v3.0.1", file_hash);
    expect(FS_APP_UPDATE, "v3.0.1", &reuploaded, true);
}

static void test_record_does_not_apply(void)
{
    fs_release_t latest = release("v3.0.1", false, NULL);

    setup(); /* the file changed since FirmSync wrote it */
    record("sdmc:/3ds/Anemone3DS.3dsx", "astronautlevel2/Anemone3DS", "v3.0.1", other_hash);
    expect(FS_APP_UNKNOWN_VERSION, "", &latest, true);

    setup(); /* written from another repo */
    record("sdmc:/3ds/Anemone3DS.3dsx", "someone/Anemone3DS", "v3.0.1", file_hash);
    expect(FS_APP_UNKNOWN_VERSION, "", &latest, true);

    setup(); /* a record for another file */
    record("sdmc:/3ds/Anemone3DS/Anemone3DS.3dsx", "astronautlevel2/Anemone3DS", "v3.0.1", file_hash);
    expect(FS_APP_UNKNOWN_VERSION, "", &latest, true);

    setup(); /* no state at all */
    const char *tag = "unset";
    CHECK_EQ_INT(fs_app_status_of(&cfg.apps[0], true, file_hash, NULL, &latest, &tag), FS_APP_UNKNOWN_VERSION);
    CHECK_EQ_STR(tag, "");
    CHECK_EQ_INT(fs_app_status_of(&cfg.apps[0], true, file_hash, NULL, &latest, NULL), FS_APP_UNKNOWN_VERSION);
}

static void test_messages(void)
{
    for (int l = FS_LANG_EN; l <= FS_LANG_ES; l++) {
        const char *unknown = fs_app_status_message((fs_app_status)99, (fs_lang)l);
        CHECK(unknown != NULL && unknown[0] != '\0');
        for (int s = FS_APP_NOT_INSTALLED; s <= FS_APP_UNKNOWN_VERSION; s++) {
            const char *m = fs_app_status_message((fs_app_status)s, (fs_lang)l);
            CHECK(m != NULL && m[0] != '\0');
            CHECK(strcmp(m, unknown) != 0);
            CHECK(strcmp(m, fs_app_status_message((fs_app_status)s, (fs_lang)(1 - l))) != 0);
            for (int q = FS_APP_NOT_INSTALLED; q < s; q++) {
                CHECK(strcmp(m, fs_app_status_message((fs_app_status)q, (fs_lang)l)) != 0);
            }
        }
    }
    CHECK_EQ_STR(fs_app_status_message(FS_APP_NOT_INSTALLED, FS_LANG_EN), "Not installed");
    CHECK_EQ_STR(fs_app_status_message(FS_APP_UP_TO_DATE, FS_LANG_ES), "Al día");
    CHECK_EQ_STR(fs_app_status_message(FS_APP_UPDATE, FS_LANG_EN), "Update available");
    CHECK_EQ_STR(fs_app_status_message(FS_APP_UNKNOWN_VERSION, FS_LANG_ES), "Versión desconocida");
}

static fs_release_t udb_release(const char *tag, const char *updated)
{
    fs_release_t r = release(tag, false, NULL);
    r.version_known = false; /* Universal-DB versions are free text */
    strcpy(r.updated, updated);
    return r;
}

/* Universal-DB: up to date only when the entry's `updated` and the record's are both there and equal AND the
 * version is the same; an entry without a date is "Version unknown" (the install is still offered). */
static void test_updated(void)
{
    const char *repo = "https://db.universal-team.net/3ds/anemone3ds";
    setup();
    strcpy(cfg.apps[0].repo, repo);
    cfg.apps[0].source.kind = FS_SRC_UDB;
    strcpy(cfg.apps[0].source.path, "anemone3ds");
    CHECK(fs_state_set_app_updated(&st, "sdmc:/3ds/Anemone3DS.3dsx", repo, "git", "2026-01-01T00:00:00Z", file_hash));
    fs_release_t same = udb_release("git", "2026-01-01T00:00:00Z");
    expect(FS_APP_UP_TO_DATE, "git", &same, true);
    fs_release_t newer = udb_release("git", "2026-02-01T00:00:00Z"); /* a rolling tag: same name, new build */
    expect(FS_APP_UPDATE, "git", &newer, true);
    fs_release_t tagged = udb_release("v2", "2026-01-01T00:00:00Z"); /* same date, other version: not "up to date" */
    expect(FS_APP_UPDATE, "git", &tagged, true);
    fs_release_t older = udb_release("git", "2025-12-01T00:00:00Z"); /* equal means up to date; anything else is offered */
    expect(FS_APP_UPDATE, "git", &older, true);
    expect(FS_APP_NOT_INSTALLED, "", &same, false);
    /* a record from before the date was kept: offered, the user decides */
    setup();
    strcpy(cfg.apps[0].repo, repo);
    cfg.apps[0].source.kind = FS_SRC_UDB;
    record("sdmc:/3ds/Anemone3DS.3dsx", repo, "git", file_hash);
    expect(FS_APP_UPDATE, "git", &same, true);
    /* the entry has no `updated` (null or missing): never "up to date", even with the same tag */
    fs_release_t nodate = udb_release("git", "");
    expect(FS_APP_UNKNOWN_VERSION, "git", &nodate, true);
    setup();
    strcpy(cfg.apps[0].repo, repo);
    cfg.apps[0].source.kind = FS_SRC_UDB;
    CHECK(fs_state_set_app_updated(&st, "sdmc:/3ds/Anemone3DS.3dsx", repo, "git", "", file_hash)); /* record without date too */
    expect(FS_APP_UNKNOWN_VERSION, "git", &nodate, true);
    CHECK(fs_state_set_app_updated(&st, "sdmc:/3ds/Anemone3DS.3dsx", repo, "git", "2026-01-01T00:00:00Z", file_hash));
    expect(FS_APP_UNKNOWN_VERSION, "git", &nodate, true); /* the record has a date, the entry none */
    fs_release_t tagq = udb_release("?", ""); /* a null version too */
    expect(FS_APP_UNKNOWN_VERSION, "git", &tagq, true);
    /* the file changed since: not what FirmSync wrote */
    setup();
    strcpy(cfg.apps[0].repo, repo);
    cfg.apps[0].source.kind = FS_SRC_UDB;
    CHECK(fs_state_set_app_updated(&st, "sdmc:/3ds/Anemone3DS.3dsx", repo, "git", "2026-01-01T00:00:00Z", other_hash));
    expect(FS_APP_UNKNOWN_VERSION, "", &same, true);
    /* another repo's record does not apply */
    setup();
    strcpy(cfg.apps[0].repo, repo);
    cfg.apps[0].source.kind = FS_SRC_UDB;
    CHECK(fs_state_set_app_updated(&st, "sdmc:/3ds/Anemone3DS.3dsx", "https://db.universal-team.net/3ds/other", "git",
                                   "2026-01-01T00:00:00Z", file_hash));
    expect(FS_APP_UNKNOWN_VERSION, "", &same, true);
    /* a source without dates keeps the tag logic */
    setup();
    fs_release_t gh = release("v3.0.1", false, NULL);
    record("sdmc:/3ds/Anemone3DS.3dsx", "astronautlevel2/Anemone3DS", "v3.0.1", file_hash);
    expect(FS_APP_UP_TO_DATE, "v3.0.1", &gh, true);
}

static void test_running_binary(void)
{
    CHECK(fs_app_is_running_binary("sdmc:/3ds/FirmSync.3dsx", "sdmc:/3ds/FirmSync.3dsx"));
    CHECK(fs_app_is_running_binary("sdmc:/3ds/firmsync.3dsx", "sdmc:/3ds/FirmSync.3dsx"));
    CHECK(!fs_app_is_running_binary("sdmc:/3ds/Anemone3DS.3dsx", "sdmc:/3ds/FirmSync.3dsx"));
    CHECK(!fs_app_is_running_binary("sdmc:/3ds/FirmSync.3dsx", "sdmc:/3ds/FirmSync.3ds"));
    CHECK(!fs_app_is_running_binary("sdmc:/3ds/FirmSync.3dsx", ""));
    CHECK(!fs_app_is_running_binary("sdmc:/3ds/FirmSync.3dsx", NULL));
    CHECK(!fs_app_is_running_binary("sdmc:/3ds/FirmSync.3dsx", "/3ds/FirmSync.3dsx"));
    CHECK(!fs_app_is_running_binary(NULL, "sdmc:/3ds/FirmSync.3dsx"));
}

int main(void)
{
    test_not_installed();
    test_digest();
    test_record();
    test_record_does_not_apply();
    test_messages();
    test_running_binary();
    test_updated();
    return CHECK_DONE();
}
