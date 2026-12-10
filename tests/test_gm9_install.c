#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "check.h"
#include "core/gm9_install.h"
#include "firm_builder.h"

#define FIRM_CAP 0x100000
static uint8_t firm[FIRM_CAP];
static size_t firm_len;
static uint8_t sha_file[32];

/* SHA-256 of the synthetic files, computed with `sha256sum` on dumps of the buffers and on `printf %s` strings (not with
 * the code under test). */
#define SHA_FIRM_223 "0f185b7bdabed87c72689786fb7b3f34de2551b6c5bcd21ff06b1989d39c4488"
#define SHA_FIRM_223B "c6b9c0192865ee1c17283c3fdf2f99e290deb07178303c845b8b8465c315de43"
#define SHA_FIRM_222 "0d1f1bb997c856774b5df60fdd69720990cda075f1d9dabb750fb728d77128da"
#define SHA_ALPHA_V1 "1045d9a162b576bcb4a38b125e9b58e110c0445714f1e07d14b8603577e34569"
#define SHA_ALPHA_V2 "52d7699527d76745b185e927b3fcc86601b9eabdf06bb685c9771974d1cfd767"
#define SHA_ALPHA_USER "2e289dda0fb6ca36e9aa11b4d633931a5eefe26876ae320aa20d3d023da9ef6d"
#define SHA_BETA_V1 "01c89b0a81e1b569d2bb6caa5de701571ca811be153aba71c52d3e4cb7cf2432"
#define SHA_BETA_V2 "494b3062ca931f9f6198f6d7cf2dcda4d9989ae2ee588323f628e8b1d2d7610e"
#define SHA_GAMMA_V1 "c85cf41d3e5ddce78273128de8c635361df51be41a5d561927d5281bbb97e7b0"
#define SHA_GAMMA_V2 "cc5a92005dce5b71b06f8835c419e8d5308db849f2bc7e417e685761f3f7f2d9"
#define SHA_EMPTY "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"

static void hex32(const char *hex, uint8_t out[32])
{
    for (int i = 0; i < 32; i++) {
        unsigned v;
        sscanf(hex + 2 * i, "%2x", &v);
        out[i] = (uint8_t)v;
    }
}

#define CHECK_HASH(actual, hex)               \
    do {                                      \
        uint8_t want_[32];                    \
        hex32((hex), want_);                  \
        CHECK_EQ_MEM((actual), want_, 32);    \
    } while (0)

/* A synthetic GodMode9.firm that carries "GodMode9 vX" (version NULL: no such text), changed by `variant`. */
static size_t make_firm(uint8_t *buf, const char *version, uint8_t variant)
{
    size_t n = fb_gm9_v2_2_3(buf, FIRM_CAP);
    uint32_t off = fb_get32(buf, FB_SEC_OFFSET(0));
    if (version != NULL) {
        char text[40];
        snprintf(text, sizeof(text), "GodMode9 v%s ", version);
        memcpy(buf + off, text, strlen(text));
    }
    buf[off + 100] = variant;
    fb_rehash(buf, 0);
    return n;
}

static fs_gm9_input in;
static fs_gm9_file_in folder[8];
static size_t nf;
static fs_ready_marker marker;
static fs_state_t prev;
static fs_gm9_plan plan;

static void sha_of(const char *s, uint8_t out[32]) { fs_sha256((const uint8_t *)s, strlen(s), out); }

static void set_firm(const char *version, uint8_t variant)
{
    firm_len = make_firm(firm, version, variant);
    fs_sha256(firm, firm_len, sha_file);
    in.firm = firm;
    in.firm_len = firm_len;
    in.sha_file = sha_file;
    in.sha_len = 32;
}

static void setup(void)
{
    memset(&in, 0, sizeof(in));
    memset(folder, 0, sizeof(folder));
    nf = 0;
    fs_state_init(&prev);
    in.tag = "v2.2.3";
    snprintf(in.payload_dest, sizeof(in.payload_dest), "sdmc:/luma/payloads/GodMode9.firm");
    in.folder_wanted = true;
    snprintf(in.folder_dest, sizeof(in.folder_dest), "sdmc:/gm9");
    in.folder = folder;
    in.prev = NULL;
    set_firm("2.2.3", 0);
}

/* A release file `rel` (below gm9/) with the content `now`; `on_sd` is what the SD has there (NULL = nothing). */
static void add(const char *rel, const char *now, const char *on_sd, const char *new_on_sd)
{
    fs_gm9_file_in *f = &folder[nf++];
    snprintf(f->rel, sizeof(f->rel), "%s", rel);
    f->present = true;
    sha_of(now, f->tmp_sha256);
    f->len = strlen(now);
    if (on_sd != NULL) {
        f->sd_exists = true;
        sha_of(on_sd, f->sd_sha256);
    }
    if (new_on_sd != NULL) {
        f->new_exists = true;
        sha_of(new_on_sd, f->new_sha256);
    }
    in.nfolder = nf;
}

/* state.json says FirmSync made the file `path` (a .bak or a .new) with this content. */
static void prev_aux(const char *path, const char *content)
{
    uint8_t h[32];
    sha_of(content, h);
    CHECK(fs_state_set_gm9_aux(&prev, path, h));
    in.prev = &prev;
}

static void prev_has(const char *rel, const char *content)
{
    fs_file_hash_t *h = &prev.gm9_release[prev.ngm9_release++];
    snprintf(h->path, sizeof(h->path), "%s", rel);
    sha_of(content, h->sha256);
    in.prev = &prev;
}

/* The marker an honest unpack leaves: the payload, its .sha and every folder file. */
static void seal(void)
{
    uint8_t h[32];
    fs_marker_init(&marker, "gm9", in.tag);
    fs_sha256(in.firm, in.firm_len, h);
    fs_marker_add(&marker, "GodMode9.firm", h);
    fs_sha256(in.sha_file, in.sha_len, h);
    fs_marker_add(&marker, "GodMode9.firm.sha", h);
    for (size_t i = 0; i < nf; i++) {
        char name[FS_PATH_MAX + 8];
        snprintf(name, sizeof(name), "gm9/%.255s", folder[i].rel);
        fs_marker_add(&marker, name, folder[i].tmp_sha256);
    }
    in.marker = &marker;
}

static const fs_gm9_step *step_of(const char *rel)
{
    for (size_t i = 0; i < plan.n; i++) {
        if (!plan.steps[i].is_payload && strcmp(plan.steps[i].rel, rel) == 0) {
            return &plan.steps[i];
        }
    }
    return NULL;
}

static const fs_gm9_step *payload(void)
{
    return &plan.steps[plan.n - 1];
}

/* alpha, beta, gamma on the release, nothing on the SD yet. */
static void fresh_release(void)
{
    setup();
    add("scripts/alpha.gm9", "alpha-v2", NULL, NULL);
    add("scripts/beta.gm9", "beta-v2", NULL, NULL);
    add("scripts/gamma.gm9", "gamma-v2", NULL, NULL);
    seal();
}

/* ---- the table of the policy, one test per row, through the plan ---- */

static void test_row_copy(void)
{
    fresh_release();
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(plan.verdict, FS_GM9_V_OK);
    const fs_gm9_step *a = step_of("scripts/alpha.gm9");
    CHECK(a != NULL);
    CHECK_EQ_INT(a->action, FS_GM9_COPY);
    CHECK(a->write);
    CHECK(!a->old_exists);
    CHECK_EQ_STR(a->dest, "sdmc:/gm9/scripts/alpha.gm9");
    CHECK_HASH(a->new_sha256, SHA_ALPHA_V2);
    CHECK_EQ_INT(a->len, 8);
    CHECK_EQ_INT(plan.n_copy, 3);
    CHECK_EQ_INT(plan.n_overwrite + plan.n_conflict + plan.n_skip, 0);
}

static void test_row_overwrite_untouched(void)
{
    setup();
    add("scripts/alpha.gm9", "alpha-v2", "alpha-v1", NULL);
    prev_has("scripts/alpha.gm9", "alpha-v1"); /* the SD copy is still the previous release's */
    seal();
    fs_gm9_plan_build(&in, &plan);
    const fs_gm9_step *a = step_of("scripts/alpha.gm9");
    CHECK_EQ_INT(plan.verdict, FS_GM9_V_OK);
    CHECK_EQ_INT(a->action, FS_GM9_OVERWRITE);
    CHECK(a->write && a->old_exists);
    CHECK_EQ_STR(a->dest, "sdmc:/gm9/scripts/alpha.gm9"); /* the file itself, not .new */
    CHECK_HASH(a->old_sha256, SHA_ALPHA_V1);
    CHECK_HASH(a->new_sha256, SHA_ALPHA_V2);
    CHECK_EQ_INT(plan.n_overwrite, 1);
    CHECK_EQ_INT(plan.n_conflict, 0);
}

static void test_row_changed_by_user_is_a_conflict(void)
{
    setup();
    add("scripts/alpha.gm9", "alpha-v2", "alpha-user", NULL);
    prev_has("scripts/alpha.gm9", "alpha-v1");
    seal();
    fs_gm9_plan_build(&in, &plan);
    const fs_gm9_step *a = step_of("scripts/alpha.gm9");
    CHECK_EQ_INT(a->action, FS_GM9_WRITE_NEW);
    CHECK(a->write);
    CHECK_EQ_STR(a->dest, "sdmc:/gm9/scripts/alpha.gm9.new"); /* the user's file is not the destination */
    CHECK(!a->old_exists);                                     /* no .new yet */
    CHECK_HASH(a->new_sha256, SHA_ALPHA_V2);
    CHECK_EQ_INT(plan.n_conflict, 1);
    CHECK_EQ_INT(plan.n_overwrite, 0);
}

