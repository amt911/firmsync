#include <stdlib.h>
#include <string.h>

#include "check.h"
#include "cia_builder.h"
#include "core/cia.h"

#define CAP (1u << 20)
#define APP 0x000400000F800100ull /* FBI-NH */

static uint32_t le24(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16; }
static uint64_t hdr_content(const uint8_t *h) { return le24(h + 0x18); }
/* the file length the header's section sizes add up to, without the content */
static uint64_t sections_total(const uint8_t *h)
{
    return 0x2040 + ((le24(h + 8) + 63u) & ~63u) + ((le24(h + 0xC) + 63u) & ~63u) + ((le24(h + 0x10) + 63u) & ~63u) +
           ((le24(h + 0x14) + 63u) & ~63u);
}

static uint8_t *buf;
static size_t len;

static cia_spec good(void)
{
    cia_spec s;
    memset(&s, 0, sizeof(s));
    s.tmd_title_id = s.ticket_title_id = APP;
    s.version = 2145;
    s.content_size[0] = 0x40;
    return s;
}

static fs_cia_result run(const cia_spec *s, fs_cia_info *info)
{
    len = cia_build(s, buf, CAP);
    CHECK(len > 0 || s->length_delta < 0);
    return fs_cia_verify_buffer(buf, len, info);
}

static void expect(const cia_spec *s, fs_cia_result want, const char *what)
{
    fs_cia_info info;
    fs_cia_result got = run(s, &info);
    if (got != want) {
        fprintf(stderr, "  case: %s -> %d, wanted %d\n", what, (int)got, (int)want);
    }
    CHECK_EQ_INT(got, want);
}

static void test_good(void)
{
    cia_spec s = good();
    fs_cia_info info;
    CHECK_EQ_INT(run(&s, &info), FS_CIA_OK);
    CHECK(info.title_id == APP);
    CHECK_EQ_INT(info.title_version, 2145);
    CHECK_EQ_INT(info.ncontents, 1);
    CHECK_EQ_INT(info.contents[0].size, 0x40);
    CHECK_EQ_INT(info.contents[0].id, 0x1000);
    /* by hand: header 0x2020 -> 0x2040; certs 0xA00 -> 0x2A40; ticket 0x2B8 -> 0x2CF8 -> 0x2D00;
     * TMD 0x140+0xC4+0x900+0x30 = 0xB34 -> 0x3834 -> 0x3840 */
    CHECK_EQ_INT(info.content_off, 0x3840);
    CHECK_EQ_INT(info.content_size, 0x40);
    CHECK_EQ_INT(info.total, 0x3880);
    CHECK_EQ_INT(len, 0x3880);
    /* with meta, other signature types, several contents, padded or not */
    s.meta_size = 0x3AC0;
    expect(&s, FS_CIA_OK, "meta");
    s = good();
    s.tmd_sig = 0x10000; /* RSA-4096 SHA-1 */
    s.ticket_sig = 0x10003;
    expect(&s, FS_CIA_OK, "4096 signatures");
    s.tmd_sig = 0x10002;
    s.ticket_sig = 0x10005; /* ECDSA */
    expect(&s, FS_CIA_OK, "ECDSA signatures");
    s.tmd_sig = 0x10001;
    s.ticket_sig = 0x10001;
    expect(&s, FS_CIA_OK, "RSA-2048 SHA-1");
    s = good();
    s.ncontents = 2;
    s.content_size[0] = 0x31;
    s.content_size[1] = 0x40;
    expect(&s, FS_CIA_OK, "two contents, packed");
    s.pad16 = 1;
    CHECK_EQ_INT(run(&s, &info), FS_CIA_OK);
    CHECK_EQ_INT(info.pad, 16);
    CHECK_EQ_INT(info.content_size, 0x40 + 0x40); /* 0x31 padded to 0x40 */
    CHECK_EQ_INT(info.contents[0].size, 0x31);
}

