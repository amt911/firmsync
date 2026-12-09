/* Builds synthetic FIRM images in memory for the tests (no real firmware in the repo). */
#ifndef FIRMSYNC_TESTS_FIRM_BUILDER_H
#define FIRMSYNC_TESTS_FIRM_BUILDER_H

#include <stddef.h>
#include <stdint.h>

typedef struct {
    uint32_t address;
    uint32_t size; /* 0 = empty section */
    uint8_t fill;  /* data byte i is (fill + i) & 0xFF, so every section hashes differently */
} fb_section;

/* Header + up to 4 sections laid out one after another from 0x200, each offset rounded up to
 * 0x200; header hashes computed. Returns the image size, or 0 if `cap` is too small. */
size_t fb_build(uint8_t *buf, size_t cap, const fb_section secs[4], uint32_t arm9_entry,
                uint32_t arm11_entry);

/* Layouts copied from the real releases (docs/RESEARCH.md § 4); data is synthetic. */
size_t fb_luma_v13_5(uint8_t *buf, size_t cap);
size_t fb_gm9_v2_2_3(uint8_t *buf, size_t cap);

uint32_t fb_get32(const uint8_t *buf, size_t off);
void fb_put32(uint8_t *buf, size_t off, uint32_t value);

/* Header field offsets of section `i`. */
#define FB_SEC_OFFSET(i) (0x40 + 0x30 * (i))
#define FB_SEC_ADDRESS(i) (0x44 + 0x30 * (i))
#define FB_SEC_SIZE(i) (0x48 + 0x30 * (i))
#define FB_SEC_HASH(i) (0x50 + 0x30 * (i))
#define FB_ARM11_ENTRY 0x08
#define FB_ARM9_ENTRY 0x0C

/* Recomputes section i's header hash after a test changed its fields or data. */
void fb_rehash(uint8_t *buf, int i);

#endif
