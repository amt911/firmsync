#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "check.h"
#include "core/appslist.h"

static fs_config_t cfg;

static void names(const char *title, const char *text, const char *want)
{
    char name[FS_APP_NAME_MAX];
    fs_appslist_unique_name(title, text, text != NULL ? strlen(text) : 0, name);
    if (strcmp(name, want) != 0) {
        fprintf(stderr, "  title \"%s\": expected \"%s\", got \"%s\"\n", title, want, name);
    }
    CHECK_EQ_STR(name, want);
}

static void test_names(void)
{
    char name[FS_APP_NAME_MAX];
    /* only the allowed characters stay */
    fs_appslist_base_name("Anemone3DS", 0, name);
    CHECK_EQ_STR(name, "Anemone3DS");
    fs_appslist_base_name("Pokémon: Sun/Moon <b>", 0, name);
    CHECK_EQ_STR(name, "Pokmon SunMoon b");
    fs_appslist_base_name("a_b+c-d.e f", 0, name);
    CHECK_EQ_STR(name, "a_b+c-d.e f");
    /* no leading space or dot, no trailing space or dot */
    fs_appslist_base_name("  .. hidden ..  ", 0, name);
    CHECK_EQ_STR(name, "hidden");
    fs_appslist_base_name("name.", 0, name);
    CHECK_EQ_STR(name, "name");
    /* nothing left */
    fs_appslist_base_name("", 0, name);
    CHECK_EQ_STR(name, "App");
    fs_appslist_base_name("日本語", 0, name);
    CHECK_EQ_STR(name, "App");
    fs_appslist_base_name(" . ", 0, name);
    CHECK_EQ_STR(name, "App");
    /* 24 bytes at most, and the cut never leaves a trailing space */
    fs_appslist_base_name("Abcdefghijklmnopqrstuvwxyz0123", 0, name);
    CHECK_EQ_STR(name, "Abcdefghijklmnopqrstuvwx");
    CHECK_EQ_INT(strlen(name), FS_APP_NAME_MAX - 1);
    fs_appslist_base_name("Checkpoint - Save Manager X", 0, name);
    CHECK_EQ_STR(name, "Checkpoint - Save Manage");
    fs_appslist_base_name("Abcdefghijklmnopqrstuvw xyz", 0, name);
    CHECK_EQ_STR(name, "Abcdefghijklmnopqrstuvw");
    /* room for a suffix */
    fs_appslist_base_name("Abcdefghijklmnopqrstuvwxyz", 2, name);
    CHECK_EQ_STR(name, "Abcdefghijklmnopqrstuv");

    /* unique, ignoring case, against the section names of the file */
    names("Anemone3DS", NULL, "Anemone3DS");
    names("Anemone3DS", "", "Anemone3DS");
    names("Anemone3DS", "[Other]\nrepo = a/b\n", "Anemone3DS");
    names("Anemone3DS", "[Anemone3DS]\nrepo = a/b\n", "Anemone3DS 2");
    names("Anemone3DS", "[anemone3ds]\nrepo = a/b\n", "Anemone3DS 2");
    names("Anemone3DS", "[Anemone3DS]\nrepo = a/b\n[Anemone3DS 2]\nrepo = c/d\n", "Anemone3DS 3");
    names("Anemone3DS", "  [ ANEMONE3DS ]  \r\nrepo = a/b\r\n", "Anemone3DS 2");
    names("Anemone3DS", "\xEF\xBB\xBF[Anemone3DS]\nrepo = a/b\n", "Anemone3DS 2"); /* BOM before the first header */
    /* a comment or a value that looks like a header is not a section */
    names("Anemone3DS", "; [Anemone3DS]\n# [Anemone3DS]\n[Other]\nrepo = [Anemone3DS]\n", "Anemone3DS");
    /* a 24-byte name still gets its suffix inside 24 bytes */
    names("Abcdefghijklmnopqrstuvwxyz", "[Abcdefghijklmnopqrstuvwx]\nrepo = a/b\n", "Abcdefghijklmnopqrstuv 2");
    names("Abcdefghijklmnopqrstuvwxyz", "[Abcdefghijklmnopqrstuvwx]\nrepo = a/b\n[Abcdefghijklmnopqrstuv 2]\nrepo = c/d\n",
          "Abcdefghijklmnopqrstuv 3");
}

static bool add(const char *text, const char *slug, const char *title, char *out, size_t cap, size_t *n, char *name, fs_config_error_t *err)
{
    fs_appslist_entry e = {slug, title};
    return fs_appslist_add(&cfg, text, text != NULL ? strlen(text) : 0, &e, FS_LANG_EN, out, cap, n, name, err);
}

