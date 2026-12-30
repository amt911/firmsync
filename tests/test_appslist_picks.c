/* fs_appslist_apply_picks: what the picker writes into apps.ini (the first file marked pins the section, each further one
 * becomes a section of its own). Expected files are written out by hand. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "check.h"
#include "core/appslist.h"

static fs_config_t cfg;

static bool load(const char *text)
{
    fs_config_error_t err;
    fs_config_defaults(&cfg);
    bool ok = fs_config_parse_apps(text, strlen(text), FS_LANG_EN, &cfg, &err);
    if (!ok) {
        fprintf(stderr, "fixture does not load: %s\n", err.message);
    }
    return ok;
}

static char out[8192];
static fs_config_error_t err;

static bool apply(const char *text, const char *section, const fs_pick_mark *marks, size_t n)
{
    size_t outlen = 0;
    memset(out, 'X', sizeof(out));
    bool ok = fs_appslist_apply_picks(&cfg, text, strlen(text), section, marks, n, FS_LANG_EN, out, sizeof(out), &outlen, &err);
    if (ok) {
        CHECK_EQ_INT(outlen, strlen(out)); /* NUL-terminated at outlen */
    }
    return ok;
}

static void test_ftpd_two_cias(void)
{
    const char *in = "[ftpd]\nrepo = mtheall/ftpd\nformat = cia\n";
    CHECK(load(in));
    const fs_pick_mark m[] = {{FS_CHOICE_CIA, "ftpd.cia"}, {FS_CHOICE_CIA, "ftpd-classic.cia"}};
    CHECK(apply(in, "ftpd", m, 2));
    CHECK_EQ_STR(out,
                 "[ftpd]\nrepo = mtheall/ftpd\nformat = cia\ncia_asset = ftpd.cia\n"
                 "\n[ftpd-classic]\nrepo = mtheall/ftpd\nformat = cia\ncia_asset = ftpd-classic.cia\n");
    /* the result loads, and both sections pin their own file */
    CHECK(load(out));
    CHECK_EQ_INT(cfg.napps, 2);
    CHECK_EQ_STR(cfg.apps[1].cia_asset, "ftpd-classic.cia");
}

static void test_a_7z_is_marked_like_a_zip(void)
{
    const char *in = "[A]\nrepo = a/b\nformat = zip\nzip_asset = agb_*.7z\n";
    CHECK(load(in));
    const fs_pick_mark m[] = {{FS_CHOICE_ZIP, "agb_1.7z"}};
    CHECK(apply(in, "A", m, 1));
    CHECK_EQ_STR(out, "[A]\nrepo = a/b\nformat = zip\nzip_asset = agb_1.7z\n");
    const fs_pick_mark other[] = {{FS_CHOICE_CIA, "agb_1.7z"}};
    CHECK(!apply(in, "A", other, 1)); /* only as a zip */
}

static void test_one_mark_only_pins_the_section(void)
{
    const char *in = "[Nimbus]\nrepo = PretendoNetwork/nimbus\nformat = zip\n";
    CHECK(load(in));
    const fs_pick_mark m[] = {{FS_CHOICE_ZIP, "cia.2.2.0.zip"}};
    CHECK(apply(in, "Nimbus", m, 1));
    CHECK_EQ_STR(out, "[Nimbus]\nrepo = PretendoNetwork/nimbus\nformat = zip\nzip_asset = cia.2.2.0.zip\n");
}

static void test_existing_key_is_replaced_in_place(void)
{
    const char *in = "; mine\n[A]\nrepo = a/b\nformat = zip\nzip_asset = *.zip ; any zip\n\n[B]\nrepo = c/d\n";
    CHECK(load(in));
    const fs_pick_mark m[] = {{FS_CHOICE_ZIP, "a-1.zip"}};
    CHECK(apply(in, "A", m, 1));
    CHECK_EQ_STR(out, "; mine\n[A]\nrepo = a/b\nformat = zip\nzip_asset = a-1.zip ; any zip\n\n[B]\nrepo = c/d\n");
    /* a new key goes after the section's last key, before the blank line and the next section */
    const char *in2 = "[A]\nrepo = a/b\nformat = zip\n\n; about B\n[B]\nrepo = c/d\n";
    CHECK(load(in2));
    CHECK(apply(in2, "A", m, 1));
    CHECK_EQ_STR(out, "[A]\nrepo = a/b\nformat = zip\nzip_asset = a-1.zip\n\n; about B\n[B]\nrepo = c/d\n");
}

