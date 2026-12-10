#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "check.h"
#include "core/config.h"
#include "core/luma_install.h"
#include "firm_builder.h"

#define FIRM_CAP 0x80000
static uint8_t firm_new[FIRM_CAP], firm_other[FIRM_CAP];
static size_t len_new, len_other;
static uint8_t tdsx[300], pem_ok[200];
static const char CERT[] = "-----BEGIN CERTIFICATE-----\nMIIBszCCAVmgAwIBAgIUQ==\n-----END CERTIFICATE-----\n";
#define CERT_LEN (sizeof(CERT) - 1)

static void put16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void put32(uint8_t *p, uint32_t v) { for (int i = 0; i < 4; i++) p[i] = (uint8_t)(v >> (8 * i)); }

/* A synthetic Luma boot.firm that carries "Luma3DS vX" (section 0 starts with the text), changed by `variant`. */
static size_t make_firm(uint8_t *buf, const char *version, uint8_t variant)
{
    size_t n = fb_luma_v13_5(buf, FIRM_CAP);
    uint32_t off = fb_get32(buf, FB_SEC_OFFSET(0));
    char text[40];
    snprintf(text, sizeof(text), "Luma3DS v%s ", version);
    memcpy(buf + off, text, strlen(text));
    buf[off + 100] = variant;
    fb_rehash(buf, 0);
    return n;
}

static void make_support(void)
{
    memset(tdsx, 0, sizeof(tdsx));
    memcpy(tdsx, "3DSX", 4);
    put16(tdsx + 4, 0x2C);
    put16(tdsx + 6, 8);
    put32(tdsx + 0x10, 100);
    put32(tdsx + 0x14, 40);
    put32(tdsx + 0x18, 60);
    put32(tdsx + 0x1C, 20);
    memcpy(pem_ok, CERT, CERT_LEN);
}

/* SHA-256 of the three synthetic files, computed with `sha256sum` on dumps of the buffers (not with the code under test). */
#define SHA_FIRM_NEW "764da953e0bcc9f1d8d9b28e00507ba54dbc012ab08cb5bd3c595720538755b6"
#define SHA_3DSX "db6ab8088cb57c7c4612e2e3b43bfdaaf3867774647800a714f32043ecf0ac3c"
#define SHA_PEM "499ec7daba0d6790d560f4b02e1c812e2e89362343cc51f0c66d9c0a89c434fa"

static void hex32(const char *hex, uint8_t out[32])
{
    for (int i = 0; i < 32; i++) {
        unsigned v;
        sscanf(hex + 2 * i, "%2x", &v);
        out[i] = (uint8_t)v;
    }
}

static fs_ready_marker marker;

static fs_luma_file_in file_in(const uint8_t *data, size_t len, const char *dest)
{
    fs_luma_file_in f;
    memset(&f, 0, sizeof(f));
    f.wanted = true;
    f.data = data;
    f.len = len;
    snprintf(f.dest, sizeof(f.dest), "%s", dest);
    return f;
}

static void sha_of(const uint8_t *d, size_t n, uint8_t out[32]) { fs_sha256(d, n, out); }

static void mk_marker(const char *tag, const uint8_t *firm, size_t flen)
{
    uint8_t h[32];
    fs_marker_init(&marker, "luma", tag);
    sha_of(firm, flen, h);
    fs_marker_add(&marker, "boot.firm", h);
    sha_of(tdsx, 248, h);
    fs_marker_add(&marker, "boot.3dsx", h);
    sha_of(pem_ok, CERT_LEN, h);
    fs_marker_add(&marker, "config/ssl/cacert.pem", h);
}

/* A baseline input: all three wanted, nothing on the SD, running 13.4, release v13.5. */
static fs_luma_input base(void)
{
    fs_luma_input in;
    memset(&in, 0, sizeof(in));
    mk_marker("v13.5", firm_new, len_new);
    in.marker = &marker;
    in.tag = "v13.5";
    in.files[FS_LUMA_FILE_3DSX] = file_in(tdsx, 248, "sdmc:/boot.3dsx");
    in.files[FS_LUMA_FILE_CACERT] = file_in(pem_ok, CERT_LEN, "sdmc:/config/ssl/cacert.pem");
    in.files[FS_LUMA_FILE_FIRM] = file_in(firm_new, len_new, "sdmc:/boot.firm");
    in.have_running = true;
    in.running = (fs_version_t){13, 4, 0, 2};
    return in;
}

static void sd_has(fs_luma_input *in, fs_luma_file f, const uint8_t *data, size_t n)
{
    in->files[f].sd_exists = true;
    sha_of(data, n, in->files[f].sd_sha256);
}

static void sd_luma(fs_luma_input *in, const char *ver, const uint8_t *data, size_t n)
{
    sd_has(in, FS_LUMA_FILE_FIRM, data, n);
    in->sd_firm_is_luma = true;
    fs_version_parse(ver, &in->sd_firm_version);
}