static void test_add(void)
{
    fs_config_defaults(&cfg);
    char out[4096], name[FS_APP_NAME_MAX];
    size_t n = 0;
    fs_config_error_t err;

    /* a new file gets the header comment and parses back with the app in it */
    CHECK(add(NULL, "anemone3ds", "Anemone3DS", out, sizeof(out), &n, name, &err));
    CHECK_EQ_STR(name, "Anemone3DS");
    CHECK_EQ_INT(n, strlen(out));
    CHECK(strncmp(out, "; FirmSync apps:", 16) == 0);
    CHECK(strstr(out, "\n\n[Anemone3DS]\nrepo = https://db.universal-team.net/3ds/anemone3ds\n") != NULL);
    CHECK(strstr(out, "format") == NULL); /* nothing else is written */
    fs_config_t parsed = cfg;
    CHECK(fs_config_parse_apps(out, n, FS_LANG_EN, &parsed, &err));
    CHECK_EQ_INT(parsed.napps, 1);
    CHECK_EQ_STR(parsed.apps[0].name, "Anemone3DS");
    CHECK_EQ_INT(parsed.apps[0].source.kind, FS_SRC_UDB);
    CHECK_EQ_STR(parsed.apps[0].source.path, "anemone3ds");
    CHECK(add("", "x", "X", out, sizeof(out), &n, name, &err)); /* an empty file is a new file too */
    CHECK(strncmp(out, "; FirmSync apps:", 16) == 0);

    /* appended after the existing text, which is kept byte for byte */
    const char *old = "; my apps\n[Checkpoint]\nrepo = FlagBrew/Checkpoint   ; mine\nenabled = false\n\n# more\n\n";
    CHECK(add(old, "anemone3ds", "Anemone3DS", out, sizeof(out), &n, name, &err));
    CHECK(strncmp(out, old, strlen(old)) == 0);
    CHECK_EQ_STR(out + strlen(old), "[Anemone3DS]\nrepo = https://db.universal-team.net/3ds/anemone3ds\n"); /* the text already ended with a blank line */
    /* a newline is added when the file does not end with one, then a blank line */
    CHECK(add("[A]\nrepo = a/b", "s", "New", out, sizeof(out), &n, name, &err));
    CHECK_EQ_STR(out, "[A]\nrepo = a/b\n\n[New]\nrepo = https://db.universal-team.net/3ds/s\n");
    CHECK(add("[A]\nrepo = a/b\n", "s", "New", out, sizeof(out), &n, name, &err));
    CHECK_EQ_STR(out, "[A]\nrepo = a/b\n\n[New]\nrepo = https://db.universal-team.net/3ds/s\n");
    CHECK(add("[A]\r\nrepo = a/b\r\n", "s", "New", out, sizeof(out), &n, name, &err));
    CHECK(strncmp(out, "[A]\r\nrepo = a/b\r\n", 17) == 0);

    /* the section name is made unique */
    CHECK(add("[Anemone3DS]\nrepo = astronautlevel2/Anemone3DS\n", "anemone3ds", "Anemone3DS", out, sizeof(out), &n, name, &err));
    CHECK_EQ_STR(name, "Anemone3DS 2");
    CHECK(strstr(out, "[Anemone3DS 2]\nrepo = https://db.universal-team.net/3ds/anemone3ds\n") != NULL);
    /* odd titles become a loadable name */
    CHECK(add(NULL, "jp", "日本語", out, sizeof(out), &n, name, &err));
    CHECK_EQ_STR(name, "App");

    /* a result that would not load is refused, nothing returned as good */
    CHECK(!add("[Broken]\nrepo = not a repo\n", "s", "New", out, sizeof(out), &n, name, &err));
    CHECK(err.line > 0);
    CHECK(strstr(err.message, "repo") != NULL);
    CHECK(!add("garbage without a section\n", "s", "New", out, sizeof(out), &n, name, &err));
    /* a default path another app already has */
    CHECK(!add("[Other]\nrepo = a/b\npath = sdmc:/3ds/New.3dsx\n", "s", "New", out, sizeof(out), &n, name, &err));
    CHECK(strstr(err.message, "3ds/New.3dsx") != NULL || strstr(err.message, "path") != NULL || strstr(err.message, "New") != NULL);
    /* the limit */
    static char many[FS_APPS_MAX * 64 + 64];
    size_t m = 0;
    for (int i = 0; i < FS_APPS_MAX; i++) {
        m += (size_t)snprintf(many + m, sizeof(many) - m, "[A%d]\nrepo = a/b%d\n", i, i);
    }
    static char big[sizeof(many) + 512];
    CHECK(!add(many, "s", "New", big, sizeof(big), &n, name, &err));
    CHECK(strstr(err.message, "64") != NULL);
    many[strstr(many, "[A63]") - many] = '\0'; /* 63 apps: one more fits */
    CHECK(add(many, "s", "New", big, sizeof(big), &n, name, &err));
    /* the config the caller holds is not touched */
    CHECK_EQ_INT(cfg.napps, 0);

    /* a buffer that is too small: refused, not cut */
    char tiny[40];
    CHECK(!add("[A]\nrepo = a/b\n", "s", "New", tiny, sizeof(tiny), &n, name, &err));
    CHECK(strstr(err.message, "too big") != NULL);
    CHECK(!add(NULL, "s", "New", tiny, sizeof(tiny), &n, name, &err));
    /* exactly enough works */
    char exact[200];
    CHECK(add("[A]\nrepo = a/b\n", "s", "New", exact, sizeof(exact), &n, name, &err));
    char just[256];
    size_t need = n + 1;
    memset(just, 'x', sizeof(just));
    CHECK(add("[A]\nrepo = a/b\n", "s", "New", just, need, &n, name, &err));
    CHECK(!add("[A]\nrepo = a/b\n", "s", "New", just, need - 1, &n, name, &err));
    /* Spanish message */
    fs_appslist_entry e = {"s", "New"};
    CHECK(!fs_appslist_add(&cfg, "[B]\nrepo = nope\n", 16, &e, FS_LANG_ES, out, sizeof(out), &n, name, &err));
    CHECK(strstr(err.message, "[B]") != NULL);
}

