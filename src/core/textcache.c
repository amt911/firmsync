#include "core/textcache.h"

#include <string.h>

uint32_t fs_tc_hash(const char *s) /* FNV-1a */
{
    uint32_t h = 2166136261u;
    for (; *s != '\0'; s++) {
        h = (h ^ (uint8_t)*s) * 16777619u;
    }
    return h;
}

int fs_tc_find(const fs_textcache *c, const char *s, float px, bool bold, bool wide, float maxw)
{
    uint32_t h = fs_tc_hash(s);
    for (int i = 0; i < c->n; i++) {
        const fs_tc_slot *e = &c->slot[i];
        if (e->hash == h && e->px == px && e->bold == bold && e->wide == wide && e->maxw == maxw && strcmp(e->s, s) == 0) {
            return i;
        }
    }
    return -1;
}

int fs_tc_add(fs_textcache *c, const char *s, float px, bool bold, bool wide, float maxw, int glyphs, int max_glyphs)
{
    size_t len = strlen(s);
    if (len >= FS_TC_STRING_MAX) {
        return -1;
    }
    if (c->n >= FS_TC_SLOTS || c->glyphs + glyphs > max_glyphs) {
        c->full = true;
        return -1;
    }
    fs_tc_slot *e = &c->slot[c->n];
    e->hash = fs_tc_hash(s);
    e->px = px;
    e->maxw = maxw;
    e->bold = bold;
    e->wide = wide;
    memcpy(e->s, s, len + 1);
    c->glyphs += glyphs;
    return c->n++;
}

void fs_tc_clear(fs_textcache *c)
{
    c->n = c->glyphs = 0;
    c->full = false;
}
