#include <stdlib.h>
#include <string.h>

#include "check.h"
#include "core/i18n.h"
#include "core/firm.h"
#include "firm_builder.h"

#define CAP 0x110000u

static uint8_t *buf;

static void expect(size_t size, fs_firm_result want, int want_section, const char *what)
{
    int section = 99;
    fs_firm_result got = fs_firm_validate(buf, size, &section);
    if (got != want || section != want_section) {
        fprintf(stderr, "  case: %s -> result %d section %d\n", what, (int)got, section);
    }
    CHECK_EQ_INT(got, want);
    CHECK_EQ_INT(section, want_section);
}

static size_t luma(void)
{
    size_t n = fb_luma_v13_5(buf, CAP);
    CHECK(n == 0x43A00 + 0x7800); /* same total size as the real boot.firm: 307712 */
    return n;
}

static void test_release_layouts_pass(void)
{
    size_t n = luma();
    CHECK_EQ_INT(n, 307712);
    expect(n, FS_FIRM_OK, -1, "luma layout");
    n = fb_gm9_v2_2_3(buf, CAP);
    CHECK_EQ_INT(n, 726528); /* same as the real GodMode9.firm */
    expect(n, FS_FIRM_OK, -1, "gm9 layout");
    CHECK(fs_firm_validate(buf, n, NULL) == FS_FIRM_OK);
}

static void test_size(void)
{
    size_t n = luma();
    expect(0, FS_FIRM_ERR_SIZE, -1, "empty");
    expect(0x1FF, FS_FIRM_ERR_SIZE, -1, "0x1FF bytes");
    (void)n;
    uint8_t *big = calloc(1, FS_FIRM_MAX_SIZE + 1);
    CHECK(big != NULL);
    if (big) {
        memcpy(big, buf, n);
        CHECK_EQ_INT(fs_firm_validate(big, FS_FIRM_MAX_SIZE + 1, NULL), FS_FIRM_ERR_SIZE);
        free(big);
    }
}

static void test_magic_and_b9s(void)
{
    size_t n = luma();
    buf[3] = 'N';
    expect(n, FS_FIRM_ERR_MAGIC, -1, "FIRN");
    n = luma();
    buf[0x3D] = 'B';
    buf[0x3E] = '9';
    buf[0x3F] = 'S';
    expect(n, FS_FIRM_ERR_BOOT9STRAP, -1, "b9s marker");
}

static void test_section_offset_and_alignment(void)
{
    size_t n = luma();
    fb_put32(buf, FB_SEC_OFFSET(1), 0x100);
    expect(n, FS_FIRM_ERR_SECTION_OFFSET, 1, "offset inside header");

    const fb_section odd_size[4] = {{0x18000000, 0x201, 1}, {0, 0, 0}, {0, 0, 0}, {0, 0, 0}};
    n = fb_build(buf, CAP, odd_size, 0x18000000, 0);
    expect(n, FS_FIRM_ERR_SECTION_ALIGN, 0, "size 0x201");

    n = luma();
    fb_put32(buf, FB_SEC_OFFSET(0), 0x210);
    expect(n, FS_FIRM_ERR_SECTION_ALIGN, 0, "offset 0x210");

    n = luma();
    fb_put32(buf, FB_SEC_ADDRESS(3), 0x18000002);
    expect(n, FS_FIRM_ERR_SECTION_ALIGN, 3, "address 0x18000002");
}

static void test_section_bounds(void)
{
    size_t n = luma();
    size_t sec2_off = fb_get32(buf, FB_SEC_OFFSET(2));
    expect(sec2_off + 0x200, FS_FIRM_ERR_SECTION_BOUNDS, 2, "download cut inside section 2");

    n = luma();
    fb_put32(buf, FB_SEC_SIZE(1), 0xFFFFFE00);
    expect(n, FS_FIRM_ERR_SECTION_BOUNDS, 1, "size 0xFFFFFE00");

    n = luma();
    fb_put32(buf, FB_SEC_OFFSET(3), 0xFFFFFE00);
    expect(n, FS_FIRM_ERR_SECTION_BOUNDS, 3, "offset 0xFFFFFE00");
}

