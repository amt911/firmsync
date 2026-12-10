#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "check.h"
#include "core/udb_search.h"

static const char DB[] =
    "["
    "{\"slug\":\"anemone3ds\",\"title\":\"Anemone3DS\",\"author\":\"Astronautlevel\",\"version\":\"v3.0.1\",\"systems\":[\"3DS\"],"
    " \"description\":\"Theme manager\\nfor the 3DS,\\tmade easy\","
    " \"downloads\":{\"Anemone3DS.3dsx\":{\"url\":\"https://x/a.3dsx\",\"size\":1000},\"Anemone3DS.cia\":{\"url\":\"https://x/a.cia\",\"size\":2000}}},"
    "{\"slug\":\"checkpoint\",\"title\":\"Checkpoint\",\"author\":\"FlagBrew\",\"version\":\"3.9.1\",\"systems\":[\"3DS\"],"
    " \"downloads\":{\"Checkpoint.3dsx\":{\"url\":\"https://x/c.3dsx\",\"size\":500}}},"
    "{\"slug\":\"nds-only\",\"title\":\"Anemone for DS\",\"author\":\"Someone\",\"version\":\"1\",\"systems\":[\"DS\"],"
    " \"downloads\":{\"a.nds\":{\"url\":\"https://x/a.nds\",\"size\":5}}},"
    "{\"slug\":\"scripts-only\",\"title\":\"Anemone scripts\",\"author\":\"Someone\",\"version\":\"1\",\"systems\":[\"3DS\"],"
    " \"downloads\":{\"scripts.zip\":{\"url\":\"https://x/s.zip\",\"size\":5}}},"
    "{\"slug\":\"nodownloads\",\"title\":\"Anemone empty\",\"author\":\"Someone\",\"systems\":[\"3DS\"]},"
    "{\"slug\":\"my-anemone-theme\",\"title\":\"Theme pack\",\"author\":\"Bob\",\"version\":\"2\",\"systems\":[\"3DS\",\"DS\"],"
    " \"downloads\":{\"pack.CIA\":{\"url\":\"https://x/p.cia\",\"size\":77}}},"
    "{\"slug\":\"bad slug!\",\"title\":\"Anemone bad slug\",\"author\":\"x\",\"systems\":[\"3DS\"],"
    " \"downloads\":{\"a.3dsx\":{\"url\":\"https://x/b.3dsx\",\"size\":5}}},"
    "{\"slug\":\"two-files\",\"title\":\"Anemone two\",\"author\":\"x\",\"version\":\"1\",\"systems\":[\"3DS\"],"
    " \"downloads\":{\"a.3dsx\":{\"url\":\"https://x/b.3dsx\",\"size\":5},\"b.3dsx\":{\"url\":\"https://x/c.3dsx\",\"size\":6}}},"
    "{\"slug\":\"by-author\",\"title\":\"Zed\",\"author\":\"ANEMONE Team\",\"version\":\"1\",\"systems\":[\"3DS\"],"
    " \"downloads\":{\"z.3dsx\":{\"url\":\"https://x/z.3dsx\",\"size\":9}}}"
    "]";

static fs_udb_t *open_db(const char *json)
{
    fs_udb_t *db = fs_udb_parse(json);
    CHECK(db != NULL);
    return db;
}

static bool has_slug(const fs_udb_results *r, const char *slug)
{
    for (size_t i = 0; i < r->n; i++) {
        if (strcmp(r->hits[i].slug, slug) == 0) {
            return true;
        }
    }
    return false;
}

static void test_filters(void)
{
    static fs_udb_results r;
    fs_udb_t *db = open_db(DB);
    fs_udb_search(db, "anemone", NULL, &r);
    /* 3DS entries with a .3dsx or .cia only: not the DS one, the zip one, the one without downloads, the bad slug */
    CHECK(has_slug(&r, "anemone3ds"));
    CHECK(has_slug(&r, "my-anemone-theme")); /* by slug */
    CHECK(has_slug(&r, "by-author"));        /* by author, any case */
    CHECK(has_slug(&r, "two-files"));
    CHECK(!has_slug(&r, "nds-only"));
    CHECK(!has_slug(&r, "scripts-only"));
    CHECK(!has_slug(&r, "nodownloads"));
    CHECK(!has_slug(&r, "bad slug!"));
    CHECK(!has_slug(&r, "checkpoint"));
    CHECK_EQ_INT(r.n, 4);
    CHECK_EQ_INT(r.more, 0);
    /* title-prefix matches first (by title), then the others by title */
    CHECK_EQ_STR(r.hits[0].slug, "two-files");        /* "Anemone two": a space sorts before "3" */
    CHECK_EQ_STR(r.hits[1].slug, "anemone3ds");       /* "Anemone3DS" */
    CHECK_EQ_STR(r.hits[2].slug, "my-anemone-theme"); /* "Theme pack" */
    CHECK_EQ_STR(r.hits[3].slug, "by-author");        /* "Zed" */
    fs_udb_free(db);
}