static void test_row_no_previous_state_is_a_conflict(void)
{
    /* state.json missing or unreadable (in.prev NULL) */
    setup();
    add("scripts/alpha.gm9", "alpha-v2", "alpha-v1", NULL);
    seal();
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(step_of("scripts/alpha.gm9")->action, FS_GM9_WRITE_NEW);
    CHECK_EQ_INT(plan.n_conflict, 1);
    /* a state that exists but has no hash for this file: the same */
    setup();
    add("scripts/alpha.gm9", "alpha-v2", "alpha-v1", NULL);
    prev_has("scripts/other.gm9", "alpha-v1");
    seal();
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(step_of("scripts/alpha.gm9")->action, FS_GM9_WRITE_NEW);
}

static void test_row_identical_is_skipped(void)
{
    setup();
    add("scripts/alpha.gm9", "alpha-v2", "alpha-v2", NULL);
    seal();
    fs_gm9_plan_build(&in, &plan);
    const fs_gm9_step *a = step_of("scripts/alpha.gm9");
    CHECK_EQ_INT(a->action, FS_GM9_SKIP);
    CHECK(!a->write);
    CHECK(a->old_exists);
    CHECK_EQ_INT(plan.n_skip, 1);
    /* identical wins over "changed since the previous release" */
    setup();
    add("scripts/alpha.gm9", "alpha-v2", "alpha-v2", NULL);
    prev_has("scripts/alpha.gm9", "alpha-v1");
    seal();
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(step_of("scripts/alpha.gm9")->action, FS_GM9_SKIP);
}

static void test_conflict_with_an_older_new_file(void)
{
    /* an earlier conflict left alpha.gm9.new, and state.json says FirmSync made it: it is replaced, and it is part of the plan */
    setup();
    add("scripts/alpha.gm9", "alpha-v2", "alpha-user", "alpha-v1");
    prev_has("scripts/alpha.gm9", "alpha-v1");
    prev_aux("sdmc:/gm9/scripts/alpha.gm9.new", "alpha-v1");
    seal();
    fs_gm9_plan_build(&in, &plan);
    const fs_gm9_step *a = step_of("scripts/alpha.gm9");
    CHECK_EQ_INT(a->action, FS_GM9_WRITE_NEW);
    CHECK(a->write && a->old_exists);
    CHECK_HASH(a->old_sha256, SHA_ALPHA_V1);
    /* a .new that already is the new release: nothing to write, still listed as a conflict */
    setup();
    add("scripts/alpha.gm9", "alpha-v2", "alpha-user", "alpha-v2");
    seal();
    fs_gm9_plan_build(&in, &plan);
    a = step_of("scripts/alpha.gm9");
    CHECK_EQ_INT(a->action, FS_GM9_WRITE_NEW);
    CHECK(!a->write);
    CHECK_EQ_INT(plan.n_conflict, 1);
}

static void test_a_file_that_left_the_release_is_kept(void)
{
    /* the SD has old.gm9 (from the previous release) and the user's own files; the new release does not list them */
    setup();
    add("scripts/alpha.gm9", "alpha-v2", "alpha-v1", NULL);
    prev_has("scripts/alpha.gm9", "alpha-v1");
    prev_has("scripts/old.gm9", "beta-v1");
    seal();
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(plan.verdict, FS_GM9_V_OK);
    CHECK_EQ_INT(plan.n, 2); /* alpha and the payload: nothing for old.gm9, nothing that deletes */
    CHECK(step_of("scripts/old.gm9") == NULL);
    for (size_t i = 0; i < plan.n; i++) {
        CHECK(plan.steps[i].action == FS_GM9_COPY || plan.steps[i].action == FS_GM9_OVERWRITE ||
              plan.steps[i].action == FS_GM9_WRITE_NEW || plan.steps[i].action == FS_GM9_SKIP);
        CHECK(plan.steps[i].write || plan.steps[i].action == FS_GM9_SKIP);
    }
}

static void test_here_markers_are_ordinary_files(void)
{
    /* the release carries 0-byte decTitleKeys.bin.here and seeddb.bin.here: installed like any file; the user's real
     * seeddb.bin is not in the release and so never in the plan */
    setup();
    add("support/seeddb.bin.here", "", NULL, NULL);
    add("support/decTitleKeys.bin.here", "", "", NULL);
    seal();
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(plan.verdict, FS_GM9_V_OK);
    const fs_gm9_step *h = step_of("support/seeddb.bin.here");
    CHECK(h != NULL && h->write);
    CHECK_EQ_INT(h->len, 0);
    CHECK_HASH(h->new_sha256, SHA_EMPTY);
    CHECK_EQ_STR(h->dest, "sdmc:/gm9/support/seeddb.bin.here");
    CHECK_EQ_INT(step_of("support/decTitleKeys.bin.here")->action, FS_GM9_SKIP); /* already there, same 0 bytes */
    CHECK(step_of("support/seeddb.bin") == NULL);
    CHECK(step_of("support/decTitleKeys.bin") == NULL);
}

static void test_order_gm9_first_payload_last(void)
{
    fresh_release();
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(plan.n, 4);
    CHECK_EQ_STR(plan.steps[0].rel, "scripts/alpha.gm9");
    CHECK_EQ_STR(plan.steps[1].rel, "scripts/beta.gm9");
    CHECK_EQ_STR(plan.steps[2].rel, "scripts/gamma.gm9");
    CHECK(plan.steps[3].is_payload);
    for (int i = 0; i < 3; i++) {
        CHECK(!plan.steps[i].is_payload);
    }
    CHECK_EQ_STR(plan.steps[3].dest, "sdmc:/luma/payloads/GodMode9.firm");
}

static void test_all_rows_together(void)
{
    setup();
    add("scripts/alpha.gm9", "alpha-v2", "alpha-v1", NULL);   /* untouched: overwrite */
    add("scripts/beta.gm9", "beta-v2", "beta-v1", NULL);      /* no state for it: conflict */
    add("scripts/gamma.gm9", "gamma-v2", NULL, NULL);          /* copy */
    add("scripts/delta.gm9", "alpha-v1", "alpha-v1", NULL);    /* identical: skip */
    prev_has("scripts/alpha.gm9", "alpha-v1");
    seal();
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(plan.verdict, FS_GM9_V_OK);
    CHECK_EQ_INT(plan.n_overwrite, 1);
    CHECK_EQ_INT(plan.n_conflict, 1);
    CHECK_EQ_INT(plan.n_copy, 1);
    CHECK_EQ_INT(plan.n_skip, 1);
    CHECK_EQ_INT(fs_gm9_plan_writes(&plan), 4); /* three folder writes + the payload */
}

static void test_folder_switched_off(void)
{
    fresh_release();
    in.folder_wanted = false;
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(plan.verdict, FS_GM9_V_OK);
    CHECK_EQ_INT(plan.n, 1); /* only the payload, although the marker lists gm9/ files */
    CHECK(plan.steps[0].is_payload);
    CHECK_EQ_INT(plan.n_copy, 0);
}

/* ---- the payload ---- */

static void test_payload_install_and_identical(void)
{
    fresh_release();
    fs_gm9_plan_build(&in, &plan);
    const fs_gm9_step *p = payload();
    CHECK_EQ_INT(p->action, FS_GM9_COPY);
    CHECK(p->write && !p->old_exists);
    CHECK_HASH(p->new_sha256, SHA_FIRM_223);
    CHECK_EQ_INT(p->len, 726528);
    CHECK(plan.payload_sd_missing);
    CHECK(plan.have_new);
    CHECK_EQ_INT(plan.new_version.major, 2);
    CHECK_EQ_INT(plan.new_version.minor, 2);
    CHECK_EQ_INT(plan.new_version.patch, 3);
    /* identical payload, nothing in the folder to write: nothing to offer */
    setup();
    in.payload_sd_exists = true;
    fs_sha256(firm, firm_len, in.payload_sd_sha256);
    in.sd_is_gm9 = true;
    fs_version_parse("v2.2.3", &in.sd_version);
    add("scripts/alpha.gm9", "alpha-v2", "alpha-v2", NULL);
    seal();
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(plan.verdict, FS_GM9_V_NOTHING);
    CHECK_EQ_INT(payload()->action, FS_GM9_SKIP);
    CHECK(!payload()->write);
    /* identical payload but a file of the folder to write: offered, the payload is a skipped step and nothing is asked */
    folder[0].sd_exists = false;
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(plan.verdict, FS_GM9_V_OK);
    CHECK(!payload()->write);
    CHECK_EQ_INT(plan.ask, FS_GM9_ASK_NONE);
    CHECK_EQ_INT(fs_gm9_plan_writes(&plan), 1);
}

static void sd_payload(const char *version, uint8_t variant)
{
    static uint8_t other[FIRM_CAP];
    size_t n = make_firm(other, version, variant);
    in.payload_sd_exists = true;
    fs_sha256(other, n, in.payload_sd_sha256);
    in.sd_is_gm9 = true;
    fs_version_parse(version, &in.sd_version);
}

static void test_payload_overwrite_newer_asks_nothing(void)
{
    fresh_release();
    sd_payload("2.2.2", 0);
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(plan.verdict, FS_GM9_V_OK);
    CHECK_EQ_INT(payload()->action, FS_GM9_OVERWRITE);
    CHECK(payload()->write && payload()->old_exists);
    CHECK_HASH(payload()->old_sha256, SHA_FIRM_222);
    CHECK_HASH(payload()->new_sha256, SHA_FIRM_223);
    CHECK_EQ_INT(plan.ask, FS_GM9_ASK_NONE);
    CHECK(plan.have_base);
    CHECK_EQ_INT(plan.base_version.patch, 2);
}