static void test_both_kinds_and_a_second_section(void)
{
    const char *in = "[ftpd]\nrepo = mtheall/ftpd\n";
    CHECK(load(in));
    const fs_pick_mark m[] = {{FS_CHOICE_3DSX, "ftpd.3dsx"}, {FS_CHOICE_CIA, "ftpd.cia"}, {FS_CHOICE_3DSX, "ftpd-classic.3dsx"}, {FS_CHOICE_CIA, "ftpd-classic.cia"}};
    CHECK(apply(in, "ftpd", m, 4));
    /* the first of each kind pins [ftpd]; the two "classic" files share one section, format both */
    CHECK_EQ_STR(out,
                 "[ftpd]\nrepo = mtheall/ftpd\nasset = ftpd.3dsx\ncia_asset = ftpd.cia\n"
                 "\n[ftpd-classic]\nrepo = mtheall/ftpd\nformat = both\nasset = ftpd-classic.3dsx\ncia_asset = ftpd-classic.cia\n");
    CHECK(load(out));
    CHECK_EQ_INT(cfg.napps, 2);
}

static void test_names_are_unique_and_valid(void)
{
    const char *in = "[ftpd-classic]\nrepo = other/thing\n[ftpd]\nrepo = mtheall/ftpd\nformat = cia\n";
    CHECK(load(in));
    const fs_pick_mark m[] = {{FS_CHOICE_CIA, "ftpd.cia"}, {FS_CHOICE_CIA, "ftpd-classic.cia"}, {FS_CHOICE_CIA, "FTPD-CLASSIC.cia"}};
    CHECK(apply(in, "ftpd", m, 3));
    /* "ftpd-classic" is taken (names ignore case): " 2", then " 3" */
    CHECK(strstr(out, "\n[ftpd-classic 2]\nrepo = mtheall/ftpd\nformat = cia\ncia_asset = ftpd-classic.cia\n") != NULL);
    CHECK(strstr(out, "\n[FTPD-CLASSIC 3]\nrepo = mtheall/ftpd\n") != NULL);
    CHECK(strstr(out, "cia_asset = FTPD-CLASSIC.cia\n") != NULL);
    /* a long stem is cut to the section-name rules */
    const char *in2 = "[a]\nrepo = a/b\nformat = cia\n";
    CHECK(load(in2));
    const fs_pick_mark m2[] = {{FS_CHOICE_CIA, "a.cia"}, {FS_CHOICE_CIA, "a-very-long-release-name-indeed-1.cia"}};
    CHECK(apply(in2, "a", m2, 2));
    CHECK(strstr(out, "\n[a-very-long-release-name]\n") != NULL);
    CHECK(load(out));
}

static void test_the_file_ending_and_line_endings(void)
{
    /* no newline at the end of the file */
    const char *in = "[A]\r\nrepo = a/b\r\nformat = zip";
    CHECK(load(in));
    const fs_pick_mark m[] = {{FS_CHOICE_ZIP, "a-1.zip"}, {FS_CHOICE_ZIP, "a-2.zip"}};
    CHECK(apply(in, "A", m, 2));
    CHECK_EQ_STR(out, "[A]\r\nrepo = a/b\r\nformat = zip\r\nzip_asset = a-1.zip\r\n\r\n[a-2]\r\nrepo = a/b\r\nformat = zip\r\nzip_asset = a-2.zip\r\n");
    CHECK(load(out));
    /* the file ends with a blank line already */
    const char *in2 = "[A]\nrepo = a/b\nformat = zip\n\n";
    CHECK(load(in2));
    CHECK(apply(in2, "A", m, 2));
    CHECK_EQ_STR(out, "[A]\nrepo = a/b\nformat = zip\nzip_asset = a-1.zip\n\n[a-2]\nrepo = a/b\nformat = zip\nzip_asset = a-2.zip\n");
    /* only_cia holds for the new section too: its files would go to the SD otherwise */
    const char *in3 = "[A]\nrepo = a/b\nformat = zip\nonly_cia = true\n";
    CHECK(load(in3));
    CHECK(apply(in3, "A", m, 2));
    CHECK(strstr(out, "\n[a-2]\nrepo = a/b\nformat = zip\nonly_cia = true\nzip_asset = a-2.zip\n") != NULL);
    CHECK(load(out));
    CHECK(cfg.napps == 2 && cfg.apps[0].only_cia && cfg.apps[1].only_cia);
    const char *in4 = "[A]\r\nrepo = a/b\r\nformat = zip\r\nonly_cia = true\r\n";
    CHECK(load(in4));
    CHECK(apply(in4, "A", m, 2));
    CHECK(strstr(out, "\r\n[a-2]\r\nrepo = a/b\r\nformat = zip\r\nonly_cia = true\r\nzip_asset = a-2.zip\r\n") != NULL);
}

