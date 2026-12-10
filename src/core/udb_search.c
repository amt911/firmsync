#include "core/udb_search.h"

#include <stdio.h>
#include <string.h>

#include "cJSON.h"
#include "core/udb_icons.h"

static char lower(char c)
{
    return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c;
}

static bool contains(const char *hay, const char *needle, size_t nn)
{
    size_t hn = strlen(hay);
    if (nn > hn) {
        return false;
    }
    for (size_t i = 0; i + nn <= hn; i++) {
        size_t k = 0;
        while (k < nn && lower(hay[i + k]) == needle[k]) {
            k++;
        }
        if (k == nn) {
            return true;
        }
    }
    return false;
}

static bool starts_with(const char *hay, const char *needle, size_t nn)
{
    for (size_t k = 0; k < nn; k++) {
        if (hay[k] == '\0' || lower(hay[k]) != needle[k]) {
            return false;
        }
    }
    return true;
}

/* Copies s into out (cap bytes) cut at a UTF-8 character boundary, control characters turned into spaces. */
static void copy_text(const char *s, char *out, size_t cap)
{
    size_t n = 0;
    for (; *s != '\0' && n + 1 < cap; s++) {
        out[n++] = (unsigned char)*s < 0x20 || *s == 0x7f ? ' ' : *s;
    }
    if (*s != '\0') { /* cut: do not leave half a character */
        while (n > 0 && ((unsigned char)out[n - 1] & 0xC0) == 0x80) {
            n--;
        }
        if (n > 0 && (unsigned char)out[n - 1] >= 0xC0) {
            n--;
        }
    }
    out[n] = '\0';
}

static bool ends_with_nocase(const char *s, const char *suffix)
{
    size_t ls = strlen(s), lx = strlen(suffix);
    if (ls < lx) {
        return false;
    }
    for (size_t i = 0; i < lx; i++) {
        if (lower(s[ls - lx + i]) != suffix[i]) {
            return false;
        }
    }
    return true;
}

static int compare_nocase(const char *a, const char *b)
{
    for (; *a != '\0' && lower(*a) == lower(*b); a++, b++) {
    }
    return (unsigned char)lower(*a) - (unsigned char)lower(*b);
}

/* Reads one entry; false when it is not for the 3DS, has no .3dsx or .cia, or has a slug apps.ini cannot name. */
static bool read_entry(const cJSON *e, fs_udb_hit *h)
{
    const cJSON *slug = cJSON_GetObjectItemCaseSensitive(e, "slug");
    const cJSON *title = cJSON_GetObjectItemCaseSensitive(e, "title");
    if (!cJSON_IsString(slug) || !cJSON_IsString(title) || strlen(slug->valuestring) >= sizeof(h->slug) ||
        !fs_udb_systems_include_3ds(cJSON_GetObjectItemCaseSensitive(e, "systems"))) {
        return false;
    }
    memset(h, 0, sizeof(*h));
    unsigned n3 = 0, nc = 0;
    const cJSON *downloads = cJSON_GetObjectItemCaseSensitive(e, "downloads");
    const cJSON *d;
    cJSON_ArrayForEach(d, downloads)
    {
        if (!cJSON_IsObject(d) || d->string == NULL) {
            continue;
        }
        const cJSON *size = cJSON_GetObjectItemCaseSensitive(d, "size");
        uint32_t sz = cJSON_IsNumber(size) && size->valuedouble >= 0 && size->valuedouble < 4294967295.0 ? (uint32_t)size->valuedouble : 0;
        if (ends_with_nocase(d->string, ".3dsx")) {
            if (n3++ == 0) {
                h->size_3dsx = sz;
            }
        } else if (ends_with_nocase(d->string, ".cia")) {
            if (nc++ == 0) {
                h->size_cia = sz;
            }
        }
    }
    if (n3 == 0 && nc == 0) {
        return false;
    }
    h->has_3dsx = n3 > 0;
    h->has_cia = nc > 0;
    h->ambiguous = n3 > 1 || nc > 1;
    char url[sizeof(h->slug) + 64];
    snprintf(url, sizeof(url), "https://db.universal-team.net/3ds/%s", slug->valuestring);
    fs_source_t src;
    if (!fs_source_parse(url, FS_LANG_EN, &src, NULL, 0) || src.kind != FS_SRC_UDB || strcmp(src.path, slug->valuestring) != 0) {
        return false;
    }
    strcpy(h->slug, slug->valuestring);
    copy_text(title->valuestring, h->title, sizeof(h->title));
    const cJSON *author = cJSON_GetObjectItemCaseSensitive(e, "author");
    copy_text(cJSON_IsString(author) ? author->valuestring : "", h->author, sizeof(h->author));
    const cJSON *version = cJSON_GetObjectItemCaseSensitive(e, "version");
    copy_text(cJSON_IsString(version) ? version->valuestring : "", h->version, sizeof(h->version));
    const cJSON *icon = cJSON_GetObjectItemCaseSensitive(e, "icon_index");
    h->icon_index = -1;
    if (cJSON_IsNumber(icon) && icon->valuedouble >= 0 && icon->valuedouble <= 65535 && icon->valuedouble == (double)(int)icon->valuedouble) {
        h->icon_index = (int)icon->valuedouble;
    }
    const cJSON *color = cJSON_GetObjectItemCaseSensitive(e, "color");
    h->has_color = cJSON_IsString(color) && fs_udb_parse_color(color->valuestring, &h->color);
    return true;
}