static bool rem(const char *text, const char *name, char *out, size_t cap, size_t *n, fs_config_error_t *err)
{
    return fs_appslist_remove(&cfg, text, strlen(text), name, FS_LANG_EN, out, cap, n, err);
}

static void test_remove(void)
{
    fs_config_defaults(&cfg);
    char out[2048];
    size_t n = 0;
    fs_config_error_t err;
    const char *three =
        "; header\n[One]\nrepo = a/one\n\n[Two]\nrepo = a/two\nenabled = false\n# note in two\n\n[Three]\nrepo = a/three\n";
    /* the middle section: its lines up to the next header, nothing else */
    CHECK(rem(three, "Two", out, sizeof(out), &n, &err));
    CHECK_EQ_STR(out, "; header\n[One]\nrepo = a/one\n\n[Three]\nrepo = a/three\n");
    CHECK_EQ_INT(n, strlen(out));
    /* the first one: the comment before it stays */
    CHECK(rem(three, "One", out, sizeof(out), &n, &err));
    CHECK_EQ_STR(out, "; header\n[Two]\nrepo = a/two\nenabled = false\n# note in two\n\n[Three]\nrepo = a/three\n");
    /* the last one: to the end of the file */
    CHECK(rem(three, "Three", out, sizeof(out), &n, &err));
    CHECK_EQ_STR(out, "; header\n[One]\nrepo = a/one\n\n[Two]\nrepo = a/two\nenabled = false\n# note in two\n\n");
    /* the name ignores case; spaces inside the brackets, CRLF and a BOM are read as the parser does */
    CHECK(rem("\xEF\xBB\xBF[ One ]\r\nrepo = a/one\r\n[Two]\r\nrepo = a/two\r\n", "one", out, sizeof(out), &n, &err));
    CHECK_EQ_STR(out, "[Two]\r\nrepo = a/two\r\n");
    /* the only section: an empty file loads (no apps) */
    CHECK(rem("[One]\nrepo = a/one\n", "One", out, sizeof(out), &n, &err));
    CHECK_EQ_STR(out, "");
    /* a header-looking comment or value is not a section */
    CHECK(rem("[One]\nrepo = a/one\n; [Two]\n[Two]\nrepo = a/two\n", "One", out, sizeof(out), &n, &err));
    CHECK_EQ_STR(out, "[Two]\nrepo = a/two\n");
    /* no such section: refused */
    CHECK(!rem(three, "Four", out, sizeof(out), &n, &err));
    CHECK(strstr(err.message, "[Four]") != NULL);
    CHECK(!rem(three, "On", out, sizeof(out), &n, &err)); /* a prefix is not the name */
    CHECK(!rem(three, "One2", out, sizeof(out), &n, &err));
    CHECK(!rem("", "One", out, sizeof(out), &n, &err));
    /* the rest must load: removing the app another one's path depends on is fine, but a file that is broken elsewhere is refused */
    CHECK(!rem("[One]\nrepo = a/one\n[Bad]\nrepo = nope nope\n", "One", out, sizeof(out), &n, &err));
    CHECK(strstr(err.message, "repo") != NULL);
    /* too small a buffer: refused */
    char tiny[8];
    CHECK(!rem(three, "Two", tiny, sizeof(tiny), &n, &err));
    char just[64];
    CHECK(rem("[One]\nrepo = a/one\n[Two]\nrepo = a/two\n", "One", just, 20, &n, &err)); /* "[Two]\nrepo = a/two\n" + NUL */
    CHECK(!rem("[One]\nrepo = a/one\n[Two]\nrepo = a/two\n", "One", just, 19, &n, &err));
    /* removing then adding gives the app back at the end */
    char again[2048], name[FS_APP_NAME_MAX];
    fs_appslist_entry e = {"one", "One"};
    CHECK(rem("[One]\nrepo = https://db.universal-team.net/3ds/one\n[Two]\nrepo = a/two\n", "One", out, sizeof(out), &n, &err));
    CHECK(fs_appslist_add(&cfg, out, n, &e, FS_LANG_EN, again, sizeof(again), &n, name, &err));
    CHECK_EQ_STR(again, "[Two]\nrepo = a/two\n\n[One]\nrepo = https://db.universal-team.net/3ds/one\n");
}

int main(void)
{
    test_names();
    test_add();
    test_remove();
    return CHECK_DONE();
}