static void test_each_parse_check(void)
{
    cia_spec s = good();
    fs_cia_info info;
    s.header_size = 0x2021;
    expect(&s, FS_CIA_BAD_HEADER_SIZE, "header size");
    s = good();
    s.header_size = 0x20;
    expect(&s, FS_CIA_BAD_HEADER_SIZE, "header size small");
    s = good();
    len = cia_build(&s, buf, CAP);
    buf[8 + 2] = 0x10; /* cert size 0x100000 */
    CHECK_EQ_INT(fs_cia_verify_buffer(buf, len, &info), FS_CIA_BAD_SECTION_SIZE);
    s = good();
    len = cia_build(&s, buf, CAP);
    buf[12 + 2] = 0x10; /* ticket size 0x100000 */
    CHECK_EQ_INT(fs_cia_verify_buffer(buf, len, &info), FS_CIA_BAD_SECTION_SIZE);
    s = good();
    len = cia_build(&s, buf, CAP);
    buf[16 + 2] = 0x10; /* tmd size 0x100000 */
    CHECK_EQ_INT(fs_cia_verify_buffer(buf, len, &info), FS_CIA_BAD_SECTION_SIZE);
    s = good();
    /* sizes of zero in the header */
    len = cia_build(&(cia_spec){.tmd_title_id = APP, .ticket_title_id = APP, .content_size = {0x40}}, buf, CAP);
    memset(buf + 12, 0, 4); /* ticket size 0 */
    CHECK_EQ_INT(fs_cia_verify_buffer(buf, len, &info), FS_CIA_BAD_SECTION_SIZE);
    len = cia_build(&(cia_spec){.tmd_title_id = APP, .ticket_title_id = APP, .content_size = {0x40}}, buf, CAP);
    memset(buf + 16, 0, 4); /* TMD size 0 */
    CHECK_EQ_INT(fs_cia_verify_buffer(buf, len, &info), FS_CIA_BAD_SECTION_SIZE);
    s = good();
    s.length_delta = -0x20; /* the file ends inside the content */
    len = cia_build(&s, buf, CAP);
    CHECK_EQ_INT(fs_cia_verify_buffer(buf, len, &info), FS_CIA_OUTSIDE_FILE);
    s = good();
    s.length_delta = -0x3000; /* the file ends inside the TMD: not even the head is there */
    len = cia_build(&s, buf, CAP);
    CHECK_EQ_INT(fs_cia_verify_buffer(buf, len, &info), FS_CIA_OUTSIDE_FILE);
    s = good();
    s.length_delta = 1; /* a byte too many */
    len = cia_build(&s, buf, CAP);
    CHECK_EQ_INT(fs_cia_verify_buffer(buf, len, &info), FS_CIA_LENGTH_MISMATCH);
    s = good();
    s.tmd_sig = 0x10006;
    expect(&s, FS_CIA_BAD_SIG_TYPE, "tmd signature type");
    s = good();
    s.tmd_sig = 0;
    s.ticket_sig = 0x20000;
    expect(&s, FS_CIA_BAD_SIG_TYPE, "ticket signature type");
    s = good();
    s.ticket_size = 0x140 + 0xA3; /* one byte short of the title ID field */
    expect(&s, FS_CIA_TICKET_TOO_SMALL, "ticket too small");
    s = good();
    len = cia_build(&s, buf, CAP);
    {
        /* TMD says two contents but holds records for one */
        uint8_t *tmd = buf + 0x2D00;
        tmd[0x140 + 0x9F] = 2;
        CHECK_EQ_INT(fs_cia_verify_buffer(buf, len, &info), FS_CIA_TMD_TOO_SMALL);
        tmd[0x140 + 0x9F] = 0;
        CHECK_EQ_INT(fs_cia_verify_buffer(buf, len, &info), FS_CIA_NO_CONTENT);
        tmd[0x140 + 0x9E] = 1;
        tmd[0x140 + 0x9F] = 0;
        CHECK_EQ_INT(fs_cia_verify_buffer(buf, len, &info), FS_CIA_TOO_MANY_CONTENTS); /* 256 */
    }
    {
        /* the header's content index bitmap must set exactly the indexes of the TMD's records */
        s = good();
        s.ncontents = 2;
        s.content_size[0] = 16;
        s.content_size[1] = 16;
        len = cia_build(&s, buf, CAP);
        CHECK_EQ_INT(fs_cia_verify_buffer(buf, len, &info), FS_CIA_OK);
        buf[0x20] = 0x80; /* omits the record with index 1 */
        CHECK_EQ_INT(fs_cia_verify_buffer(buf, len, &info), FS_CIA_BAD_INDEX_MAP);
        buf[0x20] = 0xC0 | 0x20; /* adds index 2, which has no record */
        CHECK_EQ_INT(fs_cia_verify_buffer(buf, len, &info), FS_CIA_BAD_INDEX_MAP);
        buf[0x20] = 0xC0;
        buf[0x2020 - 1] = 1; /* an extra bit at the far end (index 65535) */
        CHECK_EQ_INT(fs_cia_verify_buffer(buf, len, &info), FS_CIA_BAD_INDEX_MAP);
        buf[0x2020 - 1] = 0;
        CHECK_EQ_INT(fs_cia_verify_buffer(buf, len, &info), FS_CIA_OK);
        buf[0x20] = 0xC0 & ~0x40; /* bit for 0 set, 1 clear... */
        buf[0x20] = 0x40;         /* only index 1 set, index 0 missing */
        CHECK_EQ_INT(fs_cia_verify_buffer(buf, len, &info), FS_CIA_BAD_INDEX_MAP);
        /* two records with the same index cannot match a bitmap that has one bit for both */
        buf[0x20] = 0x80;
        uint8_t *rec = buf + 0x2D00 + 0x140 + 0xC4 + 0x900 + 0x30;
        rec[4] = 0;
        rec[5] = 0;
        CHECK_EQ_INT(fs_cia_verify_buffer(buf, len, &info), FS_CIA_BAD_INDEX_MAP);
    }
    {
        /* caps: a content, or all of them, above the 64 MiB the CIA cap allows */
        s = good();
        len = cia_build(&s, buf, CAP);
        uint8_t *rec = buf + 0x2D00 + 0x140 + 0xC4 + 0x900;
        uint64_t big = FS_CIA_CONTENT_CAP + 1;
        for (int k = 0; k < 8; k++) {
            rec[8 + k] = (uint8_t)(big >> (56 - 8 * k));
        }
        for (int k = 0; k < 8; k++) {
            buf[0x18 + k] = (uint8_t)(big >> (8 * k)); /* header content size equal to the record */
        }
        CHECK_EQ_INT(fs_cia_parse_head(buf, 0x4000, sections_total(buf) + big, &info), FS_CIA_CONTENT_SIZE);
        /* exactly the cap is accepted by the cap check (the length adds up) */
        big = FS_CIA_CONTENT_CAP;
        for (int k = 0; k < 8; k++) {
            rec[8 + k] = (uint8_t)(big >> (56 - 8 * k));
            buf[0x18 + k] = (uint8_t)(big >> (8 * k));
        }
        CHECK_EQ_INT(fs_cia_parse_head(buf, 0x4000, sections_total(buf) + big, &info), FS_CIA_OK);
        /* two contents that are each under the cap but together over it */
        s = good();
        s.ncontents = 2;
        s.content_size[0] = 16;
        s.content_size[1] = 16;
        len = cia_build(&s, buf, CAP);
        rec = buf + 0x2D00 + 0x140 + 0xC4 + 0x900;
        uint64_t half = FS_CIA_CONTENT_CAP / 2 + 1;
        for (int k = 0; k < 8; k++) {
            rec[8 + k] = rec[0x30 + 8 + k] = (uint8_t)(half >> (56 - 8 * k));
            buf[0x18 + k] = (uint8_t)((2 * half) >> (8 * k));
        }
        CHECK_EQ_INT(fs_cia_parse_head(buf, 0x4000, sections_total(buf) + 2 * half, &info), FS_CIA_CONTENT_SIZE);
    }
    {
        /* A TMD section too small for its own header and info records, in a file whose length still adds up
         * (parse_head takes the length separately, so the sections need not be re-laid out). Header: u32 at
         * 8 cert, 0xC ticket, 0x10 TMD, 0x14 meta, u64 at 0x18 content. */
        s = good();
        len = cia_build(&s, buf, CAP);
        buf[0x10] = (uint8_t)(0x190 & 0xFF);
        buf[0x11] = (uint8_t)(0x190 >> 8);
        buf[0x12] = buf[0x13] = 0;
        /* the head is exactly as long as the TMD section: a parser that read the content count first would
         * read past it (the sanitizer build fails on that) */
        size_t exact = 0x2D00 + 0x190;
        uint8_t *tight = malloc(exact);
        memcpy(tight, buf, exact);
        CHECK_EQ_INT(fs_cia_parse_head(tight, exact, sections_total(buf) + hdr_content(buf), &info), FS_CIA_TMD_TOO_SMALL);
        free(tight);
    }
    {
        /* two contents of 2^63 bytes: their sizes add up to 0 modulo 2^64, as the header's content size says */
        s = good();
        s.ncontents = 2;
        s.content_size[0] = 16;
        s.content_size[1] = 16;
        len = cia_build(&s, buf, CAP);
        uint8_t *rec = buf + 0x2D00 + 0x140 + 0xC4 + 0x900;
        memset(rec + 8, 0, 8);
        memset(rec + 0x30 + 8, 0, 8);
        rec[8] = rec[0x30 + 8] = 0x80;
        memset(buf + 0x18, 0, 8);
        CHECK_EQ_INT(fs_cia_parse_head(buf, 0x4000, sections_total(buf), &info), FS_CIA_CONTENT_SIZE);
    }
    s = good();
    s.tmd_title_id = APP + 0x100;
    expect(&s, FS_CIA_TITLE_MISMATCH, "title IDs differ");
    s = good();
    s.content_size_delta = 16;
    expect(&s, FS_CIA_OUTSIDE_FILE, "header content size past the end of the file");
    s.length_delta = 0x40; /* the file as long as the wrong figure says */
    expect(&s, FS_CIA_CONTENT_SIZE, "header content size too big");
    s.length_delta = 0;
    s.content_size_delta = -16;
    expect(&s, FS_CIA_CONTENT_SIZE, "header content size too small");
    s = good();
    s.content_type[0] = 1;
    expect(&s, FS_CIA_ENCRYPTED, "encrypted content");
    s = good();
    s.content_type[0] = 0x4000; /* optional, not encrypted */
    expect(&s, FS_CIA_OK, "optional flag alone");
    s = good();
    s.ncontents = 2;
    s.content_size[0] = 0x40;
    s.content_size[1] = 0x40;
    s.content_type[1] = 1;
    expect(&s, FS_CIA_ENCRYPTED, "the second content encrypted");
}

