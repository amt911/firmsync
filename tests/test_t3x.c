#include <stdlib.h>
#include <string.h>

#include "check.h"
#include "core/t3x.h"

/* A sheet is built here from hand-written parts: header, sub-image table, LZ11 blocks. */
typedef struct {
    uint8_t d[16384];
    size_t n;
    size_t flags_at; /* where the current flags byte is; 0 = none open */
    int bits;
} sheet;

static void put(sheet *s, unsigned v) { s->d[s->n++] = (uint8_t)v; }

static void header(sheet *s, unsigned nsub, unsigned packed, unsigned fmt, unsigned mips)
{
    s->n = 0;
    s->flags_at = 0;
    s->bits = 8;
    put(s, nsub & 0xFF);
    put(s, nsub >> 8);
    put(s, packed);
    put(s, fmt);
    put(s, mips);
}

static void sub(sheet *s, unsigned w, unsigned h, unsigned l, unsigned t, unsigned r, unsigned b)
{
    unsigned v[6] = {w, h, l, t, r, b};
    for (int i = 0; i < 6; i++) {
        put(s, v[i] & 0xFF);
        put(s, v[i] >> 8);
    }
}

static void stream_head(sheet *s, unsigned type, unsigned size)
{
    put(s, type);
    put(s, size & 0xFF);
    put(s, (size >> 8) & 0xFF);
    put(s, size >> 16);
    s->bits = 8;
}

static void item(sheet *s, int compressed)
{
    if (s->bits == 8) {
        s->flags_at = s->n;
        put(s, 0);
        s->bits = 0;
    }
    if (compressed) {
        s->d[s->flags_at] |= (uint8_t)(0x80 >> s->bits);
    }
    s->bits++;
}

static void lit(sheet *s, unsigned v)
{
    item(s, 0);
    put(s, v);
}

/* form 0 normal (len 1-16), 1 extended (17-272), 2 extra-extended (273-65808); dist is disp + 1 */
static void ref(sheet *s, int form, unsigned len, unsigned dist)
{
    unsigned d = dist - 1;
    item(s, 1);
    if (form == 0) {
        put(s, ((len - 1) << 4) | (d >> 8));
        put(s, d & 0xFF);
    } else if (form == 1) {
        unsigned v = len - 0x11;
        put(s, v >> 4);
        put(s, ((v & 0xF) << 4) | (d >> 8));
        put(s, d & 0xFF);
    } else {
        unsigned v = len - 0x111;
        put(s, 0x10 | (v >> 12));
        put(s, (v >> 4) & 0xFF);
        put(s, ((v & 0xF) << 4) | (d >> 8));
        put(s, d & 0xFF);
    }
}

/* 8x8, 2 sub-images, 4 literals + one block of each form: 4 + 4 + 248 = 256 bytes */
static void valid(sheet *s)
{
    header(s, 2, 0x00, 0, 0); /* log2 0 and 0: 8 x 8 */
    sub(s, 8, 8, 0, 0, 1024, 1024);
    sub(s, 4, 4, 0, 0, 512, 512);
    stream_head(s, 0x11, 256);
    for (unsigned i = 0; i < 4; i++) {
        lit(s, i);
    }
    ref(s, 0, 4, 4);
    ref(s, 1, 248, 4);
}

static bool run(const sheet *s, size_t len, fs_t3x_info *i, char *err)
{
    err[0] = '\0';
    /* an exact-size heap copy: ASan sees any read past `len` */
    uint8_t *copy = malloc(len > 0 ? len : 1);
    CHECK(copy != NULL);
    if (copy == NULL) {
        return false;
    }
    memcpy(copy, s->d, len);
    bool ok = fs_t3x_check(copy, len, i, err, 128);
    free(copy);
    return ok;
}

static void rejected(const sheet *s, size_t len, const char *what)
{
    fs_t3x_info i;
    char err[128];
    bool ok = run(s, len, &i, err);
    if (ok) {
        fprintf(stderr, "  case accepted but must be refused: %s\n", what);
    }
    CHECK(!ok);
    CHECK(err[0] != '\0');
}

static void test_valid(void)
{
    sheet s;
    fs_t3x_info i;
    char err[128];
    valid(&s);
    CHECK(run(&s, s.n, &i, err));
    CHECK_EQ_INT(i.nsub, 2);
    CHECK_EQ_INT(i.width, 8);
    CHECK_EQ_INT(i.height, 8);
    CHECK_EQ_INT(i.tex_bytes, 256);
    CHECK_EQ_INT(i.trailing, 0);
    CHECK(fs_t3x_check(s.d, s.n, NULL, NULL, 0));
    s.d[s.n] = 1;
    s.d[s.n + 1] = 2;
    s.d[s.n + 2] = 3;
    CHECK(run(&s, s.n + 3, &i, err));
    CHECK_EQ_INT(i.trailing, 3);
}

