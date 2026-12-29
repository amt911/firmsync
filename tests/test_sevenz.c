/* core/sevenz.c on a synthetic archive (tests/sevenz_fixture.h) and on thousands of damaged copies of it. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "check.h"
#include "core/sevenz.h"
#include "sevenz_fixture.h"

static uint8_t prog[2400], abin[500];
static char readme[181];

static void expected(void)
{
    for (uint32_t i = 0; i < 600; i++) { /* every third word is an ARM BL: what the ARM filter rewrites */
        uint32_t w = i % 3 == 0 ? 0xEB000000u | ((i * 37u) & 0xFFFFFFu) : 0xE1A00000u + i % 16u;
        for (int k = 0; k < 4; k++)
            prog[4 * i + (uint32_t)k] = (uint8_t)(w >> (8 * k));
    }
    for (int i = 0; i < 500; i++)
        abin[i] = (uint8_t)(i % 7);
    for (int i = 0; i < 20; i++)
        memcpy(readme + 9 * i, "read me, ", 10);
}

static int find(const fs_7z *z, const char *want, uint64_t *size, bool *dir)
{
    char name[256];
    for (size_t i = 0; i < fs_7z_count(z); i++) {
        CHECK_EQ_INT(fs_7z_entry(z, i, name, sizeof(name), size, dir), FS_7Z_OK);
        if (strcmp(name, want) == 0)
            return (int)i;
    }
    return -1;
}

static void check_file(fs_7z *z, const char *name, const void *want, size_t n)
{
    uint64_t size = 99;
    bool dir = true;
    const uint8_t *d = NULL;
    size_t len = 99;
    int i = find(z, name, &size, &dir);
    CHECK(i >= 0);
    if (i < 0)
        return;
    CHECK(!dir);
    CHECK_EQ_INT(size, n);
    CHECK_EQ_INT(fs_7z_read(z, (size_t)i, &d, &len), FS_7Z_OK);
    CHECK_EQ_INT(len, n);
    CHECK(d != NULL && len == n && memcmp(d, want, n) == 0);
}

static void test_reads_every_method(void)
{
    fs_7z *z = NULL;
    CHECK(fs_7z_is(FX_7Z, sizeof(FX_7Z)));
    CHECK_EQ_INT(fs_7z_open(FX_7Z, sizeof(FX_7Z), &z), FS_7Z_OK);
    if (z == NULL)
        return;
    CHECK_EQ_INT(fs_7z_count(z), 6);
    for (int round = 0; round < 2; round++) { /* in any order, more than once */
        check_file(z, "prog.firm", prog, sizeof(prog)); /* LZMA + ARM: what libarchive gets wrong */
        check_file(z, "README.md", readme, 180);        /* PPMd */
        check_file(z, "3ds/App/a.bin", abin, sizeof(abin));
        check_file(z, "3ds/App/a.bin", abin, sizeof(abin)); /* from the block already decoded */
        check_file(z, "3ds/App/empty", "", 0);
    }
    uint64_t size;
    bool dir = false;
    CHECK(find(z, "3ds/App", &size, &dir) >= 0);
    CHECK(dir);
    char small[9];
    CHECK_EQ_INT(fs_7z_entry(z, (size_t)find(z, "README.md", &size, &dir), small, sizeof(small), &size, &dir), FS_7Z_BAD_NAME); /* 9 + NUL */
    char fits[10];
    CHECK_EQ_INT(fs_7z_entry(z, (size_t)find(z, "README.md", &size, &dir), fits, sizeof(fits), &size, &dir), FS_7Z_OK);
    CHECK_EQ_STR(fits, "README.md");
    fs_7z_close(z);
    fs_7z_close(NULL);
}

static void test_not_a_7z(void)
{
    fs_7z *z = (fs_7z *)&z;
    CHECK(!fs_7z_is(FX_7Z, 5));
    CHECK(fs_7z_is(FX_7Z, 6));
    CHECK(!fs_7z_is((const uint8_t *)"PK\3\4....", 8));
    CHECK_EQ_INT(fs_7z_open((const uint8_t *)"PK\3\4....", 8, &z), FS_7Z_DAMAGED);
    CHECK(z == NULL);
    for (size_t n = 0; n < sizeof(FX_7Z); n++) { /* cut anywhere */
        CHECK(fs_7z_open(FX_7Z, n, &z) != FS_7Z_OK);
        CHECK(z == NULL);
    }
}

