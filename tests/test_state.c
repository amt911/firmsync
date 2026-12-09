#include <stdlib.h>
#include <string.h>

#include "check.h"
#include "core/state.h"

static fs_state_t a, b, empty;

static void add(fs_file_hash_t *list, size_t *n, const char *path, uint8_t fill)
{
    strcpy(list[*n].path, path);
    memset(list[*n].sha256, fill, FS_SHA256_SIZE);
    (*n)++;
}

static void sample(fs_state_t *st)
{
    fs_state_init(st);
    strcpy(st->luma.tag, "v13.5");
    add(st->luma.files, &st->luma.nfiles, "sdmc:/boot.firm", 0x11);
    add(st->luma.files, &st->luma.nfiles, "/boot.firm", 0x11);
    add(st->luma.files, &st->luma.nfiles, "sdmc:/boot.3dsx", 0x12);
    strcpy(st->gm9.tag, "v2.2.3");
    add(st->gm9.files, &st->gm9.nfiles, "sdmc:/luma/payloads/GodMode9.firm", 0x21);
    add(st->gm9_release, &st->ngm9_release, "scripts/GM9Megascript.gm9", 0x31);
    add(st->gm9_release, &st->ngm9_release, "languages/es.trf", 0x32);
}

static bool parse(const char *json, fs_state_t *st)
{
    char err[160];
    err[0] = '\0';
    bool ok = fs_state_parse(json, st, err, sizeof(err));
    if (!ok) {
        CHECK(err[0] != '\0'); /* a failure always says why */
    }
    return ok;
}

/* Must fail and leave the state empty. */
static void expect_reject(const char *json, const char *what)
{
    sample(&b); /* start from something non-empty */
    if (parse(json, &b)) {
        fprintf(stderr, "  accepted: %s\n", what);
        CHECK(false);
    }
    CHECK_EQ_MEM(&b, &empty, sizeof(empty));
}

static void test_round_trip(void)
{
    sample(&a);
    char *json = fs_state_serialize(&a);
    CHECK(json != NULL);
    if (!json) {
        return;
    }
    CHECK(strstr(json, "\"schema\"") != NULL);
    CHECK(strstr(json, "1111111111111111111111111111111111111111111111111111111111111111") != NULL);
    CHECK(parse(json, &b));
    CHECK_EQ_MEM(&a, &b, sizeof(a));
    free(json);

    fs_state_init(&b);
    json = fs_state_serialize(&b);
    CHECK(json != NULL);
    if (json) {
        CHECK(parse(json, &a));
        CHECK_EQ_MEM(&a, &empty, sizeof(empty));
        free(json);
    }
}

static void test_optional_parts(void)
{
    CHECK(parse("{\"schema\": 1}", &b));
    CHECK_EQ_MEM(&b, &empty, sizeof(empty));
    CHECK(parse("{\"schema\": 1, \"luma\": {\"tag\": \"v13.5\"}}", &b));
    CHECK_EQ_STR(b.luma.tag, "v13.5");
    CHECK_EQ_INT(b.luma.nfiles, 0);
    CHECK_EQ_INT(b.gm9.nfiles, 0);
}

static void test_rejects(void)
{
    const char *H = "\"1111111111111111111111111111111111111111111111111111111111111111\"";
    char buf[512];
    expect_reject("", "empty text");
    expect_reject("not json", "not JSON");
    expect_reject("[1, 2]", "array at top level");
    expect_reject("{}", "no schema");
    expect_reject("{\"schema\": 2}", "schema 2");
    expect_reject("{\"schema\": \"1\"}", "schema as string");
    expect_reject("{\"schema\": 1, \"schema\": 1}", "schema twice");
    expect_reject("{\"schema\": 1, \"extra\": {}}", "unknown top-level key");
    expect_reject("{\"schema\": 1, \"luma\": 3}", "component not an object");
    expect_reject("{\"schema\": 1, \"luma\": {\"tag\": 5}}", "tag not a string");
    expect_reject("{\"schema\": 1, \"luma\": {\"tag\": \"v1234567890123456789012345678901\"}}", "tag too long");
    expect_reject("{\"schema\": 1, \"luma\": {\"tag\": \"v1\", \"other\": 1}}", "unknown component key");
    snprintf(buf, sizeof(buf), "{\"schema\": 1, \"luma\": {\"files\": {\"sdmc:/boot.firm\": \"xyz\"}}}");
    expect_reject(buf, "bad hex");
    snprintf(buf, sizeof(buf), "{\"schema\": 1, \"luma\": {\"files\": {\"boot.firm\": %s}}}", H);
    expect_reject(buf, "relative path in files");
    snprintf(buf, sizeof(buf), "{\"schema\": 1, \"luma\": {\"files\": {\"/ro/sys/HWCAL0.dat\": %s}}}", H);
    expect_reject(buf, "CTRNAND path outside the whitelist");
    snprintf(buf, sizeof(buf), "{\"schema\": 1, \"godmode9\": {\"gm9_release\": {\"../x\": %s}}}", H);
    expect_reject(buf, "traversal in gm9_release");
    snprintf(buf, sizeof(buf), "{\"schema\": 1, \"godmode9\": {\"gm9_release\": {\"a\": %s, \"a\": %s}}}", H, H);
    expect_reject(buf, "duplicate gm9_release key");
    snprintf(buf, sizeof(buf), "{\"schema\": 1, \"luma\": {\"gm9_release\": {\"a\": %s}}}", H);
    expect_reject(buf, "gm9_release outside godmode9");

    /* Half of a valid file: what a power cut while writing leaves behind. */
    sample(&a);
    char *json = fs_state_serialize(&a);
    CHECK(json != NULL);
    if (json) {
        json[strlen(json) / 2] = '\0';
        expect_reject(json, "truncated file");
        free(json);
    }

    /* One file over the limit. */
    size_t cap = 64 + (FS_STATE_MAX_FILES + 1) * 100;
    char *big = malloc(cap);
    CHECK(big != NULL);
    if (big) {
        size_t n = (size_t)snprintf(big, cap, "{\"schema\": 1, \"godmode9\": {\"gm9_release\": {");
        for (int i = 0; i <= FS_STATE_MAX_FILES; i++) {
            n += (size_t)snprintf(big + n, cap - n, "%s\"f%d\": %s", i ? ", " : "", i, H);
        }
        snprintf(big + n, cap - n, "}}}");
        expect_reject(big, "129 files");
        free(big);
    }
}

static void test_lookup(void)
{
    sample(&a);
    const uint8_t *h = fs_state_gm9_release_hash(&a, "scripts/GM9Megascript.gm9");
    CHECK(h != NULL);
    if (h) {
        CHECK_EQ_INT(h[0], 0x31);
    }
    h = fs_state_gm9_release_hash(&a, "languages/es.trf");
    CHECK(h != NULL && h[31] == 0x32);
    CHECK(fs_state_gm9_release_hash(&a, "scripts/Other.gm9") == NULL);
    CHECK(fs_state_gm9_release_hash(&a, "SCRIPTS/GM9Megascript.gm9") == NULL);
    CHECK(fs_state_gm9_release_hash(&empty, "scripts/GM9Megascript.gm9") == NULL);
}

int main(void)
{
    fs_state_init(&empty);
    test_round_trip();
    test_optional_parts();
    test_rejects();
    test_lookup();
    return CHECK_DONE();
}