static void test_fresh_install(void)
{
    fs_luma_input in = base();
    fs_luma_plan p;
    fs_luma_plan_build(&in, &p);
    CHECK_EQ_INT(p.verdict, FS_LUMA_OK);
    CHECK_EQ_INT(p.n, 3);
    /* support files first, boot.firm last */
    CHECK_EQ_INT(p.steps[0].file, FS_LUMA_FILE_3DSX);
    CHECK_EQ_INT(p.steps[1].file, FS_LUMA_FILE_CACERT);
    CHECK_EQ_INT(p.steps[2].file, FS_LUMA_FILE_FIRM);
    CHECK_EQ_STR(p.steps[2].dest, "sdmc:/boot.firm");
    CHECK_EQ_INT(p.steps[2].kind, FS_KIND_FIRM);
    CHECK_EQ_INT(p.steps[0].kind, FS_KIND_3DSX);
    CHECK_EQ_INT(p.steps[1].kind, FS_KIND_PEM);
    CHECK_EQ_INT(fs_luma_plan_writes(&p), 3);
    CHECK(p.sd_firm_missing);
    CHECK_EQ_INT(p.ask, FS_LUMA_ASK_NONE); /* 13.5 over the running 13.4 */
    CHECK(p.have_new && p.new_version.major == 13 && p.new_version.minor == 5);
    CHECK(p.have_base && p.base_version.minor == 4);
    uint8_t h[32];
    sha_of(firm_new, len_new, h);
    CHECK_EQ_MEM(p.steps[2].new_sha256, h, 32);
    CHECK(!p.not_luma_forced);
}

static void test_wanted_flags(void)
{
    fs_luma_input in = base();
    in.files[FS_LUMA_FILE_3DSX].wanted = false;
    in.files[FS_LUMA_FILE_CACERT].wanted = false;
    fs_luma_plan p;
    fs_luma_plan_build(&in, &p);
    CHECK_EQ_INT(p.verdict, FS_LUMA_OK);
    CHECK_EQ_INT(p.n, 1);
    CHECK_EQ_INT(p.steps[0].file, FS_LUMA_FILE_FIRM);
    /* a file that is not wanted is not even looked at (no data needed, even a bad one) */
    in.files[FS_LUMA_FILE_3DSX].data = NULL;
    in.files[FS_LUMA_FILE_CACERT].data = (const uint8_t *)"junk";
    in.files[FS_LUMA_FILE_CACERT].len = 4;
    fs_luma_plan_build(&in, &p);
    CHECK_EQ_INT(p.verdict, FS_LUMA_OK);
    /* boot.firm is wanted whatever the flag says */
    in.files[FS_LUMA_FILE_FIRM].wanted = false;
    fs_luma_plan_build(&in, &p);
    CHECK_EQ_INT(p.n, 1);
}

static void test_skip_identical_and_nothing(void)
{
    fs_luma_input in = base();
    fs_luma_plan p;
    /* the files the plan computes hash to the hand-written constants */
    fs_luma_plan_build(&in, &p);
    uint8_t k[32];
    hex32(SHA_3DSX, k);
    CHECK_EQ_MEM(p.steps[0].new_sha256, k, 32);
    hex32(SHA_PEM, k);
    CHECK_EQ_MEM(p.steps[1].new_sha256, k, 32);
    hex32(SHA_FIRM_NEW, k);
    CHECK_EQ_MEM(p.steps[2].new_sha256, k, 32);
    /* an identical boot.3dsx on the SD (constant, not recomputed) is skipped; the others are written */
    hex32(SHA_3DSX, in.files[FS_LUMA_FILE_3DSX].sd_sha256);
    in.files[FS_LUMA_FILE_3DSX].sd_exists = true;
    sd_luma(&in, "13.4", firm_other, len_other);
    fs_luma_plan_build(&in, &p);
    CHECK_EQ_INT(p.verdict, FS_LUMA_OK);
    CHECK(!p.steps[0].write); /* identical boot.3dsx is skipped */
    CHECK(p.steps[0].old_exists);
    CHECK(p.steps[1].write);
    CHECK(p.steps[2].write);
    CHECK(p.steps[2].old_exists);
    CHECK_EQ_INT(fs_luma_plan_writes(&p), 2);
    CHECK(!p.sd_firm_missing);
    /* a different cacert on the SD is replaced */
    sd_has(&in, FS_LUMA_FILE_CACERT, firm_other, 64);
    fs_luma_plan_build(&in, &p);
    CHECK(p.steps[1].write && p.steps[1].old_exists);

    /* all three identical to the release: nothing to offer */
    in = base();
    hex32(SHA_FIRM_NEW, in.files[FS_LUMA_FILE_FIRM].sd_sha256);
    hex32(SHA_3DSX, in.files[FS_LUMA_FILE_3DSX].sd_sha256);
    hex32(SHA_PEM, in.files[FS_LUMA_FILE_CACERT].sd_sha256);
    for (int f = 0; f < FS_LUMA_NFILES; f++) {
        in.files[f].sd_exists = true;
    }
    in.sd_firm_is_luma = true;
    fs_version_parse("13.5", &in.sd_firm_version);
    fs_luma_plan_build(&in, &p);
    CHECK_EQ_INT(p.verdict, FS_LUMA_NOTHING);
    CHECK_EQ_INT(fs_luma_plan_writes(&p), 0);
    /* the SD boot.firm is the release's but boot.3dsx and cacert.pem are stale: the support files alone are offered, with a
     * normal confirmation (no question about versions, no "missing boot.firm") */
    in.files[FS_LUMA_FILE_3DSX].sd_sha256[0] ^= 1;
    in.files[FS_LUMA_FILE_CACERT].sd_sha256[0] ^= 1;
    fs_luma_plan_build(&in, &p);
    CHECK_EQ_INT(p.verdict, FS_LUMA_OK);
    CHECK_EQ_INT(fs_luma_plan_writes(&p), 2);
    CHECK(p.steps[0].write && p.steps[1].write && !p.steps[2].write);
    CHECK_EQ_INT(p.ask, FS_LUMA_ASK_NONE);
    CHECK(!p.sd_firm_missing && !p.not_luma_forced);
    /* only one of them stale */
    in.files[FS_LUMA_FILE_CACERT].sd_sha256[0] ^= 1;
    fs_luma_plan_build(&in, &p);
    CHECK_EQ_INT(fs_luma_plan_writes(&p), 1);
    CHECK(p.steps[0].write);
    /* the support files disabled and boot.firm identical: nothing */
    in.files[FS_LUMA_FILE_3DSX].wanted = false;
    in.files[FS_LUMA_FILE_CACERT].wanted = false;
    fs_luma_plan_build(&in, &p);
    CHECK_EQ_INT(p.verdict, FS_LUMA_NOTHING);
    /* identical firm, stale support file, even with an SD firm that "is not Luma" (cannot happen: it is the release's) */
}

