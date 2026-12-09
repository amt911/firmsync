#include <stdio.h>
#include <string.h>

#include "check.h"
#include "core/source.h"

static bool parse(const char *repo, fs_source_t *s)
{
    char err[200];
    return fs_source_parse(repo, FS_LANG_EN, s, err, sizeof(err));
}

static void test_accepted_forms(void)
{
    fs_source_t s;
    CHECK(parse("astronautlevel2/Anemone3DS", &s));
    CHECK_EQ_INT(s.kind, FS_SRC_GITHUB);
    CHECK_EQ_STR(s.path, "astronautlevel2/Anemone3DS");
    CHECK(parse("https://github.com/astronautlevel2/Anemone3DS", &s));
    CHECK_EQ_INT(s.kind, FS_SRC_GITHUB);
    CHECK_EQ_STR(s.path, "astronautlevel2/Anemone3DS");
    CHECK(parse("https://codeberg.org/FelixHomebrew/CtrAlarmo", &s));
    CHECK_EQ_INT(s.kind, FS_SRC_CODEBERG);
    CHECK_EQ_STR(s.path, "FelixHomebrew/CtrAlarmo");
    CHECK(parse("https://gitlab.com/3ds-netpass/netpass", &s));
    CHECK_EQ_INT(s.kind, FS_SRC_GITLAB);
    CHECK_EQ_STR(s.path, "3ds-netpass/netpass");
    CHECK(parse("https://gitlab.com/a/b/c/d", &s)); /* subgroups */
    CHECK_EQ_STR(s.path, "a/b/c/d");
    CHECK(parse("https://db.universal-team.net/3ds/checkpoint", &s));
    CHECK_EQ_INT(s.kind, FS_SRC_UDB);
    CHECK_EQ_STR(s.path, "checkpoint");
    CHECK(parse("https://db.universal-team.net/3ds/ctr-alarmo", &s));
    CHECK_EQ_STR(s.path, "ctr-alarmo");
    CHECK(parse("https://codeberg.org/a_b.c/x-y_z.1", &s));
}

static void expect_refused(const char *repo)
{
    fs_source_t s;
    char err[300] = "";
    bool ok = fs_source_parse(repo, FS_LANG_EN, &s, err, sizeof(err));
    CHECK(!ok);
    if (ok) {
        fprintf(stderr, "  accepted: %s\n", repo);
    }
    /* the message lists the supported forms */
    CHECK(strstr(err, "https://codeberg.org/") != NULL && strstr(err, "https://gitlab.com/") != NULL &&
          strstr(err, "https://db.universal-team.net/3ds/") != NULL && strstr(err, "owner/name") != NULL);
}

static void test_refused_forms(void)
{
    expect_refused("");
    expect_refused("astronautlevel2");
    expect_refused("a/b/c");                                  /* GitHub has two parts */
    expect_refused("http://github.com/a/b");                  /* http */
    expect_refused("http://codeberg.org/a/b");
    expect_refused("https://github.com/a");                   /* one part */
    expect_refused("https://github.com/a/b/c");
    expect_refused("https://github.com/a/b/");                /* the table has no trailing slash */
    expect_refused("https://github.com/a/b?tab=readme");      /* query */
    expect_refused("https://github.com/a/b#x");
    expect_refused("https://www.github.com/a/b");             /* any other host */
    expect_refused("https://evil.example/a/b");
    expect_refused("https://github.com.evil.example/a/b");
    expect_refused("https://GitHub.com/a/b");                 /* host is lower case */
    expect_refused("https://codeberg.org/a");
    expect_refused("https://codeberg.org/a/b/c");
    expect_refused("https://gitlab.com/a");                   /* needs group and name */
    expect_refused("https://gitlab.com/a/-/b");               /* "-" is GitLab's route separator */
    expect_refused("https://gitlab.com/a/b/-/releases");
    expect_refused("https://gitlab.com/a//b");
    expect_refused("https://gitlab.com/a/../b");
    expect_refused("https://gitlab.com/a/b%2Fc");
    expect_refused("https://gitlab.com/a/b?x=1");
    expect_refused("https://db.universal-team.net/3ds/");
    expect_refused("https://db.universal-team.net/ds/checkpoint"); /* only the 3DS side */
    expect_refused("https://db.universal-team.net/3ds/a/b");
    expect_refused("https://db.universal-team.net/3ds/a?b");
    expect_refused("https://db.universal-team.net/checkpoint");
    expect_refused("https://db.universal-team.net/3ds/..");
    expect_refused("ftp://github.com/a/b");
    expect_refused("https://gitlab.com/a/b c");
    expect_refused("https://gitlab.com/ä/b");
    fs_source_t s;
    CHECK(!fs_source_parse(NULL, FS_LANG_EN, &s, NULL, 0));
    /* too long */
    char longp[400] = "https://gitlab.com/";
    memset(longp + strlen(longp), 'a', 250);
    strcat(longp, "/b");
    CHECK(!parse(longp, &s));
}