static void test_fields(void)
{
    static fs_udb_results r;
    fs_udb_t *db = open_db(DB);
    fs_udb_search(db, "  ANEMONE3  ", NULL, &r);
    CHECK_EQ_INT(r.n, 1);
    const fs_udb_hit *h = &r.hits[0];
    CHECK_EQ_STR(h->title, "Anemone3DS");
    CHECK_EQ_STR(h->author, "Astronautlevel");
    CHECK_EQ_STR(h->version, "v3.0.1");
    CHECK(h->has_3dsx && h->has_cia);
    CHECK_EQ_INT(h->size_3dsx, 1000);
    CHECK_EQ_INT(h->size_cia, 2000);
    CHECK(!h->ambiguous);
    fs_udb_search(db, "theme pack", NULL, &r);
    CHECK_EQ_INT(r.n, 1);
    CHECK(!r.hits[0].has_3dsx && r.hits[0].has_cia); /* ".CIA": any case */
    CHECK_EQ_INT(r.hits[0].size_cia, 77);
    fs_udb_search(db, "two", NULL, &r);
    CHECK_EQ_INT(r.n, 1);
    CHECK(r.hits[0].ambiguous);
    /* a query that matches nothing, an empty one, blanks */
    fs_udb_search(db, "nothing like this", NULL, &r);
    CHECK_EQ_INT(r.n, 0);
    fs_udb_search(db, "", NULL, &r);
    CHECK_EQ_INT(r.n, 0);
    fs_udb_search(db, "   ", NULL, &r);
    CHECK_EQ_INT(r.n, 0);
    fs_udb_search(NULL, "anemone", NULL, &r);
    CHECK_EQ_INT(r.n, 0);
    /* description: one line, control characters become spaces */
    char d[80];
    CHECK(fs_udb_description(db, "anemone3ds", d, sizeof(d)));
    CHECK_EQ_STR(d, "Theme manager for the 3DS, made easy");
    CHECK(fs_udb_description(db, "checkpoint", d, sizeof(d)));
    CHECK_EQ_STR(d, "");
    CHECK(!fs_udb_description(db, "nope", d, sizeof(d)));
    char tiny[10];
    CHECK(fs_udb_description(db, "anemone3ds", tiny, sizeof(tiny)));
    CHECK_EQ_STR(tiny, "Theme man");
    fs_udb_free(db);
}

static void test_listed(void)
{
    static fs_udb_results r;
    static fs_config_t cfg;
    fs_udb_t *db = open_db(DB);
    fs_config_defaults(&cfg);
    cfg.napps = 2;
    snprintf(cfg.apps[0].name, sizeof(cfg.apps[0].name), "Anemone3DS");
    cfg.apps[0].source.kind = FS_SRC_UDB;
    snprintf(cfg.apps[0].source.path, sizeof(cfg.apps[0].source.path), "anemone3ds");
    snprintf(cfg.apps[1].name, sizeof(cfg.apps[1].name), "Other");
    cfg.apps[1].source.kind = FS_SRC_GITHUB; /* the same text on another site is not the same app */
    snprintf(cfg.apps[1].source.path, sizeof(cfg.apps[1].source.path), "by-author");
    fs_udb_search(db, "anemone", &cfg, &r);
    CHECK_EQ_INT(r.n, 4);
    for (size_t i = 0; i < r.n; i++) {
        CHECK_EQ_INT(r.hits[i].listed, strcmp(r.hits[i].slug, "anemone3ds") == 0);
    }
    fs_udb_search(db, "anemone", NULL, &r);
    for (size_t i = 0; i < r.n; i++) {
        CHECK(!r.hits[i].listed);
    }
    fs_udb_free(db);
}