static void test_short(void)
{
    sheet s;
    valid(&s);
    rejected(&s, 0, "len 0");
    rejected(&s, 4, "len < 5");
    CHECK(!fs_t3x_check(NULL, 100, NULL, NULL, 0));
    rejected(&s, 5 + 12, "shorter than the table");
    rejected(&s, 5 + 24 + 3, "no room for the stream header");
}

static void test_count(void)
{
    sheet s;
    /* the rest of each file is valid, so only the count can refuse it */
    header(&s, 0, 0x00, 0, 0);
    stream_head(&s, 0x11, 256);
    lit(&s, 1);
    ref(&s, 1, 255, 1);
    rejected(&s, s.n, "0 sub-images");
    fs_t3x_info i;
    char err[128];
    unsigned counts[3] = {1024, 1025};
    for (int k = 0; k < 2; k++) {
        header(&s, counts[k], 0x00, 0, 0);
        for (unsigned j = 0; j < counts[k]; j++) {
            sub(&s, 8, 8, 0, 0, 8, 8);
        }
        stream_head(&s, 0x11, 256);
        lit(&s, 1);
        ref(&s, 1, 255, 1);
        if (k == 0) {
            CHECK(run(&s, s.n, &i, err));
            CHECK_EQ_INT(i.nsub, 1024);
        } else {
            rejected(&s, s.n, "1025 sub-images");
        }
    }
}

static void test_header_fields(void)
{
    sheet s;
    valid(&s);
    s.d[2] = 0x40;
    rejected(&s, s.n, "type 1");
    valid(&s);
    s.d[3] = 1;
    rejected(&s, s.n, "format 1");
    valid(&s);
    s.d[4] = 1;
    rejected(&s, s.n, "mipmapLevels 1");
}

static void test_sub_images(void)
{
    sheet s;
    valid(&s);
    s.d[5] = 9;
    rejected(&s, s.n, "9 wide in an 8 wide texture");
    valid(&s);
    s.d[7] = 9;
    rejected(&s, s.n, "9 high in an 8 high texture");
    valid(&s); /* exactly as wide and high as the texture: accepted */
    fs_t3x_info i8;
    char err8[128];
    CHECK(run(&s, s.n, &i8, err8));
    valid(&s);
    valid(&s);
    s.d[7] = 0;
    s.d[5 + 12 + 2] = 0;
    s.d[5 + 12 + 3] = 0;
    rejected(&s, s.n, "0 high");
    valid(&s);
    s.d[5 + 8] = 0x01;
    s.d[5 + 9] = 0x04; /* right 1025 */
    rejected(&s, s.n, "right 1025");
    valid(&s);
    s.d[5 + 8] = 0x00;
    s.d[5 + 9] = 0x04; /* right 1024 is fine */
    fs_t3x_info i;
    char err[128];
    CHECK(run(&s, s.n, &i, err));
    valid(&s);
    s.d[5 + 6] = 0x01; /* left 1025 */
    s.d[5 + 7] = 0x04;
    rejected(&s, s.n, "left 1025");
}

static void test_stream_head(void)
{
    sheet s;
    valid(&s);
    s.d[5 + 24] = 0x10;
    rejected(&s, s.n, "first byte 0x10");
    valid(&s);
    s.d[5 + 24 + 1] = 0; /* the extended-size form: a zero 24-bit size, the real one in the next 4 bytes */
    s.d[5 + 24 + 2] = 0;
    rejected(&s, s.n, "extended size, 24-bit size 0");
    /* 0x91: type 0x11 with the 0x80 extended-size flag; the size is valid, so only the type byte can refuse it */
    header(&s, 2, 0x00, 0, 0);
    sub(&s, 8, 8, 0, 0, 1024, 1024);
    sub(&s, 4, 4, 0, 0, 512, 512);
    put(&s, 0x91);
    put(&s, 0x00);
    put(&s, 0x01);
    put(&s, 0x00);
    s.bits = 8;
    for (unsigned k = 0; k < 4; k++) {
        lit(&s, k);
    }
    ref(&s, 0, 4, 4);
    ref(&s, 1, 248, 4);
    rejected(&s, s.n, "0x91 extended-size header");
    valid(&s);
    s.d[5 + 24 + 1] = 0xFC; /* 252 */
    rejected(&s, s.n, "size 252");
    valid(&s);
    s.d[5 + 24 + 1] = 0x04; /* 260 */
    s.d[5 + 24 + 2] = 0x01;
    rejected(&s, s.n, "size 260");
}

