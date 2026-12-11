#include <stdlib.h>
#include <string.h>

#include "check.h"
#include "core/t3x.h"

/* A sheet is built here from hand-written parts: header, sub-image table, LZ11 blocks. */
typedef struct {
    uint8_t d[40000];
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
    bool ok = fs_t3x_check(FS_LANG_EN, copy, len, i, err, 128);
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
    CHECK(fs_t3x_check(FS_LANG_EN, s.d, s.n, NULL, NULL, 0));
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
    CHECK(!fs_t3x_check(FS_LANG_EN, NULL, 100, NULL, NULL, 0));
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
    fs_t3x_info i;
    char err[128];
    valid(&s);
    s.d[5] = 9;
    rejected(&s, s.n, "9 wide in an 8 wide texture");
    valid(&s);
    s.d[7] = 9;
    rejected(&s, s.n, "9 high in an 8 high texture");
    valid(&s); /* exactly as wide and high as the texture: accepted */
    CHECK(run(&s, s.n, &i, err));
    valid(&s);
    s.d[5] = 0;
    s.d[6] = 0;
    rejected(&s, s.n, "0 wide");
    valid(&s);
    s.d[7] = 0;
    s.d[8] = 0;
    rejected(&s, s.n, "0 high");
    /* each coordinate (left, top, right, bottom) at 1025 is refused, at 1024 accepted */
    const char *names[4] = {"left 1025", "top 1025", "right 1025", "bottom 1025"};
    for (int k = 0; k < 4; k++) {
        valid(&s);
        s.d[5 + 4 + 2 * k] = 0x01;
        s.d[5 + 5 + 2 * k] = 0x04;
        rejected(&s, s.n, names[k]);
        valid(&s);
        s.d[5 + 4 + 2 * k] = 0x00;
        s.d[5 + 5 + 2 * k] = 0x04;
        CHECK(run(&s, s.n, &i, err));
    }
}

/* packed 0x01: 16 wide, 8 high (width and height are not swapped) */
static void wide(sheet *s, unsigned sw, unsigned sh)
{
    header(s, 1, 0x01, 0, 0);
    sub(s, sw, sh, 0, 0, 1024, 1024);
    stream_head(s, 0x11, 512);
    lit(s, 1);
    ref(s, 2, 511, 1);
}

static void test_non_square(void)
{
    sheet s;
    fs_t3x_info i;
    char err[128];
    wide(&s, 16, 8);
    CHECK(run(&s, s.n, &i, err));
    CHECK_EQ_INT(i.width, 16);
    CHECK_EQ_INT(i.height, 8);
    CHECK_EQ_INT(i.tex_bytes, 512);
    wide(&s, 17, 8);
    rejected(&s, s.n, "17 wide in a 16 wide texture");
    wide(&s, 16, 9);
    rejected(&s, s.n, "9 high in an 8 high texture (16 x 8)");
    /* 8 x 16 (packed 0x08): a 9 wide sub-image is refused, a 16 high one accepted */
    header(&s, 1, 0x08, 0, 0);
    sub(&s, 8, 16, 0, 0, 1024, 1024);
    stream_head(&s, 0x11, 512);
    lit(&s, 1);
    ref(&s, 2, 511, 1);
    CHECK(run(&s, s.n, &i, err));
    CHECK_EQ_INT(i.width, 8);
    CHECK_EQ_INT(i.height, 16);
    header(&s, 1, 0x08, 0, 0);
    sub(&s, 9, 16, 0, 0, 1024, 1024);
    stream_head(&s, 0x11, 512);
    lit(&s, 1);
    ref(&s, 2, 511, 1);
    rejected(&s, s.n, "9 wide in an 8 x 16 texture");
}

static void test_reserved_bit(void)
{
    sheet s;
    valid(&s);
    s.d[2] = 0x80;
    rejected(&s, s.n, "header bit 7");
}

static void test_error_language(void)
{
    sheet s;
    char en[128] = "", es[128] = "";
    valid(&s);
    s.d[3] = 1;
    CHECK(!fs_t3x_check(FS_LANG_EN, s.d, s.n, NULL, en, sizeof en));
    CHECK(!fs_t3x_check(FS_LANG_ES, s.d, s.n, NULL, es, sizeof es));
    CHECK_EQ_STR(en, "texture format is not RGBA8");
    CHECK_EQ_STR(es, "el formato de la textura no es RGBA8");
}

/* Back-reference displacement in all three block forms, on a 64 x 64 texture (16384 bytes): `p` bytes are produced
 * first (one literal and a run at distance 1), then one probe block of `form` copies from `dist` back. */
static void fill(sheet *s, unsigned p)
{
    header(s, 1, 0x1B, 0, 0); /* 64 x 64 */
    sub(s, 64, 64, 0, 0, 1024, 1024);
    stream_head(s, 0x11, 16384);
    lit(s, 0);
    unsigned left = p - 1;
    while (left > 0) {
        unsigned n = left > 65000 ? 65000 : left;
        ref(s, n <= 16 ? 0 : n <= 272 ? 1 : 2, n, 1);
        left -= n;
    }
}

static void probe(sheet *s, int form, unsigned dist)
{
    ref(s, form, form == 0 ? 5 : form == 1 ? 20 : 294, dist);
    ref(s, 2, 16384, 1); /* the rest, clipped */
}

static void test_displacement(void)
{
    static const unsigned produced[] = {255, 256, 257, 300, 1000, 4095, 4096};
    fs_t3x_info i;
    char err[128];
    sheet *s = malloc(sizeof *s);
    CHECK(s != NULL);
    if (s == NULL) {
        return;
    }
    for (int form = 0; form < 3; form++) {
        for (size_t k = 0; k < sizeof produced / sizeof produced[0]; k++) {
            unsigned p = produced[k];
            fill(s, p);
            probe(s, form, p); /* dist == produced: accepted */
            if (!run(s, s->n, &i, err)) {
                fprintf(stderr, "  form %d: dist == produced == %u refused\n", form, p);
            }
            CHECK(run(s, s->n, &i, err));
            if (p < 4096) {
                fill(s, p);
                probe(s, form, p + 1); /* one byte too far: refused */
                rejected(s, s->n, "dist == produced + 1");
            }
        }
    }
    free(s);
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

static void test_normal_length(void)
{
    sheet s;
    fs_t3x_info i;
    char err[128];
    /* 4 literals, normal block 4, extended block 247: 255 bytes, one short of 256 */
    header(&s, 1, 0x00, 0, 0);
    sub(&s, 8, 8, 0, 0, 1024, 1024);
    stream_head(&s, 0x11, 256);
    for (unsigned k = 0; k < 4; k++) {
        lit(&s, k);
    }
    ref(&s, 0, 4, 4);
    ref(&s, 1, 247, 4);
    rejected(&s, s.n, "normal block 4 + extended 247 = 255");
    header(&s, 1, 0x00, 0, 0);
    sub(&s, 8, 8, 0, 0, 1024, 1024);
    stream_head(&s, 0x11, 256);
    for (unsigned k = 0; k < 4; k++) {
        lit(&s, k);
    }
    ref(&s, 0, 4, 4);
    ref(&s, 1, 248, 4);
    CHECK(run(&s, s.n, &i, err));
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
    test_normal_length();
    test_non_square();
    test_reserved_bit();
    test_error_language();
    test_displacement();
    return CHECK_DONE();
}