static void test_version_rules(void)
{
    /* older than the SD */
    fresh_release();
    sd_payload("2.3.0", 0);
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(plan.verdict, FS_GM9_V_OK);
    CHECK_EQ_INT(plan.ask, FS_GM9_ASK_OLDER_THAN_SD);
    /* same version, other bytes */
    fresh_release();
    sd_payload("2.2.3", 1);
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(plan.ask, FS_GM9_ASK_SAME_VERSION);
    CHECK_HASH(payload()->old_sha256, SHA_FIRM_223B);
    /* the tag is not a version number */
    fresh_release();
    in.tag = "nightly-1";
    seal();
    sd_payload("2.2.2", 0);
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(plan.ask, FS_GM9_ASK_TAG_UNPARSED);
    CHECK(!plan.have_tag_version);
    /* ... and no SD payload either: still asked */
    fresh_release();
    in.tag = "nightly-1";
    seal();
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(plan.ask, FS_GM9_ASK_TAG_UNPARSED);
    /* the tag parses but the file says another version */
    fresh_release();
    in.tag = "v2.2.9";
    seal();
    sd_payload("2.2.2", 0);
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(plan.ask, FS_GM9_ASK_TAG_MISMATCH);
    CHECK(plan.have_tag_version);
    /* older and unparseable tag together: the older one is what is said */
    fresh_release();
    in.tag = "nightly-1";
    seal();
    sd_payload("2.3.0", 0);
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(plan.ask, FS_GM9_ASK_OLDER_THAN_SD);
    /* a normal first install: tag matches, nothing to compare with */
    fresh_release();
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(plan.ask, FS_GM9_ASK_NONE);
    CHECK(!plan.have_base);
}

static void test_not_gm9_payload_on_the_sd(void)
{
    fresh_release();
    in.payload_sd_exists = true;
    sha_of("some other firm", in.payload_sd_sha256);
    in.sd_is_gm9 = false;
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(plan.verdict, FS_GM9_V_NOT_GM9);
    CHECK_EQ_INT(plan.n, 4); /* the steps are there, for the question that names the file */
    CHECK(payload()->old_exists);
    CHECK(!plan.not_gm9_forced);
    /* forced: installable, and says so */
    in.force_not_gm9 = true;
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(plan.verdict, FS_GM9_V_OK);
    CHECK(plan.not_gm9_forced);
    CHECK(!plan.have_base); /* nothing to compare with */
    /* forcing changes nothing when the SD payload is GodMode9 or absent */
    fresh_release();
    in.force_not_gm9 = true;
    fs_gm9_plan_build(&in, &plan);
    CHECK(!plan.not_gm9_forced);
}

static void test_new_payload_is_not_gm9(void)
{
    fresh_release();
    set_firm(NULL, 0); /* valid FIRM, no "GodMode9 v" text */
    seal();
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(plan.verdict, FS_GM9_V_NEW_NOT_GM9);
    CHECK_EQ_INT(plan.n, 0);
}

static void test_firm_and_sha_checks(void)
{
    fresh_release();
    firm[fb_get32(firm, FB_SEC_OFFSET(0)) + 5] ^= 1; /* a section no longer matches its header hash */
    fs_gm9_input broken = in;
    uint8_t h[32];
    fs_marker_init(&marker, "gm9", in.tag); /* the marker records the broken bytes, as an unpack would */
    fs_sha256(firm, firm_len, h);
    fs_marker_add(&marker, "GodMode9.firm", h);
    fs_sha256(sha_file, 32, h);
    fs_marker_add(&marker, "GodMode9.firm.sha", h);
    for (size_t i = 0; i < nf; i++) {
        char name[FS_PATH_MAX + 8];
        snprintf(name, sizeof(name), "gm9/%.255s", folder[i].rel);
        fs_marker_add(&marker, name, folder[i].tmp_sha256);
    }
    fs_gm9_plan_build(&broken, &plan);
    CHECK_EQ_INT(plan.verdict, FS_GM9_V_INVALID);
    CHECK(plan.firm_result != FS_FIRM_OK);
    CHECK_EQ_INT(plan.n, 0);

    /* a .sha that does not match */
    fresh_release();
    in.sha_file = (const uint8_t *)"0123456789abcdef0123456789abcdef";
    seal();
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(plan.verdict, FS_GM9_V_SHA);
    /* a .sha of the wrong length */
    fresh_release();
    in.sha_len = 31;
    seal();
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(plan.verdict, FS_GM9_V_SHA);
    /* the payload or the .sha not read */
    fresh_release();
    in.sha_file = NULL;
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(plan.verdict, FS_GM9_V_MISSING);
    fresh_release();
    in.firm = NULL;
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(plan.verdict, FS_GM9_V_MISSING);
}

/* ---- the marker ---- */

static void test_marker_checks(void)
{
    fresh_release();
    in.marker = NULL;
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(plan.verdict, FS_GM9_V_NO_MARKER);
    CHECK_EQ_INT(plan.n, 0);

    fresh_release();
    strcpy(marker.component, "luma");
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(plan.verdict, FS_GM9_V_MARKER_TAG);

    fresh_release();
    strcpy(marker.tag, "v2.2.2");
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(plan.verdict, FS_GM9_V_MARKER_TAG);

    fresh_release();
    in.tag = NULL;
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(plan.verdict, FS_GM9_V_MARKER_TAG);
}

static void test_marker_extra_entries_are_refused(void)
{
    static const char *const extras[] = {"GodMode9_dev.firm", "GodMode9_dev.firm.sha", "ntrboot/GodMode9_ntr.firm",
                                         "ntrboot/GodMode9_ntr_dev.firm", "README.md", "elf/x.elf", "boot.firm"};
    for (size_t i = 0; i < sizeof(extras) / sizeof(extras[0]); i++) {
        fresh_release();
        uint8_t h[32] = {1};
        CHECK(fs_marker_add(&marker, extras[i], h));
        fs_gm9_plan_build(&in, &plan);
        CHECK_EQ_INT(plan.verdict, FS_GM9_V_MARKER_EXTRA);
        CHECK_EQ_STR(plan.bad, extras[i]);
        CHECK_EQ_INT(plan.n, 0); /* nothing is planned, so nothing is written */
    }
    /* a marker that fs_marker_add would refuse (written by hand, as a tampered file could): still not installed */
    fresh_release();
    snprintf(marker.files[marker.nfiles].path, sizeof(marker.files[0].path), "gm9/../GodMode9_dev.firm");
    marker.nfiles++;
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(plan.verdict, FS_GM9_V_MARKER_EXTRA);
    CHECK_EQ_STR(plan.bad, "gm9/../GodMode9_dev.firm");
    CHECK_EQ_INT(plan.n, 0);
}

static void test_marker_must_match_the_files(void)
{
    /* payload not in the marker */
    fresh_release();
    fs_marker_init(&marker, "gm9", in.tag);
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(plan.verdict, FS_GM9_V_MISSING);
    /* a folder file missing from the marker */
    fresh_release();
    marker.nfiles--;
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(plan.verdict, FS_GM9_V_MISSING);
    CHECK_EQ_STR(plan.bad, "gm9/scripts/gamma.gm9");
    /* a gm9/ file in the marker that the app did not read */
    fresh_release();
    in.nfolder--;
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(plan.verdict, FS_GM9_V_MISSING);
    CHECK_EQ_STR(plan.bad, "gm9/scripts/gamma.gm9");
    /* a folder file that could not be read from tmp/ */
    fresh_release();
    folder[1].present = false;
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(plan.verdict, FS_GM9_V_MISSING);
    CHECK_EQ_STR(plan.bad, "gm9/scripts/beta.gm9");
    /* tampered after the unpack: the payload, the .sha, a folder file */
    fresh_release();
    marker.files[0].sha256[0] ^= 1;
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(plan.verdict, FS_GM9_V_TAMPERED);
    CHECK_EQ_STR(plan.bad, "GodMode9.firm");
    fresh_release();
    marker.files[1].sha256[0] ^= 1;
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(plan.verdict, FS_GM9_V_TAMPERED);
    CHECK_EQ_STR(plan.bad, "GodMode9.firm.sha");
    fresh_release();
    folder[0].tmp_sha256[0] ^= 1;
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(plan.verdict, FS_GM9_V_TAMPERED);
    CHECK_EQ_STR(plan.bad, "gm9/scripts/alpha.gm9");
    CHECK_EQ_INT(plan.n, 0);
    /* folder not wanted: its files are not checked, the payload still is */
    fresh_release();
    in.folder_wanted = false;
    folder[0].tmp_sha256[0] ^= 1;
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(plan.verdict, FS_GM9_V_OK);
    /* folder wanted, but the release has none */
    setup();
    seal();
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(plan.verdict, FS_GM9_V_MISSING);
    CHECK_EQ_STR(plan.bad, "gm9/");
}

/* ---- destinations ---- */

