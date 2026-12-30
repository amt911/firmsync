#include <stdio.h>
#include <string.h>

#include "check.h"
#include "cia_builder.h"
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

/* ---- CIA status: AM's answer is passed in ---- */

static fs_release_t cia_release(const char *tag, const char *updated)
{
    fs_release_t r = release(tag, false, NULL);
    strcpy(r.asset_name, "Anemone3DS.cia");
    strcpy(r.updated, updated);
    return r;
}

static fs_am_title am(bool installed, uint16_t version)
{
    fs_am_title a = {true, installed, version};
    return a;
}

static const uint64_t ID = 0x000400000BAFE000ull;

static void cia_expect_head(fs_app_status want, const char *want_tag, const fs_cia_record_t *rec, const fs_release_t *latest,
                            const fs_cia_head *head, fs_am_title a)
{
    const char *tag = "unset";
    fs_app_status got = fs_cia_status_of(&cfg.apps[0], rec, latest, head, &a, &tag);
    if (got != want) {
        fprintf(stderr, "  cia status %d, wanted %d\n", (int)got, (int)want);
    }
    CHECK_EQ_INT(got, want);
    CHECK_EQ_STR(tag, want_tag);
}

static void cia_expect(fs_app_status want, const char *want_tag, const fs_cia_record_t *rec, const fs_release_t *latest,
                       fs_am_title a)
{
    cia_expect_head(want, want_tag, rec, latest, NULL, a);
}

static void test_cia_status(void)
{
    setup();
    fs_release_t latest = cia_release("v3.0.1", "");
    fs_release_t older = cia_release("v3.0.0", "");
    CHECK(fs_state_set_cia(&st, ID, 3073, "astronautlevel2/Anemone3DS", "v3.0.0", ""));
    const fs_cia_record_t *rec = fs_state_find_cia(&st, ID);
    /* the record and AM agree: the recorded tag is installed */
    cia_expect(FS_APP_UPDATE, "v3.0.0", rec, &latest, am(true, 3073));
    cia_expect(FS_APP_UP_TO_DATE, "v3.0.0", rec, &older, am(true, 3073));
    CHECK(fs_state_set_cia(&st, ID, 3073, "astronautlevel2/Anemone3DS", "v3.0.1", ""));
    rec = fs_state_find_cia(&st, ID);
    cia_expect(FS_APP_UP_TO_DATE, "v3.0.1", rec, &latest, am(true, 3073));
    /* a GitHub .cia has a digest, but the installed bytes are AM's: the same tag is up to date */
    fs_release_t withd = cia_release("v3.0.1", "");
    withd.has_digest = true;
    memset(withd.asset_sha256, 0x11, FS_SHA256_SIZE);
    cia_expect(FS_APP_UP_TO_DATE, "v3.0.1", rec, &withd, am(true, 3073));
    /* the title is gone: not installed, whatever the record says */
    cia_expect(FS_APP_NOT_INSTALLED, "", rec, &latest, am(false, 0));
    /* AM has another version than the record: changed outside FirmSync */
    cia_expect(FS_APP_UNKNOWN_VERSION, "", rec, &latest, am(true, 3074));
    cia_expect(FS_APP_UNKNOWN_VERSION, "", rec, &latest, am(true, 0));
    /* AM could not be asked */
    fs_am_title none = {false, false, 0};
    cia_expect(FS_APP_UNKNOWN_VERSION, "", rec, &latest, none);
    /* an unordered tag: offered */
    fs_release_t odd = cia_release("nightly", "");
    cia_expect(FS_APP_UPDATE, "v3.0.1", rec, &odd, am(true, 3073));

    /* no record: Universal-DB's unique_ids give the ID; AM then says installed or not */
    fs_release_t udb = cia_release("v3.0.1", "2026-01-01T00:00:00Z");
    udb.has_unique_id = true;
    udb.unique_id = 0xBAFE0;
    cia_expect(FS_APP_NOT_INSTALLED, "", NULL, &udb, am(false, 0));
    cia_expect(FS_APP_UNKNOWN_VERSION, "", NULL, &udb, am(true, 3073)); /* installed by someone else: version unknown */
    CHECK(fs_cia_status_title(NULL, &udb, NULL) == ID);
    /* no record and no unique id: nothing to ask AM, "Version unknown" */
    CHECK(fs_cia_status_title(NULL, &latest, NULL) == 0);
    cia_expect(FS_APP_UNKNOWN_VERSION, "", NULL, &latest, am(true, 3073));
    cia_expect(FS_APP_UNKNOWN_VERSION, "", NULL, &latest, am(false, 0));
    CHECK(fs_cia_status_title(rec, &latest, NULL) == ID); /* a record wins over unique_ids */
    udb.unique_id = 0x12345;
    CHECK(fs_cia_status_title(rec, &udb, NULL) == ID);

    /* Universal-DB: the date decides, as for a .3dsx, with the version too */
    strcpy(cfg.apps[0].repo, "https://db.universal-team.net/3ds/anemone3ds");
    cfg.apps[0].source.kind = FS_SRC_UDB;
    fs_state_init(&st);
    CHECK(fs_state_set_cia(&st, ID, 3073, "https://db.universal-team.net/3ds/anemone3ds", "git", "2026-01-01T00:00:00Z"));
    rec = fs_state_find_cia(&st, ID);
    fs_release_t same = cia_release("git", "2026-01-01T00:00:00Z");
    cia_expect(FS_APP_UP_TO_DATE, "git", rec, &same, am(true, 3073));
    fs_release_t newer = cia_release("git", "2026-02-01T00:00:00Z");
    cia_expect(FS_APP_UPDATE, "git", rec, &newer, am(true, 3073));
    fs_release_t tagged = cia_release("v2", "2026-01-01T00:00:00Z");
    cia_expect(FS_APP_UPDATE, "git", rec, &tagged, am(true, 3073));
    fs_release_t nodate = cia_release("git", "");
    cia_expect(FS_APP_UNKNOWN_VERSION, "git", rec, &nodate, am(true, 3073)); /* an entry without a date says nothing */
    CHECK(fs_state_set_cia(&st, ID, 3073, "https://db.universal-team.net/3ds/anemone3ds", "git", ""));
    rec = fs_state_find_cia(&st, ID);
    cia_expect(FS_APP_UPDATE, "git", rec, &same, am(true, 3073)); /* the record has no date: offered */
}