/* One wrong byte anywhere: it does not open, or each file fails or comes out exactly right. Never other bytes, never a crash. */
static void test_damage_is_never_accepted(void)
{
    static uint8_t bad[sizeof(FX_7Z)];
    unsigned refused = 0;
    for (size_t at = 0; at < sizeof(FX_7Z); at++) {
        for (unsigned bit = 0; bit < 8; bit++) {
            memcpy(bad, FX_7Z, sizeof(bad));
            bad[at] ^= (uint8_t)(1u << bit);
            fs_7z *z = NULL;
            if (fs_7z_open(bad, sizeof(bad), &z) != FS_7Z_OK) {
                refused++;
                continue;
            }
            for (size_t i = 0; i < fs_7z_count(z); i++) {
                char name[256];
                uint64_t size;
                bool dir;
                const uint8_t *d;
                size_t len;
                CHECK_EQ_INT(fs_7z_entry(z, i, name, sizeof(name), &size, &dir), FS_7Z_OK);
                if (fs_7z_read(z, i, &d, &len) != FS_7Z_OK) {
                    refused++;
                    CHECK_EQ_INT(len, 0);
                    CHECK(fs_7z_read(z, i, &d, &len) != FS_7Z_OK); /* asked again: still refused */
                } else if (strcmp(name, "prog.firm") == 0) {
                    CHECK(len == sizeof(prog) && memcmp(d, prog, len) == 0);
                } else if (strcmp(name, "3ds/App/a.bin") == 0) {
                    CHECK(len == sizeof(abin) && memcmp(d, abin, len) == 0);
                } else if (strcmp(name, "README.md") == 0) {
                    CHECK(len == 180 && memcmp(d, readme, len) == 0);
                }
            }
            fs_7z_close(z);
        }
    }
    CHECK(refused > sizeof(FX_7Z) * 4);
}

static fs_7z_result read_first(const uint8_t *data, size_t n)
{
    fs_7z *z = NULL;
    const uint8_t *d;
    size_t len = 99;
    fs_7z_result r = fs_7z_open(data, n, &z);
    CHECK_EQ_INT(r, FS_7Z_OK);
    if (r != FS_7Z_OK)
        return r;
    r = fs_7z_read(z, 0, &d, &len);
    CHECK_EQ_INT(len, 0);
    fs_7z_close(z);
    return r;
}

static void test_each_refusal(void)
{
    CHECK_EQ_INT(read_first(FX_BIG, sizeof(FX_BIG)), FS_7Z_TOO_BIG); /* a few bytes that unpack to 16 MiB + 1 */
    CHECK_EQ_INT(read_first(FX_AES, sizeof(FX_AES)), FS_7Z_UNSUPPORTED);
    CHECK_EQ_INT(read_first(FX_NOCRC, sizeof(FX_NOCRC)), FS_7Z_DAMAGED); /* nothing says its bytes are right */
    fs_7z *z = NULL;
    char name[256];
    uint64_t size;
    bool dir;
    CHECK_EQ_INT(fs_7z_open(FX_NAME, sizeof(FX_NAME), &z), FS_7Z_OK);
    CHECK_EQ_INT(fs_7z_entry(z, 0, name, sizeof(name), &size, &dir), FS_7Z_BAD_NAME);
    fs_7z_close(z);
}

static void test_messages(void)
{
    for (int r = FS_7Z_OK; r <= FS_7Z_BAD_NAME; r++) {
        CHECK(fs_7z_result_message((fs_7z_result)r, FS_LANG_EN)[0] != '\0');
        CHECK(strcmp(fs_7z_result_message((fs_7z_result)r, FS_LANG_EN), fs_7z_result_message((fs_7z_result)r, FS_LANG_ES)) != 0);
    }
    CHECK_EQ_STR(fs_7z_result_message((fs_7z_result)99, FS_LANG_EN), "");
}

int main(void)
{
    expected();
    test_reads_every_method();
    test_not_a_7z();
    test_damage_is_never_accepted();
    test_each_refusal();
    test_messages();
    return CHECK_DONE();
}