static void test_destinations(void)
{
    fresh_release();
    snprintf(in.payload_dest, sizeof(in.payload_dest), "/boot.firm");
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(plan.verdict, FS_GM9_V_BAD_DEST);
    CHECK_EQ_INT(plan.n, 0);

    fresh_release();
    snprintf(in.payload_dest, sizeof(in.payload_dest), "sdmc:/luma/../GodMode9.firm");
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(plan.verdict, FS_GM9_V_BAD_DEST);

    fresh_release();
    snprintf(in.folder_dest, sizeof(in.folder_dest), "/rw/gm9");
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(plan.verdict, FS_GM9_V_BAD_DEST);
    /* a bad folder path does not matter when the folder is not wanted */
    in.folder_wanted = false;
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(plan.verdict, FS_GM9_V_OK);

    /* a release file that would land on the payload */
    fresh_release();
    snprintf(in.folder_dest, sizeof(in.folder_dest), "sdmc:/luma");
    snprintf(folder[0].rel, sizeof(folder[0].rel), "payloads/GodMode9.firm");
    seal();
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(plan.verdict, FS_GM9_V_BAD_DEST);
    /* ... also with another capitalisation (FAT does not care) */
    snprintf(folder[0].rel, sizeof(folder[0].rel), "payloads/godmode9.FIRM");
    seal();
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(plan.verdict, FS_GM9_V_BAD_DEST);

    /* a release path that is not a plain relative path */
    static const char *const bad[] = {"../x.gm9", "/x.gm9", "a/../../x.gm9", "a\\b.gm9", "c:x", ""};
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
        fresh_release();
        snprintf(folder[0].rel, sizeof(folder[0].rel), "%s", bad[i]);
        seal();
        fs_gm9_plan_build(&in, &plan);
        CHECK_EQ_INT(plan.verdict, FS_GM9_V_BAD_DEST);
    }

    /* two release files with one destination, or one that is the other's .new */
    fresh_release();
    snprintf(folder[1].rel, sizeof(folder[1].rel), "SCRIPTS/alpha.gm9");
    seal();
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(plan.verdict, FS_GM9_V_BAD_DEST);
    fresh_release();
    snprintf(folder[1].rel, sizeof(folder[1].rel), "scripts/alpha.gm9.new");
    seal();
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(plan.verdict, FS_GM9_V_BAD_DEST);

    /* a destination too long once ".new" is added */
    char longrel[FS_PATH_MAX];
    memset(longrel, 'a', sizeof(longrel));
    longrel[233] = '\0'; /* "sdmc:/gm9/" + 233 = 243 characters, 255 with ".new.bak.old" (the longest name the safe write derives) */
    fresh_release();
    snprintf(folder[0].rel, sizeof(folder[0].rel), "%s", longrel);
    seal();
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(plan.verdict, FS_GM9_V_OK);
    longrel[233] = 'a';
    longrel[234] = '\0'; /* 244 characters: the file fits, its .new.bak.old would not, and the plan does not depend on the SD */
    fresh_release();
    snprintf(folder[0].rel, sizeof(folder[0].rel), "%s", longrel);
    seal();
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(plan.verdict, FS_GM9_V_BAD_DEST);
}

static void test_too_many_files(void)
{
    static fs_gm9_file_in many[FS_GM9_MAX_FOLDER + 1];
    setup();
    in.folder = many;
    in.nfolder = FS_GM9_MAX_FOLDER + 1;
    for (size_t i = 0; i < in.nfolder; i++) {
        snprintf(many[i].rel, sizeof(many[i].rel), "f%03zu.gm9", i);
        many[i].present = true;
    }
    uint8_t h[32] = {0};
    fs_marker_init(&marker, "gm9", in.tag);
    fs_marker_add(&marker, "GodMode9.firm", h);
    in.marker = &marker;
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(plan.verdict, FS_GM9_V_TOO_MANY);
    CHECK_EQ_INT(plan.n, 0);
}

/* ---- re-check right before a write ---- */

static void test_dest_unchanged(void)
{
    fs_gm9_step s;
    memset(&s, 0, sizeof(s));
    /* planned as "not there" */
    CHECK(fs_gm9_dest_unchanged(&s, false, NULL));
    CHECK(!fs_gm9_dest_unchanged(&s, true, NULL));
    uint8_t h[32] = {7};
    CHECK(!fs_gm9_dest_unchanged(&s, true, h));
    /* planned over an existing file */
    s.old_exists = true;
    memcpy(s.old_sha256, h, 32);
    CHECK(fs_gm9_dest_unchanged(&s, true, h));
    uint8_t other[32] = {8};
    CHECK(!fs_gm9_dest_unchanged(&s, true, other));
    CHECK(!fs_gm9_dest_unchanged(&s, true, NULL)); /* unreadable counts as changed */
    CHECK(!fs_gm9_dest_unchanged(&s, false, NULL)); /* it vanished */
}

/* ---- state.json ---- */

static void test_record_state_release_hashes(void)
{
    setup();
    add("scripts/alpha.gm9", "alpha-v2", "alpha-user", NULL); /* the user changed it: conflict */
    add("scripts/beta.gm9", "beta-v2", "beta-v1", NULL);      /* untouched: overwritten */
    add("scripts/gamma.gm9", "gamma-v2", NULL, NULL);          /* new: copied */
    prev_has("scripts/alpha.gm9", "alpha-v1");
    prev_has("scripts/beta.gm9", "beta-v1");
    prev_has("scripts/old.gm9", "gamma-v1"); /* left the release */
    seal();
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(plan.verdict, FS_GM9_V_OK);

    static fs_state_t st;
    fs_state_init(&st);
    CHECK(fs_gm9_record_state(&st, "v2.2.3", &plan, plan.n));
    CHECK_EQ_STR(st.gm9.tag, "v2.2.3");
    /* the RELEASE hashes: alpha is recorded as the release's v2, not as the user's file and not as the .new */
    CHECK_EQ_INT(st.ngm9_release, 3);
    const uint8_t *h = fs_state_gm9_release_hash(&st, "scripts/alpha.gm9");
    CHECK(h != NULL);
    if (h != NULL) {
        CHECK_HASH(h, SHA_ALPHA_V2);
    }
    CHECK(fs_state_gm9_release_hash(&st, "scripts/beta.gm9") != NULL);
    CHECK_HASH(fs_state_gm9_release_hash(&st, "scripts/beta.gm9"), SHA_BETA_V2);
    CHECK_HASH(fs_state_gm9_release_hash(&st, "scripts/gamma.gm9"), SHA_GAMMA_V2);
    CHECK(fs_state_gm9_release_hash(&st, "scripts/old.gm9") == NULL); /* left the release: not tracked (the file stays on the SD) */
    /* gm9.files: every file left under gm9/ (the .new of the conflict by its own path) and the payload */
    CHECK_EQ_INT(st.gm9.nfiles, 4);
    CHECK_EQ_STR(st.gm9.files[0].path, "sdmc:/gm9/scripts/alpha.gm9.new");
    CHECK_HASH(st.gm9.files[0].sha256, SHA_ALPHA_V2);
    CHECK_EQ_STR(st.gm9.files[1].path, "sdmc:/gm9/scripts/beta.gm9");
    CHECK_EQ_STR(st.gm9.files[3].path, "sdmc:/luma/payloads/GodMode9.firm");
    CHECK_HASH(st.gm9.files[3].sha256, SHA_FIRM_223);

    /* a plan that is not what fs_gm9_plan_build makes is refused whole, the state untouched */
    fs_gm9_plan bad = plan;
    snprintf(bad.steps[0].dest, sizeof(bad.steps[0].dest), "/rw/luma/payloads/x");
    CHECK(!fs_gm9_record_state(&st, "v9", &bad, bad.n));
    bad = plan;
    snprintf(bad.steps[1].rel, sizeof(bad.steps[1].rel), "../x");
    CHECK(!fs_gm9_record_state(&st, "v9", &bad, bad.n));
    CHECK_EQ_STR(st.gm9.tag, "v2.2.3");
    CHECK_EQ_INT(st.ngm9_release, 3);

    /* it survives serialisation */
    char *json = fs_state_serialize(&st);
    static fs_state_t back;
    char err[200];
    CHECK(json != NULL && fs_state_parse(json, FS_LANG_EN, &back, err, sizeof(err)));
    CHECK(fs_state_gm9_release_hash(&back, "scripts/alpha.gm9") != NULL);
    free(json);
}

static void test_record_state_partial(void)
{
    setup();
    add("scripts/alpha.gm9", "alpha-v2", "alpha-v1", NULL);
    add("scripts/beta.gm9", "beta-v2", "beta-v1", NULL);
    add("scripts/gamma.gm9", "gamma-v2", "gamma-v1", NULL);
    prev_has("scripts/alpha.gm9", "alpha-v1");
    prev_has("scripts/beta.gm9", "beta-v1");
    prev_has("scripts/gamma.gm9", "gamma-v1");
    seal();
    fs_gm9_plan_build(&in, &plan);
    static fs_state_t st;
    fs_state_init(&st);
    memcpy(st.gm9_release, prev.gm9_release, sizeof(prev.gm9_release[0]) * 3);
    st.ngm9_release = 3;
    snprintf(st.gm9.tag, sizeof(st.gm9.tag), "v2.2.2");
    /* the install stopped at step 1 (beta): only alpha was written */
    CHECK(fs_gm9_record_state(&st, "v2.2.3", &plan, 1));
    CHECK_EQ_INT(st.ngm9_release, 3);
    CHECK_HASH(fs_state_gm9_release_hash(&st, "scripts/alpha.gm9"), SHA_ALPHA_V2);
    CHECK_HASH(fs_state_gm9_release_hash(&st, "scripts/beta.gm9"), SHA_BETA_V1); /* not reached: still the old release's */
    CHECK_HASH(fs_state_gm9_release_hash(&st, "scripts/gamma.gm9"), SHA_GAMMA_V1);
    CHECK_EQ_STR(st.gm9.tag, "v2.2.2"); /* the payload was not written: still the old tag */
    /* with no previous state a file not reached has no entry at all */
    static fs_state_t st2;
    fs_state_init(&st2);
    CHECK(fs_gm9_record_state(&st2, "v2.2.3", &plan, 2));
    CHECK_EQ_INT(st2.ngm9_release, 2);
    CHECK(fs_state_gm9_release_hash(&st2, "scripts/gamma.gm9") == NULL);
    CHECK_EQ_STR(st2.gm9.tag, "");
}

