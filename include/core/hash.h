/* SHA-256 (own implementation, FIPS 180-4) shared by the 3DS build and the host tests. */
#ifndef FIRMSYNC_CORE_HASH_H
#define FIRMSYNC_CORE_HASH_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define FS_SHA256_SIZE 32
#define FS_SHA256_HEX_SIZE 65 /* 64 hex digits + NUL */

/* Incremental SHA-256 (FIPS 180-4), for data that does not fit in memory at once. */
typedef struct {
    uint32_t state[8];
    uint64_t total_len; /* bytes fed so far */
    uint8_t block[64];
    size_t block_len;   /* bytes waiting in `block` */
} fs_sha256_ctx;

void fs_sha256_init(fs_sha256_ctx *ctx);
void fs_sha256_update(fs_sha256_ctx *ctx, const void *data, size_t len);
void fs_sha256_final(fs_sha256_ctx *ctx, uint8_t out[FS_SHA256_SIZE]);

/* SHA-256 of `len` bytes at `data` (data may be NULL when len is 0). */
void fs_sha256(const void *data, size_t len, uint8_t out[FS_SHA256_SIZE]);

/* Lowercase hex, NUL-terminated. */
void fs_sha256_to_hex(const uint8_t digest[FS_SHA256_SIZE], char out[FS_SHA256_HEX_SIZE]);

/* Exactly 64 hex digits (either case), nothing else. Returns false and leaves `out` untouched
 * on any other input, including NULL. */
bool fs_sha256_from_hex(const char *hex, uint8_t out[FS_SHA256_SIZE]);

#endif
