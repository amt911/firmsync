#include "core/content.h"

#include <string.h>

#include "core/hash.h"

static uint32_t get32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

bool fs_check_3dsx(const uint8_t *data, size_t len)
{
    if (data == NULL || len < 0x20 || memcmp(data, "3DSX", 4) != 0) {
        return false;
    }
    uint32_t header = (uint32_t)data[4] | ((uint32_t)data[5] << 8);
    uint32_t reloc = (uint32_t)data[6] | ((uint32_t)data[7] << 8);
    if ((header != 0x20 && header != 0x2C) || reloc != 8 || get32(data + 8) != 0 || len < header) {
        return false;
    }
    uint64_t code = get32(data + 0x10), rodata = get32(data + 0x14);
    uint64_t seg_data = get32(data + 0x18), bss = get32(data + 0x1C);
    if (bss > seg_data) {
        return false;
    }
    /* Header, three relocation headers, then the segments (data without its bss) are in the file. */
    uint64_t needed = (uint64_t)header + 3u * reloc + code + rodata + (seg_data - bss);
    return needed <= len;
}

static size_t count(const uint8_t *data, size_t len, const char *needle)
{
    size_t n = strlen(needle), found = 0;
    for (size_t i = 0; i + n <= len; i++) {
        if (memcmp(data + i, needle, n) == 0) {
            found++;
            i += n - 1;
        }
    }
    return found;
}

size_t fs_check_pem_bundle(const uint8_t *data, size_t len)
{
    if (data == NULL || len == 0 || len > 1024u * 1024u) {
        return 0;
    }
    for (size_t i = 0; i < len; i++) {
        uint8_t c = data[i];
        if ((c < 0x20 && c != '\t' && c != '\r' && c != '\n') || c == 0x7F) {
            return 0;
        }
    }
    size_t begins = count(data, len, "-----BEGIN CERTIFICATE-----");
    size_t ends = count(data, len, "-----END CERTIFICATE-----");
    return begins > 0 && begins == ends ? begins : 0;
}

bool fs_check_gm9_sha(const uint8_t *firm, size_t firm_len, const uint8_t *sha_file, size_t sha_len)
{
    if (sha_file == NULL || sha_len != FS_SHA256_SIZE) {
        return false;
    }
    uint8_t digest[FS_SHA256_SIZE];
    fs_sha256(firm, firm_len, digest);
    return memcmp(digest, sha_file, FS_SHA256_SIZE) == 0;
}