static void test_a_universal_db_repo_is_copied_as_written(void)
{
    const char *in = "[Nimbus]\nrepo = https://db.universal-team.net/3ds/nimbus\nformat = zip\n";
    CHECK(load(in));
    const fs_pick_mark m[] = {{FS_CHOICE_ZIP, "cia.2.2.0.zip"}, {FS_CHOICE_ZIP, "3dsx.2.2.0.zip"}};
    CHECK(apply(in, "nimbus", m, 2)); /* the section is found without regard to case */
    CHECK(strstr(out, "\n[3dsx.2.2.0]\nrepo = https://db.universal-team.net/3ds/nimbus\nformat = zip\nzip_asset = 3dsx.2.2.0.zip\n") != NULL);
    CHECK(load(out));
    CHECK_EQ_INT(cfg.napps, 2);
}

static void test_refusals(void)
{
    const char *in = "[ftpd]\nrepo = mtheall/ftpd\nformat = cia\n";
    CHECK(load(in));
    fs_pick_mark ok = {FS_CHOICE_CIA, "ftpd.cia"};
    CHECK(!apply(in, "ftpd", &ok, 0));                                          /* nothing marked */
    CHECK(!apply(in, "Nope", &ok, 1));                                           /* no such section */
    CHECK(strstr(err.message, "no section") != NULL);
    const fs_pick_mark badname[] = {{FS_CHOICE_CIA, "../x.cia"}};
    CHECK(!apply(in, "ftpd", badname, 1));
    const fs_pick_mark wild[] = {{FS_CHOICE_CIA, "ftpd*.cia"}};
    CHECK(!apply(in, "ftpd", wild, 1));
    const fs_pick_mark nl[] = {{FS_CHOICE_CIA, "a.cia\n[x]"}};
    CHECK(!apply(in, "ftpd", nl, 1));
    const fs_pick_mark wrongext[] = {{FS_CHOICE_CIA, "ftpd.3dsx"}};
    CHECK(!apply(in, "ftpd", wrongext, 1));
    const fs_pick_mark same[] = {{FS_CHOICE_CIA, "ftpd.cia"}, {FS_CHOICE_CIA, "ftpd.cia"}};
    CHECK(!apply(in, "ftpd", same, 2));
    CHECK(strstr(err.message, "twice") != NULL); /* refused for that reason, not because the result would not load */
    /* a key the section's format does not allow: the result would not load, so nothing is returned as good */
    const fs_pick_mark z[] = {{FS_CHOICE_ZIP, "a.zip"}};
    CHECK(!apply(in, "ftpd", z, 1));
    CHECK(strstr(err.message, "zip_asset") != NULL);
    /* more marks than a picker can give */
    static fs_pick_mark many[FS_APPSLIST_PICK_MAX + 1];
    for (size_t i = 0; i <= FS_APPSLIST_PICK_MAX; i++) {
        many[i].kind = FS_CHOICE_CIA;
        snprintf(many[i].name, sizeof(many[i].name), "f%zu.cia", i);
    }
    CHECK(!apply(in, "ftpd", many, FS_APPSLIST_PICK_MAX + 1));
    /* the file is too big for the buffer */
    size_t outlen;
    char tiny[16];
    CHECK(!fs_appslist_apply_picks(&cfg, in, strlen(in), "ftpd", &ok, 1, FS_LANG_EN, tiny, sizeof(tiny), &outlen, &err));
    CHECK(strstr(err.message, "too big") != NULL);
}

int main(void)
{
    test_ftpd_two_cias();
    test_a_7z_is_marked_like_a_zip();
    test_one_mark_only_pins_the_section();
    test_existing_key_is_replaced_in_place();
    test_both_kinds_and_a_second_section();
    test_names_are_unique_and_valid();
    test_the_file_ending_and_line_endings();
    test_a_universal_db_repo_is_copied_as_written();
    test_refusals();
    return CHECK_DONE();
}