static void test_marker_rules(void)
{
    fs_luma_input in = base();
    fs_luma_plan p;
    in.marker = NULL;
    fs_luma_plan_build(&in, &p);
    CHECK_EQ_INT(p.verdict, FS_LUMA_ERR_NO_MARKER);
    CHECK_EQ_INT(p.n, 0);
    in = base();
    in.tag = "v13.6"; /* the download in tmp/ is for another release */
    fs_luma_plan_build(&in, &p);
    CHECK_EQ_INT(p.verdict, FS_LUMA_ERR_MARKER_TAG);
    in = base();
    in.tag = NULL;
    fs_luma_plan_build(&in, &p);
    CHECK_EQ_INT(p.verdict, FS_LUMA_ERR_MARKER_TAG);
    in = base();
    strcpy(marker.component, "gm9");
    fs_luma_plan_build(&in, &p);
    CHECK_EQ_INT(p.verdict, FS_LUMA_ERR_MARKER_TAG);
    /* a wanted file the marker does not list */
    in = base();
    marker.nfiles--; /* drops cacert (the last one added) */
    fs_luma_plan_build(&in, &p);
    CHECK_EQ_INT(p.verdict, FS_LUMA_ERR_MISSING);
    CHECK_EQ_INT(p.bad_file, FS_LUMA_FILE_CACERT);
    /* the file is not in tmp/ any more */
    in = base();
    in.files[FS_LUMA_FILE_FIRM].data = NULL;
    fs_luma_plan_build(&in, &p);
    CHECK_EQ_INT(p.verdict, FS_LUMA_ERR_MISSING);
    CHECK_EQ_INT(p.bad_file, FS_LUMA_FILE_FIRM);
    /* a file changed after it was validated: one bit anywhere */
    static uint8_t changed[FIRM_CAP];
    memcpy(changed, firm_new, len_new);
    changed[len_new - 1] ^= 1;
    in = base();
    in.files[FS_LUMA_FILE_FIRM].data = changed;
    fs_luma_plan_build(&in, &p);
    CHECK_EQ_INT(p.verdict, FS_LUMA_ERR_TAMPERED);
    CHECK_EQ_INT(p.bad_file, FS_LUMA_FILE_FIRM);
    CHECK_EQ_INT(p.n, 0);
    in = base();
    uint8_t t2[300];
    memcpy(t2, tdsx, sizeof(t2));
    t2[100] ^= 1;
    in.files[FS_LUMA_FILE_3DSX].data = t2;
    fs_luma_plan_build(&in, &p);
    CHECK_EQ_INT(p.verdict, FS_LUMA_ERR_TAMPERED);
    CHECK_EQ_INT(p.bad_file, FS_LUMA_FILE_3DSX);
    in = base();
    in.files[FS_LUMA_FILE_CACERT].len -= 1;
    fs_luma_plan_build(&in, &p);
    CHECK_EQ_INT(p.verdict, FS_LUMA_ERR_TAMPERED); /* a shorter file hashes differently */
}