/* The head of the release's .cia (header, certificates, ticket, TMD) gives its title ID and version without the whole file
 * (user, 2026-12-10: apps installed with FBI or Universal-Updater showed "Version unknown", and L found nothing missing). */
static void test_cia_head_bytes(void)
{
    static uint8_t buf[0x8000];
    cia_spec s;
    memset(&s, 0, sizeof(s));
    s.tmd_title_id = s.ticket_title_id = 0x000400000BEEF500ull;
    s.version = 3105;
    size_t n = cia_build(&s, buf, sizeof(buf));
    CHECK(n > 0x2A40);
    fs_cia_head h;
    CHECK(fs_cia_head_from_bytes(buf, n, n, &h));
    CHECK(h.known);
    CHECK(h.title_id == 0x000400000BEEF500ull);
    CHECK_EQ_INT(h.title_version, 3105);
    /* only the bytes up to the end of the TMD are needed: the contents may be missing */
    s.content_size[0] = 0x4000;
    n = cia_build(&s, buf, sizeof(buf));
    CHECK(fs_cia_head_from_bytes(buf, n - 0x4000 + 0x10, n, &h));
    CHECK_EQ_INT(h.title_version, 3105);
    /* too few bytes, a wrong file length, a broken head: not known */
    h.known = true;
    CHECK(!fs_cia_head_from_bytes(buf, 0x100, n, &h));
    CHECK(!h.known);
    h.known = true;
    CHECK(!fs_cia_head_from_bytes(buf, n, n + 1, &h));
    CHECK(!h.known);
    s.ticket_title_id = 0x000400000BEEF600ull; /* ticket and TMD disagree */
    n = cia_build(&s, buf, sizeof(buf));
    h.known = true;
    CHECK(!fs_cia_head_from_bytes(buf, n, n, &h));
    CHECK(!h.known);
    CHECK(!fs_cia_head_from_bytes(NULL, 10, 10, &h));
}