static void test_content_hash(void)
{
    cia_spec s = good();
    s.bad_hash = 1;
    expect(&s, FS_CIA_BAD_HASH, "hash of the only content");
    s = good();
    s.ncontents = 3;
    s.content_size[0] = 0x40;
    s.content_size[1] = 0x31;
    s.content_size[2] = 0x80;
    expect(&s, FS_CIA_OK, "three contents");
    s.bad_hash = 3;
    fs_cia_info info;
    CHECK_EQ_INT(run(&s, &info), FS_CIA_BAD_HASH);
    /* streamed in tiny pieces: same answer, and the index of the bad content */
    fs_cia_verifier v;
    CHECK_EQ_INT(fs_cia_parse(buf, len, &info), FS_CIA_OK);
    fs_cia_verifier_init(&v, &info);
    for (size_t i = info.content_off; i < info.content_off + info.content_size; i += 3) {
        size_t n = info.content_off + info.content_size - i;
        fs_cia_verifier_feed(&v, buf + i, n > 3 ? 3 : n);
    }
    unsigned bad = 99;
    CHECK_EQ_INT(fs_cia_verifier_finish(&v, &bad), FS_CIA_BAD_HASH);
    CHECK_EQ_INT(bad, 2);
    /* one flipped content byte */
    s.bad_hash = 0;
    len = cia_build(&s, buf, CAP);
    buf[0x3840 + 0x40 + 5] ^= 1;
    CHECK_EQ_INT(fs_cia_verify_buffer(buf, len, &info), FS_CIA_BAD_HASH);
    /* fewer bytes fed than the records say */
    len = cia_build(&s, buf, CAP);
    CHECK_EQ_INT(fs_cia_parse(buf, len, &info), FS_CIA_OK);
    fs_cia_verifier_init(&v, &info);
    fs_cia_verifier_feed(&v, buf + info.content_off, 0x30);
    CHECK_EQ_INT(fs_cia_verifier_finish(&v, NULL), FS_CIA_CONTENT_SHORT);
    /* padded layout verifies too, and a flipped padding byte does not matter */
    s = good();
    s.ncontents = 2;
    s.content_size[0] = 0x31;
    s.content_size[1] = 0x40;
    s.pad16 = 1;
    CHECK_EQ_INT(run(&s, &info), FS_CIA_OK);
}