/* Each content check on its own: the marker is made to agree with the bad file so only the check can refuse it. */
static void test_content_checks(void)
{
    fs_luma_plan p;
    /* FIRM: bad magic, bad section hash, boot9strap */
    static uint8_t bad[FIRM_CAP];
    memcpy(bad, firm_new, len_new);
    bad[0] = 'X';
    fs_luma_input in = base();
    mk_marker("v13.5", bad, len_new);
    in.files[FS_LUMA_FILE_FIRM].data = bad;
    fs_luma_plan_build(&in, &p);
    CHECK_EQ_INT(p.verdict, FS_LUMA_ERR_INVALID);
    CHECK_EQ_INT(p.bad_file, FS_LUMA_FILE_FIRM);
    CHECK_EQ_INT(p.firm_result, FS_FIRM_ERR_MAGIC);
    memcpy(bad, firm_new, len_new);
    bad[fb_get32(bad, FB_SEC_OFFSET(1)) + 3] ^= 0xFF; /* section data no longer matches its hash */
    in = base();
    mk_marker("v13.5", bad, len_new);
    in.files[FS_LUMA_FILE_FIRM].data = bad;
    fs_luma_plan_build(&in, &p);
    CHECK_EQ_INT(p.verdict, FS_LUMA_ERR_INVALID);
    CHECK_EQ_INT(p.firm_result, FS_FIRM_ERR_SECTION_HASH);
    memcpy(bad, firm_new, len_new);
    memcpy(bad + 0x3D, "B9S", 3);
    in = base();
    mk_marker("v13.5", bad, len_new);
    in.files[FS_LUMA_FILE_FIRM].data = bad;
    fs_luma_plan_build(&in, &p);
    CHECK_EQ_INT(p.verdict, FS_LUMA_ERR_INVALID);
    CHECK_EQ_INT(p.firm_result, FS_FIRM_ERR_BOOT9STRAP);
    /* 3DSX: bad magic */
    uint8_t t3[300];
    memcpy(t3, tdsx, sizeof(t3));
    t3[0] = 'Y';
    in = base();
    in.files[FS_LUMA_FILE_3DSX].data = t3;
    mk_marker("v13.5", firm_new, len_new);
    {
        uint8_t h[32];
        sha_of(t3, 248, h);
        memcpy(marker.files[1].sha256, h, 32); /* boot.3dsx is the second one added */
    }
    fs_luma_plan_build(&in, &p);
    CHECK_EQ_INT(p.verdict, FS_LUMA_ERR_INVALID);
    CHECK_EQ_INT(p.bad_file, FS_LUMA_FILE_3DSX);
    /* PEM without a certificate */
    in = base();
    const uint8_t junk[] = "no certificates here\n";
    in.files[FS_LUMA_FILE_CACERT].data = junk;
    in.files[FS_LUMA_FILE_CACERT].len = sizeof(junk) - 1;
    {
        uint8_t h[32];
        sha_of(junk, sizeof(junk) - 1, h);
        memcpy(marker.files[2].sha256, h, 32);
    }
    fs_luma_plan_build(&in, &p);
    CHECK_EQ_INT(p.verdict, FS_LUMA_ERR_INVALID);
    CHECK_EQ_INT(p.bad_file, FS_LUMA_FILE_CACERT);
    /* a valid FIRM that does not say it is Luma */
    static uint8_t notluma[FIRM_CAP];
    memcpy(notluma, firm_new, len_new);
    uint32_t off = fb_get32(notluma, FB_SEC_OFFSET(0));
    memcpy(notluma + off, "Luma3DX", 7);
    fb_rehash(notluma, 0);
    in = base();
    mk_marker("v13.5", notluma, len_new);
    in.files[FS_LUMA_FILE_FIRM].data = notluma;
    fs_luma_plan_build(&in, &p);
    CHECK_EQ_INT(p.verdict, FS_LUMA_ERR_NEW_NOT_LUMA);
}

static void test_destinations(void)
{
    fs_luma_plan p;
    fs_luma_input in = base();
    strcpy(in.files[FS_LUMA_FILE_FIRM].dest, "/boot.firm"); /* CTRNAND-looking path: never planned */
    fs_luma_plan_build(&in, &p);
    CHECK_EQ_INT(p.verdict, FS_LUMA_ERR_BAD_DEST);
    CHECK_EQ_INT(p.bad_file, FS_LUMA_FILE_FIRM);
    in = base();
    strcpy(in.files[FS_LUMA_FILE_3DSX].dest, "sdmc:/a/../boot.3dsx");
    fs_luma_plan_build(&in, &p);
    CHECK_EQ_INT(p.verdict, FS_LUMA_ERR_BAD_DEST);
    CHECK_EQ_INT(p.bad_file, FS_LUMA_FILE_3DSX);
    in = base();
    strcpy(in.files[FS_LUMA_FILE_CACERT].dest, "nand:/rw/luma/x.pem");
    fs_luma_plan_build(&in, &p);
    CHECK_EQ_INT(p.verdict, FS_LUMA_ERR_BAD_DEST);
    /* two files, one destination (compared without case, as FAT does) */
    in = base();
    strcpy(in.files[FS_LUMA_FILE_FIRM].dest, "sdmc:/BOOT.3DSX");
    fs_luma_plan_build(&in, &p);
    CHECK_EQ_INT(p.verdict, FS_LUMA_ERR_BAD_DEST);
    /* but a not-wanted file's destination is ignored */
    in = base();
    in.files[FS_LUMA_FILE_3DSX].wanted = false;
    strcpy(in.files[FS_LUMA_FILE_3DSX].dest, "garbage");
    fs_luma_plan_build(&in, &p);
    CHECK_EQ_INT(p.verdict, FS_LUMA_OK);
    /* custom valid paths are used as they are */
    in = base();
    strcpy(in.files[FS_LUMA_FILE_FIRM].dest, "sdmc:/luma/alt.firm");
    fs_luma_plan_build(&in, &p);
    CHECK_EQ_STR(p.steps[2].dest, "sdmc:/luma/alt.firm");
}