/* The length the head is checked against: the source's size, else curl's Content-Length, else the whole file read; 0 unknown. */
static void test_cia_head_file_len(void)
{
    CHECK(fs_cia_head_file_len(true, 8287168, 0, false, 65536) == 8287168);
    CHECK(fs_cia_head_file_len(true, 8287168, 9999999, true, 65536) == 8287168); /* the source's size wins */
    CHECK(fs_cia_head_file_len(false, 0, 8287168, false, 65536) == 8287168);     /* GitLab: Content-Length */
    CHECK(fs_cia_head_file_len(false, 0, 30000, true, 30000) == 30000);
    CHECK(fs_cia_head_file_len(false, 0, 0, true, 30000) == 30000);             /* all of it came, no length said */
    CHECK(fs_cia_head_file_len(false, 0, 0, false, 65536) == 0);                /* stopped early, nothing said: unknown */
    CHECK(fs_cia_head_file_len(false, 0, 0, true, 0) == 0);
}

static fs_cia_head head(uint64_t id, uint16_t version)
{
    fs_cia_head h = {true, id, version};
    return h;
}

static void test_cia_status_head(void)
{
    setup();
    fs_release_t latest = cia_release("v3.0.1", "");
    fs_cia_head h = head(ID, 3073);
    /* no record, not from Universal-DB: the head gives the ID to ask AM about */
    CHECK(fs_cia_status_title(NULL, &latest, &h) == ID);
    cia_expect_head(FS_APP_NOT_INSTALLED, "", NULL, &latest, &h, am(false, 0));
    cia_expect_head(FS_APP_UP_TO_DATE, "v3.0.1", NULL, &latest, &h, am(true, 3073)); /* installed with FBI, same version */
    cia_expect_head(FS_APP_UPDATE, "", NULL, &latest, &h, am(true, 3072));
    cia_expect_head(FS_APP_UP_TO_DATE, "", NULL, &latest, &h, am(true, 3074)); /* newer than the release */
    fs_am_title none = {false, false, 0};
    cia_expect_head(FS_APP_UNKNOWN_VERSION, "", NULL, &latest, &h, none);
    fs_cia_head unknown = {false, ID, 3073};
    CHECK(fs_cia_status_title(NULL, &latest, &unknown) == 0);
    cia_expect_head(FS_APP_UNKNOWN_VERSION, "", NULL, &latest, &unknown, am(true, 3073));

    /* a record that AM agrees with still decides by tag */
    CHECK(fs_state_set_cia(&st, ID, 3073, "astronautlevel2/Anemone3DS", "v3.0.0", ""));
    const fs_cia_record_t *rec = fs_state_find_cia(&st, ID);
    fs_cia_head h74 = head(ID, 3074);
    CHECK(fs_cia_status_title(rec, &latest, &h74) == ID);
    cia_expect_head(FS_APP_UPDATE, "v3.0.0", rec, &latest, &h74, am(true, 3073));
    /* the title changed outside FirmSync: the head says what the release has */
    cia_expect_head(FS_APP_UP_TO_DATE, "v3.0.1", rec, &latest, &h74, am(true, 3074));
    cia_expect_head(FS_APP_UPDATE, "", rec, &latest, &h74, am(true, 3072));
    /* a head for another title says nothing about this one */
    fs_cia_head other = head(0x000400000BEEF500ull, 3074);
    cia_expect_head(FS_APP_UNKNOWN_VERSION, "", rec, &latest, &other, am(true, 3074));

    /* Universal-DB gives the ID; the head gives the version */
    fs_release_t udb = cia_release("v3.0.1", "2026-01-01T00:00:00Z");
    udb.has_unique_id = true;
    udb.unique_id = 0xBAFE0;
    cia_expect_head(FS_APP_UP_TO_DATE, "v3.0.1", NULL, &udb, &h, am(true, 3073));
    cia_expect_head(FS_APP_UPDATE, "", NULL, &udb, &h, am(true, 3000));
}

/* When the head is worth fetching: no record, or AM has another version than the record. */
static void test_cia_head_wanted(void)
{
    setup();
    fs_am_title none = {false, false, 0};
    CHECK(fs_cia_head_wanted(NULL, NULL));
    CHECK(fs_cia_head_wanted(NULL, &none));
    CHECK(fs_state_set_cia(&st, ID, 3073, "astronautlevel2/Anemone3DS", "v3.0.0", ""));
    const fs_cia_record_t *rec = fs_state_find_cia(&st, ID);
    fs_am_title a = am(true, 3073);
    CHECK(!fs_cia_head_wanted(rec, &a));
    a = am(false, 0);
    CHECK(!fs_cia_head_wanted(rec, &a));
    a = am(true, 3074);
    CHECK(fs_cia_head_wanted(rec, &a));
    CHECK(!fs_cia_head_wanted(rec, &none));
    CHECK(!fs_cia_head_wanted(rec, NULL));
}