static void test_record_state_folder_off_and_refusals(void)
{
    fresh_release();
    in.folder_wanted = false;
    fs_gm9_plan_build(&in, &plan);
    static fs_state_t st;
    fs_state_init(&st);
    snprintf(st.gm9_release[0].path, sizeof(st.gm9_release[0].path), "scripts/keep.gm9");
    st.ngm9_release = 1;
    CHECK(fs_gm9_record_state(&st, "v2.2.3", &plan, plan.n));
    CHECK_EQ_INT(st.ngm9_release, 1); /* the folder was not touched: its record is not either */
    CHECK_EQ_STR(st.gm9_release[0].path, "scripts/keep.gm9");
    CHECK_EQ_INT(st.gm9.nfiles, 1);
    CHECK_EQ_STR(st.gm9.files[0].path, "sdmc:/luma/payloads/GodMode9.firm");

    /* refusals leave the state exactly as it was */
    fresh_release();
    fs_gm9_plan_build(&in, &plan);
    fs_state_init(&st);
    snprintf(st.gm9.tag, sizeof(st.gm9.tag), "v1");
    CHECK(!fs_gm9_record_state(&st, "v2.2.3", &plan, 0));
    CHECK(!fs_gm9_record_state(&st, "v2.2.3", &plan, plan.n + 1));
    CHECK(!fs_gm9_record_state(&st, NULL, &plan, plan.n));
    char longtag[64];
    memset(longtag, 'x', sizeof(longtag) - 1);
    longtag[sizeof(longtag) - 1] = '\0';
    CHECK(!fs_gm9_record_state(&st, longtag, &plan, plan.n));
    CHECK_EQ_STR(st.gm9.tag, "v1");
    CHECK_EQ_INT(st.ngm9_release, 0);
    CHECK_EQ_INT(st.gm9.nfiles, 0);
    /* a plan that is not OK records nothing */
    fresh_release();
    in.marker = NULL;
    fs_gm9_plan_build(&in, &plan);
    CHECK(!fs_gm9_record_state(&st, "v2.2.3", &plan, 1));
}

/* ---- the words ---- */

static void test_messages(void)
{
    for (int v = FS_GM9_V_NOTHING; v <= FS_GM9_V_NOT_GM9; v++) {
        const char *en = fs_gm9_verdict_message((fs_gm9_verdict)v, FS_LANG_EN);
        const char *es = fs_gm9_verdict_message((fs_gm9_verdict)v, FS_LANG_ES);
        CHECK(en[0] != '\0' && es[0] != '\0');
        CHECK(strcmp(en, es) != 0);
        CHECK(strlen(en) <= 64);
        CHECK(strlen(es) <= 68);
    }
    CHECK_EQ_STR(fs_gm9_verdict_message(FS_GM9_V_OK, FS_LANG_EN), "");
    for (int a = FS_GM9_ASK_TAG_UNPARSED; a <= FS_GM9_ASK_OLDER_THAN_SD; a++) {
        CHECK(fs_gm9_ask_message((fs_gm9_ask)a, FS_LANG_EN)[0] != '\0');
        CHECK(strcmp(fs_gm9_ask_message((fs_gm9_ask)a, FS_LANG_EN), fs_gm9_ask_message((fs_gm9_ask)a, FS_LANG_ES)) != 0);
    }
    CHECK_EQ_STR(fs_gm9_ask_message(FS_GM9_ASK_NONE, FS_LANG_EN), "");
    CHECK_EQ_STR(fs_gm9_verdict_message(FS_GM9_V_NOT_GM9, FS_LANG_EN), "The SD payload is not GodMode9: it is left as it is.");

    fresh_release();
    in.tag = "v2.2.9";
    seal();
    sd_payload("2.2.2", 0);
    fs_gm9_plan_build(&in, &plan);
    char q[300];
    fs_gm9_ask_text(&plan, FS_LANG_EN, q, sizeof(q));
    CHECK_EQ_STR(q, "The release tag says v2.2.9 but the GodMode9.firm inside is v2.2.3. Install anyway?");
    fs_gm9_ask_text(&plan, FS_LANG_ES, q, sizeof(q));
    CHECK_EQ_STR(q, "La etiqueta dice v2.2.9 pero el GodMode9.firm de dentro es v2.2.3. ¿Instalar igualmente?");
    fresh_release();
    sd_payload("2.3.0", 0);
    fs_gm9_plan_build(&in, &plan);
    fs_gm9_ask_text(&plan, FS_LANG_EN, q, sizeof(q));
    CHECK_EQ_STR(q, "This is OLDER than the GodMode9 on the SD. Downgrade anyway?");
}

/* ---- a user's own .tmp / .bak / .bak.old / .new in gm9/ is never rotated, replaced or removed ---- */

static fs_gm9_file_in *folder_of(const char *rel)
{
    for (size_t i = 0; i < nf; i++) {
        if (strcmp(folder[i].rel, rel) == 0) {
            return &folder[i];
        }
    }
    return NULL;
}

static fs_gm9_aux_in *aux_dest_of(const char *rel) { return &folder_of(rel)->aux_dest; }
static fs_gm9_aux_in *aux_new_of(const char *rel) { return &folder_of(rel)->aux_new; }

/* alpha overwrites (untouched on the SD), beta is a conflict, gamma is copied; one line each for the three rows. */
static void rows3(void)
{
    setup();
    add("scripts/alpha.gm9", "alpha-v2", "alpha-v1", NULL);
    add("scripts/beta.gm9", "beta-v2", "beta-user", NULL);
    add("scripts/gamma.gm9", "gamma-v2", NULL, NULL);
    prev_has("scripts/alpha.gm9", "alpha-v1");
    prev_has("scripts/beta.gm9", "beta-v1");
    seal();
}

static void test_block_tmp_and_bak_old(void)
{
    rows3();
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(plan.n_blocked, 0);
    CHECK_EQ_INT(plan.n_overwrite + plan.n_conflict + plan.n_copy, 3);
    /* alpha.gm9.tmp is there: the overwrite would remove it */
    aux_dest_of("scripts/alpha.gm9")->tmp = true;
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(plan.verdict, FS_GM9_V_OK);
    const fs_gm9_step *a = step_of("scripts/alpha.gm9");
    CHECK_EQ_INT(a->block, FS_GM9_BLOCK_TMP);
    CHECK(!a->write);
    CHECK_EQ_INT(plan.n_blocked, 1);
    CHECK_EQ_INT(plan.n_overwrite, 0); /* a blocked file is counted once, as blocked */
    CHECK_EQ_INT(plan.n_conflict, 1);
    CHECK_EQ_INT(plan.n_copy, 1);
    CHECK(step_of("scripts/beta.gm9")->write && step_of("scripts/gamma.gm9")->write); /* the others go on */
    CHECK(fs_gm9_step_conflicts(a));
    /* bak.old, on the copy row */
    rows3();
    aux_dest_of("scripts/gamma.gm9")->bak_old = true;
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(step_of("scripts/gamma.gm9")->block, FS_GM9_BLOCK_BAK_OLD);
    CHECK(!step_of("scripts/gamma.gm9")->write);
    CHECK_EQ_INT(plan.n_copy, 0);
    CHECK_EQ_INT(plan.n_blocked, 1);
    /* the .tmp beside the .new matters for a conflict, the one beside the file does not */
    rows3();
    aux_dest_of("scripts/beta.gm9")->tmp = true;
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(step_of("scripts/beta.gm9")->block, FS_GM9_BLOCK_NONE);
    aux_new_of("scripts/beta.gm9")->tmp = true;
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(step_of("scripts/beta.gm9")->block, FS_GM9_BLOCK_TMP);
    /* a file that is not written (identical) is never blocked */
    setup();
    add("scripts/alpha.gm9", "alpha-v2", "alpha-v2", NULL);
    aux_dest_of("scripts/alpha.gm9")->tmp = true;
    aux_dest_of("scripts/alpha.gm9")->bak_old = true;
    aux_dest_of("scripts/alpha.gm9")->bak = true;
    seal();
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(step_of("scripts/alpha.gm9")->block, FS_GM9_BLOCK_NONE);
    CHECK_EQ_INT(plan.n_skip, 1);
    CHECK_EQ_INT(plan.n_blocked, 0);
}

static void test_block_bak_needs_the_recorded_hash(void)
{
    /* a .bak with no record, or with another hash, is the user's */
    rows3();
    fs_gm9_aux_in *x = aux_dest_of("scripts/alpha.gm9");
    x->bak = true;
    sha_of("what FirmSync made", x->bak_sha256);
    in.prev = NULL;
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(step_of("scripts/alpha.gm9")->action, FS_GM9_WRITE_NEW); /* no previous state: a conflict, so its .new is the target */
    CHECK_EQ_INT(step_of("scripts/alpha.gm9")->block, FS_GM9_BLOCK_NONE);  /* and a .bak beside the file is not touched */
    rows3();
    x = aux_dest_of("scripts/alpha.gm9");
    x->bak = true;
    sha_of("what FirmSync made", x->bak_sha256);
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(step_of("scripts/alpha.gm9")->block, FS_GM9_BLOCK_BAK); /* state.json has no record of this .bak */
    CHECK(!step_of("scripts/alpha.gm9")->write);
    prev_aux("sdmc:/gm9/scripts/alpha.gm9.bak", "something else");
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(step_of("scripts/alpha.gm9")->block, FS_GM9_BLOCK_BAK); /* recorded, but another file now */
    prev_aux("sdmc:/gm9/scripts/alpha.gm9.bak", "what FirmSync made");
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(step_of("scripts/alpha.gm9")->block, FS_GM9_BLOCK_NONE); /* the recorded one: it may be rotated */
    CHECK(step_of("scripts/alpha.gm9")->write);
    CHECK_EQ_INT(plan.n_overwrite, 1);
    /* the .bak of a .new is checked under its own name */
    rows3();
    x = aux_new_of("scripts/beta.gm9");
    x->bak = true;
    sha_of("a user's file", x->bak_sha256);
    prev_aux("sdmc:/gm9/scripts/beta.gm9.bak", "a user's file"); /* the record for the OTHER target does not count */
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(step_of("scripts/beta.gm9")->block, FS_GM9_BLOCK_BAK);
    prev_aux("sdmc:/gm9/scripts/beta.gm9.new.bak", "a user's file");
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(step_of("scripts/beta.gm9")->block, FS_GM9_BLOCK_NONE);
}