static void test_not_luma(void)
{
    fs_luma_plan p;
    fs_luma_input in = base();
    sd_has(&in, FS_LUMA_FILE_FIRM, firm_other, len_other); /* a boot.firm that is not Luma */
    fs_luma_plan_build(&in, &p);
    CHECK_EQ_INT(p.verdict, FS_LUMA_NOT_LUMA);
    CHECK(!p.not_luma_forced);
    in.force_not_luma = true;
    fs_luma_plan_build(&in, &p);
    CHECK_EQ_INT(p.verdict, FS_LUMA_OK);
    CHECK(p.not_luma_forced);
    CHECK(!p.sd_firm_missing);
    CHECK_EQ_INT(fs_luma_plan_writes(&p), 3);
    /* forcing changes nothing when the SD file is Luma, or absent */
    in = base();
    in.force_not_luma = true;
    fs_luma_plan_build(&in, &p);
    CHECK(!p.not_luma_forced);
    in = base();
    sd_luma(&in, "13.4", firm_other, len_other);
    in.force_not_luma = true;
    fs_luma_plan_build(&in, &p);
    CHECK(!p.not_luma_forced);
}

static uint8_t firm_v[FIRM_CAP];

/* A plan for release `tag` whose boot.firm says `embedded`; the SD has a Luma `sd_ver` (NULL = no SD boot.firm);
 * `running` NULL = not running Luma. */
static fs_luma_plan plan_for(const char *tag, const char *embedded, const char *sd_ver, const char *running)
{
    size_t n = make_firm(firm_v, embedded, 9);
    fs_luma_input in = base();
    mk_marker(tag, firm_v, n);
    in.tag = tag;
    in.files[FS_LUMA_FILE_FIRM].data = firm_v;
    in.files[FS_LUMA_FILE_FIRM].len = n;
    in.have_running = running != NULL;
    if (running != NULL) {
        fs_version_parse(running, &in.running);
    }
    if (sd_ver != NULL) {
        sd_luma(&in, sd_ver, firm_other, len_other);
    }
    fs_luma_plan p;
    fs_luma_plan_build(&in, &p);
    return p;
}

static void expect_ask(const char *tag, const char *embedded, const char *sd_ver, const char *running, fs_luma_ask want,
                       const char *what)
{
    fs_luma_plan p = plan_for(tag, embedded, sd_ver, running);
    if (p.verdict != FS_LUMA_OK || (int)p.ask != (int)want) {
        fprintf(stderr, "  %s: verdict %d ask %d (wanted %d)\n", what, p.verdict, p.ask, want);
        CHECK(false);
    } else {
        CHECK(true);
    }
}