static fs_part_status part(bool present, fs_app_status s)
{
    fs_part_status p = {present, s};
    return p;
}

static void test_combine(void)
{
    /* one format only: that one's status */
    for (int s = 0; s <= FS_APP_UNKNOWN_VERSION; s++) {
        CHECK_EQ_INT(fs_app_combine_status(part(true, (fs_app_status)s), part(false, FS_APP_UPDATE)), s);
        CHECK_EQ_INT(fs_app_combine_status(part(false, FS_APP_UPDATE), part(true, (fs_app_status)s)), s);
    }
    /* both: UPDATE > UNKNOWN > UP_TO_DATE > NOT_INSTALLED */
    CHECK_EQ_INT(fs_app_combine_status(part(true, FS_APP_UPDATE), part(true, FS_APP_UP_TO_DATE)), FS_APP_UPDATE);
    CHECK_EQ_INT(fs_app_combine_status(part(true, FS_APP_UP_TO_DATE), part(true, FS_APP_UPDATE)), FS_APP_UPDATE);
    CHECK_EQ_INT(fs_app_combine_status(part(true, FS_APP_UPDATE), part(true, FS_APP_UNKNOWN_VERSION)), FS_APP_UPDATE);
    CHECK_EQ_INT(fs_app_combine_status(part(true, FS_APP_UNKNOWN_VERSION), part(true, FS_APP_UP_TO_DATE)), FS_APP_UNKNOWN_VERSION);
    CHECK_EQ_INT(fs_app_combine_status(part(true, FS_APP_UP_TO_DATE), part(true, FS_APP_UNKNOWN_VERSION)), FS_APP_UNKNOWN_VERSION);
    CHECK_EQ_INT(fs_app_combine_status(part(true, FS_APP_UP_TO_DATE), part(true, FS_APP_UP_TO_DATE)), FS_APP_UP_TO_DATE);
    CHECK_EQ_INT(fs_app_combine_status(part(true, FS_APP_NOT_INSTALLED), part(true, FS_APP_NOT_INSTALLED)), FS_APP_NOT_INSTALLED);
    /* a format the user never installed does not make an installed one "not installed" */
    CHECK_EQ_INT(fs_app_combine_status(part(true, FS_APP_UP_TO_DATE), part(true, FS_APP_NOT_INSTALLED)), FS_APP_UP_TO_DATE);
    CHECK_EQ_INT(fs_app_combine_status(part(true, FS_APP_NOT_INSTALLED), part(true, FS_APP_UP_TO_DATE)), FS_APP_UP_TO_DATE);
    CHECK_EQ_INT(fs_app_combine_status(part(true, FS_APP_UPDATE), part(true, FS_APP_NOT_INSTALLED)), FS_APP_UPDATE);
    CHECK_EQ_INT(fs_app_combine_status(part(true, FS_APP_NOT_INSTALLED), part(true, FS_APP_UNKNOWN_VERSION)), FS_APP_UNKNOWN_VERSION);
    /* no part at all */
    CHECK_EQ_INT(fs_app_combine_status(part(false, FS_APP_UPDATE), part(false, FS_APP_UPDATE)), FS_APP_NOT_INSTALLED);

    /* which part an install writes */
    CHECK(fs_app_part_offered(part(true, FS_APP_UPDATE), part(true, FS_APP_UP_TO_DATE)));
    CHECK(fs_app_part_offered(part(true, FS_APP_UNKNOWN_VERSION), part(true, FS_APP_UP_TO_DATE)));
    CHECK(!fs_app_part_offered(part(true, FS_APP_UP_TO_DATE), part(true, FS_APP_UPDATE)));
    CHECK(!fs_app_part_offered(part(true, FS_APP_UP_TO_DATE), part(false, FS_APP_UPDATE)));
    CHECK(!fs_app_part_offered(part(false, FS_APP_UPDATE), part(true, FS_APP_UPDATE))); /* the release has no such file */
    /* a fresh install: both missing, both written */
    CHECK(fs_app_part_offered(part(true, FS_APP_NOT_INSTALLED), part(true, FS_APP_NOT_INSTALLED)));
    CHECK(fs_app_part_offered(part(true, FS_APP_NOT_INSTALLED), part(false, FS_APP_NOT_INSTALLED)));
    /* one installed and current, the other never installed: not added behind the user's back */
    CHECK(!fs_app_part_offered(part(true, FS_APP_NOT_INSTALLED), part(true, FS_APP_UP_TO_DATE)));
    /* an update of one installed part does not add the part that was never installed */
    CHECK(!fs_app_part_offered(part(true, FS_APP_NOT_INSTALLED), part(true, FS_APP_UPDATE)));
    CHECK(fs_app_part_offered(part(true, FS_APP_UPDATE), part(true, FS_APP_NOT_INSTALLED)));
}