static void test_block_new_edited_by_the_user(void)
{
    /* beta.gm9.new exists with a hash that is not the one FirmSync recorded: the user edited it */
    setup();
    add("scripts/beta.gm9", "beta-v2", "beta-user", "beta-user-notes");
    prev_has("scripts/beta.gm9", "beta-v1");
    seal();
    fs_gm9_plan_build(&in, &plan);
    const fs_gm9_step *b = step_of("scripts/beta.gm9");
    CHECK_EQ_INT(b->block, FS_GM9_BLOCK_NEW_EDITED); /* no record at all */
    CHECK(!b->write);
    CHECK_EQ_INT(plan.n_blocked, 1);
    CHECK_EQ_INT(plan.n_conflict, 0);
    prev_aux("sdmc:/gm9/scripts/beta.gm9.new", "beta-v1");
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(step_of("scripts/beta.gm9")->block, FS_GM9_BLOCK_NEW_EDITED); /* recorded another content */
    prev_aux("sdmc:/gm9/scripts/beta.gm9.new", "beta-user-notes");
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(step_of("scripts/beta.gm9")->block, FS_GM9_BLOCK_NONE); /* the one FirmSync made, untouched */
    CHECK(step_of("scripts/beta.gm9")->write);
    CHECK_EQ_INT(plan.n_conflict, 1);
    /* already the release's bytes: nothing to write, nothing to protect */
    setup();
    add("scripts/beta.gm9", "beta-v2", "beta-user", "beta-v2");
    prev_has("scripts/beta.gm9", "beta-v1");
    seal();
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(step_of("scripts/beta.gm9")->block, FS_GM9_BLOCK_NONE);
    CHECK_EQ_INT(plan.n_blocked, 0);
}

static void test_blocked_files_alone_are_not_nothing(void)
{
    /* everything else identical: the plan has no write, but a blocked file is news, so it is not NOTHING */
    setup();
    add("scripts/alpha.gm9", "alpha-v2", "alpha-v2", NULL);
    add("scripts/beta.gm9", "beta-v2", "beta-v1", NULL);
    prev_has("scripts/beta.gm9", "beta-v1");
    aux_dest_of("scripts/beta.gm9")->tmp = true;
    in.payload_sd_exists = true;
    fs_sha256(firm, firm_len, in.payload_sd_sha256);
    in.sd_is_gm9 = true;
    fs_version_parse("2.2.3", &in.sd_version);
    seal();
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(plan.verdict, FS_GM9_V_OK);
    CHECK_EQ_INT(plan.n_blocked, 1);
    CHECK_EQ_INT(fs_gm9_plan_writes(&plan), 0);
    /* and without the blocked file it is NOTHING */
    aux_dest_of("scripts/beta.gm9")->tmp = false;
    setup();
    add("scripts/alpha.gm9", "alpha-v2", "alpha-v2", NULL);
    in.payload_sd_exists = true;
    fs_sha256(firm, firm_len, in.payload_sd_sha256);
    in.sd_is_gm9 = true;
    fs_version_parse("2.2.3", &in.sd_version);
    seal();
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(plan.verdict, FS_GM9_V_NOTHING);
}

static void test_check_target_directly(void)
{
    fs_gm9_step s;
    memset(&s, 0, sizeof(s));
    snprintf(s.dest, sizeof(s.dest), "sdmc:/gm9/a.gm9");
    s.action = FS_GM9_OVERWRITE;
    s.write = true;
    s.old_exists = true;
    sha_of("old", s.old_sha256);
    fs_gm9_facts now;
    memset(&now, 0, sizeof(now));
    now.exists = true;
    now.have_sha = true;
    sha_of("old", now.sha256);
    fs_gm9_block why = FS_GM9_BLOCK_TMP;
    CHECK_EQ_INT(fs_gm9_check_target(&s, &now, NULL, &why), FS_GM9_T_OK);
    CHECK_EQ_INT(why, FS_GM9_BLOCK_NONE);
    /* the target changed, vanished or could not be read: CHANGED comes before any block */
    now.aux.tmp = true;
    sha_of("edited", now.sha256);
    CHECK_EQ_INT(fs_gm9_check_target(&s, &now, NULL, &why), FS_GM9_T_CHANGED);
    sha_of("old", now.sha256);
    now.have_sha = false;
    CHECK_EQ_INT(fs_gm9_check_target(&s, &now, NULL, &why), FS_GM9_T_CHANGED);
    now.have_sha = true;
    now.exists = false;
    CHECK_EQ_INT(fs_gm9_check_target(&s, &now, NULL, &why), FS_GM9_T_CHANGED);
    now.exists = true;
    /* a block names its reason; the first of tmp, bak.old, bak, edited .new wins */
    CHECK_EQ_INT(fs_gm9_check_target(&s, &now, NULL, &why), FS_GM9_T_BLOCKED);
    CHECK_EQ_INT(why, FS_GM9_BLOCK_TMP);
    now.aux.tmp = false;
    now.aux.bak_old = true;
    CHECK_EQ_INT(fs_gm9_check_target(&s, &now, NULL, &why), FS_GM9_T_BLOCKED);
    CHECK_EQ_INT(why, FS_GM9_BLOCK_BAK_OLD);
    now.aux.bak_old = false;
    now.aux.bak = true;
    sha_of("bak", now.aux.bak_sha256);
    CHECK_EQ_INT(fs_gm9_check_target(&s, &now, NULL, &why), FS_GM9_T_BLOCKED);
    CHECK_EQ_INT(why, FS_GM9_BLOCK_BAK);
    fs_state_t st;
    fs_state_init(&st);
    uint8_t h[32];
    sha_of("bak", h);
    CHECK(fs_state_set_gm9_aux(&st, "sdmc:/gm9/a.gm9.bak", h));
    CHECK_EQ_INT(fs_gm9_check_target(&s, &now, &st, &why), FS_GM9_T_OK);
    /* an edited .new: the target is the .new itself */
    s.action = FS_GM9_WRITE_NEW;
    snprintf(s.dest, sizeof(s.dest), "sdmc:/gm9/a.gm9.new");
    now.aux.bak = false;
    CHECK_EQ_INT(fs_gm9_check_target(&s, &now, &st, &why), FS_GM9_T_BLOCKED);
    CHECK_EQ_INT(why, FS_GM9_BLOCK_NEW_EDITED);
    sha_of("old", h);
    CHECK(fs_state_set_gm9_aux(&st, "sdmc:/gm9/a.gm9.new", h));
    CHECK_EQ_INT(fs_gm9_check_target(&s, &now, &st, &why), FS_GM9_T_OK);
    /* a .new target that does not exist yet has nothing to protect */
    s.old_exists = false;
    now.exists = false;
    fs_state_init(&st);
    CHECK_EQ_INT(fs_gm9_check_target(&s, &now, &st, &why), FS_GM9_T_OK);
    /* the payload: the destination check only, never a block */
    s.is_payload = true;
    s.action = FS_GM9_OVERWRITE;
    s.old_exists = true;
    now.exists = true;
    now.aux.tmp = true;
    now.aux.bak_old = true;
    CHECK_EQ_INT(fs_gm9_check_target(&s, &now, NULL, &why), FS_GM9_T_OK);
    sha_of("other", now.sha256);
    CHECK_EQ_INT(fs_gm9_check_target(&s, &now, NULL, &why), FS_GM9_T_CHANGED);
}