static void test_version_rules(void)
{
    /* the version INSIDE the file is what counts; the tag only has to agree */
    expect_ask("v13.5", "13.5", "13.4", "13.4", FS_LUMA_ASK_NONE, "newer than SD");
    expect_ask("v13.5", "13.5", "13.4.1", "13.4.1", FS_LUMA_ASK_NONE, "newer than a patch release");
    expect_ask("v14.0", "14.0", "13.5", "13.5", FS_LUMA_ASK_NONE, "newer major");
    expect_ask("v13.5", "13.5", "13.5", "13.5", FS_LUMA_ASK_SAME_VERSION, "same version, other bytes");
    expect_ask("v13.5.0", "13.5", "13.5", "13.5", FS_LUMA_ASK_SAME_VERSION, "13.5.0 is 13.5");
    expect_ask("v13.4", "13.4", "13.5", "13.5", FS_LUMA_ASK_OLDER_THAN_SD, "older than SD");
    expect_ask("v13.5", "13.5", "13.6", "13.4", FS_LUMA_ASK_OLDER_THAN_SD, "older than SD, newer than running");
    expect_ask("v13.5", "13.5", "13.4", "13.6", FS_LUMA_ASK_OLDER_THAN_RUNNING, "newer than SD, older than running");
    /* a tag that is not a version: asked, but the file's own version is still compared and OLDER / SAME win */
    expect_ask("nightly", "13.5", "13.4", "13.4", FS_LUMA_ASK_TAG_UNPARSED, "tag not a version");
    expect_ask("v13.5-rc1", "13.5", "13.4", "13.4", FS_LUMA_ASK_TAG_UNPARSED, "rc tag");
    expect_ask("nightly", "13.3", "13.4", "13.4", FS_LUMA_ASK_OLDER_THAN_SD, "unparsed tag, older file");
    expect_ask("nightly", "13.3", "13.2", "13.4", FS_LUMA_ASK_OLDER_THAN_RUNNING, "unparsed tag, older than running");
    expect_ask("nightly", "13.5", "13.5", "13.5", FS_LUMA_ASK_SAME_VERSION, "unparsed tag, same file version");
    /* a mislabelled asset: the tag parses and differs from the file */
    expect_ask("v14.0", "13.5", "13.4", "13.4", FS_LUMA_ASK_TAG_MISMATCH, "tag says 14.0, file 13.5");
    expect_ask("v13.5.1", "13.5", "13.4", "13.4", FS_LUMA_ASK_TAG_MISMATCH, "tag 13.5.1, file 13.5");
    expect_ask("v14.0", "13.3", "13.4", "13.4", FS_LUMA_ASK_OLDER_THAN_SD, "mislabelled AND older: older wins");
    fs_luma_plan p = plan_for("v14.0", "13.5", "13.4", "13.4");
    CHECK(p.new_version.major == 13 && p.new_version.minor == 5); /* the file's, not the tag's */
    CHECK(p.have_tag_version && p.tag_version.major == 14);
    char q[200];
    fs_luma_ask_text(&p, FS_LANG_EN, q, sizeof(q));
    CHECK(strstr(q, "v14.0") != NULL && strstr(q, "v13.5") != NULL);
    fs_luma_ask_text(&p, FS_LANG_ES, q, sizeof(q));
    CHECK(strstr(q, "v14.0") != NULL && strstr(q, "v13.5") != NULL && strstr(q, "etiqueta") != NULL);
    p = plan_for("v13.5", "13.5", "13.5", "13.5");
    fs_luma_ask_text(&p, FS_LANG_EN, q, sizeof(q));
    CHECK_EQ_STR(q, fs_luma_ask_message(FS_LUMA_ASK_SAME_VERSION, FS_LANG_EN));
}

static void test_no_sd_firm(void)
{
    /* no SD boot.firm: compared with what runs, and the wording is about the running Luma, not "the SD" */
    expect_ask("v13.5", "13.5", NULL, "13.4", FS_LUMA_ASK_NONE, "newer than running, no SD file");
    expect_ask("v13.5", "13.5", NULL, "13.5", FS_LUMA_ASK_NONE, "same as running: no question");
    expect_ask("v13.4", "13.4", NULL, "13.5", FS_LUMA_ASK_OLDER_THAN_RUNNING, "older than running, no SD file");
    expect_ask("v13.5", "13.5", NULL, NULL, FS_LUMA_ASK_NONE, "no SD file and not running Luma");
    expect_ask("nightly", "13.4", NULL, "13.5", FS_LUMA_ASK_OLDER_THAN_RUNNING, "unparsed tag, older than running");
    expect_ask("nightly", "13.6", NULL, "13.5", FS_LUMA_ASK_TAG_UNPARSED, "unparsed tag, newer");
    fs_luma_plan p = plan_for("v13.5", "13.5", NULL, "13.4");
    CHECK(p.sd_firm_missing);
    CHECK(p.base_is_running);
    CHECK_EQ_INT(p.verdict, FS_LUMA_OK);
    p = plan_for("v13.5", "13.5", "13.4", "13.4");
    CHECK(!p.base_is_running && !p.sd_firm_missing);
}

static void test_state_record(void)
{
    fs_luma_input in = base();
    fs_luma_plan p;
    sd_has(&in, FS_LUMA_FILE_3DSX, tdsx, 248);
    fs_luma_plan_build(&in, &p);
    fs_state_t st;
    fs_state_init(&st);
    CHECK(fs_luma_record_state(&st, "v13.5", &p, p.n));
    CHECK_EQ_STR(st.luma.tag, "v13.5");
    CHECK_EQ_INT(st.luma.nfiles, 3); /* the skipped, identical file is recorded too */
    CHECK_EQ_STR(st.luma.files[0].path, "sdmc:/boot.3dsx");
    CHECK_EQ_STR(st.luma.files[2].path, "sdmc:/boot.firm");
    CHECK_EQ_MEM(st.luma.files[2].sha256, p.steps[2].new_sha256, 32);
    /* it loads back */
    char *json = fs_state_serialize(&st);
    fs_state_t back;
    char err[100];
    CHECK(json != NULL && fs_state_parse(json, FS_LANG_EN, &back, err, sizeof(err)));
    CHECK_EQ_STR(back.luma.tag, "v13.5");
    free(json);
    /* refusals leave the state alone */
    fs_state_t keep = st;
    CHECK(!fs_luma_record_state(&st, "a-tag-that-is-far-too-long-to-be-stored-in-state", &p, p.n));
    CHECK(!fs_luma_record_state(&st, NULL, &p, p.n));
    fs_luma_plan empty;
    memset(&empty, 0, sizeof(empty));
    CHECK(!fs_luma_record_state(&st, "v1", &empty, 1));
    fs_luma_plan badp = p;
    strcpy(badp.steps[0].dest, "/boot.3dsx");
    CHECK(!fs_luma_record_state(&st, "v13.5", &badp, badp.n));
    CHECK(!fs_luma_record_state(&st, "v13.5", &p, 0));
    CHECK(!fs_luma_record_state(&st, "v13.5", &p, p.n + 1));
    CHECK(memcmp(&st, &keep, sizeof(st)) == 0);
    /* after a failure at step 2 only the first two are recorded (the failed one and the rest are not) */
    CHECK(fs_luma_record_state(&st, "v13.5", &p, 2));
    CHECK_EQ_INT(st.luma.nfiles, 2);
    CHECK_EQ_STR(st.luma.files[1].path, "sdmc:/config/ssl/cacert.pem");
    CHECK(st.luma.files[2].path[0] == '\0'); /* the old third entry is cleared, not left behind */
}