/* An earlier entry with the same slug that is usable too: only the first of them is listed. */
static bool earlier_same_slug(const cJSON *root, const cJSON *e, const char *slug)
{
    for (const cJSON *p = root->child; p != NULL && p != e; p = p->next) {
        const cJSON *ps = cJSON_GetObjectItemCaseSensitive(p, "slug");
        fs_udb_hit other;
        if (cJSON_IsString(ps) && strcmp(ps->valuestring, slug) == 0 && read_entry(p, &other)) {
            return true;
        }
    }
    return false;
}

/* Is `a` before `b`: prefix matches first, then by title, then by slug. */
static bool before(const fs_udb_hit *a, int ra, const fs_udb_hit *b, int rb)
{
    if (ra != rb) {
        return ra < rb;
    }
    int c = compare_nocase(a->title, b->title);
    if (c != 0) {
        return c < 0;
    }
    return strcmp(a->slug, b->slug) < 0;
}

void fs_udb_search(const fs_udb_t *db, const char *query, const fs_config_t *cfg, fs_udb_results *r)
{
    r->n = 0;
    r->more = 0;
    char q[64];
    size_t qn = 0;
    while (*query == ' ') {
        query++;
    }
    for (; *query != '\0' && qn + 1 < sizeof(q); query++) {
        q[qn++] = lower(*query);
    }
    if (*query != '\0') { /* cut: not in the middle of a character */
        while (qn > 0 && ((unsigned char)q[qn - 1] & 0xC0) == 0x80) {
            qn--;
        }
        if (qn > 0 && (unsigned char)q[qn - 1] >= 0xC0) {
            qn--;
        }
    }
    while (qn > 0 && q[qn - 1] == ' ') {
        qn--;
    }
    q[qn] = '\0';
    if (qn == 0 || db == NULL) {
        return;
    }
    int rank[FS_UDB_HITS_MAX];
    const cJSON *e;
    cJSON_ArrayForEach(e, fs_udb_root(db))
    {
        fs_udb_hit h;
        if (!read_entry(e, &h) || earlier_same_slug(fs_udb_root(db), e, h.slug)) {
            continue;
        }
        const cJSON *title = cJSON_GetObjectItemCaseSensitive(e, "title");
        const cJSON *author = cJSON_GetObjectItemCaseSensitive(e, "author");
        bool match = contains(title->valuestring, q, qn) || contains(h.slug, q, qn) ||
                     (cJSON_IsString(author) && contains(author->valuestring, q, qn));
        if (!match) {
            continue;
        }
        int rk = starts_with(title->valuestring, q, qn) ? 0 : 1;
        size_t at = r->n;
        while (at > 0 && before(&h, rk, &r->hits[at - 1], rank[at - 1])) {
            at--;
        }
        if (at >= FS_UDB_HITS_MAX) {
            r->more++; /* sorts after all the kept ones */
            continue;
        }
        if (r->n == FS_UDB_HITS_MAX) {
            r->more++; /* the last one is pushed out */
            r->n--;
        }
        memmove(&r->hits[at + 1], &r->hits[at], (r->n - at) * sizeof(r->hits[0]));
        memmove(&rank[at + 1], &rank[at], (r->n - at) * sizeof(rank[0]));
        r->hits[at] = h;
        rank[at] = rk;
        r->n++;
    }
    for (size_t i = 0; i < r->n; i++) {
        r->hits[i].listed = false;
        for (size_t a = 0; cfg != NULL && a < cfg->napps; a++) {
            if (cfg->apps[a].source.kind == FS_SRC_UDB && strcmp(cfg->apps[a].source.path, r->hits[i].slug) == 0) {
                r->hits[i].listed = true;
            }
        }
    }
}

bool fs_udb_description(const fs_udb_t *db, const char *slug, char *buf, size_t n)
{
    const cJSON *e;
    cJSON_ArrayForEach(e, fs_udb_root(db))
    {
        const cJSON *s = cJSON_GetObjectItemCaseSensitive(e, "slug");
        if (cJSON_IsString(s) && strcmp(s->valuestring, slug) == 0) {
            const cJSON *d = cJSON_GetObjectItemCaseSensitive(e, "description");
            copy_text(cJSON_IsString(d) ? d->valuestring : "", buf, n);
            return true;
        }
    }
    return false;
}