static void test_block_paths_and_texts(void)
{
    fs_gm9_step s;
    memset(&s, 0, sizeof(s));
    snprintf(s.rel, sizeof(s.rel), "scripts/a.gm9");
    snprintf(s.dest, sizeof(s.dest), "sdmc:/gm9/scripts/a.gm9");
    char path[300], text[400];
    CHECK(!fs_gm9_block_path(&s, path, sizeof(path))); /* not blocked: no path */
    s.block = FS_GM9_BLOCK_TMP;
    CHECK(fs_gm9_block_path(&s, path, sizeof(path)));
    CHECK_EQ_STR(path, "sdmc:/gm9/scripts/a.gm9.tmp");
    s.block = FS_GM9_BLOCK_BAK_OLD;
    CHECK(fs_gm9_block_path(&s, path, sizeof(path)));
    CHECK_EQ_STR(path, "sdmc:/gm9/scripts/a.gm9.bak.old");
    s.block = FS_GM9_BLOCK_BAK;
    CHECK(fs_gm9_block_path(&s, path, sizeof(path)));
    CHECK_EQ_STR(path, "sdmc:/gm9/scripts/a.gm9.bak");
    char tiny[8];
    CHECK(!fs_gm9_block_path(&s, tiny, sizeof(tiny)));
    s.block = FS_GM9_BLOCK_NEW_EDITED;
    snprintf(s.dest, sizeof(s.dest), "sdmc:/gm9/scripts/a.gm9.new");
    CHECK(fs_gm9_block_path(&s, path, sizeof(path)));
    CHECK_EQ_STR(path, "sdmc:/gm9/scripts/a.gm9.new");

    fs_gm9_conflict_text(&s, FS_LANG_EN, text, sizeof(text));
    CHECK_EQ_STR(text, "gm9/scripts/a.gm9 not written: sdmc:/gm9/scripts/a.gm9.new is not the .new FirmSync made. Rename or move it, then update again");
    fs_gm9_conflict_text(&s, FS_LANG_ES, text, sizeof(text));
    CHECK_EQ_STR(text, "gm9/scripts/a.gm9 no se escribió: sdmc:/gm9/scripts/a.gm9.new no es el .new que hizo FirmSync. Renómbralo o muévelo y actualiza de nuevo");
    s.block = FS_GM9_BLOCK_BAK;
    snprintf(s.dest, sizeof(s.dest), "sdmc:/gm9/scripts/a.gm9");
    fs_gm9_conflict_text(&s, FS_LANG_EN, text, sizeof(text));
    CHECK_EQ_STR(text, "gm9/scripts/a.gm9 not written: sdmc:/gm9/scripts/a.gm9.bak is not a backup FirmSync made. Rename or move it, then update again");
    fs_gm9_conflict_text(&s, FS_LANG_ES, text, sizeof(text));
    CHECK_EQ_STR(text, "gm9/scripts/a.gm9 no se escribió: sdmc:/gm9/scripts/a.gm9.bak no es una copia que hizo FirmSync. Renómbrala o muévela y actualiza de nuevo");
    /* a plain conflict (.new written) and the rows that are no conflict */
    s.block = FS_GM9_BLOCK_NONE;
    s.action = FS_GM9_WRITE_NEW;
    snprintf(s.dest, sizeof(s.dest), "sdmc:/gm9/scripts/a.gm9.new");
    fs_gm9_conflict_text(&s, FS_LANG_EN, text, sizeof(text));
    CHECK_EQ_STR(text, "gm9/scripts/a.gm9 was changed (or has no record): kept; the release's version is sdmc:/gm9/scripts/a.gm9.new");
    CHECK(fs_gm9_step_conflicts(&s));
    s.action = FS_GM9_COPY;
    fs_gm9_conflict_text(&s, FS_LANG_EN, text, sizeof(text));
    CHECK_EQ_STR(text, "");
    CHECK(!fs_gm9_step_conflicts(&s));
    s.is_payload = true;
    s.block = FS_GM9_BLOCK_TMP;
    CHECK(!fs_gm9_step_conflicts(&s)); /* the payload is not a gm9/ conflict */
}

static void test_derived_names_clash(void)
{
    /* one file's .tmp, .bak, .bak.old or .new.bak is another file's destination: refused, as the .new case is */
    static const char *const clash[] = {"scripts/alpha.gm9.tmp", "scripts/alpha.gm9.bak", "scripts/alpha.gm9.bak.old",
                                        "scripts/alpha.gm9.new.tmp", "scripts/alpha.gm9.new.bak", "scripts/alpha.gm9.new.bak.old",
                                        "SCRIPTS/ALPHA.GM9.BAK"};
    for (size_t i = 0; i < sizeof(clash) / sizeof(clash[0]); i++) {
        fresh_release();
        snprintf(folder[1].rel, sizeof(folder[1].rel), "%s", clash[i]);
        seal();
        fs_gm9_plan_build(&in, &plan);
        CHECK_EQ_INT(plan.verdict, FS_GM9_V_BAD_DEST);
        /* and the other way round: the first file is the second's derived name */
        fresh_release();
        snprintf(folder[0].rel, sizeof(folder[0].rel), "%s", clash[i]);
        snprintf(folder[1].rel, sizeof(folder[1].rel), "scripts/alpha.gm9");
        seal();
        fs_gm9_plan_build(&in, &plan);
        CHECK_EQ_INT(plan.verdict, FS_GM9_V_BAD_DEST);
    }
    /* the payload path against a gm9/ file's derived name */
    fresh_release();
    snprintf(in.payload_dest, sizeof(in.payload_dest), "sdmc:/gm9/scripts/alpha.gm9.bak");
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(plan.verdict, FS_GM9_V_BAD_DEST);
    fresh_release();
    snprintf(in.payload_dest, sizeof(in.payload_dest), "sdmc:/gm9/scripts/alpha.gm9.new.tmp");
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(plan.verdict, FS_GM9_V_BAD_DEST);
    /* names that only look alike are fine */
    fresh_release();
    snprintf(folder[1].rel, sizeof(folder[1].rel), "scripts/alpha.gm9.bakery");
    seal();
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(plan.verdict, FS_GM9_V_OK);
}

static void test_tilde_digit_is_refused(void)
{
    /* a FAT short-name alias such as PROGRA~1 may be another file: the marker is refused, as the extras refuse it */
    fresh_release();
    snprintf(folder[1].rel, sizeof(folder[1].rel), "scripts/BETA~1.gm9");
    seal();
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(plan.verdict, FS_GM9_V_MARKER_EXTRA);
    CHECK_EQ_STR(plan.bad, "gm9/scripts/BETA~1.gm9");
    fresh_release();
    snprintf(folder[1].rel, sizeof(folder[1].rel), "dir~7/beta.gm9");
    seal();
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(plan.verdict, FS_GM9_V_MARKER_EXTRA);
    /* a "~" with no digit after it is an ordinary character */
    fresh_release();
    snprintf(folder[1].rel, sizeof(folder[1].rel), "scripts/beta~x.gm9");
    seal();
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(plan.verdict, FS_GM9_V_OK);
    fresh_release();
    snprintf(folder[1].rel, sizeof(folder[1].rel), "scripts/beta~");
    seal();
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(plan.verdict, FS_GM9_V_OK);
}

static void test_recognize_the_sd_payload(void)
{
    static uint8_t buf[FIRM_CAP];
    fs_version_t v;
    size_t n = make_firm(buf, "2.2.3", 0);
    CHECK(fs_gm9_recognize(buf, n, &v));
    CHECK_EQ_INT(v.major, 2);
    CHECK_EQ_INT(v.patch, 3);
    CHECK(fs_gm9_recognize(buf, n, NULL));
    /* a valid FIRM with no GodMode9 text */
    n = make_firm(buf, NULL, 0);
    CHECK(!fs_gm9_recognize(buf, n, &v));
    /* NOT a FIRM, but it carries the text: not GodMode9 */
    static uint8_t junk[512];
    memset(junk, 0, sizeof(junk));
    memcpy(junk + 100, "GodMode9 v2.2.3", 15);
    CHECK(!fs_gm9_recognize(junk, sizeof(junk), &v));
    /* a FIRM that was cut short (the text is there, the image is not whole) */
    n = make_firm(buf, "2.2.3", 0);
    CHECK(!fs_gm9_recognize(buf, n - 1, &v));
    CHECK(!fs_gm9_recognize(buf, 0, &v));
    CHECK(!fs_gm9_recognize(NULL, 10, &v));
}

static void test_record_state_blocked_and_aux(void)
{
    static fs_state_t st;
    /* alpha: overwrite (its .bak is recorded), beta: conflict, no .new there before (.new recorded), gamma: copy (no aux),
     * delta: blocked (keeps the previous release hash, no aux, not in gm9.files) */
    setup();
    add("scripts/alpha.gm9", "alpha-v2", "alpha-v1", NULL);
    add("scripts/beta.gm9", "beta-v2", "beta-user", NULL);
    add("scripts/gamma.gm9", "gamma-v2", NULL, NULL);
    add("scripts/delta.gm9", "alpha-v1", "alpha-v2", NULL);
    prev_has("scripts/alpha.gm9", "alpha-v1");
    prev_has("scripts/beta.gm9", "beta-v1");
    prev_has("scripts/delta.gm9", "gamma-v1");
    prev_aux("sdmc:/gm9/scripts/other.gm9.bak", "keep me");
    aux_dest_of("scripts/delta.gm9")->tmp = true;
    folder[3].sd_exists = true;
    sha_of("gamma-v1", folder[3].sd_sha256);
    seal();
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(plan.verdict, FS_GM9_V_OK);
    CHECK_EQ_INT(plan.n_blocked, 1);
    fs_state_init(&st);
    memcpy(st.gm9_aux, prev.gm9_aux, sizeof(st.gm9_aux));
    st.ngm9_aux = prev.ngm9_aux;
    st.ngm9_release = prev.ngm9_release;
    memcpy(st.gm9_release, prev.gm9_release, sizeof(st.gm9_release));
    CHECK(fs_gm9_record_state(&st, "v2.2.3", &plan, plan.n));
    uint8_t h[32];
    const uint8_t *r = fs_state_gm9_aux_hash(&st, "sdmc:/gm9/scripts/alpha.gm9.bak");
    sha_of("alpha-v1", h);
    CHECK(r != NULL && memcmp(r, h, 32) == 0); /* the .bak holds what was replaced */
    r = fs_state_gm9_aux_hash(&st, "sdmc:/gm9/scripts/beta.gm9.new");
    sha_of("beta-v2", h);
    CHECK(r != NULL && memcmp(r, h, 32) == 0); /* the .new is the release's file */
    CHECK(fs_state_gm9_aux_hash(&st, "sdmc:/gm9/scripts/beta.gm9.new.bak") == NULL); /* nothing was rotated */
    CHECK(fs_state_gm9_aux_hash(&st, "sdmc:/gm9/scripts/gamma.gm9.bak") == NULL);
    CHECK(fs_state_gm9_aux_hash(&st, "sdmc:/gm9/scripts/delta.gm9.bak") == NULL);
    CHECK(fs_state_gm9_aux_hash(&st, "sdmc:/gm9/scripts/other.gm9.bak") != NULL); /* other entries stay */
    /* the blocked file keeps what was recorded before; it is not on the SD under the new release */
    CHECK_HASH(fs_state_gm9_release_hash(&st, "scripts/delta.gm9"), SHA_GAMMA_V1);
    CHECK_HASH(fs_state_gm9_release_hash(&st, "scripts/alpha.gm9"), SHA_ALPHA_V2);
    for (size_t i = 0; i < st.gm9.nfiles; i++) {
        CHECK(strstr(st.gm9.files[i].path, "delta") == NULL);
    }
    CHECK_EQ_INT(st.gm9.nfiles, 4); /* alpha, beta.new, gamma, payload */
    /* a partial record: steps not reached leave no aux */
    fs_state_init(&st);
    CHECK(fs_gm9_record_state(&st, "v2.2.3", &plan, 1));
    CHECK(fs_state_gm9_aux_hash(&st, "sdmc:/gm9/scripts/alpha.gm9.bak") != NULL);
    CHECK(fs_state_gm9_aux_hash(&st, "sdmc:/gm9/scripts/beta.gm9.new") == NULL);
    /* a .new that was already there with the release's bytes is FirmSync's too */
    setup();
    add("scripts/beta.gm9", "beta-v2", "beta-user", "beta-v2");
    prev_has("scripts/beta.gm9", "beta-v1");
    seal();
    fs_gm9_plan_build(&in, &plan);
    fs_state_init(&st);
    CHECK(fs_gm9_record_state(&st, "v2.2.3", &plan, plan.n));
    r = fs_state_gm9_aux_hash(&st, "sdmc:/gm9/scripts/beta.gm9.new");
    sha_of("beta-v2", h);
    CHECK(r != NULL && memcmp(r, h, 32) == 0);
    /* the aux list is full: refused whole, nothing changes */
    fs_state_init(&st);
    for (int i = 0; i < FS_STATE_MAX_FILES; i++) {
        char path[64];
        snprintf(path, sizeof(path), "sdmc:/x/f%d.bak", i);
        CHECK(fs_state_set_gm9_aux(&st, path, h));
    }
    st.ngm9_release = 0;
    CHECK(!fs_gm9_record_state(&st, "v2.2.3", &plan, plan.n));
    CHECK_EQ_STR(st.gm9.tag, "");
    CHECK_EQ_INT(st.ngm9_release, 0);
}

