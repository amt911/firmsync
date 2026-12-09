#include <stdlib.h>
#include <string.h>

#include "check.h"
#include "core/content.h"

static void put16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void put32(uint8_t *p, uint32_t v) { for (int i = 0; i < 4; i++) p[i] = (uint8_t)(v >> (8 * i)); }

/* A 3DSX header like the real Luma3DS v13.5 boot.3dsx, scaled down: sizes add up within `len`. */
static size_t make_3dsx(uint8_t *b, size_t len)
{
    memset(b, 0, len);
    memcpy(b, "3DSX", 4);
    put16(b + 4, 0x2C);   /* header size (extended) */
    put16(b + 6, 8);      /* relocation header size */
    put32(b + 8, 0);      /* version */
    put32(b + 0x10, 100); /* code */
    put32(b + 0x14, 40);  /* rodata */
    put32(b + 0x18, 60);  /* data (incl. bss) */
    put32(b + 0x1C, 20);  /* bss */
    return len;           /* 0x2C + 3*8 + 100 + 40 + 40 = 248 */
}

static void test_3dsx(void)
{
    uint8_t b[300];
    CHECK(fs_check_3dsx(b, make_3dsx(b, 248)));
    CHECK(fs_check_3dsx(b, make_3dsx(b, 300)));
    CHECK(!fs_check_3dsx(b, make_3dsx(b, 247)));      /* one byte short */
    make_3dsx(b, 300); b[3] = 'Y';
    CHECK(!fs_check_3dsx(b, 300));                     /* magic */
    make_3dsx(b, 300); put16(b + 4, 0x20);
    CHECK(fs_check_3dsx(b, 300));                      /* plain header is fine too */
    make_3dsx(b, 300); put16(b + 4, 0x24);
    CHECK(!fs_check_3dsx(b, 300));                     /* odd header size */
    make_3dsx(b, 300); put16(b + 6, 12);
    CHECK(!fs_check_3dsx(b, 300));                     /* relocation header */
    make_3dsx(b, 300); put32(b + 8, 1);
    CHECK(!fs_check_3dsx(b, 300));                     /* version */
    make_3dsx(b, 300); put32(b + 0x1C, 61);
    CHECK(!fs_check_3dsx(b, 300));                     /* bss larger than data */
    make_3dsx(b, 300); put32(b + 0x10, 0xFFFFFFF0u);
    CHECK(!fs_check_3dsx(b, 300));                     /* sizes that would wrap */
    CHECK(!fs_check_3dsx(b, 0x10));                    /* shorter than a header */
    CHECK(!fs_check_3dsx(NULL, 0));
}

static const char CERT[] =
    "-----BEGIN CERTIFICATE-----\nMIIBszCCAVmgAwIBAgIUQ==\n-----END CERTIFICATE-----\n";

static size_t pem(const char *s)
{
    return fs_check_pem_bundle((const uint8_t *)s, strlen(s));
}

static void test_pem(void)
{
    char buf[1024];
    CHECK_EQ_INT(pem(CERT), 1);
    snprintf(buf, sizeof(buf), "##\n## Bundle\n##\n\nNetLock Arany (Class Gold) F\xc5\x91tan\xc3\xbas\xc3\xadtv\xc3\xa1ny\n"
                               "%s\nOther\r\n%s", CERT, CERT);
    CHECK_EQ_INT(pem(buf), 2); /* comments, UTF-8 names and CRLF are fine */
    CHECK_EQ_INT(pem(""), 0);
    CHECK_EQ_INT(pem("no certificates here\n"), 0);
    CHECK_EQ_INT(pem("-----BEGIN CERTIFICATE-----\nAAAA\n"), 0);         /* unterminated */
    CHECK_EQ_INT(pem("-----END CERTIFICATE-----\n"), 0);                 /* END without BEGIN */
    snprintf(buf, sizeof(buf), "%s\x1b[2J", CERT);
    CHECK_EQ_INT(pem(buf), 0);                                          /* control byte */
    uint8_t nul[sizeof(CERT)];
    memcpy(nul, CERT, sizeof(CERT));
    CHECK_EQ_INT(fs_check_pem_bundle(nul, sizeof(CERT)), 0);            /* includes the NUL */
    size_t big = 1024 * 1024 + 1;
    uint8_t *b = malloc(big);
    CHECK(b != NULL);
    if (b) {
        memset(b, '#', big);
        memcpy(b, CERT, strlen(CERT));
        CHECK_EQ_INT(fs_check_pem_bundle(b, big), 0);                   /* over 1 MiB */
        CHECK_EQ_INT(fs_check_pem_bundle(b, big - 1), 1);
        free(b);
    }
    CHECK_EQ_INT(fs_check_pem_bundle(NULL, 0), 0);
}

static void test_gm9_sha(void)
{
    /* SHA-256("abc") from FIPS 180-2, as the 32 raw bytes GodMode9 stores. */
    static const uint8_t abc_sha[32] = {
        0xba, 0x78, 0x16, 0xbf, 0x8f, 0x01, 0xcf, 0xea, 0x41, 0x41, 0x40, 0xde, 0x5d, 0xae, 0x22, 0x23,
        0xb0, 0x03, 0x61, 0xa3, 0x96, 0x17, 0x7a, 0x9c, 0xb4, 0x10, 0xff, 0x61, 0xf2, 0x00, 0x15, 0xad,
    };
    const uint8_t *abc = (const uint8_t *)"abc";
    CHECK(fs_check_gm9_sha(abc, 3, abc_sha, 32));
    CHECK(!fs_check_gm9_sha(abc, 2, abc_sha, 32));
    CHECK(!fs_check_gm9_sha(abc, 3, abc_sha, 31));
    uint8_t bad[33];
    memcpy(bad, abc_sha, 32);
    bad[32] = 0;
    CHECK(!fs_check_gm9_sha(abc, 3, bad, 33)); /* trailing byte: not the raw format */
    bad[31] ^= 1;
    CHECK(!fs_check_gm9_sha(abc, 3, bad, 32));
}

int main(void)
{
    test_3dsx();
    test_pem();
    test_gm9_sha();
    return CHECK_DONE();
}