static void test_section_address(void)
{
    size_t n = luma();
    fb_put32(buf, FB_SEC_ADDRESS(1), 0x10000000);
    expect(n, FS_FIRM_ERR_SECTION_ADDRESS, 1, "address in IO space");

    const fb_section crosses[4] = {{0x1FFFFA00, 0x400, 9}, {0, 0, 0}, {0, 0, 0}, {0, 0, 0}};
    n = fb_build(buf, CAP, crosses, 0x1FFFFA00, 0);
    expect(n, FS_FIRM_ERR_SECTION_ADDRESS, 0, "crosses the end of AXI WRAM range");

    const fb_section below[4] = {{0x08000000, 0x200, 9}, {0, 0, 0}, {0, 0, 0}, {0, 0, 0}};
    n = fb_build(buf, CAP, below, 0x08000000, 0);
    expect(n, FS_FIRM_ERR_SECTION_ADDRESS, 0, "ARM9 RAM below 0x08000040");

    const fb_section wraps[4] = {{0xFFFFFE00, 0x400, 9}, {0, 0, 0}, {0, 0, 0}, {0, 0, 0}};
    n = fb_build(buf, CAP, wraps, 0xFFFFFE00, 0);
    expect(n, FS_FIRM_ERR_SECTION_ADDRESS, 0, "address + size wraps");

    const fb_section fcram_end[4] = {{0x27FFF800, 0x200, 9}, {0, 0, 0}, {0, 0, 0}, {0, 0, 0}};
    n = fb_build(buf, CAP, fcram_end, 0x27FFF800, 0);
    expect(n, FS_FIRM_OK, -1, "ends exactly at 0x27FFFA00");
}

static void test_section_hash(void)
{
    size_t n = luma();
    size_t sec3_off = fb_get32(buf, FB_SEC_OFFSET(3));
    buf[sec3_off + 5] ^= 0x01;
    expect(n, FS_FIRM_ERR_SECTION_HASH, 3, "one byte flipped in section 3");

    n = luma();
    buf[FB_SEC_HASH(0) + 31] ^= 0x80;
    expect(n, FS_FIRM_ERR_SECTION_HASH, 0, "header hash changed");
}

static void test_no_sections_and_entrypoints(void)
{
    size_t n = luma();
    for (int i = 0; i < 4; i++) {
        fb_put32(buf, FB_SEC_SIZE(i), 0);
    }
    expect(n, FS_FIRM_ERR_NO_SECTIONS, -1, "all sections empty");

    n = luma();
    fb_put32(buf, FB_ARM9_ENTRY, 0);
    expect(n, FS_FIRM_ERR_ENTRYPOINT, -1, "ARM9 entry 0");

    n = luma();
    fb_put32(buf, FB_ARM9_ENTRY, 0x0801EA00); /* one past the end of section 2 */
    expect(n, FS_FIRM_ERR_ENTRYPOINT, -1, "ARM9 entry just outside");

    n = luma();
    fb_put32(buf, FB_ARM11_ENTRY, 0x1FF90000);
    expect(n, FS_FIRM_ERR_ENTRYPOINT, -1, "ARM11 entry outside");

    n = luma();
    fb_put32(buf, FB_ARM11_ENTRY, 0);
    expect(n, FS_FIRM_OK, -1, "ARM11 entry 0 is allowed");
}

static void test_messages(void)
{
    /* Every result has its own message in each language, and none is the fallback. */
    for (int l = FS_LANG_EN; l <= FS_LANG_ES; l++) {
        const char *unknown = fs_firm_result_message((fs_firm_result)99, (fs_lang)l);
        CHECK(unknown != NULL && unknown[0] != '\0');
        for (int r = FS_FIRM_OK; r <= FS_FIRM_ERR_BOOT9STRAP; r++) {
            const char *m = fs_firm_result_message((fs_firm_result)r, (fs_lang)l);
            CHECK(m != NULL && m[0] != '\0');
            CHECK(strcmp(m, unknown) != 0);
            CHECK(strcmp(m, fs_firm_result_message((fs_firm_result)r, (fs_lang)(1 - l))) != 0); /* really translated */
            for (int q = FS_FIRM_OK; q < r; q++) {
                CHECK(strcmp(m, fs_firm_result_message((fs_firm_result)q, (fs_lang)l)) != 0);
            }
        }
    }
    CHECK_EQ_STR(fs_firm_result_message(FS_FIRM_ERR_SECTION_HASH, FS_LANG_EN),
                 "A FIRM section's SHA-256 does not match: corrupt file.");
    CHECK_EQ_STR(fs_firm_result_message(FS_FIRM_ERR_SECTION_HASH, FS_LANG_ES),
                 "El SHA-256 de una sección del FIRM no coincide: archivo corrupto.");
}