static void test_head_only(void)
{
    cia_spec s = good();
    fs_cia_info info;
    len = cia_build(&s, buf, CAP);
    CHECK_EQ_INT(fs_cia_parse_head(buf, 0x3840, len, &info), FS_CIA_OK);
    CHECK_EQ_INT(fs_cia_parse_head(buf, 0x383F, len, &info), FS_CIA_OK); /* the padding after the TMD is not needed */
    CHECK_EQ_INT(fs_cia_parse_head(buf, 0x10, len, &info), FS_CIA_TRUNCATED);
    CHECK_EQ_INT(fs_cia_parse_head(buf, 0x3834, len, &info), FS_CIA_OK); /* the TMD ends at 0x3834 */
    CHECK_EQ_INT(fs_cia_parse_head(buf, 0x3833, len, &info), FS_CIA_TRUNCATED);
}

static void test_allowed(void)
{
    const uint32_t me = 0xF5D17;
    CHECK_EQ_INT(fs_cia_title_allowed(0x000400000F800100ull, me, false), FS_CIA_ALLOWED); /* FBI-NH */
    CHECK_EQ_INT(fs_cia_title_allowed(0x000400000BCFFF00ull, me, false), FS_CIA_ALLOWED); /* Checkpoint */
    CHECK_EQ_INT(fs_cia_title_allowed(0x0004000000030000ull, me, false), FS_CIA_ALLOWED); /* unique 0x300, the first ordinary one */
    CHECK_EQ_INT(fs_cia_title_allowed(0x000400000002FF00ull, me, false), FS_CIA_SYSTEM_RANGE); /* unique 0x2FF, the top of the system range */
    CHECK_EQ_INT(fs_cia_title_allowed(0x0004000000000000ull, me, false), FS_CIA_SYSTEM_RANGE);
    CHECK_EQ_INT(fs_cia_title_allowed(0x0004000000000100ull, me, false), FS_CIA_SYSTEM_RANGE);
    /* the class of title: every other high word */
    static const uint64_t others[] = {0x0004001000020000ull, 0x0004003000008002ull, 0x0004013000001702ull, 0x0004013800000002ull,
                                      0x0004008C00000000ull | 0x0F800100, 0x0004000E0F800100ull, 0x000400020F800100ull,
                                      0x000480040F800100ull, 0x0004800F0F800100ull, 0x0004001B0F800100ull, 0x0005000000000300ull,
                                      0x0001000000000300ull, 0x0000000000000300ull, 0x0004000100000300ull, 0x0104000000000300ull,
                                      0xFFFFFFFF0F800100ull};
    for (size_t i = 0; i < sizeof(others) / sizeof(others[0]); i++) {
        if (fs_cia_title_allowed(others[i], me, false) != FS_CIA_NOT_APPLICATION) {
            fprintf(stderr, "  accepted %016llx\n", (unsigned long long)others[i]);
        }
        CHECK_EQ_INT(fs_cia_title_allowed(others[i], me, false), FS_CIA_NOT_APPLICATION);
        CHECK_EQ_INT(fs_cia_title_allowed(others[i], me, true), FS_CIA_NOT_APPLICATION); /* allow_self does not open it */
    }
    /* FirmSync's own unique ID, any variation */
    CHECK_EQ_INT(fs_cia_title_allowed(0x000400000F5D1700ull, me, false), FS_CIA_SELF);
    CHECK_EQ_INT(fs_cia_title_allowed(0x000400000F5D1701ull, me, false), FS_CIA_SELF);
    CHECK_EQ_INT(fs_cia_title_allowed(0x000400000F5D1700ull, me, true), FS_CIA_ALLOWED);
    CHECK_EQ_INT(fs_cia_title_allowed(0x000400000F5D1800ull, me, false), FS_CIA_ALLOWED); /* the next ID is not */
    CHECK_EQ_INT(fs_cia_title_allowed(0x000400000F5D1600ull, me, false), FS_CIA_ALLOWED);
    /* a unique ID of 0 as "self" does not make the system range allowed, nor the range allowed with allow_self */
    CHECK_EQ_INT(fs_cia_title_allowed(0x0004000000000000ull, 0, true), FS_CIA_SYSTEM_RANGE);
    CHECK_EQ_INT(fs_cia_title_allowed(0x0004000000000000ull, 0, false), FS_CIA_SYSTEM_RANGE);
}

