#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "check.h"
#include "core/marker.h"

static void sha_of(uint8_t out[32], uint8_t seed)
{
    for (int i = 0; i < 32; i++) {
        out[i] = (uint8_t)(seed + i);
    }
}

static void test_round_trip(void)
{
    fs_ready_marker m, back;
    uint8_t a[32], b[32], c[32];
    sha_of(a, 1);
    sha_of(b, 50);
    sha_of(c, 99);
    CHECK(fs_marker_init(&m, "luma", "v13.5"));
    CHECK(fs_marker_add(&m, "boot.firm", a));
    CHECK(fs_marker_add(&m, "boot.3dsx", b));
    CHECK(fs_marker_add(&m, "config/ssl/cacert.pem", c));
    char *json = fs_marker_serialize(&m);
    CHECK(json != NULL);
    char err[200] = "";
    CHECK(fs_marker_parse(json, FS_LANG_EN, &back, err, sizeof(err)));
    CHECK_EQ_STR(back.component, "luma");
    CHECK_EQ_STR(back.tag, "v13.5");
    CHECK_EQ_INT(back.nfiles, 3);
    CHECK(memcmp(fs_marker_find(&back, "boot.firm"), a, 32) == 0);
    CHECK(memcmp(fs_marker_find(&back, "boot.3dsx"), b, 32) == 0);
    CHECK(memcmp(fs_marker_find(&back, "config/ssl/cacert.pem"), c, 32) == 0);
    CHECK(fs_marker_find(&back, "other") == NULL);
    free(json);
}

/* GodMode9's release keeps about 30 files and a marker lists them all: a full marker survives the JSON round trip. */
static void test_full_marker_round_trip(void)
{
    CHECK(FS_MARKER_MAX_FILES >= 128);
    fs_ready_marker *m = malloc(sizeof(*m)), *back = malloc(sizeof(*back));
    uint8_t h[32];
    CHECK(fs_marker_init(m, "gm9", "v2.2.3"));
    for (int i = 0; i < FS_MARKER_MAX_FILES; i++) {
        char n[48];
        snprintf(n, sizeof(n), "gm9/scripts/s%03d.gm9", i);
        sha_of(h, (uint8_t)i);
        CHECK(fs_marker_add(m, n, h));
    }
    CHECK(!fs_marker_add(m, "gm9/one-too-many", h));
    char *json = fs_marker_serialize(m);
    char err[200] = "";
    CHECK(json != NULL && fs_marker_parse(json, FS_LANG_EN, back, err, sizeof(err)));
    CHECK_EQ_INT(back->nfiles, FS_MARKER_MAX_FILES);
    sha_of(h, 77);
    CHECK(memcmp(fs_marker_find(back, "gm9/scripts/s077.gm9"), h, 32) == 0);
    free(json);
    free(m);
    free(back);
}

static void test_build_limits(void)
{
    fs_ready_marker m;
    uint8_t a[32];
    sha_of(a, 1);
    CHECK(!fs_marker_init(&m, "", "v1"));
    CHECK(!fs_marker_init(&m, "luma", ""));
    CHECK(!fs_marker_init(&m, NULL, "v1"));
    CHECK(!fs_marker_init(&m, "luma", "a\"b"));
    CHECK(!fs_marker_init(&m, "luma", "a b"));
    CHECK(!fs_marker_init(&m, "toolongcomponent", "v1"));
    char longtag[64];
    memset(longtag, 'x', sizeof(longtag) - 1);
    longtag[sizeof(longtag) - 1] = '\0';
    CHECK(!fs_marker_init(&m, "luma", longtag));
    CHECK(fs_marker_init(&m, "luma", "v1"));
    CHECK(!fs_marker_add(&m, "../boot.firm", a));
    CHECK(!fs_marker_add(&m, "/boot.firm", a));
    CHECK(!fs_marker_add(&m, NULL, a));
    CHECK(fs_marker_add(&m, "boot.firm", a));
    CHECK(!fs_marker_add(&m, "boot.firm", a)); /* no silent last-one-wins */
    for (int i = 0; i < FS_MARKER_MAX_FILES - 1; i++) {
        char n[16];
        snprintf(n, sizeof(n), "f%d", i);
        CHECK(fs_marker_add(&m, n, a));
    }
    CHECK(!fs_marker_add(&m, "one-too-many", a));
    /* an unset marker does not serialize */
    fs_ready_marker empty;
    memset(&empty, 0, sizeof(empty));
    CHECK(fs_marker_serialize(&empty) == NULL);
}

#define H64 "000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f"

