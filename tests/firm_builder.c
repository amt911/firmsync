#include "firm_builder.h"

#include <string.h>

#include "core/hash.h"

uint32_t fb_get32(const uint8_t *buf, size_t off)
{
    return (uint32_t)buf[off] | ((uint32_t)buf[off + 1] << 8) | ((uint32_t)buf[off + 2] << 16) |
           ((uint32_t)buf[off + 3] << 24);
}

void fb_put32(uint8_t *buf, size_t off, uint32_t value)
{
    buf[off] = (uint8_t)value;
    buf[off + 1] = (uint8_t)(value >> 8);
    buf[off + 2] = (uint8_t)(value >> 16);
    buf[off + 3] = (uint8_t)(value >> 24);
}

void fb_rehash(uint8_t *buf, int i)
{
    fs_sha256(buf + fb_get32(buf, FB_SEC_OFFSET(i)), fb_get32(buf, FB_SEC_SIZE(i)), buf + FB_SEC_HASH(i));
}

size_t fb_build(uint8_t *buf, size_t cap, const fb_section secs[4], uint32_t arm9_entry,
                uint32_t arm11_entry)
{
    size_t total = 0x200;
    for (int i = 0; i < 4; i++) {
        if (secs[i].size != 0) {
            total = ((total + 0x1FF) & ~(size_t)0x1FF) + secs[i].size;
        }
    }
    if (total > cap) {
        return 0;
    }
    memset(buf, 0, total);
    memcpy(buf, "FIRM", 4);
    fb_put32(buf, FB_ARM11_ENTRY, arm11_entry);
    fb_put32(buf, FB_ARM9_ENTRY, arm9_entry);
    size_t off = 0x200;
    for (int i = 0; i < 4; i++) {
        if (secs[i].size == 0) {
            continue;
        }
        off = (off + 0x1FF) & ~(size_t)0x1FF;
        for (uint32_t b = 0; b < secs[i].size; b++) {
            buf[off + b] = (uint8_t)(secs[i].fill + b);
        }
        fb_put32(buf, FB_SEC_OFFSET(i), (uint32_t)off);
        fb_put32(buf, FB_SEC_ADDRESS(i), secs[i].address);
        fb_put32(buf, FB_SEC_SIZE(i), secs[i].size);
        fb_put32(buf, FB_SEC_HASH(i) - 4, i == 2 ? 0 : 1); /* copy method, as in the releases */
        fb_rehash(buf, i);
        off += secs[i].size;
    }
    return total;
}

size_t fb_luma_v13_5(uint8_t *buf, size_t cap)
{
    const fb_section secs[4] = {
        {0x18180000, 0x2A600, 0x11},
        {0x1FF80000, 0x800, 0x22},
        {0x08006000, 0x18A00, 0x33},
        {0x18000000, 0x7800, 0x44},
    };
    return fb_build(buf, cap, secs, 0x08006000, 0x1FF80000);
}

size_t fb_gm9_v2_2_3(uint8_t *buf, size_t cap)
{
    const fb_section secs[4] = {
        {0x08000040, 0x73C00, 0x55},
        {0x080A0000, 0x39800, 0x66},
        {0x1FF80000, 0x4000, 0x77},
        {0, 0, 0},
    };
    return fb_build(buf, cap, secs, 0x08000070, 0x1FF81DC0);
}
