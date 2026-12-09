#include "check.h"
#include "core/version.h"

static void check_parse(const char *tag, unsigned major, unsigned minor, unsigned patch, unsigned nparts)
{
    fs_version_t v;
    bool ok = fs_version_parse(tag, &v);
    CHECK(ok);
    if (ok) {
        CHECK_EQ_INT(v.major, major);
        CHECK_EQ_INT(v.minor, minor);
        CHECK_EQ_INT(v.patch, patch);
        CHECK_EQ_INT(v.nparts, nparts);
    }
}

static void test_parse_accepts(void)
{
    check_parse("v13.3.2", 13, 3, 2, 3);
    check_parse("v13.5", 13, 5, 0, 2);
    check_parse("13.5", 13, 5, 0, 2);
    check_parse("v2.2.3", 2, 2, 3, 3);
    check_parse("v256.0", 256, 0, 0, 2);
    check_parse("v65535.65535.65535", 65535, 65535, 65535, 3);
    check_parse("v0.0", 0, 0, 0, 2);
}

static void test_parse_rejects(void)
{
    static const char *bad[] = {
        "", "v", "v13", "v13.5.1.2", "v1.9.3pre1", "v13.5-hotfix", "v13.5-abcdef12", "v13.5-",
        "vv13.5", " v13.5", "v13.5 ", "v13..5", "v13.5.", ".13.5", "v65536.0", "v-1.0", "v+1.0",
        "V13.5", "v13,5", "v1 3.5", "v99999999999999999999.0",
    };
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
        fs_version_t v = {7, 7, 7, 2};
        if (fs_version_parse(bad[i], &v)) {
            fprintf(stderr, "  accepted bad tag \"%s\"\n", bad[i]);
            CHECK(false);
        }
    }
    fs_version_t v;
    CHECK(!fs_version_parse(NULL, &v));
}

static int cmp(const char *a, const char *b)
{
    fs_version_t va, vb;
    CHECK(fs_version_parse(a, &va));
    CHECK(fs_version_parse(b, &vb));
    return fs_version_compare(&va, &vb);
}

static void test_compare(void)
{
    CHECK_EQ_INT(cmp("v13.5", "v13.4.9"), 1);
    CHECK_EQ_INT(cmp("v13.4.9", "v13.5"), -1);
    CHECK_EQ_INT(cmp("v13.5", "v13.5.0"), 0);
    CHECK_EQ_INT(cmp("v2.10.0", "v2.9.9"), 1);
    CHECK_EQ_INT(cmp("v12.0", "v13.0"), -1);
    CHECK_EQ_INT(cmp("v13.3.2", "v13.3.1"), 1);
    CHECK_EQ_INT(cmp("v13.3.1", "v13.3.2"), -1);
    CHECK_EQ_INT(cmp("v1.0.0", "v0.99.99"), 1);
}

static void test_luma_packed(void)
{
    fs_version_t v = fs_version_from_luma(0x0D050000);
    CHECK_EQ_INT(v.major, 13);
    CHECK_EQ_INT(v.minor, 5);
    CHECK_EQ_INT(v.patch, 0);
    CHECK_EQ_INT(v.nparts, 3);
    v = fs_version_from_luma(0x0D030200);
    CHECK_EQ_INT(v.major, 13);
    CHECK_EQ_INT(v.minor, 3);
    CHECK_EQ_INT(v.patch, 2);
    v = fs_version_from_luma(0xFFFFFFFF); /* low byte is not part of the version */
    CHECK_EQ_INT(v.major, 255);
    CHECK_EQ_INT(v.minor, 255);
    CHECK_EQ_INT(v.patch, 255);
}

static void test_format(void)
{
    char buf[32];
    fs_version_t v;
    CHECK(fs_version_parse("v13.5", &v));
    fs_version_format(&v, buf, sizeof(buf));
    CHECK_EQ_STR(buf, "v13.5");
    CHECK(fs_version_parse("13.3.2", &v));
    fs_version_format(&v, buf, sizeof(buf));
    CHECK_EQ_STR(buf, "v13.3.2");
    v = fs_version_from_luma(0x0D050000);
    fs_version_format(&v, buf, sizeof(buf));
    CHECK_EQ_STR(buf, "v13.5.0");
    fs_version_format(&v, buf, 4); /* truncated, still terminated */
    CHECK_EQ_STR(buf, "v13");
}

int main(void)
{
    test_parse_accepts();
    test_parse_rejects();
    test_compare();
    test_luma_packed();
    test_format();
    return CHECK_DONE();
}
