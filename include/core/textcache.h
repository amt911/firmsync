/* Which strings src/ui.c has already laid out: measuring and parsing a string costs far more than drawing it, and most strings
 * stay the same from frame to frame. Pure: this keeps the keys, src/ui.c keeps the laid-out text of each slot. */
#ifndef FIRMSYNC_CORE_TEXTCACHE_H
#define FIRMSYNC_CORE_TEXTCACHE_H

#include <stdbool.h>
#include <stdint.h>

#define FS_TC_SLOTS 160
#define FS_TC_STRING_MAX 192 /* bytes with the NUL; a longer string is never kept */

typedef struct {
    uint32_t hash;
    float px, maxw;
    bool bold, wide;
    char s[FS_TC_STRING_MAX];
} fs_tc_slot;

typedef struct {
    int n, glyphs; /* slots in use; glyphs they hold */
    bool full;     /* a string did not fit since the last clear: the owner clears between two frames */
    fs_tc_slot slot[FS_TC_SLOTS];
} fs_textcache;

uint32_t fs_tc_hash(const char *s);
/* The slot of that string at that size, weight, font set (`wide`: the 800 px top screen's) and width limit, or -1. */
int fs_tc_find(const fs_textcache *c, const char *s, float px, bool bold, bool wide, float maxw);
/* Takes a slot for it. -1 when the string is too long to keep, or (then `full` is set) when there is no slot left or its
 * `glyphs` would pass `max_glyphs` in total. */
int fs_tc_add(fs_textcache *c, const char *s, float px, bool bold, bool wide, float maxw, int glyphs, int max_glyphs);
void fs_tc_clear(fs_textcache *c);

#endif