static void test_record_outcome(void)
{
    static fs_state_t st;
    setup();
    add("scripts/alpha.gm9", "alpha-v2", "alpha-v2", NULL);
    in.payload_sd_exists = true;
    fs_sha256(firm, firm_len, in.payload_sd_sha256);
    in.sd_is_gm9 = true;
    fs_version_parse("2.2.3", &in.sd_version);
    seal();
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(plan.verdict, FS_GM9_V_NOTHING);
    bool wanted = true;
    fs_state_init(&st);
    /* a dry run records nothing */
    CHECK(!fs_gm9_record_outcome(&st, "v2.2.3", &plan, true, plan.n, &wanted));
    CHECK(!wanted);
    CHECK_EQ_STR(st.gm9.tag, "");
    /* no step handled: nothing to record */
    CHECK(!fs_gm9_record_outcome(&st, "v2.2.3", &plan, false, 0, &wanted));
    CHECK(!wanted);
    /* NOTHING: the tag and the release's hashes are recorded, so the app stops offering it */
    CHECK(fs_gm9_record_outcome(&st, "v2.2.3", &plan, false, plan.n, &wanted));
    CHECK(wanted);
    CHECK_EQ_STR(st.gm9.tag, "v2.2.3");
    CHECK_HASH(fs_state_gm9_release_hash(&st, "scripts/alpha.gm9"), SHA_ALPHA_V2);
    CHECK_EQ_INT(st.gm9.nfiles, 2);
    /* a partial stop records the steps before the failed one and leaves the tag */
    rows3();
    fs_gm9_plan_build(&in, &plan);
    fs_state_init(&st);
    CHECK(fs_gm9_record_outcome(&st, "v2.2.3", &plan, false, 1, &wanted));
    CHECK(wanted);
    CHECK_EQ_STR(st.gm9.tag, "");
    CHECK_EQ_INT(st.ngm9_release, 1);
    /* a plan that cannot be recorded says so: wanted, but not made */
    CHECK(!fs_gm9_record_outcome(&st, NULL, &plan, false, 1, &wanted));
    CHECK(wanted);
}

/* Configurable paths, end to end: config.ini values reach the destinations the plan writes, through fs_gm9_input_from_config
 * (the function src/app.c calls); renamed payloads (start_GodMode9.firm, x_GodMode9.firm) and a moved gm9/ folder work, and what
 * must be refused still is. */
static void load_config(const char *text, fs_config_t *c)
{
    fs_config_error_t e;
    CHECK(fs_config_parse(text, strlen(text), FS_LANG_EN, c, &e));
}

static void test_configured_paths(void)
{
    static const char *payloads[] = {"sdmc:/luma/payloads/start_GodMode9.firm", "sdmc:/luma/payloads/x_GodMode9.firm",
                                     "sdmc:/backup/GM9.firm"};
    for (size_t k = 0; k < sizeof(payloads) / sizeof(payloads[0]); k++) {
        char text[256];
        snprintf(text, sizeof(text), "[godmode9]\nsd_payload_path = %s\ngm9_folder_path = sdmc:/tools/gm9/\n", payloads[k]);
        fs_config_t c;
        load_config(text, &c);
        fresh_release();
        fs_gm9_input_from_config(&in, &c);
        CHECK(in.folder_wanted);
        fs_gm9_plan_build(&in, &plan);
        CHECK_EQ_INT(plan.verdict, FS_GM9_V_OK);
        CHECK_EQ_STR(step_of("scripts/alpha.gm9")->dest, "sdmc:/tools/gm9/scripts/alpha.gm9"); /* trailing "/" dropped by the loader */
        const fs_gm9_step *ps = payload();
        CHECK_EQ_STR(ps->dest, payloads[k]); /* the payload, last, at the configured name and nowhere else */
        for (size_t i = 0; i < plan.n; i++) {
            CHECK(strcmp(plan.steps[i].dest, "sdmc:/luma/payloads/GodMode9.firm") != 0);
            CHECK(strncmp(plan.steps[i].dest, "sdmc:/gm9/", 10) != 0);
        }
    }
    /* update_gm9_folder = false: no gm9/ step at all, the payload still goes where configured */
    fs_config_t c;
    load_config("[godmode9]\nupdate_gm9_folder = false\nsd_payload_path = sdmc:/luma/payloads/start_GodMode9.firm\n", &c);
    fresh_release();
    fs_gm9_input_from_config(&in, &c);
    CHECK(!in.folder_wanted);
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(plan.n, 1);
    CHECK_EQ_STR(plan.steps[0].dest, "sdmc:/luma/payloads/start_GodMode9.firm");
    /* what the loader refuses never reaches a plan; what a caller could still pass, the plan refuses */
    fs_config_t bad;
    fs_config_error_t e;
    const char *refused[] = {"[godmode9]\nsd_payload_path = /boot.firm\n", "[godmode9]\nsd_payload_path = sdmc:/luma/payloads/GodMode9.bin\n",
                             "[godmode9]\ngm9_folder_path = /rw/gm9\n", "[godmode9]\ngm9_folder_path = sdmc:/\n",
                             "[godmode9]\nsd_payload_path = sdmc:/../x.firm\n"};
    for (size_t k = 0; k < sizeof(refused) / sizeof(refused[0]); k++) {
        CHECK(!fs_config_parse(refused[k], strlen(refused[k]), FS_LANG_EN, &bad, &e));
    }
    fresh_release();
    fs_gm9_input_from_config(&in, &c);
    snprintf(in.payload_dest, sizeof(in.payload_dest), "/rw/luma/payloads/GodMode9.firm"); /* a NAND path is no SD destination */
    fs_gm9_plan_build(&in, &plan);
    CHECK_EQ_INT(plan.verdict, FS_GM9_V_BAD_DEST);
}

int main(void)
{
    test_row_copy();
    test_row_overwrite_untouched();
    test_row_changed_by_user_is_a_conflict();
    test_row_no_previous_state_is_a_conflict();
    test_row_identical_is_skipped();
    test_conflict_with_an_older_new_file();
    test_a_file_that_left_the_release_is_kept();
    test_here_markers_are_ordinary_files();
    test_order_gm9_first_payload_last();
    test_all_rows_together();
    test_folder_switched_off();
    test_payload_install_and_identical();
    test_payload_overwrite_newer_asks_nothing();
    test_version_rules();
    test_not_gm9_payload_on_the_sd();
    test_new_payload_is_not_gm9();
    test_firm_and_sha_checks();
    test_marker_checks();
    test_marker_extra_entries_are_refused();
    test_marker_must_match_the_files();
    test_destinations();
    test_too_many_files();
    test_dest_unchanged();
    test_record_state_release_hashes();
    test_record_state_partial();
    test_record_state_folder_off_and_refusals();
    test_messages();
    test_block_tmp_and_bak_old();
    test_block_bak_needs_the_recorded_hash();
    test_configured_paths();
    test_block_new_edited_by_the_user();
    test_blocked_files_alone_are_not_nothing();
    test_check_target_directly();
    test_block_paths_and_texts();
    test_derived_names_clash();
    test_tilde_digit_is_refused();
    test_recognize_the_sd_payload();
    test_record_state_blocked_and_aux();
    test_record_outcome();
    return CHECK_DONE();
}