/* the limit: 120 matches, the best 50 kept in order, the rest counted */
static void test_limit(void)
{
    static fs_udb_results r;
    static char json[200000];
    size_t n = 0;
    n += (size_t)snprintf(json + n, sizeof(json) - n, "[");
    for (int i = 0; i < 120; i++) {
        /* the "App" titles are the odd numbers, in reverse order in the file, and "Zzz app" ones that only contain the query */
        n += (size_t)snprintf(json + n, sizeof(json) - n,
                              "%s{\"slug\":\"s%d\",\"title\":\"%s %03d\",\"author\":\"a\",\"version\":\"1\",\"systems\":[\"3DS\"],"
                              "\"downloads\":{\"a.3dsx\":{\"url\":\"https://x/a\",\"size\":1}}}",
                              i ? "," : "", i, i % 2 ? "My app" : "App", 119 - i);
    }
    snprintf(json + n, sizeof(json) - n, "]");
    fs_udb_t *db = open_db(json);
    fs_udb_search(db, "app", NULL, &r);
    CHECK_EQ_INT(r.n, FS_UDB_HITS_MAX);
    CHECK_EQ_INT(r.more, 70);
    /* the 60 "App ..." titles are the prefix matches: the first 50 of them by title, 001 up */
    CHECK_EQ_STR(r.hits[0].title, "App 001");
    CHECK_EQ_STR(r.hits[49].title, "App 099");
    for (size_t i = 1; i < r.n; i++) {
        CHECK(strcmp(r.hits[i - 1].title, r.hits[i].title) < 0);
        CHECK(strncmp(r.hits[i].title, "App", 3) == 0);
    }
    /* a query that only 10 match: all kept, none more */
    fs_udb_search(db, "App 01", NULL, &r);
    CHECK_EQ_INT(r.n, 10);
    CHECK_EQ_INT(r.more, 0);
    /* 10 "My app 1xx" titles, which come in worst-first order in the file */
    fs_udb_search(db, "my app 1", NULL, &r);
    CHECK_EQ_INT(r.n, 10);
    CHECK_EQ_INT(r.more, 0);
    for (size_t i = 1; i < r.n; i++) {
        CHECK(strcmp(r.hits[i - 1].title, r.hits[i].title) < 0);
    }
    fs_udb_free(db);
}

static void test_text(void)
{
    static fs_udb_results r;
    /* a long title is cut at a character boundary, never in the middle of one */
    fs_udb_t *db = open_db(
        "[{\"slug\":\"long\",\"title\":\"Ééééééééééééééééééééééééééééééééééé\",\"author\":\"a\",\"version\":\"1\",\"systems\":[\"3DS\"],"
        "\"downloads\":{\"a.3dsx\":{\"url\":\"https://x/a\",\"size\":1}}},"
        "{\"slug\":\"ctl\",\"title\":\"Tab\\there\",\"author\":\"a\",\"version\":\"1\",\"systems\":[\"3DS\"],"
        "\"downloads\":{\"a.3dsx\":{\"url\":\"https://x/a\",\"size\":1}}}]");
    fs_udb_search(db, "tab", NULL, &r);
    CHECK_EQ_INT(r.n, 1);
    CHECK_EQ_STR(r.hits[0].title, "Tab here");
    fs_udb_search(db, "é", NULL, &r); /* non-ASCII bytes compare as they are */
    CHECK_EQ_INT(r.n, 1);
    fs_udb_search(db, "Ééé", NULL, &r);
    CHECK_EQ_INT(r.n, 1);
    size_t tl = strlen(r.hits[0].title);
    CHECK(tl < sizeof(r.hits[0].title));
    CHECK_EQ_INT(tl % 2, 0); /* whole two-byte characters only */
    CHECK_EQ_INT((unsigned char)r.hits[0].title[tl - 1] & 0xC0, 0x80);
    fs_udb_free(db);
}

/* A DS entry whose download is a .3dsx is not for the 3DS; a title-prefix match comes before a title that merely sorts earlier. */
static void test_system_filter_and_prefix_rank(void)
{
    static const char JSON[] =
        "["
        "{\"slug\":\"ds-with-3dsx\",\"title\":\"Anemone DS\",\"author\":\"x\",\"version\":\"1\",\"systems\":[\"DS\"],"
        " \"downloads\":{\"a.3dsx\":{\"url\":\"https://x/a.3dsx\",\"size\":5}}},"
        "{\"slug\":\"ab-anemone\",\"title\":\"Ab theme\",\"author\":\"x\",\"version\":\"1\",\"systems\":[\"3DS\"],"
        " \"downloads\":{\"a.3dsx\":{\"url\":\"https://x/b.3dsx\",\"size\":5}}},"
        "{\"slug\":\"zz\",\"title\":\"Anemone Zed\",\"author\":\"x\",\"version\":\"1\",\"systems\":[\"3DS\"],"
        " \"downloads\":{\"a.3dsx\":{\"url\":\"https://x/z.3dsx\",\"size\":5}}}"
        "]";
    static fs_udb_results r;
    fs_udb_t *db = open_db(JSON);
    fs_udb_search(db, "anemone", NULL, &r);
    CHECK(!has_slug(&r, "ds-with-3dsx"));
    CHECK_EQ_INT((int)r.n, 2);
    CHECK_EQ_STR(r.hits[0].slug, "zz");        /* starts with the query, although "Ab theme" sorts first */
    CHECK_EQ_STR(r.hits[1].slug, "ab-anemone");
    fs_udb_free(db);
}