static void test_parse_refusals(void)
{
    fs_ready_marker m;
    char err[200];
    const char *good = "{\"schema\":1,\"component\":\"luma\",\"tag\":\"v1\",\"files\":{\"boot.firm\":\"" H64 "\"}}";
    CHECK(fs_marker_parse(good, FS_LANG_EN, &m, err, sizeof(err)));
    static const char *const bad[] = {
        NULL,
        "",
        "not json",
        "[]",
        "{}",
        "{\"schema\":2,\"component\":\"luma\",\"tag\":\"v1\",\"files\":{}}",
        "{\"schema\":\"1\",\"component\":\"luma\",\"tag\":\"v1\",\"files\":{}}",
        "{\"component\":\"luma\",\"tag\":\"v1\",\"files\":{}}",
        "{\"schema\":1,\"tag\":\"v1\",\"files\":{}}",
        "{\"schema\":1,\"component\":\"luma\",\"files\":{}}",
        "{\"schema\":1,\"component\":\"luma\",\"tag\":\"v1\"}",
        "{\"schema\":1,\"component\":\"\",\"tag\":\"v1\",\"files\":{}}",
        "{\"schema\":1,\"component\":\"luma\",\"tag\":\"\",\"files\":{}}",
        "{\"schema\":1,\"component\":5,\"tag\":\"v1\",\"files\":{}}",
        "{\"schema\":1,\"component\":\"luma\",\"tag\":7,\"files\":{}}",
        "{\"schema\":1,\"component\":\"luma\",\"tag\":\"v1\",\"files\":[]}",
        "{\"schema\":1,\"component\":\"luma\",\"tag\":\"v1\",\"files\":{},\"extra\":1}",
        "{\"schema\":1,\"schema\":1,\"component\":\"luma\",\"tag\":\"v1\",\"files\":{}}",
        "{\"schema\":1,\"component\":\"luma\",\"component\":\"luma\",\"tag\":\"v1\",\"files\":{}}",
        "{\"schema\":1,\"component\":\"luma\",\"tag\":\"v1\",\"tag\":\"v2\",\"files\":{}}",
        "{\"schema\":1,\"component\":\"luma\",\"tag\":\"v1\",\"files\":{},\"files\":{}}",
        "{\"schema\":1,\"component\":\"luma\",\"tag\":\"v1\",\"files\":{\"boot.firm\":\"abc\"}}",
        "{\"schema\":1,\"component\":\"luma\",\"tag\":\"v1\",\"files\":{\"boot.firm\":5}}",
        "{\"schema\":1,\"component\":\"luma\",\"tag\":\"v1\",\"files\":{\"../x\":\"" H64 "\"}}",
        "{\"schema\":1,\"component\":\"luma\",\"tag\":\"v1\",\"files\":{\"boot.firm\":\"" H64 "\",\"boot.firm\":\"" H64 "\"}}",
    };
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
        err[0] = '\0';
        if (fs_marker_parse(bad[i], FS_LANG_EN, &m, err, sizeof(err))) {
            fprintf(stderr, "  accepted marker: %s\n", bad[i] ? bad[i] : "(null)");
            CHECK(false);
        } else {
            CHECK(err[0] != '\0');
            CHECK_EQ_INT(m.nfiles, 0);
            CHECK_EQ_STR(m.tag, "");
        }
    }
    CHECK(!fs_marker_parse("{}", FS_LANG_ES, &m, err, 0)); /* no room for a message: still false */
    fs_marker_parse("{}", FS_LANG_ES, &m, err, sizeof(err));
    char es[200];
    snprintf(es, sizeof(es), "%s", err);
    fs_marker_parse("{}", FS_LANG_EN, &m, err, sizeof(err));
    CHECK(strcmp(es, err) != 0);
}

static void test_file_name(void)
{
    char n[64];
    CHECK(fs_marker_file_name("luma", "v13.5", n, sizeof(n)));
    CHECK_EQ_STR(n, "luma-v13.5.ready.json");
    CHECK(fs_marker_file_name("luma", "v1/../x y", n, sizeof(n)));
    CHECK_EQ_STR(n, "luma-v1_.._x_y.ready.json"); /* one file directly in tmp/, whatever the tag says */
    CHECK(!fs_marker_file_name("luma", "", n, sizeof(n)));
    CHECK(!fs_marker_file_name("", "v1", n, sizeof(n)));
    CHECK(!fs_marker_file_name("luma", "v13.5", n, 10));
}

int main(void)
{
    test_round_trip();
    test_full_marker_round_trip();
    test_build_limits();
    test_parse_refusals();
    test_file_name();
    return CHECK_DONE();
}