static void check_find(const char *text, size_t len, const char *prefix, bool ok, unsigned major,
                       unsigned minor, unsigned patch)
{
    fs_version_t v = {0, 0, 0, 0};
    /* Exact-size heap copy, so ASan sees any read past the end of the buffer. */
    uint8_t *copy = malloc(len ? len : 1);
    if (copy == NULL) {
        CHECK(false);
        return;
    }
    memcpy(copy, text, len);
    bool got = fs_find_version_after(copy, len, prefix, &v);
    free(copy);
    CHECK_EQ_INT(got, ok);
    if (ok && got) {
        CHECK_EQ_INT(v.major, major);
        CHECK_EQ_INT(v.minor, minor);
        CHECK_EQ_INT(v.patch, patch);
    }
}

static void test_find_version(void)
{
    static const char luma_bin[] = "xx\0Luma3DS v%d.%d\0yy\0Luma3DS v13.5 configuration\0zz";
    check_find(luma_bin, sizeof(luma_bin), "Luma3DS v", true, 13, 5, 0);
    static const char gm9_bin[] = "..GodMode9 v2.2.3\0..";
    check_find(gm9_bin, sizeof(gm9_bin), "GodMode9 v", true, 2, 2, 3);
    static const char dev[] = "Luma3DS v13.5-abcdef12 configuration";
    check_find(dev, sizeof(dev) - 1, "Luma3DS v", true, 13, 5, 0);
    static const char none[] = "no version here";
    check_find(none, sizeof(none) - 1, "Luma3DS v", false, 0, 0, 0);
    static const char at_end[] = "....Luma3DS v";
    check_find(at_end, sizeof(at_end) - 1, "Luma3DS v", false, 0, 0, 0);
    static const char cut[] = "....Luma3DS v13.5"; /* no terminator inside the buffer */
    check_find(cut, sizeof(cut) - 1, "Luma3DS v", false, 0, 0, 0);
    static const char junk[] = "Luma3DS v13.5x configuration";
    check_find(junk, sizeof(junk) - 1, "Luma3DS v", false, 0, 0, 0);
    check_find("", 0, "Luma3DS v", false, 0, 0, 0);

    /* Found by mutation testing. */
    static const char zeros_nines[] = "Luma3DS v10.9 configuration";
    check_find(zeros_nines, sizeof(zeros_nines) - 1, "Luma3DS v", true, 10, 9, 0);
    static const char near_low[] = "Luma3DS !13.5 x";  /* '!' < 'v' */
    check_find(near_low, sizeof(near_low) - 1, "Luma3DS v", false, 0, 0, 0);
    static const char near_high[] = "Luma3DS ~13.5 x"; /* '~' > 'v' */
    check_find(near_high, sizeof(near_high) - 1, "Luma3DS v", false, 0, 0, 0);
    static const char no_prefix[] = "abcdefghi13.5 ";
    check_find(no_prefix, sizeof(no_prefix) - 1, "Luma3DS v", false, 0, 0, 0);
    static const char tab_after[] = "Luma3DS v13.5\tconfiguration";
    check_find(tab_after, sizeof(tab_after) - 1, "Luma3DS v", false, 0, 0, 0);
    static const char comma_after[] = "Luma3DS v13.5,configuration";
    check_find(comma_after, sizeof(comma_after) - 1, "Luma3DS v", false, 0, 0, 0);
    static const char long_digits[] = "Luma3DS v123456789012345678901234567890 configuration";
    check_find(long_digits, sizeof(long_digits) - 1, "Luma3DS v", false, 0, 0, 0);
    static const char short_prefix[] = "xx v2.2.3 yy";
    check_find(short_prefix, sizeof(short_prefix) - 1, "v", true, 2, 2, 3);
    static const char digits_first[] = "13.5 configuration";
    check_find(digits_first, sizeof(digits_first) - 1, "", false, 0, 0, 0);
    static const char unparsable_first[] = "Luma3DS v1 x Luma3DS v13.5 configuration";
    check_find(unparsable_first, sizeof(unparsable_first) - 1, "Luma3DS v", true, 13, 5, 0);
    fs_version_t v;
    CHECK(!fs_find_version_after(NULL, 10, "Luma3DS v", &v));
}