/* The kept-settings sync asks this. cloudpoint, installed with FBI before FirmSync, has no CIA record: its settings were never
 * saved although the Apps page said "Up to date" (user, 2026-12-29). */
static void test_installed_title(void)
{
    const char *repo = "astronautlevel2/Anemone3DS";
    setup();
    cfg.apps[0].format = FS_APP_FMT_CIA;
    strcpy(cfg.apps[0].cia_asset, "Anemone3DS*.cia");
    /* never checked, never installed by FirmSync: not known */
    CHECK(fs_apps_installed_title(&cfg, &st, 0, 0) == 0);
    /* installed by another tool: the cached head of the release's .cia names the title */
    CHECK(fs_state_set_cia_head(&st, repo, "Anemone3DS.cia", "v3.0.1", "", ID, 3073));
    CHECK(fs_apps_installed_title(&cfg, &st, 0, 0) == ID);
    /* the head of another file of the release is another section's app */
    strcpy(cfg.apps[0].cia_asset, "Other.cia");
    CHECK(fs_apps_installed_title(&cfg, &st, 0, 0) == 0);
    strcpy(cfg.apps[0].cia_asset, "Anemone3DS*.cia");
    /* the head of another repository says nothing */
    strcpy(cfg.apps[0].repo, "someone/else");
    CHECK(fs_apps_installed_title(&cfg, &st, 0, 0) == 0);
    strcpy(cfg.apps[0].repo, repo);
    /* two sections on one repo: the second one's head replaced the first one's in state.json, the check still knows both */
    CHECK(fs_state_set_cia_head(&st, repo, "Classic.cia", "v3.0.1", "", ID + 0x200, 3073));
    CHECK(fs_apps_installed_title(&cfg, &st, 0, 0) == 0);
    CHECK(fs_apps_installed_title(&cfg, &st, 0, ID) == ID);
    /* FirmSync's own record wins */
    CHECK(fs_state_set_cia(&st, ID + 0x100, 3073, repo, "v3.0.1", ""));
    CHECK(fs_apps_installed_title(&cfg, &st, 0, ID) == ID + 0x100);
    /* no such section */
    CHECK(fs_apps_installed_title(&cfg, &st, 1, ID) == 0);
    /* a zip app: the record of the CIA FirmSync took out of the zip, found by zip_asset (a zip may hold nothing but that CIA) */
    setup();
    cfg.apps[0].format = FS_APP_FMT_ZIP;
    strcpy(cfg.apps[0].zip_asset, "cia.*.zip");
    CHECK(fs_apps_installed_title(&cfg, &st, 0, 0) == 0);
    CHECK(fs_state_set_cia_for(&st, ID, 3073, repo, "v3.0.1", "", "cia.*.zip"));
    CHECK(fs_state_set_cia_asset(&st, ID, "cia.3.0.1.zip"));
    CHECK(fs_apps_installed_title(&cfg, &st, 0, 0) == ID);
    /* the zip of another section */
    strcpy(cfg.apps[0].zip_asset, "other.*.zip");
    CHECK(fs_apps_installed_title(&cfg, &st, 0, 0) == 0);
    /* installed by another tool: what the check asked about, else the cached head of the CIA inside that zip */
    setup();
    cfg.apps[0].format = FS_APP_FMT_ZIP;
    strcpy(cfg.apps[0].zip_asset, "cia.*.zip");
    CHECK(fs_apps_installed_title(&cfg, &st, 0, ID) == ID);
    CHECK(fs_state_set_cia_head(&st, repo, "cia.3.0.1.zip", "v3.0.1", "", ID, 3073));
    CHECK(fs_apps_installed_title(&cfg, &st, 0, 0) == ID);
    strcpy(cfg.apps[0].zip_asset, "other.*.zip");
    CHECK(fs_apps_installed_title(&cfg, &st, 0, 0) == 0);
    /* a .cia head is never about a zip, whatever the pattern */
    setup();
    cfg.apps[0].format = FS_APP_FMT_ZIP;
    strcpy(cfg.apps[0].zip_asset, "*");
    strcpy(cfg.apps[0].cia_asset, "*.cia");
    CHECK(fs_state_set_cia_head(&st, repo, "Anemone3DS.cia", "v3.0.1", "", ID, 3073));
    CHECK(fs_apps_installed_title(&cfg, &st, 0, 0) == 0);
}

