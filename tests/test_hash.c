#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "check.h"
#include "core/hash.h"

/* Expected digests: FIPS 180-2 examples (B.1, B.2, B.3) and the empty string. */
static void check_digest(const void *data, size_t len, const char *expected_hex)
{
    uint8_t digest[32];
    char hex[65];
    fs_sha256(data, len, digest);
    fs_sha256_to_hex(digest, hex);
    CHECK_EQ_STR(hex, expected_hex);
}

static void test_known_vectors(void)
{
    check_digest("", 0, "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    check_digest("abc", 3, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    const char *two_blocks = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
    check_digest(two_blocks, strlen(two_blocks),
                 "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
    size_t million = 1000000;
    char *as = malloc(million);
    CHECK(as != NULL);
    if (as) {
        memset(as, 'a', million);
        check_digest(as, million, "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
        free(as);
    }
}

/* Lengths around the 64-byte block and the 56-byte padding boundary, all 'a'.
 * Expected values from `head -c N /dev/zero | tr '\0' a | sha256sum`. */
static void test_block_boundaries(void)
{
    static const struct { size_t len; const char *hex; } cases[] = {
        {55, "9f4390f8d30c2dd92ec9f095b65e2b9ae9b0a925a5258e241c9f1e910f734318"},
        {56, "b35439a4ac6f0948b6d6f9e3c6af0f5f590ce20f1bde7090ef7970686ec6738a"},
        {63, "7d3e74a05d7db15bce4ad9ec0658ea98e3f06eeecf16b4c6fff2da457ddc2f34"},
        {64, "ffe054fe7ae0cb6dc65c3af9b61d5209f439851db43d0ba5997337df154668eb"},
        {65, "635361c48bb9eab14198e76ea8ab7f1a41685d6ad62aa9146d301d4f17eb0ae0"},
        {119, "31eba51c313a5c08226adf18d4a359cfdfd8d2e816b13f4af952f7ea6584dcfb"},
        {120, "2f3d335432c70b580af0e8e1b3674a7c020d683aa5f73aaaedfdc55af904c21c"},
        {127, "c57e9278af78fa3cab38667bef4ce29d783787a2f731d4e12200270f0c32320a"},
        {128, "6836cf13bac400e9105071cd6af47084dfacad4e5e302c94bfed24e013afb73e"},
        {129, "c12cb024a2e5551cca0e08fce8f1c5e314555cc3fef6329ee994a3db752166ae"},
    };
    char buf[129];
    memset(buf, 'a', sizeof(buf));
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        check_digest(buf, cases[i].len, cases[i].hex);
    }
}

/* Feeding the same bytes in pieces gives the same digest as one call. */
static void test_streaming(void)
{
    const char *fox = "The quick brown fox jumps over the lazy dog";
    const char *expected = "d7a8fbb307d7809469ca9abcb0082e4f8d5651e46d3cdb762d02d0bf37c9e592";
    static const size_t chunk_sizes[] = {1, 7, 43};
    for (size_t c = 0; c < 3; c++) {
        fs_sha256_ctx ctx;
        fs_sha256_init(&ctx);
        size_t len = strlen(fox);
        for (size_t off = 0; off < len; off += chunk_sizes[c]) {
            size_t n = len - off < chunk_sizes[c] ? len - off : chunk_sizes[c];
            fs_sha256_update(&ctx, fox + off, n);
        }
        uint8_t digest[32];
        char hex[65];
        fs_sha256_final(&ctx, digest);
        fs_sha256_to_hex(digest, hex);
        CHECK_EQ_STR(hex, expected);
    }

    /* 129 bytes as 64 + 1 + 64: crosses a full block, a partial one, then another full one. */
    char buf[129];
    memset(buf, 'a', sizeof(buf));
    fs_sha256_ctx ctx;
    fs_sha256_init(&ctx);
    fs_sha256_update(&ctx, buf, 64);
    fs_sha256_update(&ctx, buf, 1);
    fs_sha256_update(&ctx, buf, 64);
    fs_sha256_update(&ctx, buf, 0);
    uint8_t digest[32];
    char hex[65];
    fs_sha256_final(&ctx, digest);
    fs_sha256_to_hex(digest, hex);
    CHECK_EQ_STR(hex, "c12cb024a2e5551cca0e08fce8f1c5e314555cc3fef6329ee994a3db752166ae");
}

static void test_from_hex(void)
{
    const char *abc_hex = "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad";
    const uint8_t abc_bytes[32] = {
        0xba, 0x78, 0x16, 0xbf, 0x8f, 0x01, 0xcf, 0xea, 0x41, 0x41, 0x40, 0xde, 0x5d, 0xae, 0x22, 0x23,
        0xb0, 0x03, 0x61, 0xa3, 0x96, 0x17, 0x7a, 0x9c, 0xb4, 0x10, 0xff, 0x61, 0xf2, 0x00, 0x15, 0xad,
    };
    uint8_t out[32];
    CHECK(fs_sha256_from_hex(abc_hex, out));
    CHECK_EQ_MEM(out, abc_bytes, 32);
    CHECK(fs_sha256_from_hex("BA7816BF8F01CFEA414140DE5DAE2223B00361A396177A9CB410FF61F20015AD", out));
    CHECK_EQ_MEM(out, abc_bytes, 32);

    /* 63 chars, 65 chars, a non-hex digit, a leading space, NULL */
    CHECK(!fs_sha256_from_hex("a7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", out));
    CHECK(!fs_sha256_from_hex("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad0", out));
    CHECK(!fs_sha256_from_hex("ga7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", out));
    CHECK(!fs_sha256_from_hex(" ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015a", out));
    CHECK(!fs_sha256_from_hex(NULL, out));
}

int main(void)
{
    test_known_vectors();
    test_block_boundaries();
    test_streaming();
    test_from_hex();
    return CHECK_DONE();
}