static void test_dest_recheck(void)
{
    fs_luma_input in = base();
    fs_luma_plan p;
    sd_has(&in, FS_LUMA_FILE_3DSX, tdsx, 248);
    fs_luma_plan_build(&in, &p);
    const fs_luma_step *had = &p.steps[0];  /* a file that existed */
    const fs_luma_step *none = &p.steps[1]; /* one that did not */
    uint8_t same[32], other[32];
    sha_of(tdsx, 248, same);
    memcpy(other, same, 32);
    other[5] ^= 1;
    CHECK(fs_luma_dest_unchanged(had, true, same));
    CHECK(!fs_luma_dest_unchanged(had, true, other));  /* changed during the confirmation */
    CHECK(!fs_luma_dest_unchanged(had, true, NULL));   /* could not be read now */
    CHECK(!fs_luma_dest_unchanged(had, false, NULL));  /* removed meanwhile */
    CHECK(fs_luma_dest_unchanged(none, false, NULL));
    CHECK(!fs_luma_dest_unchanged(none, true, same));  /* a file appeared meanwhile */
}

static void test_messages(void)
{
    for (int v = 1; v <= FS_LUMA_NOT_LUMA; v++) {
        CHECK(strlen(fs_luma_verdict_message((fs_luma_verdict)v, FS_LANG_EN)) > 20);
        CHECK(strlen(fs_luma_verdict_message((fs_luma_verdict)v, FS_LANG_EN)) <= 64); /* a notice is one line of the bottom screen */
        CHECK(strlen(fs_luma_verdict_message((fs_luma_verdict)v, FS_LANG_ES)) <= 68);
        CHECK(strcmp(fs_luma_verdict_message((fs_luma_verdict)v, FS_LANG_EN), fs_luma_verdict_message((fs_luma_verdict)v, FS_LANG_ES)) != 0);
    }
    CHECK_EQ_STR(fs_luma_verdict_message(FS_LUMA_OK, FS_LANG_EN), "");
    for (int a = 1; a <= FS_LUMA_ASK_OLDER_THAN_RUNNING; a++) {
        CHECK(strlen(fs_luma_ask_message((fs_luma_ask)a, FS_LANG_EN)) > 20);
        CHECK(strcmp(fs_luma_ask_message((fs_luma_ask)a, FS_LANG_EN), fs_luma_ask_message((fs_luma_ask)a, FS_LANG_ES)) != 0);
    }
    CHECK_EQ_STR(fs_luma_ask_message(FS_LUMA_ASK_NONE, FS_LANG_EN), "");
    CHECK_EQ_STR(fs_luma_file_rel(FS_LUMA_FILE_FIRM), "boot.firm");
    CHECK_EQ_STR(fs_luma_file_rel(FS_LUMA_FILE_3DSX), "boot.3dsx");
    CHECK_EQ_STR(fs_luma_file_rel(FS_LUMA_FILE_CACERT), "config/ssl/cacert.pem");
}

/* Configurable paths, end to end: a custom config.ini value reaches the destination the plan writes, through
 * fs_luma_input_from_config (the function src/app.c fs_app_luma_prepare calls), and what must be refused still is. */
static fs_config_t cfg_of(const char *text)
{
    fs_config_t c;
    fs_config_error_t e;
    CHECK(fs_config_parse(text, strlen(text), FS_LANG_EN, &c, &e));
    return c;
}

/* what app.c does: the same function fills wanted and dest from the config */
static fs_luma_input input_from(const fs_config_t *c)
{
    fs_luma_input in = base();
    fs_luma_input_from_config(&in, c);
    return in;
}