static void test_with_status(void)
{
    const fs_app_status st[6] = {FS_APP_NOT_INSTALLED, FS_APP_UP_TO_DATE, FS_APP_NOT_INSTALLED, FS_APP_UPDATE, FS_APP_NOT_INSTALLED,
                                 FS_APP_NOT_INSTALLED};
    const bool ok[6] = {true, true, true, true, false /* failed check */, true};
    size_t out[6];
    /* file order, only Not installed ones that were checked */
    CHECK_EQ_INT(fs_apps_with_status(st, ok, 6, FS_APP_NOT_INSTALLED, out, 6), 3);
    CHECK_EQ_INT(out[0], 0);
    CHECK_EQ_INT(out[1], 2);
    CHECK_EQ_INT(out[2], 5);
    /* the count goes on past the room given */
    size_t two[2];
    CHECK_EQ_INT(fs_apps_with_status(st, ok, 6, FS_APP_NOT_INSTALLED, two, 2), 3);
    CHECK_EQ_INT(two[1], 2);
    CHECK_EQ_INT(fs_apps_with_status(st, ok, 6, FS_APP_NOT_INSTALLED, NULL, 0), 3);
    /* nothing, or nothing eligible */
    const bool none[6] = {false, false, false, false, false, false};
    CHECK_EQ_INT(fs_apps_with_status(st, none, 6, FS_APP_NOT_INSTALLED, out, 6), 0);
    CHECK_EQ_INT(fs_apps_with_status(st, ok, 0, FS_APP_NOT_INSTALLED, out, 6), 0);
}

/* "Update all": only what has an update; an unknown version is left to the user, one by one. */
static void test_with_update(void)
{
    const fs_app_status st[5] = {FS_APP_NOT_INSTALLED, FS_APP_UPDATE, FS_APP_UNKNOWN_VERSION, FS_APP_UPDATE, FS_APP_UP_TO_DATE};
    const bool all[5] = {true, true, true, true, true}, but3[5] = {true, true, true, false, true};
    size_t out[5];
    CHECK_EQ_INT(fs_apps_with_status(st, all, 5, FS_APP_UPDATE, out, 5), 2);
    CHECK_EQ_INT(out[0], 1);
    CHECK_EQ_INT(out[1], 3);
    CHECK_EQ_INT(fs_apps_with_status(st, but3, 5, FS_APP_UPDATE, out, 5), 1);
    CHECK_EQ_INT(out[0], 1);
}

/* An app of two formats is "Update available" when one part has an update, even if the other part's version is unknown (a file
 * the user changed, say): "Update all" would replace that part without a word, so it leaves the app to X. */
static void test_update_all_ok(void)
{
    const fs_part_status up = {true, FS_APP_UPDATE}, same = {true, FS_APP_UP_TO_DATE}, unk = {true, FS_APP_UNKNOWN_VERSION},
                         absent = {false, FS_APP_UNKNOWN_VERSION};
    CHECK(fs_app_update_all_ok(up, same));
    CHECK(fs_app_update_all_ok(up, absent)); /* a part the release lacks is not written */
    CHECK(fs_app_update_all_ok(absent, up));
    CHECK(!fs_app_update_all_ok(unk, up));
    CHECK(!fs_app_update_all_ok(up, unk));
}

int main(void)
{
    test_not_installed();
    test_digest();
    test_record();
    test_record_does_not_apply();
    test_messages();
    test_running_binary();
    test_cia_status();
    test_cia_head_bytes();
    test_cia_head_file_len();
    test_cia_status_head();
    test_cia_head_wanted();
    test_combine();
    test_updated();
    test_installed_title();
    test_with_status();
    test_with_update();
    test_update_all_ok();
    return CHECK_DONE();
}
