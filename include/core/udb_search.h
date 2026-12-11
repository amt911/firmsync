/* The Universal-DB browser's search over data/full.json (docs/superpowers/specs/2026-12-09-udb-browser-self-update-design.md § 1). */
#ifndef FIRMSYNC_CORE_UDB_SEARCH_H
#define FIRMSYNC_CORE_UDB_SEARCH_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/config.h"
#include "core/github.h"

#define FS_UDB_HITS_MAX 50

typedef struct {
    char slug[65]; /* a Universal-DB slug is at most 64 bytes (the address parser's cap) */
    char title[48];  /* cut at a character boundary */
    char author[32];
    char version[FS_TAG_MAX];
    bool has_3dsx, has_cia;
    uint32_t size_3dsx, size_cia; /* of the first such download, 0 when unknown */
    bool ambiguous;               /* more than one .3dsx or .cia: the default patterns would refuse it */
    bool listed;                  /* already a section of apps.ini */
    int icon_index;               /* the entry's icon in the store sheets, -1 = none */
    uint32_t color;               /* 0xRRGGBB, valid when has_color */
    bool has_color;
} fs_udb_hit;

typedef struct {
    fs_udb_hit hits[FS_UDB_HITS_MAX];
    size_t n;     /* kept: title-prefix matches first, then the others, each by title */
    size_t more;  /* matches that did not fit */
} fs_udb_results;

/* Entries for the 3DS with a .3dsx or a .cia download and a slug apps.ini can name, whose title, author or slug
 * contains `query` (ASCII case ignored; surrounding spaces of the query are ignored; an empty query finds nothing).
 * `cfg` (may be NULL) marks the entries apps.ini already lists. */
void fs_udb_search(const fs_udb_t *db, const char *query, const fs_config_t *cfg, fs_udb_results *r);

/* The entry's description as one line (control characters and newlines become spaces, cut at a character
 * boundary to fit `n`); false when the slug is not in the list. */
bool fs_udb_description(const fs_udb_t *db, const char *slug, char *buf, size_t n);

#endif