static void test_configured_paths(void)
{
    fs_config_t c = cfg_of("[luma]\nsd_path = sdmc:/backup/Luma/boot.firm\nboot3dsx_path = sdmc:/launcher/boot.3dsx\n"
                           "cacert_path = sdmc:/certs/ca.pem\n");
    fs_luma_input in = input_from(&c);
    fs_luma_plan p;
    fs_luma_plan_build(&in, &p);
    CHECK_EQ_INT(p.verdict, FS_LUMA_OK);
    CHECK_EQ_INT(p.n, 3);
    CHECK_EQ_STR(p.steps[0].dest, "sdmc:/launcher/boot.3dsx");
    CHECK_EQ_STR(p.steps[1].dest, "sdmc:/certs/ca.pem");
    CHECK_EQ_STR(p.steps[2].dest, "sdmc:/backup/Luma/boot.firm"); /* nothing is written at the default paths */
    for (size_t i = 0; i < p.n; i++) {
        CHECK(strcmp(p.steps[i].dest, "sdmc:/boot.firm") != 0 && strcmp(p.steps[i].dest, "sdmc:/boot.3dsx") != 0);
    }
    /* switching an optional file off leaves its path out of the plan */
    c = cfg_of("[luma]\nsd_path = sdmc:/other.firm\nupdate_boot3dsx = false\nupdate_cacert = false\n");
    in = input_from(&c);
    fs_luma_plan_build(&in, &p);
    CHECK_EQ_INT(p.n, 1);
    CHECK_EQ_STR(p.steps[0].dest, "sdmc:/other.firm");
    /* two keys naming one file: refused at load (config) ... */
    fs_config_t bad;
    fs_config_error_t e;
    const char *same = "[luma]\nsd_path = sdmc:/x.firm\nboot3dsx_path = sdmc:/x.firm\n";
    CHECK(!fs_config_parse(same, strlen(same), FS_LANG_EN, &bad, &e));
    /* ... and by the plan itself, whatever the caller passes */
    in = base();
    snprintf(in.files[FS_LUMA_FILE_3DSX].dest, FS_PATH_MAX, "sdmc:/boot.firm");
    fs_luma_plan_build(&in, &p);
    CHECK_EQ_INT(p.verdict, FS_LUMA_ERR_BAD_DEST);
    in = base();
    snprintf(in.files[FS_LUMA_FILE_FIRM].dest, FS_PATH_MAX, "sdmc:/../boot.firm");
    fs_luma_plan_build(&in, &p);
    CHECK_EQ_INT(p.verdict, FS_LUMA_ERR_BAD_DEST);
    in = base();
    snprintf(in.files[FS_LUMA_FILE_CACERT].dest, FS_PATH_MAX, "/rw/luma/cacert.pem"); /* never a NAND path through the SD plan */
    fs_luma_plan_build(&in, &p);
    CHECK_EQ_INT(p.verdict, FS_LUMA_ERR_BAD_DEST);
}

/* The mapping field by field, with every flag different from its neighbours, both ways round. */
static void test_input_from_config_fields(void)
{
    for (int variant = 0; variant < 2; variant++) {
        bool a = variant == 0, b = !a; /* a: boot.3dsx, b: cacert */
        fs_config_t c;
        char text[400];
        snprintf(text, sizeof(text),
                 "[luma]\nsd_path = sdmc:/p1.firm\nboot3dsx_path = sdmc:/p2.3dsx\ncacert_path = sdmc:/p3.pem\n"
                 "update_boot3dsx = %s\nupdate_cacert = %s\n",
                 a ? "true" : "false", b ? "true" : "false");
        c = cfg_of(text);
        fs_luma_input in;
        memset(&in, 0, sizeof(in));
        fs_luma_input_from_config(&in, &c);
        CHECK_EQ_STR(in.files[FS_LUMA_FILE_FIRM].dest, "sdmc:/p1.firm");
        CHECK_EQ_STR(in.files[FS_LUMA_FILE_3DSX].dest, "sdmc:/p2.3dsx");
        CHECK_EQ_STR(in.files[FS_LUMA_FILE_CACERT].dest, "sdmc:/p3.pem");
        CHECK_EQ_INT(in.files[FS_LUMA_FILE_3DSX].wanted, a);
        CHECK_EQ_INT(in.files[FS_LUMA_FILE_CACERT].wanted, b);
        CHECK(in.files[FS_LUMA_FILE_FIRM].wanted);
    }
    /* boot.firm is wanted even when both optional files are switched off */
    fs_config_t c = cfg_of("[luma]\nupdate_boot3dsx = false\nupdate_cacert = false\n");
    fs_luma_input in;
    memset(&in, 0, sizeof(in));
    fs_luma_input_from_config(&in, &c);
    CHECK(in.files[FS_LUMA_FILE_FIRM].wanted);
    CHECK(!in.files[FS_LUMA_FILE_3DSX].wanted && !in.files[FS_LUMA_FILE_CACERT].wanted);
}

int main(void)
{
    len_new = make_firm(firm_new, "13.5", 1);
    len_other = fb_luma_v13_5(firm_other, FIRM_CAP); /* valid FIRM with no Luma3DS text: "another FIRM" */
    make_support();
    test_fresh_install();
    test_wanted_flags();
    test_skip_identical_and_nothing();
    test_marker_rules();
    test_content_checks();
    test_destinations();
    test_not_luma();
    test_version_rules();
    test_no_sd_firm();
    test_state_record();
    test_dest_recheck();
    test_messages();
    test_configured_paths();
    test_input_from_config_fields();
    return CHECK_DONE();
}