static void test_back_reference_boundary(void)
{
    sheet s;
    fs_t3x_info i;
    char err[128];
    /* 4 literals, then a copy of the 4 produced bytes: dist == produced, accepted */
    valid(&s);
    CHECK(run(&s, s.n, &i, err));
    /* dist == produced + 1 reaches one byte before the start: refused */
    header(&s, 2, 0x00, 0, 0);
    sub(&s, 8, 8, 0, 0, 1024, 1024);
    sub(&s, 4, 4, 0, 0, 512, 512);
    stream_head(&s, 0x11, 256);
    for (unsigned k = 0; k < 4; k++) {
        lit(&s, k);
    }
    ref(&s, 0, 4, 5);
    ref(&s, 1, 248, 4);
    rejected(&s, s.n, "dist == produced + 1");
    /* the very first item is a reference to nothing */
    header(&s, 2, 0x00, 0, 0);
    sub(&s, 8, 8, 0, 0, 1024, 1024);
    sub(&s, 4, 4, 0, 0, 512, 512);
    stream_head(&s, 0x11, 256);
    ref(&s, 1, 256, 1);
    rejected(&s, s.n, "reference with nothing produced");
}

static void test_truncated(void)
{
    sheet s;
    valid(&s);
    rejected(&s, s.n - 1, "ends inside the last block");
    rejected(&s, s.n - 3, "last block missing");
    header(&s, 1, 0x00, 0, 0);
    sub(&s, 8, 8, 0, 0, 1024, 1024);
    stream_head(&s, 0x11, 256);
    for (unsigned k = 0; k < 10; k++) {
        lit(&s, k);
    }
    rejected(&s, s.n, "10 literals then the end");
    header(&s, 1, 0x00, 0, 0);
    sub(&s, 8, 8, 0, 0, 1024, 1024);
    stream_head(&s, 0x11, 256);
    for (unsigned k = 0; k < 8; k++) {
        lit(&s, k);
    }
    rejected(&s, s.n, "8 literals, then no flags byte");
}

static void test_forms(void)
{
    sheet s;
    fs_t3x_info i;
    char err[128];
    /* extra-extended: 32x32 = 4096 bytes = 4 literals + 4092 copied by one block of 0x111 + 3819 */
    header(&s, 1, 0x12, 0, 0); /* log2 2 and 2: 32 x 32 */
    sub(&s, 32, 32, 0, 0, 1024, 1024);
    stream_head(&s, 0x11, 4096);
    for (unsigned k = 0; k < 4; k++) {
        lit(&s, k);
    }
    ref(&s, 2, 4092, 4);
    CHECK(run(&s, s.n, &i, err));
    CHECK_EQ_INT(i.width, 32);
    CHECK_EQ_INT(i.height, 32);
    CHECK_EQ_INT(i.tex_bytes, 4096);
    /* one byte short: the same blocks fall short of 4096 */
    header(&s, 1, 0x12, 0, 0);
    sub(&s, 32, 32, 0, 0, 1024, 1024);
    stream_head(&s, 0x11, 4096);
    for (unsigned k = 0; k < 4; k++) {
        lit(&s, k);
    }
    ref(&s, 2, 4091, 4);
    rejected(&s, s.n, "extra-extended block one byte short");
    /* the same block, longer than needed: libctru clips it, so it is accepted */
    header(&s, 1, 0x12, 0, 0);
    sub(&s, 32, 32, 0, 0, 1024, 1024);
    stream_head(&s, 0x11, 4096);
    for (unsigned k = 0; k < 4; k++) {
        lit(&s, k);
    }
    ref(&s, 2, 5000, 4);
    CHECK(run(&s, s.n, &i, err));
    /* extended block byte 17 long: 4 + 4 + 17 + ... in an 8x8 sheet, hand bytes: 00 00 00 = len 0x11 dist 1 */
    header(&s, 1, 0x00, 0, 0);
    sub(&s, 8, 8, 0, 0, 1024, 1024);
    stream_head(&s, 0x11, 256);
    lit(&s, 7);
    item(&s, 1);
    put(&s, 0x0E);
    put(&s, 0xE0);
    put(&s, 0x00); /* v = 0xEE = 238, len 255, dist 1: 1 + 255 = 256 */
    CHECK(run(&s, s.n, &i, err));
    CHECK_EQ_INT(i.trailing, 0);
}

int main(void)
{
    test_valid();
    test_short();
    test_count();
    test_header_fields();
    test_sub_images();
    test_stream_head();
    test_back_reference_boundary();
    test_truncated();
    test_forms();
    return CHECK_DONE();
}