static void test_refusal_message_spanish(void)
{
    fs_source_t s;
    char err[300];
    CHECK(!fs_source_parse("nope", FS_LANG_ES, &s, err, sizeof(err)));
    CHECK(strstr(err, "propietario/nombre") != NULL);
    CHECK(strstr(err, "https://gitlab.com/") != NULL);
}

static void test_canonical_and_label(void)
{
    fs_source_t s;
    char buf[300];
    CHECK(parse("https://github.com/Astro/Anemone3DS", &s));
    fs_source_canonical(&s, buf, sizeof(buf));
    CHECK_EQ_STR(buf, "Astro/Anemone3DS");
    CHECK(parse("https://codeberg.org/F/C", &s));
    fs_source_canonical(&s, buf, sizeof(buf));
    CHECK_EQ_STR(buf, "https://codeberg.org/F/C");
    CHECK(parse("https://gitlab.com/a/b/c", &s));
    fs_source_canonical(&s, buf, sizeof(buf));
    CHECK_EQ_STR(buf, "https://gitlab.com/a/b/c");
    CHECK(parse("https://db.universal-team.net/3ds/x", &s));
    fs_source_canonical(&s, buf, sizeof(buf));
    CHECK_EQ_STR(buf, "https://db.universal-team.net/3ds/x");
    /* the canonical text parses back to the same source */
    fs_source_t t;
    CHECK(parse(buf, &t));
    CHECK_EQ_INT(t.kind, s.kind);
    CHECK_EQ_STR(t.path, s.path);
    CHECK_EQ_STR(fs_source_label(FS_SRC_GITHUB), "GitHub");
    CHECK_EQ_STR(fs_source_label(FS_SRC_CODEBERG), "Codeberg");
    CHECK_EQ_STR(fs_source_label(FS_SRC_GITLAB), "GitLab");
    CHECK_EQ_STR(fs_source_label(FS_SRC_UDB), "Universal-DB");
}

static void test_api_url(void)
{
    fs_source_t s;
    char url[300];
    CHECK(parse("astronautlevel2/Anemone3DS", &s));
    CHECK(fs_source_api_url(&s, url, sizeof(url)));
    CHECK_EQ_STR(url, "https://api.github.com/repos/astronautlevel2/Anemone3DS/releases?per_page=5");
    CHECK(parse("https://codeberg.org/FelixHomebrew/CtrAlarmo", &s));
    CHECK(fs_source_api_url(&s, url, sizeof(url)));
    CHECK_EQ_STR(url, "https://codeberg.org/api/v1/repos/FelixHomebrew/CtrAlarmo/releases?limit=5");
    CHECK(parse("https://gitlab.com/3ds-netpass/netpass", &s));
    CHECK(fs_source_api_url(&s, url, sizeof(url)));
    CHECK_EQ_STR(url, "https://gitlab.com/api/v4/projects/3ds-netpass%2Fnetpass/releases?per_page=5");
    CHECK(parse("https://gitlab.com/a/b/c", &s));
    CHECK(fs_source_api_url(&s, url, sizeof(url)));
    CHECK_EQ_STR(url, "https://gitlab.com/api/v4/projects/a%2Fb%2Fc/releases?per_page=5");
    CHECK(parse("https://db.universal-team.net/3ds/checkpoint", &s));
    CHECK(fs_source_api_url(&s, url, sizeof(url)));
    CHECK_EQ_STR(url, "https://db.universal-team.net/data/full.json");
    char small[10];
    CHECK(!fs_source_api_url(&s, small, sizeof(small)));
}