static void test_mutation_gaps(void)
{
    /* Exactly 0x200 bytes: header only, so "no sections", not "bad size". */
    memset(buf, 0, 0x200);
    memcpy(buf, "FIRM", 4);
    expect(0x200, FS_FIRM_ERR_NO_SECTIONS, -1, "header-only FIRM of exactly 0x200 bytes");

    /* Exactly 4 MiB is allowed. */
    uint8_t *max = calloc(1, FS_FIRM_MAX_SIZE);
    CHECK(max != NULL);
    if (max) {
        size_t n = fb_luma_v13_5(max, FS_FIRM_MAX_SIZE);
        CHECK(n > 0);
        CHECK_EQ_INT(fs_firm_validate(max, FS_FIRM_MAX_SIZE, NULL), FS_FIRM_OK);
        free(max);
    }

    size_t n = luma();
    buf[3] = 'A'; /* "FIRA" sorts before "FIRM" */
    expect(n, FS_FIRM_ERR_MAGIC, -1, "FIRA");

    n = luma();
    buf[4] = 1; /* boot priority right after the magic */
    expect(n, FS_FIRM_OK, -1, "non-zero boot priority");

    /* Look-alikes of the boot9strap marker are not boot9strap. */
    static const char *const lookalikes[] = {"A9S", "C9S", "B8S", "B:S", "B9R", "B9T", "BXX", "B9X", "XXS", "BXS"};
    for (size_t i = 0; i < sizeof(lookalikes) / sizeof(lookalikes[0]); i++) {
        n = luma();
        memcpy(buf + 0x3D, lookalikes[i], 3);
        expect(n, FS_FIRM_OK, -1, lookalikes[i]);
    }

    /* Real FIRMs carry an RSA signature at 0x100: random bytes there are not a fifth section. */
    n = luma();
    for (size_t i = 0x100; i < 0x200; i++) {
        buf[i] = (uint8_t)(0xA5 ^ i);
    }
    expect(n, FS_FIRM_OK, -1, "junk signature bytes");

    /* A header hash that sorts above the real one is still a mismatch. */
    n = luma();
    memset(buf + FB_SEC_HASH(2), 0xFF, 32);
    expect(n, FS_FIRM_ERR_SECTION_HASH, 2, "header hash all 0xFF");

    /* ARM11 entry in IO space: outside every section. */
    n = luma();
    fb_put32(buf, FB_ARM11_ENTRY, 0x10000000);
    expect(n, FS_FIRM_ERR_ENTRYPOINT, -1, "ARM11 entry 0x10000000");

    /* An empty section in the middle does not stop the checks of the ones after it. */
    const fb_section gap[4] = {{0x08006000, 0x200, 1}, {0, 0, 0}, {0x18000000, 0x200, 2}, {0, 0, 0}};
    n = fb_build(buf, CAP, gap, 0x08006000, 0);
    expect(n, FS_FIRM_OK, -1, "empty middle section");
    buf[fb_get32(buf, FB_SEC_OFFSET(2))] ^= 1;
    expect(n, FS_FIRM_ERR_SECTION_HASH, 2, "bad section after an empty one");
}

static void test_find_marker(void)
{
    const uint8_t a[] = "xx Luma3DS v13.5 configuration";
    const uint8_t b[] = "Luma3DS vNEXT";        /* the marker is there, the version does not parse */
    const uint8_t c[] = "Luma3DS ";            /* only a part of it */
    CHECK(fs_find_marker(a, sizeof(a) - 1, "Luma3DS v"));
    CHECK(fs_find_marker(b, sizeof(b) - 1, "Luma3DS v"));
    CHECK(!fs_find_marker(c, sizeof(c) - 1, "Luma3DS v"));
    CHECK(!fs_find_marker(a, sizeof(a) - 1, "GodMode9 v"));
    CHECK(!fs_find_marker(a, 10, "Luma3DS v")); /* cut in the middle of the marker */
    CHECK(fs_find_marker(a, 12, "Luma3DS v"));
    CHECK(!fs_find_marker(NULL, 10, "Luma3DS v"));
    CHECK(!fs_find_marker(a, sizeof(a) - 1, ""));
    CHECK(!fs_find_marker(a, 0, "Luma3DS v"));
}

int main(void)
{
    buf = malloc(CAP);
    if (buf == NULL) {
        return 2;
    }
    test_release_layouts_pass();
    test_size();
    test_magic_and_b9s();
    test_section_offset_and_alignment();
    test_section_bounds();
    test_section_address();
    test_section_hash();
    test_no_sections_and_entrypoints();
    test_messages();
    test_find_version();
    test_find_marker();
    test_mutation_gaps();
    free(buf);
    return CHECK_DONE();
}