static void test_review_fixes(void)
{
    static fs_udb_results r;
    char json[4096], slug64[80], slug65[80];
    memset(slug64, 's', 64);
    slug64[64] = '\0';
    memset(slug65, 's', 65);
    slug65[65] = '\0';
    char e31[100] = "";
    for (int i = 0; i < 31; i++)
        strcat(e31, "\xC3\xA9");
    snprintf(json, sizeof(json),
             "["
             "{\"slug\":\"dup\",\"title\":\"First %s\",\"author\":\"a\",\"systems\":[\"3DS\"],\"downloads\":{\"a.3dsx\":{\"size\":1}}},"
             "{\"slug\":\"dup\",\"title\":\"Second %s\",\"author\":\"a\",\"systems\":[\"3DS\"],\"downloads\":{\"a.3dsx\":{\"size\":1}}},"
             "{\"slug\":\"evil\\n[x]\",\"title\":\"%s hostile\",\"systems\":[\"3DS\"],\"downloads\":{\"a.3dsx\":{\"size\":1}}},"
             "{\"slug\":\"a/b\",\"title\":\"%s hostile\",\"systems\":[\"3DS\"],\"downloads\":{\"a.3dsx\":{\"size\":1}}},"
             "{\"slug\":\"x%%2fy\",\"title\":\"%s hostile\",\"systems\":[\"3DS\"],\"downloads\":{\"a.3dsx\":{\"size\":1}}},"
             "{\"slug\":\"..\",\"title\":\"%s hostile\",\"systems\":[\"3DS\"],\"downloads\":{\"a.3dsx\":{\"size\":1}}},"
             "{\"slug\":\"%s\",\"title\":\"%s long\",\"systems\":[\"3DS\"],\"downloads\":{\"a.3dsx\":{\"size\":1}}},"
             "{\"slug\":\"%s\",\"title\":\"%s long\",\"systems\":[\"3DS\"],\"downloads\":{\"a.3dsx\":{\"size\":1}}}"
             "]",
             "zzz", "zzz", e31, e31, e31, e31, slug64, e31, slug65, e31);
    fs_udb_t *db = open_db(json);
    /* a repeated slug: the first entry is kept, once */
    fs_udb_search(db, "zzz", NULL, &r);
    CHECK_EQ_INT((int)r.n, 1);
    int firsts = 0, seconds = 0;
    for (size_t i = 0; i < r.n; i++) {
        firsts += strncmp(r.hits[i].title, "First", 5) == 0;
        seconds += strncmp(r.hits[i].title, "Second", 6) == 0;
    }
    CHECK_EQ_INT(firsts + seconds, 1);
    CHECK_EQ_INT(firsts, 1);
    /* hostile slugs never reach the results, the 64-byte one does, the 65-byte one does not */
    fs_udb_search(db, "hostile", NULL, &r);
    CHECK_EQ_INT((int)r.n, 0);
    fs_udb_search(db, "long", NULL, &r);
    CHECK_EQ_INT((int)r.n, 1);
    CHECK_EQ_STR(r.hits[0].slug, slug64);
    CHECK_EQ_INT((int)sizeof(r.hits[0].slug), 65);
    /* a long query is cut on a character boundary, not in the middle of one (31 chars of 2 bytes fit in 63 bytes) */
    char q[200] = "";
    for (int i = 0; i < 40; i++)
        strcat(q, "\xC3\xA9");
    fs_udb_search(db, q, NULL, &r);
    CHECK(r.n >= 1);
    fs_udb_free(db);

    /* a 3-byte character cut by the 63-byte limit is dropped whole: 61 'a' + euro sign + more */
    char q3[100];
    memset(q3, 'a', 61);
    strcpy(q3 + 61, "\xE2\x82\xAC tail");
    char j3[512];
    snprintf(j3, sizeof(j3),
             "[{\"slug\":\"u1\",\"title\":\"%.61szz\",\"systems\":[\"3DS\"],\"downloads\":{\"a.3dsx\":{\"size\":1}}},"
             "{\"slug\":\"u2\",\"title\":\"nope\",\"systems\":[\"3DS\"],\"downloads\":{\"a.3dsx\":{\"size\":1}}}]",
             q3);
    db = open_db(j3);
    fs_udb_search(db, q3, NULL, &r);
    CHECK_EQ_INT((int)r.n, 1);
    fs_udb_free(db);

    /* a repeated slug whose first entry is unusable: the usable one is kept */
    db = open_db("[{\"slug\":\"d\",\"title\":\"Broken dd\",\"systems\":[\"3DS\"]},"
                 "{\"slug\":\"d\",\"title\":\"Good dd\",\"systems\":[\"3DS\"],\"downloads\":{\"a.3dsx\":{\"size\":1}}}]");
    fs_udb_search(db, "dd", NULL, &r);
    CHECK_EQ_INT((int)r.n, 1);
    CHECK_EQ_STR(r.hits[0].title, "Good dd");
    fs_udb_free(db);
}