static void test_download_url_rules(void)
{
    fs_source_t gh, cb, gl, db;
    CHECK(parse("a/b", &gh));
    CHECK(parse("https://codeberg.org/FelixHomebrew/CtrAlarmo", &cb));
    CHECK(parse("https://gitlab.com/3ds-netpass/netpass", &gl));
    CHECK(parse("https://db.universal-team.net/3ds/x", &db));
    CHECK(fs_source_download_url_ok(&gh, "https://github.com/a/b/releases/download/v1/x.3dsx"));
    CHECK(!fs_source_download_url_ok(&gh, "http://github.com/a/b/releases/download/v1/x.3dsx"));
    CHECK(!fs_source_download_url_ok(&gh, "https://evil.example/x.3dsx"));
    CHECK(!fs_source_download_url_ok(&gh, "https://github.com.evil.example/x.3dsx"));
    CHECK(fs_source_download_url_ok(&cb, "https://codeberg.org/FelixHomebrew/CtrAlarmo/releases/download/1.1.0/CtrAlarmo.3dsx"));
    CHECK(fs_source_download_url_ok(&cb, "https://codeberg.org/felixhomebrew/ctralarmo/releases/download/1.1.0/x.3dsx")); /* case of the repo */
    CHECK(!fs_source_download_url_ok(&cb, "https://codeberg.org/Other/Repo/releases/download/1/x.3dsx"));
    CHECK(!fs_source_download_url_ok(&cb, "https://codeberg.org/FelixHomebrew/CtrAlarmo/raw/branch/main/x.3dsx"));
    CHECK(!fs_source_download_url_ok(&cb, "http://codeberg.org/FelixHomebrew/CtrAlarmo/releases/download/1/x.3dsx"));
    CHECK(!fs_source_download_url_ok(&cb, "https://github.com/FelixHomebrew/CtrAlarmo/releases/download/1/x.3dsx"));
    CHECK(fs_source_download_url_ok(&gl, "https://gitlab.com/3ds-netpass/netpass/-/raw/79cc/netpass.cia?inline=false"));
    CHECK(fs_source_download_url_ok(&gl, "https://gitlab.com/uploads/abc/netpass.cia"));
    CHECK(!fs_source_download_url_ok(&gl, "http://gitlab.com/3ds-netpass/netpass/x"));
    CHECK(!fs_source_download_url_ok(&gl, "https://gitlab.example.com/x"));
    CHECK(!fs_source_download_url_ok(&gl, "https://evilgitlab.com/x"));
    CHECK(fs_source_download_url_ok(&db, "https://github.com/a/b/releases/download/v1/x.3dsx")); /* any https host */
    CHECK(fs_source_download_url_ok(&db, "https://cdn.classicube.net/x.3dsx"));
    CHECK(fs_source_download_url_ok(&db, "https://imaginye.ddns.net:7777/x.3dsx"));
    CHECK(!fs_source_download_url_ok(&db, "http://lolsnes.kuribo64.net/lolsnes.7z"));
    CHECK(!fs_source_download_url_ok(&db, "https://"));
    CHECK(!fs_source_download_url_ok(&db, "https:///x"));
    CHECK(!fs_source_download_url_ok(&db, "ftp://x.net/y"));
    CHECK(!fs_source_download_url_ok(&db, "https://user:pw@evil.example/x"));
    CHECK(!fs_source_download_url_ok(&db, "https://exa mple.com/x"));
    CHECK(!fs_source_download_url_ok(&db, NULL));
    CHECK(!fs_source_download_url_ok(&gh, NULL));
}

int main(void)
{
    test_accepted_forms();
    test_refused_forms();
    test_refusal_message_spanish();
    test_canonical_and_label();
    test_api_url();
    test_download_url_rules();
    return CHECK_DONE();
}