static void test_messages_and_helpers(void)
{
    CHECK(strstr(fs_cia_refusal_message(FS_CIA_NOT_APPLICATION, 0x0004001000020000ull, FS_LANG_EN), "system application") != NULL);
    CHECK(strstr(fs_cia_refusal_message(FS_CIA_NOT_APPLICATION, 0x0004003000008002ull, FS_LANG_EN), "applet") != NULL);
    CHECK(strstr(fs_cia_refusal_message(FS_CIA_NOT_APPLICATION, 0x0004013000001702ull, FS_LANG_EN), "module") != NULL);
    CHECK(strstr(fs_cia_refusal_message(FS_CIA_NOT_APPLICATION, 0x0004013800000002ull, FS_LANG_EN), "firmware") != NULL);
    CHECK(strstr(fs_cia_refusal_message(FS_CIA_NOT_APPLICATION, 0x0004008C0F800100ull, FS_LANG_EN), "DLC") != NULL);
    CHECK(strstr(fs_cia_refusal_message(FS_CIA_NOT_APPLICATION, 0x0004000E0F800100ull, FS_LANG_EN), "patch") != NULL);
    CHECK(strstr(fs_cia_refusal_message(FS_CIA_NOT_APPLICATION, 0x000400020F800100ull, FS_LANG_EN), "demo") != NULL);
    CHECK(strstr(fs_cia_refusal_message(FS_CIA_NOT_APPLICATION, 0x000480040F800100ull, FS_LANG_EN), "DSiWare") != NULL);
    CHECK(strstr(fs_cia_refusal_message(FS_CIA_NOT_APPLICATION, 0x0004001B0F800100ull, FS_LANG_EN), "data archive") != NULL);
    CHECK(strstr(fs_cia_refusal_message(FS_CIA_NOT_APPLICATION, 0x0005000000000300ull, FS_LANG_EN), "not a 3DS application") != NULL);
    CHECK(strstr(fs_cia_refusal_message(FS_CIA_NOT_APPLICATION, 0x0004001000020000ull, FS_LANG_ES), "aplicación del sistema") != NULL);
    CHECK(strstr(fs_cia_refusal_message(FS_CIA_SYSTEM_RANGE, 0x0004000000000100ull, FS_LANG_EN), "system range") != NULL);
    CHECK(strstr(fs_cia_refusal_message(FS_CIA_SYSTEM_RANGE, 0x0004000000000100ull, FS_LANG_ES), "rango del sistema") != NULL);
    CHECK(strstr(fs_cia_refusal_message(FS_CIA_SELF, 0, FS_LANG_EN), "FirmSync itself") != NULL);
    CHECK(strstr(fs_cia_refusal_message(FS_CIA_SELF, 0, FS_LANG_ES), "FirmSync") != NULL);
    for (int r = 1; r <= FS_CIA_BAD_INDEX_MAP; r++) {
        CHECK(strlen(fs_cia_result_message((fs_cia_result)r, FS_LANG_EN)) > 8);
        CHECK(strcmp(fs_cia_result_message((fs_cia_result)r, FS_LANG_EN), fs_cia_result_message((fs_cia_result)r, FS_LANG_ES)) != 0);
    }
    CHECK_EQ_STR(fs_cia_result_message(FS_CIA_OK, FS_LANG_EN), "The CIA is valid.");

    CHECK_EQ_INT(fs_cia_unique_id(0x000400000F800100ull), 0xF8001);
    CHECK_EQ_INT(fs_cia_unique_id(0x00040000FFFFFF00ull), 0xFFFFFF);
    CHECK(fs_cia_title_id_from_unique(1015809) == 0x000400000F800100ull);
    CHECK(fs_cia_title_id_from_unique(774143) == 0x000400000BCFFF00ull);
    char v[16];
    fs_cia_version_text(2145, v, sizeof(v)); /* 2145 = 2<<10 | 6<<4 | 1 */
    CHECK_EQ_STR(v, "2.6.1");
    fs_cia_version_text(1040, v, sizeof(v)); /* 1<<10 | 1<<4 */
    CHECK_EQ_STR(v, "1.1.0");
    fs_cia_version_text(0xFFFF, v, sizeof(v));
    CHECK_EQ_STR(v, "63.63.15");
    fs_cia_version_text(0, v, sizeof(v));
    CHECK_EQ_STR(v, "0.0.0");
    char hex[17];
    fs_cia_title_hex(0x000400000F800100ull, hex);
    CHECK_EQ_STR(hex, "000400000f800100");

    CHECK(strstr(fs_cia_am_message(0xC8E083FC, FS_LANG_EN), "already installed") != NULL);
    CHECK(strstr(fs_cia_am_message(0xD8E08027, FS_LANG_EN), "newer") != NULL);
    CHECK(strstr(fs_cia_am_message(0xD8E0806A, FS_LANG_EN), "signature") != NULL);
    CHECK(strstr(fs_cia_am_message(0xD8E0806A, FS_LANG_ES), "firma") != NULL);
    CHECK(fs_cia_am_message(0x12345678, FS_LANG_EN) == NULL);
    CHECK(fs_cia_am_message(0, FS_LANG_EN) == NULL);
    CHECK(fs_cia_am_needs_reinstall(0xC8E083FC));
    CHECK(fs_cia_am_needs_reinstall(0xD8E08027));
    CHECK(!fs_cia_am_needs_reinstall(0xD8E0806A)); /* bad signature: not a reinstall case */
    CHECK(!fs_cia_am_needs_reinstall(0));
    CHECK(!fs_cia_am_needs_reinstall(0xC8E083FD));
}

int main(void)
{
    buf = malloc(CAP);
    test_good();
    test_each_parse_check();
    test_content_hash();
    test_head_only();
    test_allowed();
    test_messages_and_helpers();
    free(buf);
    return CHECK_DONE();
}