static const char ICONS[] =
    "["
    "{\"slug\":\"a\",\"title\":\"bullets\",\"systems\":[\"3DS\"],\"icon_index\":12,\"color\":\"#112233\",\"downloads\":{\"a.3dsx\":{\"size\":1}}},"
    "{\"slug\":\"b\",\"title\":\"noicon\",\"systems\":[\"3DS\"],\"color\":\"red\",\"downloads\":{\"a.3dsx\":{\"size\":1}}},"
    "{\"slug\":\"c\",\"title\":\"neg\",\"systems\":[\"3DS\"],\"icon_index\":-5,\"downloads\":{\"a.3dsx\":{\"size\":1}}},"
    "{\"slug\":\"d\",\"title\":\"big\",\"systems\":[\"3DS\"],\"icon_index\":65536,\"downloads\":{\"a.3dsx\":{\"size\":1}}},"
    "{\"slug\":\"e\",\"title\":\"str\",\"systems\":[\"3DS\"],\"icon_index\":\"7\",\"downloads\":{\"a.3dsx\":{\"size\":1}}},"
    "{\"slug\":\"f\",\"title\":\"max\",\"systems\":[\"3DS\"],\"icon_index\":65535,\"downloads\":{\"a.3dsx\":{\"size\":1}}},"
    "{\"slug\":\"g\",\"title\":\"frac\",\"systems\":[\"3DS\"],\"icon_index\":2.5,\"downloads\":{\"a.3dsx\":{\"size\":1}}},"
    "{\"slug\":\"h\",\"title\":\"zero\",\"systems\":[\"3DS\"],\"icon_index\":0,\"downloads\":{\"a.3dsx\":{\"size\":1}}}"
    "]";

static const fs_udb_hit *by_slug(const fs_udb_results *r, const char *slug)
{
    for (size_t i = 0; i < r->n; i++) {
        if (strcmp(r->hits[i].slug, slug) == 0) {
            return &r->hits[i];
        }
    }
    return NULL;
}

static void test_icon_fields(void)
{
    static fs_udb_results r;
    fs_udb_t *db = open_db(ICONS);
    fs_udb_search(db, "", NULL, &r);
    CHECK_EQ_INT(r.n, 0);
    /* titles share no letter, so search each */
    const char *q[] = {"bullets", "noicon", "neg", "big", "str", "max", "frac", "zero"};
    const char *slug[] = {"a", "b", "c", "d", "e", "f", "g", "h"};
    const int want_idx[] = {12, -1, -1, -1, -1, 65535, -1, 0};
    for (int i = 0; i < 8; i++) {
        fs_udb_search(db, q[i], NULL, &r);
        const fs_udb_hit *h = by_slug(&r, slug[i]);
        CHECK(h != NULL);
        if (h == NULL)
            continue;
        CHECK_EQ_INT(h->icon_index, want_idx[i]);
        CHECK_EQ_INT(h->has_color, i == 0);
    }
    fs_udb_search(db, "bullets", NULL, &r);
    CHECK_EQ_INT(r.hits[0].color, 0x112233);
    fs_udb_search(db, "noicon", NULL, &r);
    CHECK(!r.hits[0].has_color); /* "red" is not a colour */
    fs_udb_free(db);
}

int main(void)
{
    test_filters();
    test_fields();
    test_listed();
    test_limit();
    test_text();
    test_system_filter_and_prefix_rank();
    test_review_fixes();
    test_icon_fields();
    return CHECK_DONE();
}
