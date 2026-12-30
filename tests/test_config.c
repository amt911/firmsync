#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "check.h"
#include "core/config.h"
#include "fixture.h"

static bool parse(const char *text, fs_config_t *cfg, fs_config_error_t *err)
{
    memset(err, 0, sizeof(*err));
    return fs_config_parse(text, strlen(text), FS_LANG_EN, cfg, err);
}

/* The parse must fail at `line` with a message that mentions `needle` (usually the key). */
static void expect_error(const char *text, int line, const char *needle)
{
    fs_config_t cfg;
    fs_config_error_t err;
    bool ok = parse(text, &cfg, &err);
    CHECK(!ok);
    CHECK_EQ_INT(err.line, line);
    if (strstr(err.message, needle) == NULL) {
        fprintf(stderr, "  message \"%s\" does not mention \"%s\"\n", err.message, needle);
        CHECK(false);
    }
}

static const char SPEC_EXAMPLE[] =
    "[general]\n"
    "include_prereleases = false\n"
    "min_battery_percent = 20      ; no escribir en NAND por debajo de esto salvo si está cargando\n"
    "\n"
    "[luma]\n"
    "enabled = true\n"
    "sd_path = sdmc:/boot.firm\n"
    "ctrnand_sync = true\n"
    "ctrnand_path = /boot.firm      ; ruta dentro de CTRNAND\n"
    "\n"
    "[godmode9]\n"
    "enabled = true\n"
    "sd_payload_path = sdmc:/luma/payloads/GodMode9.firm\n"
    "update_gm9_folder = true\n"
    "gm9_folder_path = sdmc:/gm9\n"
    "ctrnand_payload_sync = false\n"
    "ctrnand_payload_path = /rw/luma/payloads/GodMode9.firm   ; VERIFICAR en el paso 0.2\n";

static void test_defaults(void)
{
    fs_config_t c;
    fs_config_defaults(&c);
    CHECK_EQ_INT(c.include_prereleases, false);
    CHECK_EQ_INT(c.min_battery_percent, 20);
    CHECK_EQ_INT(c.dry_run, false);
    CHECK_EQ_INT(c.luma.enabled, true);
    CHECK_EQ_STR(c.luma.sd_path, "sdmc:/boot.firm");
    CHECK_EQ_INT(c.luma.ctrnand_sync, true);
    CHECK_EQ_STR(c.luma.ctrnand_path, "/boot.firm");
    CHECK_EQ_INT(c.luma.update_boot3dsx, true);
    CHECK_EQ_STR(c.luma.boot3dsx_path, "sdmc:/boot.3dsx");
    CHECK_EQ_INT(c.luma.update_cacert, true);
    CHECK_EQ_STR(c.luma.cacert_path, "sdmc:/config/ssl/cacert.pem");
    CHECK_EQ_INT(c.gm9.enabled, true);
    CHECK_EQ_STR(c.gm9.sd_payload_path, "sdmc:/luma/payloads/GodMode9.firm");
    CHECK_EQ_INT(c.gm9.update_gm9_folder, true);
    CHECK_EQ_STR(c.gm9.gm9_folder_path, "sdmc:/gm9");
    CHECK_EQ_INT(c.gm9.ctrnand_payload_sync, true); /* user, 2026-12-09: like Luma */
    CHECK_EQ_STR(c.gm9.ctrnand_payload_path, "/rw/luma/payloads/GodMode9.firm");
}

static void test_default_text_round_trip(void)
{
    size_t need = fs_config_default_text(NULL, 0);
    CHECK(need > 100);
    char *text = malloc(need + 1);
    CHECK(text != NULL);
    if (!text) {
        return;
    }
    CHECK_EQ_INT(fs_config_default_text(text, need + 1), need);
    CHECK_EQ_INT(strlen(text), need);
    CHECK(strstr(text, "[general]") && strstr(text, "[luma]") && strstr(text, "[godmode9]"));

    fs_config_t parsed, defaults;
    fs_config_error_t err;
    fs_config_defaults(&defaults);
    bool ok = parse(text, &parsed, &err);
    if (!ok) {
        fprintf(stderr, "  default text: line %d: %s\n", err.line, err.message);
    }
    CHECK(ok);
    CHECK_EQ_MEM(&parsed, &defaults, sizeof(defaults));

    char small[10];
    CHECK_EQ_INT(fs_config_default_text(small, sizeof(small)), need);
    CHECK_EQ_INT(strlen(small), sizeof(small) - 1);
    free(text);
}

static void test_spec_example_and_line_endings(void)
{
    fs_config_t a, b, defaults;
    fs_config_error_t err;
    fs_config_defaults(&defaults);
    CHECK(parse(SPEC_EXAMPLE, &a, &err));
    /* The example spells out the defaults, except one the user changed later (2026-12-09): the
     * GodMode9 payload is kept in sync on CTRNAND like Luma's boot.firm. */
    fs_config_t spec = a;
    CHECK_EQ_INT(spec.gm9.ctrnand_payload_sync, false);
    spec.gm9.ctrnand_payload_sync = true;
    CHECK_EQ_MEM(&spec, &defaults, sizeof(defaults));

    /* Windows: CRLF line endings and a UTF-8 BOM. */
    char crlf[2048] = "\xEF\xBB\xBF";
    size_t n = 3;
    for (const char *p = SPEC_EXAMPLE; *p; p++) {
        if (*p == '\n') {
            crlf[n++] = '\r';
        }
        crlf[n++] = *p;
    }
    crlf[n] = '\0';
    bool ok = parse(crlf, &b, &err);
    if (!ok) {
        fprintf(stderr, "  crlf+bom: line %d: %s\n", err.line, err.message);
    }
    CHECK(ok);
    CHECK_EQ_MEM(&a, &b, sizeof(a));
}

static void test_values(void)
{
    fs_config_t c;
    fs_config_error_t err;
    CHECK(parse("[general]\ndry_run = true\nmin_battery_percent = 0\n"
                "[luma]\nsd_path = sdmc:/boot.firm   \n"
                "[godmode9]\ngm9_folder_path = sdmc:/gm9/\nsd_payload_path = sdmc:/luma/payloads/start_GodMode9.firm\n",
                &c, &err));
    CHECK_EQ_INT(c.dry_run, true);
    CHECK_EQ_INT(c.min_battery_percent, 0);
    CHECK_EQ_STR(c.luma.sd_path, "sdmc:/boot.firm");
    CHECK_EQ_STR(c.gm9.gm9_folder_path, "sdmc:/gm9"); /* trailing '/' dropped */
    CHECK_EQ_STR(c.gm9.sd_payload_path, "sdmc:/luma/payloads/start_GodMode9.firm");
    CHECK(parse("# comment\n; comment\n   \n[general]\nmin_battery_percent = 100 # inline\n", &c, &err));
    CHECK_EQ_INT(c.min_battery_percent, 100);
    CHECK(parse("", &c, &err)); /* empty file: all defaults */
}

static void test_syntax_errors(void)
{
    expect_error("[otra]\n", 1, "otra");
    expect_error("[luma]\nctrnand_sycn = true\n", 2, "ctrnand_sycn");
    expect_error("enabled = true\n", 1, "enabled");
    expect_error("[luma]\n[general]\n[luma]\n", 3, "luma");
    expect_error("[luma]\nsd_path = sdmc:/boot.firm\nsd_path = sdmc:/b.firm\n", 3, "sd_path");
    expect_error("[luma]\nenabled true\n", 2, "=");
    expect_error("[luma]\nsd_path =\n", 2, "sd_path");
    expect_error("[luma]\nsd_path = ; just a comment\n", 2, "sd_path");
    expect_error("[luma]\nenabled = yes\n", 2, "enabled");
    expect_error("[luma]\nenabled = TRUE\n", 2, "enabled");
    expect_error("[general]\nmin_battery_percent = 101\n", 2, "min_battery_percent");
    expect_error("[general]\nmin_battery_percent = -5\n", 2, "min_battery_percent");
    expect_error("[general]\nmin_battery_percent = 20%\n", 2, "min_battery_percent");
    expect_error("[general]\nmin_battery_percent = 0020\n", 2, "min_battery_percent");
    expect_error("[luma\n", 1, "luma");
    expect_error("[LUMA]\n", 1, "LUMA");

    char long_line[700] = "[luma]\nsd_path = sdmc:/";
    size_t n = strlen(long_line);
    memset(long_line + n, 'a', 600);
    long_line[n + 600] = '\0';
    expect_error(long_line, 2, "too long");

    /* A long line that is otherwise harmless (a comment) is still refused, by the line rule. */
    char long_comment[700] = "[luma]\n;";
    n = strlen(long_comment);
    memset(long_comment + n, 'c', 600);
    long_comment[n + 600] = '\0';
    expect_error(long_comment, 2, "line too long");

    static const char with_nul[] = "[luma]\nenabled = tr\0ue\n";
    fs_config_t c;
    fs_config_error_t err;
    CHECK(!fs_config_parse(with_nul, sizeof(with_nul) - 1, FS_LANG_EN, &c, &err));
    CHECK_EQ_INT(err.line, 2);
}

static void test_path_errors(void)
{
    expect_error("[luma]\nsd_path = /boot.firm\n", 2, "sd_path");
    expect_error("[luma]\nsd_path = sdmc:/luma/../boot.firm\n", 2, "sd_path");
    expect_error("[luma]\nsd_path = sdmc:/boot.bin\n", 2, ".firm");
    expect_error("[godmode9]\nsd_payload_path = sdmc:/luma/payloads/GodMode9.bin\n", 2, "sd_payload_path");
    expect_error("[luma]\nctrnand_path = /rw/luma/boot.firm\n", 2, "ctrnand_path");
    expect_error("[godmode9]\nctrnand_payload_path = /boot.firm\n", 2, "ctrnand_payload_path");
    expect_error("[godmode9]\nctrnand_payload_path = /ro/sys/HWCAL0.dat\n", 2, "ctrnand_payload_path");
    expect_error("[godmode9]\nctrnand_payload_path = /rw/luma/payloads/GodMode9.bin\n", 2, ".firm");
    /* the CTRNAND whitelist at load: traversal, dot and empty segments, backslash, prefixes of other archives, length */
    expect_error("[godmode9]\nctrnand_payload_path = /rw/luma/../boot.firm\n", 2, "ctrnand_payload_path");
    expect_error("[godmode9]\nctrnand_payload_path = /rw/luma/./x.firm\n", 2, "ctrnand_payload_path");
    expect_error("[godmode9]\nctrnand_payload_path = /rw/luma//x.firm\n", 2, "ctrnand_payload_path");
    expect_error("[godmode9]\nctrnand_payload_path = /rw/luma/a\\b.firm\n", 2, "ctrnand_payload_path");
    expect_error("[godmode9]\nctrnand_payload_path = nand:/rw/luma/x.firm\n", 2, "ctrnand_payload_path");
    expect_error("[godmode9]\nctrnand_payload_path = /rw/lumaX/x.firm\n", 2, "ctrnand_payload_path");
    expect_error("[luma]\nctrnand_path = /rw/luma/../boot.firm\n", 2, "ctrnand_path");
    expect_error("[luma]\nctrnand_path = /boot.firm.bak\n", 2, "ctrnand_path");
    expect_error("[luma]\nctrnand_path = /boot.firm/\n", 2, "ctrnand_path");
    expect_error("[luma]\nctrnand_path = \\boot.firm\n", 2, "ctrnand_path");
    expect_error("[godmode9]\ngm9_folder_path = sdmc:/\n", 2, "gm9_folder_path");
    expect_error("[luma]\nboot3dsx_path = sdmc:/a//boot.3dsx\n", 2, "boot3dsx_path");
    expect_error("[luma]\ncacert_path = 1:/cacert.pem\n", 2, "cacert_path");
    /* FAT would strip the dot and write the Homebrew Menu over boot.firm. */
    expect_error("[luma]\nboot3dsx_path = sdmc:/boot.firm.\n", 2, "boot3dsx_path");
}

/* On failure the struct is zeroed: every component disabled and every path empty, so a careless
 * caller acting on it does nothing instead of mixing the user's values with defaults. */
static void test_failure_leaves_nothing_enabled(void)
{
    static fs_config_t zero;
    static const char *const bad[] = {
        "[luma]\nsd_path = sdmc:/x.firm\nenabled = maybe\n",       /* fails after a good key */
        "[luma]\nsd_path = sdmc:/luma/payloads/GodMode9.firm\n",     /* fails in the whole-file check */
    };
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
        fs_config_t c;
        fs_config_error_t err;
        CHECK(!parse(bad[i], &c, &err));
        CHECK_EQ_MEM(&c, &zero, sizeof(zero));
        CHECK_EQ_INT(c.luma.enabled, false);
        CHECK_EQ_INT(c.gm9.enabled, false);
    }
}

static void test_destination_conflicts(void)
{
    expect_error("[luma]\nsd_path = sdmc:/luma/payloads/GodMode9.firm\n", 0, "sd_payload_path");
    expect_error("[godmode9]\nsd_payload_path = sdmc:/BOOT.FIRM\n", 0, "sd_path");
    expect_error("[luma]\nboot3dsx_path = sdmc:/config/ssl/cacert.pem\n", 0, "cacert_path");
    expect_error("[godmode9]\nsd_payload_path = sdmc:/gm9/GodMode9.firm\n", 0, "gm9_folder_path");
    expect_error("[godmode9]\ngm9_folder_path = sdmc:/LUMA/payloads\n", 0, "gm9_folder_path");
    /* a folder whose name merely starts like another path is not "inside" it */
    fs_config_t c;
    fs_config_error_t err;
    CHECK(parse("[godmode9]\ngm9_folder_path = sdmc:/boot\n", &c, &err));
}

static void test_language(void)
{
    fs_config_t cfg;
    fs_config_error_t err;
    fs_config_defaults(&cfg);
    CHECK_EQ_INT(cfg.language, FS_LANG_EN); /* English unless the user picks Spanish */
    CHECK(parse("[general]\nlanguage = es\n", &cfg, &err));
    CHECK_EQ_INT(cfg.language, FS_LANG_ES);
    CHECK(parse("[general]\nlanguage = en   ; English\n", &cfg, &err));
    CHECK_EQ_INT(cfg.language, FS_LANG_EN);
    expect_error("[general]\nlanguage = fr\n", 2, "language");
    expect_error("[general]\nlanguage = ES\n", 2, "language");
    expect_error("[general]\nlanguage = en\nlanguage = es\n", 3, "language");
    expect_error("[luma]\nlanguage = es\n", 2, "language"); /* only in [general] */
}

static void test_messages_follow_language(void)
{
    fs_config_t cfg;
    fs_config_error_t err;
    const char *text = "[general]\ndry_run = maybe\n";
    CHECK(!fs_config_parse(text, strlen(text), FS_LANG_EN, &cfg, &err));
    CHECK_EQ_STR(err.message, "[general] dry_run: must be true or false");
    CHECK(!fs_config_parse(text, strlen(text), FS_LANG_ES, &cfg, &err));
    CHECK_EQ_STR(err.message, "[general] dry_run: tiene que ser true o false");
    text = "[luma]\nsd_path = sdmc:/boot.bin\n";
    CHECK(!fs_config_parse(text, strlen(text), FS_LANG_EN, &cfg, &err));
    CHECK_EQ_STR(err.message, "[luma] sd_path = sdmc:/boot.bin: must end in .firm");
    CHECK(!fs_config_parse(text, strlen(text), FS_LANG_ES, &cfg, &err));
    CHECK_EQ_STR(err.message, "[luma] sd_path = sdmc:/boot.bin: tiene que terminar en .firm");
    text = "[luma]\nsd_path = boot.firm\n"; /* the path module's message, in the same language */
    CHECK(!fs_config_parse(text, strlen(text), FS_LANG_ES, &cfg, &err));
    CHECK_EQ_STR(err.message, "[luma] sd_path = boot.firm: Las rutas de la SD tienen que empezar por sdmc:/");
}

static void test_peek_language(void)
{
    const char *t;
    CHECK_EQ_INT(fs_config_peek_language("", 0), FS_LANG_EN);
    t = "[general]\nlanguage = es\n";
    CHECK_EQ_INT(fs_config_peek_language(t, strlen(t)), FS_LANG_ES);
    t = "; c\n[general]\r\n  language=es ; Spanish\r\n[luma]\nenabled = maybe\n"; /* broken later on */
    CHECK_EQ_INT(fs_config_peek_language(t, strlen(t)), FS_LANG_ES);
    t = "[general]\nlanguage = en\n";
    CHECK_EQ_INT(fs_config_peek_language(t, strlen(t)), FS_LANG_EN);
    t = "[luma]\nlanguage = es\n"; /* not in [general] */
    CHECK_EQ_INT(fs_config_peek_language(t, strlen(t)), FS_LANG_EN);
    t = "[general]\nlanguage = esx\n";
    CHECK_EQ_INT(fs_config_peek_language(t, strlen(t)), FS_LANG_EN);
    t = "[general]\n; language = es\n";
    CHECK_EQ_INT(fs_config_peek_language(t, strlen(t)), FS_LANG_EN);
    t = "[general]\nlanguage = es"; /* no final newline */
    CHECK_EQ_INT(fs_config_peek_language(t, strlen(t)), FS_LANG_ES);
}

static void check_set(const char *in, fs_lang lang, const char *expected)
{
    char out[256];
    size_t need = fs_config_set_language(in, strlen(in), lang, out, sizeof(out));
    CHECK_EQ_INT((int)need, (int)strlen(expected));
    CHECK_EQ_STR(out, expected);
}

static void test_set_language(void)
{
    /* An existing line is replaced, everything else is kept byte for byte. */
    check_set("; mine\n[general]\ndry_run = true\nlanguage = en   ; x\n\n[luma]\nenabled = false\n", FS_LANG_ES,
              "; mine\n[general]\ndry_run = true\nlanguage = es   ; x\n\n[luma]\nenabled = false\n");
    /* Only the value changes: indentation, spacing and the comment stay. */
    check_set("[general]\n  language=en ;c\n", FS_LANG_ES, "[general]\n  language=es ;c\n");
    check_set("[general]\nlanguage = english ; typo\n", FS_LANG_ES, "[general]\nlanguage = es ; typo\n");
    /* No value at all: the whole line is rewritten. */
    check_set("[general]\nlanguage =\n", FS_LANG_ES, "[general]\nlanguage = es\n");
    check_set("[general]\r\nlanguage = es\r\n", FS_LANG_EN, "[general]\r\nlanguage = en\r\n");
    /* No line yet: added right after [general]. */
    check_set("[general]\ndry_run = true\n[luma]\n", FS_LANG_ES,
              "[general]\nlanguage = es\ndry_run = true\n[luma]\n");
    check_set("[general]", FS_LANG_ES, "[general]\nlanguage = es\n");
    /* No [general] at all: one is added at the top. */
    check_set("[luma]\nenabled = true\n", FS_LANG_ES, "[general]\nlanguage = es\n\n[luma]\nenabled = true\n");
    check_set("", FS_LANG_ES, "[general]\nlanguage = es\n\n");
    /* "language" in another section is not the setting. */
    check_set("[luma]\nlanguage = en\n[general]\n", FS_LANG_ES, "[luma]\nlanguage = en\n[general]\nlanguage = es\n");

    /* The result always parses and holds the language. */
    char buf[2048];
    size_t n = fs_config_default_text(buf, sizeof(buf));
    char out[2100];
    size_t need = fs_config_set_language(buf, n, FS_LANG_ES, out, sizeof(out));
    CHECK(need < sizeof(out));
    fs_config_t cfg;
    fs_config_error_t err;
    CHECK(fs_config_parse(out, need, FS_LANG_EN, &cfg, &err));
    CHECK_EQ_INT(cfg.language, FS_LANG_ES);
    CHECK(strstr(out, "language = es                 ; en = English, es = Español\n") != NULL);

    /* Too small, or no buffer at all: nothing written, the needed size is still returned. */
    CHECK_EQ_INT((int)fs_config_set_language("[general]\n", 10, FS_LANG_ES, NULL, 0), 24);
    char tiny[8];
    CHECK_EQ_INT((int)fs_config_set_language("[general]\n", 10, FS_LANG_ES, tiny, sizeof(tiny)), 24);
}

static const char ANEMONE[] = "[Anemone3DS]\n"
                              "repo = astronautlevel2/Anemone3DS\n";

/* apps.ini over the default config.ini. */
static bool parse_apps(const char *text, fs_config_t *cfg, fs_config_error_t *err)
{
    fs_config_defaults(cfg);
    memset(err, 0, sizeof(*err));
    return fs_config_parse_apps(text, strlen(text), FS_LANG_EN, cfg, err);
}

static void expect_apps_error(const char *text, int line, const char *needle)
{
    static fs_config_t cfg;
    fs_config_error_t err;
    bool ok = parse_apps(text, &cfg, &err);
    CHECK(!ok);
    CHECK_EQ_INT(err.line, line);
    if (strstr(err.message, needle) == NULL) {
        fprintf(stderr, "  message \"%s\" does not mention \"%s\"\n", err.message, needle);
        CHECK(false);
    }
    /* No app survives a broken apps.ini; Luma and GodMode9 keep their settings. */
    static fs_config_t defaults;
    fs_config_defaults(&defaults);
    CHECK_EQ_MEM(&cfg, &defaults, sizeof(cfg));
}

/* ANEMONE with more lines appended to its section. */
static const char *anemone_plus(const char *lines)
{
    static char buf[1024];
    snprintf(buf, sizeof(buf), "%s%s", ANEMONE, lines);
    return buf;
}

/* The same rules, asked of one app at install time (after apps.ini has loaded). */
static void check_browser(const char *in, bool on, const char *expected)
{
    char out[512];
    size_t need = fs_config_set_browser(in, strlen(in), on, out, sizeof(out));
    CHECK_EQ_INT((int)need, (int)strlen(expected));
    CHECK_EQ_STR(out, expected);
}

static void test_browser_switch(void)
{
    /* parsed: off by default, on or off from [apps] */
    fs_config_t cfg;
    fs_config_error_t err;
    CHECK(parse("", &cfg, &err));
    CHECK(!cfg.universal_db_browser);
    CHECK(parse("[apps]\nuniversal_db_browser = true\n", &cfg, &err));
    CHECK(cfg.universal_db_browser);
    CHECK(parse("[apps]\nuniversal_db_browser = false\n", &cfg, &err));
    CHECK(!cfg.universal_db_browser);
    expect_error("[apps]\nuniversal_db_browser = yes\n", 2, "universal_db_browser");
    expect_error("[apps]\nuniversal_db_browser = true\nuniversal_db_browser = false\n", 3, "twice");
    expect_error("[apps]\nbrowser = true\n", 2, "unknown key");
    expect_error("[apps]\n[apps]\n", 2, "twice");
    expect_error("universal_db_browser = true\n", 1, "before any");
    /* the key belongs to [apps] only */
    expect_error("[general]\nuniversal_db_browser = true\n", 2, "unknown key");

    /* an existing line: only the value changes */
    check_browser("[apps]\nuniversal_db_browser = false ; c\n", true, "[apps]\nuniversal_db_browser = true ; c\n");
    check_browser("# mine\n[general]\ndry_run = true\n\n[apps]\n  universal_db_browser=true\n[luma]\nenabled = false\n", false,
                  "# mine\n[general]\ndry_run = true\n\n[apps]\n  universal_db_browser=false\n[luma]\nenabled = false\n");
    check_browser("[apps]\nuniversal_db_browser =\n", true, "[apps]\nuniversal_db_browser = true\n");
    check_browser("[apps]\r\nuniversal_db_browser = false\r\n", true, "[apps]\r\nuniversal_db_browser = true\r\n");
    /* a missing key goes right after [apps] */
    check_browser("[apps]\n; nothing yet\n[luma]\n", true, "[apps]\nuniversal_db_browser = true\n; nothing yet\n[luma]\n");
    check_browser("[apps]", true, "[apps]\nuniversal_db_browser = true\n");
    /* a missing [apps] goes at the end, with every line kept */
    check_browser("[general]\nlanguage = es ; x\n", true, "[general]\nlanguage = es ; x\n\n[apps]\nuniversal_db_browser = true\n");
    check_browser("[general]\nlanguage = es", true, "[general]\nlanguage = es\n\n[apps]\nuniversal_db_browser = true\n");
    check_browser("", true, "[apps]\nuniversal_db_browser = true\n");
    /* the key in another section is not the setting */
    check_browser("[luma]\nuniversal_db_browser = true\n", false, "[luma]\nuniversal_db_browser = true\n\n[apps]\nuniversal_db_browser = false\n");
    /* the first [apps] line wins when there are two keys: the parser refuses the file anyway */
    check_browser("[apps]\nuniversal_db_browser = true\nuniversal_db_browser = true\n", false,
                  "[apps]\nuniversal_db_browser = false\nuniversal_db_browser = true\n");

    /* language and switch both survive each other, and the result parses */
    char buf[2048], a[2200], b[2300];
    size_t n = fs_config_default_text(buf, sizeof(buf));
    size_t na = fs_config_set_browser(buf, n, true, a, sizeof(a));
    CHECK(na < sizeof(a));
    size_t nb = fs_config_set_language(a, na, FS_LANG_ES, b, sizeof(b));
    CHECK(parse(b, &cfg, &err));
    CHECK_EQ_INT(nb, strlen(b));
    CHECK(cfg.universal_db_browser);
    CHECK_EQ_INT(cfg.language, FS_LANG_ES);
    CHECK(strstr(b, "universal_db_browser = true ; true: search Universal-DB from the Apps page (Y)\n") != NULL);
    /* the default text has the switch, off */
    CHECK(parse(buf, &cfg, &err));
    CHECK(!cfg.universal_db_browser);
    CHECK(strstr(buf, "[apps]\nuniversal_db_browser = false") != NULL);

    /* too small, or no buffer: the needed size is still returned */
    CHECK_EQ_INT((int)fs_config_set_browser("", 0, true, NULL, 0), 35);
    char tiny[8];
    CHECK_EQ_INT((int)fs_config_set_browser("", 0, true, tiny, sizeof(tiny)), 35);
    CHECK_EQ_STR(tiny, "[apps]\n");
}

static void check_sound(const char *in, bool on, const char *expected)
{
    char out[512];
    size_t need = fs_config_set_sound(in, strlen(in), on, out, sizeof(out));
    CHECK_EQ_INT((int)need, (int)strlen(expected));
    CHECK_EQ_STR(out, expected);
}

static void test_sound_switch(void)
{
    fs_config_t cfg;
    fs_config_error_t err;
    CHECK(parse("", &cfg, &err));
    CHECK(cfg.sound); /* on by default */
    CHECK(parse("[general]\nsound = false\n", &cfg, &err));
    CHECK(!cfg.sound);
    CHECK(parse("[general]\nsound = true\n", &cfg, &err));
    CHECK(cfg.sound);
    expect_error("[general]\nsound = maybe\n", 2, "sound");
    expect_error("[general]\nsound = true\nsound = false\n", 3, "twice");
    expect_error("[apps]\nsound = true\n", 2, "unknown key");

    /* an existing line: only the value changes */
    check_sound("[general]\n  sound=true  ; mine\ndry_run = true\n", false, "[general]\n  sound=false  ; mine\ndry_run = true\n");
    /* a missing key goes right after [general], a missing section at the top */
    check_sound("# x\n[general]\nlanguage = es\n", false, "# x\n[general]\nsound = false\nlanguage = es\n");
    check_sound("[luma]\nenabled = true\n", true, "[general]\nsound = true\n\n[luma]\nenabled = true\n");

    char buf[2048], out[2100];
    size_t n = fs_config_default_text(buf, sizeof(buf));
    CHECK(n < sizeof(buf));
    CHECK(strstr(buf, "\nsound = true") != NULL);
    CHECK(parse(buf, &cfg, &err));
    CHECK(cfg.sound);
    CHECK(fs_config_set_sound(buf, n, false, out, sizeof(out)) < sizeof(out));
    CHECK(parse(out, &cfg, &err));
    CHECK(!cfg.sound);
}

static void test_app_destination_recheck(void)
{
    static fs_config_t cfg;
    fs_config_error_t err;
    CHECK(parse_apps(ANEMONE, &cfg, &err));
    CHECK(fs_config_check_app_destination(&cfg, 0, FS_LANG_EN, &err));
    strcpy(cfg.apps[0].path, cfg.luma.sd_path);
    CHECK(!fs_config_check_app_destination(&cfg, 0, FS_LANG_EN, &err));
    CHECK(strstr(err.message, "name the same file") != NULL);
    strcpy(cfg.apps[0].path, "sdmc:/3ds/firmsync/state.json");
    CHECK(!fs_config_check_app_destination(&cfg, 0, FS_LANG_ES, &err));
    CHECK(strstr(err.message, "carpeta de FirmSync") != NULL);
    strcpy(cfg.apps[0].path, "sdmc:/gm9/scripts/x.3dsx");
    CHECK(!fs_config_check_app_destination(&cfg, 0, FS_LANG_EN, &err));
    CHECK(strstr(err.message, "gm9_folder_path") != NULL);
    cfg.napps = 2;
    cfg.apps[1] = cfg.apps[0];
    strcpy(cfg.apps[0].path, "sdmc:/3ds/A.3dsx");
    strcpy(cfg.apps[1].path, "sdmc:/3ds/a.3dsx");
    CHECK(fs_config_check_app_destination(&cfg, 0, FS_LANG_EN, &err));
    CHECK(!fs_config_check_app_destination(&cfg, 1, FS_LANG_EN, &err));
    CHECK(!fs_config_check_app_destination(&cfg, 2, FS_LANG_EN, &err)); /* out of range */
}

/* format = 3dsx | cia | both, cia_asset */
static void test_app_formats(void)
{
    static fs_config_t cfg;
    fs_config_error_t err;
    CHECK(parse_apps(ANEMONE, &cfg, &err));
    CHECK_EQ_INT(cfg.apps[0].format, FS_APP_FMT_BOTH); /* the default */
    CHECK_EQ_STR(cfg.apps[0].cia_asset, "*.cia");
    CHECK(parse_apps("[A]\nrepo = a/b\nformat = 3dsx\n", &cfg, &err));
    CHECK_EQ_INT(cfg.apps[0].format, FS_APP_FMT_3DSX);
    CHECK(parse_apps("[A]\nrepo = a/b\nformat = cia\ncia_asset = A-*.cia\n", &cfg, &err));
    CHECK_EQ_INT(cfg.apps[0].format, FS_APP_FMT_CIA);
    CHECK_EQ_STR(cfg.apps[0].cia_asset, "A-*.cia");
    CHECK_EQ_STR(cfg.apps[0].asset, "*.3dsx"); /* untouched */
    CHECK(parse_apps("[A]\nrepo = a/b\nformat = both\n", &cfg, &err));
    CHECK_EQ_INT(cfg.apps[0].format, FS_APP_FMT_BOTH);
    expect_apps_error("[A]\nrepo = a/b\nformat = rar\n", 3, "3dsx, cia, zip or both");
    expect_apps_error("[A]\nrepo = a/b\nformat = CIA\n", 3, "3dsx, cia, zip or both");
    expect_apps_error("[A]\nrepo = a/b\nformat =\n", 3, "format: missing value");
    expect_apps_error("[A]\nrepo = a/b\ncia_asset = x.3dsx\n", 3, "must end in .cia");
    expect_apps_error("[A]\nrepo = a/b\ncia_asset = x/y.cia\n", 3, "asset name");
    expect_apps_error("[A]\nrepo = a/b\nformat = cia\nformat = both\n", 4, "format");
    expect_apps_error("[A]\nrepo = a/b\nasset = x.cia\n", 3, "must end in .3dsx"); /* asset is still the .3dsx */
    /* a CIA-only app has no .3dsx path, so two of them never clash on one */
    CHECK(parse_apps("[A]\nrepo = a/b\nformat = cia\n[B]\nrepo = c/d\nformat = cia\n", &cfg, &err));
    CHECK_EQ_INT(cfg.napps, 2);
    /* a .3dsx format app's path is checked as before */
    CHECK(!parse_apps("[A]\nrepo = a/b\npath = sdmc:/3ds/firmsync/state.3dsx\n", &cfg, &err));
    CHECK(!parse_apps("[A]\nrepo = a/b\nformat = both\npath = sdmc:/3ds/X.3dsx\n[B]\nrepo = c/d\npath = sdmc:/3ds/X.3dsx\n", &cfg, &err));
    CHECK(parse_apps("[A]\nrepo = a/b\nformat = cia\n[B]\nrepo = c/d\npath = sdmc:/3ds/A.3dsx\n", &cfg, &err));
    /* keys that the format makes useless are errors, not silently ignored (seen flags, in any order) */
    expect_apps_error("[A]\nrepo = a/b\nformat = cia\nasset = x.3dsx\n", 1, "[A]: format = cia ignores asset");
    expect_apps_error("[A]\nrepo = a/b\nformat = cia\npath = sdmc:/3ds/A.3dsx\n", 1, "[A]: format = cia ignores path");
    expect_apps_error("[A]\nrepo = a/b\nasset = x.3dsx\nformat = cia\n", 1, "[A]: format = cia ignores asset");
    expect_apps_error("[A]\nrepo = a/b\nformat = 3dsx\ncia_asset = x.cia\n", 1, "[A]: format = 3dsx ignores cia_asset");
    expect_apps_error("[A]\nrepo = a/b\ncia_asset = x.cia\nformat = 3dsx\n", 1, "[A]: format = 3dsx ignores cia_asset");
    CHECK(parse_apps("[A]\nrepo = a/b\nformat = 3dsx\nasset = x.3dsx\npath = sdmc:/3ds/A.3dsx\n", &cfg, &err));
    CHECK(parse_apps("[A]\nrepo = a/b\nformat = cia\ncia_asset = x.cia\n", &cfg, &err));
    CHECK(parse_apps("[A]\nrepo = a/b\nformat = both\nasset = x.3dsx\ncia_asset = x.cia\npath = sdmc:/3ds/A.3dsx\n", &cfg, &err));
    /* the second app of a section in a later keys' state: the flags do not leak from [A] to [B] */
    CHECK(parse_apps("[A]\nrepo = a/b\nformat = 3dsx\nasset = x.3dsx\n[B]\nrepo = c/d\nformat = cia\ncia_asset = y.cia\n", &cfg, &err));
    /* one repo twice: an error that names both sections when either has a CIA (format cia or both) */
    expect_apps_error("[A]\nrepo = a/b\n[B]\nrepo = a/b\n", 0, "[A] and [B] use the same repo");
    expect_apps_error("[A]\nrepo = a/b\nformat = 3dsx\n[B]\nrepo = A/B\nformat = cia\n", 0, "[A] and [B] use the same repo");
    expect_apps_error("[A]\nrepo = https://codeberg.org/a/b\nformat = cia\n[B]\nrepo = https://codeberg.org/a/b\nformat = cia\n", 0, "same repo");
    CHECK(parse_apps("[A]\nrepo = a/b\nformat = 3dsx\n[B]\nrepo = a/b\nformat = 3dsx\npath = sdmc:/3ds/B.3dsx\n", &cfg, &err)); /* .3dsx only: unchanged */
    CHECK(parse_apps("[A]\nrepo = a/b\nformat = cia\n[B]\nrepo = https://codeberg.org/a/b\nformat = cia\n", &cfg, &err)); /* another site */
}

/* format = zip, zip_asset (docs/superpowers/specs/2026-12-10-zip-apps-design.md) */
static void test_zip_format(void)
{
    static fs_config_t cfg;
    fs_config_error_t err;
    CHECK(parse_apps("[Nimbus]\nrepo = PretendoNetwork/nimbus\nformat = zip\n", &cfg, &err));
    CHECK_EQ_INT(cfg.apps[0].format, FS_APP_FMT_ZIP);
    CHECK_EQ_STR(cfg.apps[0].zip_asset, "*.zip"); /* the default */
    CHECK_EQ_STR(cfg.apps[0].path, "");           /* a zip app has no .3dsx path */
    CHECK(parse_apps("[Nimbus]\nrepo = PretendoNetwork/nimbus\nformat = zip\nzip_asset = cia.*.zip\n", &cfg, &err));
    CHECK_EQ_STR(cfg.apps[0].zip_asset, "cia.*.zip");
    CHECK(parse_apps("[N]\nrepo = a/b\nformat = zip\nzip_asset = x.ZIP\n", &cfg, &err)); /* the suffix ignores case, like .3dsx and .cia */
    /* every key the format makes useless is a load error, in any order */
    expect_apps_error("[A]\nrepo = a/b\nformat = zip\nasset = x.3dsx\n", 1, "[A]: format = zip ignores asset");
    expect_apps_error("[A]\nrepo = a/b\nasset = x.3dsx\nformat = zip\n", 1, "[A]: format = zip ignores asset");
    expect_apps_error("[A]\nrepo = a/b\nformat = zip\npath = sdmc:/3ds/A.3dsx\n", 1, "[A]: format = zip ignores path");
    expect_apps_error("[A]\nrepo = a/b\nformat = zip\ncia_asset = x.cia\n", 1, "[A]: format = zip ignores cia_asset");
    expect_apps_error("[A]\nrepo = a/b\nzip_asset = x.zip\n", 1, "[A]: format = both ignores zip_asset");
    expect_apps_error("[A]\nrepo = a/b\nformat = 3dsx\nzip_asset = x.zip\n", 1, "[A]: format = 3dsx ignores zip_asset");
    expect_apps_error("[A]\nrepo = a/b\nzip_asset = x.zip\nformat = cia\n", 1, "[A]: format = cia ignores zip_asset");
    expect_apps_error("[A]\nrepo = a/b\nformat = zip\nzip_asset = x.cia\n", 4, "must end in .zip");
    expect_apps_error("[A]\nrepo = a/b\nformat = zip\nzip_asset = x/y.zip\n", 4, "asset name");
    expect_apps_error("[A]\nrepo = a/b\nformat = zip\nzip_asset = a.zip\nzip_asset = b.zip\n", 5, "zip_asset appears twice");
    /* zip apps have no path, so they never clash on one, and never on a .3dsx's */
    CHECK(parse_apps("[A]\nrepo = a/b\nformat = zip\n[B]\nrepo = c/d\nformat = zip\n[C]\nrepo = e/f\n", &cfg, &err));
    CHECK_EQ_INT(cfg.napps, 3);
    CHECK(fs_config_check_app_destination(&cfg, 0, FS_LANG_EN, &err));
    CHECK(fs_config_check_app_destination(&cfg, 1, FS_LANG_EN, &err));
    CHECK(parse_apps(ANEMONE, &cfg, &err));
}

/* two sections on one repo: each must pin its own exact CIA or zip file */
static void test_same_repo_pinned_files(void)
{
    static fs_config_t cfg;
    fs_config_error_t err;
    /* ftpd: two CIAs of one release */
    CHECK(parse_apps("[ftpd]\nrepo = mtheall/ftpd\ncia_asset = ftpd.cia\n[ftpd-classic]\nrepo = mtheall/ftpd\nformat = cia\ncia_asset = ftpd-classic.cia\n", &cfg, &err));
    CHECK_EQ_INT(cfg.napps, 2);
    expect_apps_error("[ftpd]\nrepo = mtheall/ftpd\ncia_asset = ftpd.cia\n[b]\nrepo = mtheall/ftpd\nformat = cia\ncia_asset = ftpd.cia\n", 0, "use the same repo");
    expect_apps_error("[ftpd]\nrepo = mtheall/ftpd\ncia_asset = ftpd.cia\n[b]\nrepo = mtheall/ftpd\nformat = cia\n", 0, "[ftpd] and [b] use the same repo");
    expect_apps_error("[ftpd]\nrepo = mtheall/ftpd\ncia_asset = ftpd-*.cia\n[b]\nrepo = mtheall/ftpd\nformat = cia\ncia_asset = ftpd-classic.cia\n", 0, "use the same repo");
    /* a .3dsx-only section has no pinned file: still an error next to a CIA section */
    expect_apps_error("[a]\nrepo = a/b\nformat = 3dsx\n[b]\nrepo = a/b\nformat = cia\ncia_asset = x.cia\n", 0, "use the same repo");
    /* zips: Nimbus' two variants, pinned */
    CHECK(parse_apps("[N]\nrepo = P/n\nformat = zip\nzip_asset = cia.2.2.0.zip\n[N2]\nrepo = P/n\nformat = zip\nzip_asset = 3dsx.2.2.0.zip\n", &cfg, &err));
    expect_apps_error("[N]\nrepo = P/n\nformat = zip\nzip_asset = cia.2.2.0.zip\n[N2]\nrepo = P/n\nformat = zip\nzip_asset = cia.2.2.0.zip\n", 0, "use the same repo");
    expect_apps_error("[N]\nrepo = P/n\nformat = zip\n[N2]\nrepo = P/n\nformat = zip\nzip_asset = 3dsx.2.2.0.zip\n", 0, "use the same repo");
    /* a zip next to a CIA section of the same repo: both pinned and different */
    CHECK(parse_apps("[z]\nrepo = a/b\nformat = zip\nzip_asset = a.zip\n[c]\nrepo = a/b\nformat = cia\ncia_asset = a.cia\n", &cfg, &err));
    expect_apps_error("[z]\nrepo = a/b\nformat = zip\nzip_asset = a.zip\n[c]\nrepo = a/b\nformat = 3dsx\n", 0, "use the same repo");
    /* another site, or another repo: unchanged */
    CHECK(parse_apps("[z]\nrepo = a/b\nformat = zip\n[c]\nrepo = c/d\nformat = zip\n", &cfg, &err));
}

/* repo = the address of the project page, for each source */
static void test_app_sources(void)
{
    static fs_config_t cfg;
    fs_config_error_t err;
    CHECK(parse_apps("[CtrAlarmo]\nrepo = https://codeberg.org/FelixHomebrew/CtrAlarmo\n"
                     "[NetPass]\nrepo = https://gitlab.com/3ds-netpass/netpass\nasset = netpass.3dsx\n"
                     "[Checkpoint]\nrepo = https://db.universal-team.net/3ds/checkpoint\n"
                     "[Anemone3DS]\nrepo = astronautlevel2/Anemone3DS\n",
                     &cfg, &err));
    CHECK_EQ_INT(cfg.napps, 4);
    CHECK_EQ_INT(cfg.apps[0].source.kind, FS_SRC_CODEBERG);
    CHECK_EQ_STR(cfg.apps[0].source.path, "FelixHomebrew/CtrAlarmo");
    CHECK_EQ_STR(cfg.apps[0].repo, "https://codeberg.org/FelixHomebrew/CtrAlarmo");
    CHECK_EQ_INT(cfg.apps[1].source.kind, FS_SRC_GITLAB);
    CHECK_EQ_STR(cfg.apps[1].source.path, "3ds-netpass/netpass");
    CHECK_EQ_INT(cfg.apps[2].source.kind, FS_SRC_UDB);
    CHECK_EQ_STR(cfg.apps[2].source.path, "checkpoint");
    CHECK_EQ_STR(cfg.apps[2].repo, "https://db.universal-team.net/3ds/checkpoint");
    CHECK_EQ_INT(cfg.apps[3].source.kind, FS_SRC_GITHUB);
    CHECK_EQ_STR(cfg.apps[3].repo, "astronautlevel2/Anemone3DS");
    /* the default file name still comes from the section name */
    CHECK_EQ_STR(cfg.apps[1].path, "sdmc:/3ds/NetPass.3dsx");
    CHECK(parse_apps("[A]\nrepo = https://github.com/a/b\n", &cfg, &err)); /* the address of the project page */
    CHECK_EQ_STR(cfg.apps[0].repo, "a/b");
    CHECK_EQ_INT(cfg.apps[0].source.kind, FS_SRC_GITHUB);
    CHECK_EQ_STR(cfg.apps[0].source.path, "a/b");

    /* everything else is refused, and the message lists the forms */
    expect_apps_error("[A]\nrepo = http://codeberg.org/a/b\n", 2, "https://gitlab.com/");
    expect_apps_error("[A]\nrepo = https://example.com/a/b\n", 2, "https://db.universal-team.net/3ds/");
    expect_apps_error("[A]\nrepo = https://gitlab.com/a\n", 2, "owner/name");
    expect_apps_error("[A]\nrepo = https://github.com/a/b?x=1\n", 2, "repo");
    expect_apps_error("[A]\nrepo = https://db.universal-team.net/ds/x\n", 2, "https://codeberg.org/");
}

static void test_apps(void)
{
    static fs_config_t cfg, defaults;
    fs_config_error_t err;
    fs_config_defaults(&defaults);
    CHECK_EQ_INT(defaults.napps, 0);

    /* The least an app needs: a name and its repo. */
    CHECK(parse_apps(ANEMONE, &cfg, &err));
    CHECK_EQ_INT(cfg.napps, 1);
    CHECK_EQ_STR(cfg.apps[0].name, "Anemone3DS");
    CHECK_EQ_INT(cfg.apps[0].enabled, true);
    CHECK_EQ_STR(cfg.apps[0].repo, "astronautlevel2/Anemone3DS");
    CHECK_EQ_STR(cfg.apps[0].asset, "*.3dsx");                     /* the release's one .3dsx */
    CHECK_EQ_STR(cfg.apps[0].path, "sdmc:/3ds/Anemone3DS.3dsx");   /* where the Homebrew Launcher looks */
    /* Luma and GodMode9 untouched. */
    cfg.napps = 0;
    memset(cfg.apps, 0, sizeof(cfg.apps));
    CHECK_EQ_MEM(&cfg, &defaults, sizeof(cfg));

    /* The config.ini settings stay as loaded: apps.ini does not reset them. */
    const char *ini = "[general]\nlanguage = es\n[luma]\nenabled = false\n";
    CHECK(fs_config_parse(ini, strlen(ini), FS_LANG_EN, &cfg, &err));
    CHECK(fs_config_parse_apps(ANEMONE, strlen(ANEMONE), FS_LANG_EN, &cfg, &err));
    CHECK_EQ_INT(cfg.language, FS_LANG_ES);
    CHECK_EQ_INT(cfg.luma.enabled, false);
    CHECK_EQ_INT(cfg.napps, 1);
    /* ...and a second apps.ini replaces the first one's apps. */
    const char *fbi = "[FBI]\nrepo = Steveice10/FBI\n";
    CHECK(fs_config_parse_apps(fbi, strlen(fbi), FS_LANG_EN, &cfg, &err));
    CHECK_EQ_INT(cfg.napps, 1);
    CHECK_EQ_STR(cfg.apps[0].name, "FBI");
    CHECK_EQ_STR(cfg.apps[0].path, "sdmc:/3ds/FBI.3dsx");

    const char *text = "; my apps\n\n"
                       "[ FBI ]\nenabled = false\npath = sdmc:/3ds/FBI/FBI.3dsx\nasset = FBI.3dsx   ; one file\n"
                       "repo = Steveice10/FBI\n\n"
                       "[Checkpoint]\nrepo = BernardoGiordano/Checkpoint\nasset = Checkpoint*.3dsx\nenabled = true\n"
                       "[ftpd classic]\nrepo = mtheall/ftpd\nasset = ftpd-classic.3dsx\n";
    CHECK(parse_apps(text, &cfg, &err));
    CHECK_EQ_INT(cfg.napps, 3);
    CHECK_EQ_STR(cfg.apps[0].name, "FBI"); /* file order kept, spaces around the name trimmed */
    CHECK_EQ_INT(cfg.apps[0].enabled, false);
    CHECK_EQ_STR(cfg.apps[0].asset, "FBI.3dsx");
    CHECK_EQ_STR(cfg.apps[0].path, "sdmc:/3ds/FBI/FBI.3dsx");
    CHECK_EQ_STR(cfg.apps[1].name, "Checkpoint");
    CHECK_EQ_INT(cfg.apps[1].enabled, true);
    CHECK_EQ_STR(cfg.apps[1].asset, "Checkpoint*.3dsx");
    CHECK_EQ_STR(cfg.apps[1].path, "sdmc:/3ds/Checkpoint.3dsx");
    CHECK_EQ_STR(cfg.apps[2].path, "sdmc:/3ds/ftpd classic.3dsx");

    /* An empty apps.ini (or only comments): no apps. */
    CHECK(parse_apps("; nothing yet\n", &cfg, &err));
    CHECK_EQ_INT(cfg.napps, 0);

    /* Names: 24 bytes of letters, digits, space . _ + - */
    CHECK(parse_apps("[Abcdefghijklmnopqrstuvw_]\nrepo = a/b\n", &cfg, &err));
    CHECK_EQ_STR(cfg.apps[0].name, "Abcdefghijklmnopqrstuvw_");
    CHECK(parse_apps("[My app_2+ -x]\nrepo = a/b\n", &cfg, &err));
    CHECK_EQ_STR(cfg.apps[0].name, "My app_2+ -x");

    /* The most apps there can be. */
    static char many[FS_APPS_MAX * 64 + 64];
    size_t n = 0;
    for (int i = 0; i < FS_APPS_MAX; i++) {
        n += (size_t)snprintf(many + n, sizeof(many) - n, "[A%d]\nrepo = a/b%d\n", i, i);
    }
    CHECK(parse_apps(many, &cfg, &err));
    CHECK_EQ_INT(cfg.napps, FS_APPS_MAX);
    CHECK_EQ_INT(FS_APPS_MAX, 64);
    CHECK_EQ_STR(cfg.apps[FS_APPS_MAX - 1].path, "sdmc:/3ds/A63.3dsx");
    snprintf(many + n, sizeof(many) - n, "[Extra]\n");
    expect_apps_error(many, 2 * FS_APPS_MAX + 1, "64");
}

static void test_app_errors(void)
{
    expect_apps_error("[]\n", 1, "[]");
    expect_apps_error("[  ]\n", 1, "[]");
    expect_apps_error("[Ane/mone]\nrepo = a/b\n", 1, "Ane/mone");
    expect_apps_error("[Ane:mone]\nrepo = a/b\n", 1, "Ane:mone");
    expect_apps_error("[Ané]\n", 1, "Ané");
    expect_apps_error("[trailing.]\nrepo = a/b\n", 1, "trailing.");   /* FAT drops a trailing dot: the file would be another one */
    expect_apps_error("[.hidden]\nrepo = a/b\n", 1, ".hidden");     /* the default path would be a hidden file */
    expect_apps_error("[Abcdefghijklmnopqrstuvwxy]\n", 1, "Abcdefghijklmnopqrstuvwxy"); /* 25 bytes */
    expect_apps_error(anemone_plus("[anemone3ds]\nrepo = a/b\n"), 3, "anemone3ds"); /* same name, other case */
    expect_apps_error("repo = a/b\n", 1, "repo");                   /* key before any section */
    expect_apps_error("[Anemone3DS\n", 1, "Anemone3DS");

    expect_apps_error("[A]\nasset = a.3dsx\npath = sdmc:/3ds/a.3dsx\n", 1, "repo");
    expect_apps_error("[A]\n[B]\nrepo = a/b\n", 1, "repo");
    expect_apps_error("[B]\nrepo = a/b\n[A]\nasset = a.3dsx\n", 3, "repo");

    expect_apps_error(anemone_plus("repo = a/c\n"), 3, "repo");
    expect_apps_error(anemone_plus("enabled = true\nenabled = false\n"), 4, "enabled");
    expect_apps_error(anemone_plus("sd_path = sdmc:/x.3dsx\n"), 3, "sd_path");
    expect_apps_error(anemone_plus("language = es\n"), 3, "language");
    expect_apps_error(anemone_plus("enabled = yes\n"), 3, "enabled");
    expect_apps_error(anemone_plus("asset =\n"), 3, "asset");
    expect_apps_error("[A]\nrepo =\n", 2, "repo");

    expect_apps_error("[A]\nrepo = astronautlevel2\n", 2, "repo");
    expect_apps_error("[A]\nrepo = a/b/c\n", 2, "repo");
    expect_apps_error("[A]\nrepo = ../x\n", 2, "repo");
    expect_apps_error("[A]\nrepo = https://github.com/a/b/\n", 2, "repo"); /* no trailing slash in the table */
    expect_apps_error("[A]\nrepo = https://github.com/a\n", 2, "repo");
    expect_apps_error(anemone_plus("asset = Anemone3DS.cia\n"), 3, ".3dsx");
    expect_apps_error(anemone_plus("asset = *\n"), 3, ".3dsx");
    expect_apps_error(anemone_plus("asset = a/b.3dsx\n"), 3, "asset");
    expect_apps_error(anemone_plus("asset = a?.3dsx\n"), 3, "asset");
    expect_apps_error(anemone_plus("path = sdmc:/3ds/a.cia\n"), 3, ".3dsx");
    expect_apps_error(anemone_plus("path = sdmc:/3ds/a.3dsx.\n"), 3, "path");
    expect_apps_error(anemone_plus("path = /3ds/a.3dsx\n"), 3, "path");
    expect_apps_error(anemone_plus("path = 1:/a.3dsx\n"), 3, "path");
    expect_apps_error(anemone_plus("path = sdmc:/3ds/../a.3dsx\n"), 3, "path");

    /* Apps are no longer config.ini sections. */
    expect_error("[app:Anemone3DS]\nrepo = astronautlevel2/Anemone3DS\n", 1, "app:Anemone3DS");
}

static void test_app_destination_conflicts(void)
{
    expect_apps_error(anemone_plus("[Copy]\nrepo = a/b\npath = sdmc:/3DS/anemone3ds.3dsx\n"), 0, "Copy");
    expect_apps_error(anemone_plus("[Copy]\nrepo = a/b\npath = sdmc:/3ds/ANEMONE3DS.3dsx\n"), 0, "Anemone3DS");
    expect_apps_error(anemone_plus("[Copy]\nenabled = false\nrepo = a/b\npath = sdmc:/3ds/Anemone3DS.3dsx\n"), 0,
                      "Copy"); /* a disabled app still may not share a file */
    expect_apps_error("[Hb]\nrepo = a/b\npath = sdmc:/boot.3dsx\n", 0, "boot3dsx_path");
    expect_apps_error("[G]\nrepo = a/b\npath = sdmc:/gm9/x.3dsx\n", 0, "gm9_folder_path");
    expect_apps_error("[F]\nrepo = a/b\npath = sdmc:/3ds/firmsync/x.3dsx\n", 0, "sdmc:/3ds/firmsync");
    expect_apps_error("[F]\nrepo = a/b\npath = sdmc:/3DS/FirmSync/tmp/x.3dsx\n", 0, "sdmc:/3ds/firmsync");

    /* The checks use the loaded config.ini, not the defaults. */
    static fs_config_t c;
    fs_config_error_t err;
    const char *ini = "[luma]\nboot3dsx_path = sdmc:/3ds/hb.3dsx\n";
    const char *apps = "[Hb]\nrepo = a/b\n";
    CHECK(fs_config_parse(ini, strlen(ini), FS_LANG_EN, &c, &err));
    CHECK(!fs_config_parse_apps(apps, strlen(apps), FS_LANG_EN, &c, &err));
    CHECK(strstr(err.message, "boot3dsx_path") != NULL);
    CHECK_EQ_INT(c.napps, 0);
    CHECK_EQ_STR(c.luma.boot3dsx_path, "sdmc:/3ds/hb.3dsx"); /* the config itself is kept */

    /* FirmSync's own .3dsx is just another file, and a folder that only starts like firmsync is fine. */
    CHECK(parse_apps("[FirmSync]\nrepo = amt911/firmsync\nasset = FirmSync.3dsx\n", &c, &err));
    CHECK(parse_apps("[F]\nrepo = a/b\npath = sdmc:/3ds/firmsync2/x.3dsx\n", &c, &err));
    /* Two apps may come from one repo (ftpd and ftpd-classic) as long as both are .3dsx only. */
    CHECK(parse_apps("[ftpd]\nrepo = mtheall/ftpd\nformat = 3dsx\nasset = ftpd.3dsx\n"
                     "[ftpd classic]\nrepo = mtheall/ftpd\nformat = 3dsx\nasset = ftpd-classic.3dsx\n",
                     &c, &err));
    CHECK_EQ_INT(c.napps, 2);
}

static void test_app_messages(void)
{
    static fs_config_t cfg;
    fs_config_error_t err;
    const char *text = "[A]\nrepo = astronautlevel2\n";
    fs_config_defaults(&cfg);
    CHECK(!fs_config_parse_apps(text, strlen(text), FS_LANG_EN, &cfg, &err));
    CHECK_EQ_STR(err.message, "[A] repo: astronautlevel2 is not a supported address. Use owner/name or https://github.com/owner/name (GitHub), "
                 "https://codeberg.org/owner/name, https://gitlab.com/group/name or https://db.universal-team.net/3ds/<name>");
    CHECK(!fs_config_parse_apps(text, strlen(text), FS_LANG_ES, &cfg, &err));
    CHECK_EQ_STR(err.message, "[A] repo: astronautlevel2 no es una dirección admitida. Usa propietario/nombre o https://github.com/propietario/nombre (GitHub), "
                 "https://codeberg.org/propietario/nombre, https://gitlab.com/grupo/nombre o https://db.universal-team.net/3ds/<nombre>");
    text = "[A]\nasset = a.3dsx\n";
    CHECK(!fs_config_parse_apps(text, strlen(text), FS_LANG_EN, &cfg, &err));
    CHECK_EQ_STR(err.message, "[A]: missing repo");
    CHECK_EQ_INT(err.line, 1);
    CHECK(!fs_config_parse_apps(text, strlen(text), FS_LANG_ES, &cfg, &err));
    CHECK_EQ_STR(err.message, "[A]: falta repo");
    text = "[A]\nrepo = a/b\npath = sdmc:/a.cia\n";
    CHECK(!fs_config_parse_apps(text, strlen(text), FS_LANG_EN, &cfg, &err));
    CHECK_EQ_STR(err.message, "[A] path = sdmc:/a.cia: must end in .3dsx");
    CHECK(!fs_config_parse_apps(text, strlen(text), FS_LANG_ES, &cfg, &err));
    CHECK_EQ_STR(err.message, "[A] path = sdmc:/a.cia: tiene que terminar en .3dsx");
}

/* docs/apps.ini, the example the README points to, loads as it is. */
static void test_apps_example(void)
{
    size_t len = 0;
    char *text = fixture_read("../../docs/apps.ini", &len);
    CHECK(text != NULL);
    if (text == NULL) {
        return;
    }
    static fs_config_t cfg;
    fs_config_error_t err;
    fs_config_defaults(&cfg);
    bool ok = fs_config_parse_apps(text, len, FS_LANG_EN, &cfg, &err);
    if (!ok) {
        fprintf(stderr, "  docs/apps.ini: line %d: %s\n", err.line, err.message);
    }
    CHECK(ok);
    CHECK_EQ_INT(cfg.napps, 9);
    CHECK_EQ_STR(cfg.apps[8].name, "mGBA"); /* the only_cia example */
    CHECK_EQ_STR(cfg.apps[8].repo, "mgba-emu/mgba");
    CHECK_EQ_STR(cfg.apps[8].zip_asset, "mGBA-*-3ds.7z");
    CHECK(cfg.apps[8].only_cia);
    CHECK(!cfg.apps[7].only_cia);
    CHECK_EQ_STR(cfg.apps[7].name, "Vapecord");
    CHECK_EQ_INT(cfg.apps[7].format, FS_APP_FMT_ZIP);
    CHECK_EQ_STR(cfg.apps[7].zip_asset, "Vapecord.Public.zip");
    CHECK_EQ_STR(cfg.apps[0].name, "Anemone3DS");
    CHECK_EQ_STR(cfg.apps[0].repo, "astronautlevel2/Anemone3DS");
    CHECK_EQ_STR(cfg.apps[0].path, "sdmc:/3ds/Anemone3DS.3dsx");
    CHECK_EQ_STR(cfg.apps[1].name, "FBI");
    CHECK_EQ_STR(cfg.apps[2].name, "Checkpoint");
    CHECK_EQ_INT(cfg.apps[2].source.kind, FS_SRC_UDB); /* one entry per source form */
    CHECK_EQ_INT(cfg.apps[3].source.kind, FS_SRC_CODEBERG);
    CHECK_EQ_INT(cfg.apps[4].source.kind, FS_SRC_GITLAB);
    CHECK_EQ_INT(cfg.apps[3].format, FS_APP_FMT_CIA); /* CtrAlarmo: the CIA example */
    CHECK_EQ_STR(cfg.apps[5].name, "Nimbus"); /* the zip example */
    CHECK_EQ_STR(cfg.apps[5].repo, "PretendoNetwork/nimbus");
    CHECK_EQ_INT(cfg.apps[5].format, FS_APP_FMT_ZIP);
    CHECK_EQ_STR(cfg.apps[5].zip_asset, "cia.*.zip");
    CHECK_EQ_STR(cfg.apps[6].name, "open_agb_firm"); /* the payload example */
    CHECK_EQ_STR(cfg.apps[6].payload, "open_agb_firm.firm");
    free(text);
}

static void check_language(const char *in, fs_lang lang, const char *expected)
{
    char out[512];
    size_t need = fs_config_set_language(in, strlen(in), lang, out, sizeof(out));
    CHECK_EQ_INT((int)need, (int)strlen(expected));
    CHECK_EQ_STR(out, expected);
}

static void test_rewriter_bom_eol_sections(void)
{
    /* \v and \f are not blanks to the parser: a header followed by one is no header */
    {
        fs_config_t *c = malloc(sizeof(*c));
        fs_config_error_t e;
        CHECK(!fs_config_parse("[apps]\v\n", 8, FS_LANG_EN, c, &e));
        CHECK(!fs_config_parse("[apps]\f\n", 8, FS_LANG_EN, c, &e));
        CHECK(!fs_config_parse("\f[apps]\n", 8, FS_LANG_EN, c, &e));
        free(c);
    }
    /* a BOM before the first header: the header is still found on line 1 */
    check_browser("\xEF\xBB\xBF[apps]\nuniversal_db_browser = false\n", true, "\xEF\xBB\xBF[apps]\nuniversal_db_browser = true\n");
    check_browser("\xEF\xBB\xBF[apps]\n", true, "\xEF\xBB\xBF[apps]\nuniversal_db_browser = true\n");
    check_language("\xEF\xBB\xBF[general]\ndry_run = true\n", FS_LANG_ES, "\xEF\xBB\xBF[general]\nlanguage = es\ndry_run = true\n");
    check_language("\xEF\xBB\xBF[general]\nlanguage = en\n", FS_LANG_ES, "\xEF\xBB\xBF[general]\nlanguage = es\n");
    /* no [general] at all: the new one goes after the BOM, not before it */
    check_language("\xEF\xBB\xBF; mine\n[luma]\n", FS_LANG_ES, "\xEF\xBB\xBF[general]\nlanguage = es\n\n; mine\n[luma]\n");
    /* CRLF: everything the rewriter adds ends in CRLF */
    check_browser("[general]\r\ndry_run = false\r\n", true, "[general]\r\ndry_run = false\r\n\r\n[apps]\r\nuniversal_db_browser = true\r\n");
    check_browser("[general]\r\ndry_run = false", true, "[general]\r\ndry_run = false\r\n\r\n[apps]\r\nuniversal_db_browser = true\r\n");
    check_browser("[general]\r\n\r\n", true, "[general]\r\n\r\n[apps]\r\nuniversal_db_browser = true\r\n");
    check_browser("[apps]\r\n[luma]\r\n", true, "[apps]\r\nuniversal_db_browser = true\r\n[luma]\r\n");
    check_language("[luma]\r\nenabled = true\r\n", FS_LANG_ES, "[general]\r\nlanguage = es\r\n\r\n[luma]\r\nenabled = true\r\n");
    /* LF without a final newline */
    check_browser("[luma]\nenabled = true", true, "[luma]\nenabled = true\n\n[apps]\nuniversal_db_browser = true\n");
    check_browser("[apps]", true, "[apps]\nuniversal_db_browser = true\n");
    /* "[apps]" in a comment is not a section; the same key in another section is not the one */
    check_browser("; [apps]\nuniversal_db_browser = false\n[luma]\n", true,
                  "; [apps]\nuniversal_db_browser = false\n[luma]\n\n[apps]\nuniversal_db_browser = true\n");
    check_browser("[luma]\nuniversal_db_browser = false\n[apps]\n", true, "[luma]\nuniversal_db_browser = false\n[apps]\nuniversal_db_browser = true\n");
    check_browser("[luma]\nuniversal_db_browser = false\n[apps]\nuniversal_db_browser = false\n", true,
                  "[luma]\nuniversal_db_browser = false\n[apps]\nuniversal_db_browser = true\n");
}

static void test_self_destination(void)
{
    fs_config_t *c = malloc(sizeof(*c));
    fs_config_error_t e;
    fs_config_defaults(c);
    CHECK(fs_config_check_self_destination(c, "sdmc:/3ds/FirmSync.3dsx", FS_LANG_EN, &e));
    CHECK(fs_config_check_self_destination(c, "sdmc:/3ds/Tools/FirmSync.3dsx", FS_LANG_EN, &e));
    CHECK(fs_config_check_self_destination(c, "sdmc:/3ds/firmsync.3DSX", FS_LANG_EN, &e)); /* FAT: case does not matter */
    /* the HBL layout: a .3dsx that is a direct child of FirmSync's own folder, whatever the case of the folder */
    CHECK(fs_config_check_self_destination(c, "sdmc:/3ds/FirmSync/FirmSync.3dsx", FS_LANG_EN, &e));
    CHECK(fs_config_check_self_destination(c, "sdmc:/3ds/firmsync/firmsync.3dsx", FS_LANG_EN, &e));
    CHECK(fs_config_check_self_destination(c, "sdmc:/3ds/FIRMSYNC/App.3DSX", FS_LANG_EN, &e));
    /* refused: nothing known, not the SD, not a .3dsx, not under 3ds/, FirmSync's folder, gm9/, a file Luma owns */
    static const char *const bad[] = {
        NULL, "", "sdmc:/3ds/FirmSync.cia", "sdmc:/3ds/FirmSync", "sdmc:/3ds/FirmSync.3dsx.bak", "sdmc:/boot.3dsx",
        "sdmc:/FirmSync.3dsx", "sdmc:/3ds", "sdmc:/3ds/", "sdmc:/3ds/FIRMSYNC/tmp/x.3dsx",
        "sdmc:/3ds/firmsync/tmp/FirmSync.3dsx", "sdmc:/3ds/firmsync/extras/FirmSync.3dsx", "sdmc:/3ds/firmsync/fake-self/FirmSync.3dsx",
        "sdmc:/3ds/firmsync/a/b/FirmSync.3dsx", "sdmc:/3ds/firmsync/FirmSync.cia", "sdmc:/3ds/firmsync/.3dsx/",
        "sdmc:/gm9/FirmSync.3dsx", "/boot.firm", "romfs:/FirmSync.3dsx", "sdmc:/3ds/../boot.3dsx", "sdmc:/3ds/a/../../boot.3dsx",
        "sdmc:/3ds/a\n.3dsx", "3ds/FirmSync.3dsx", "sdmc:/3ds/FirmSync.3dsx/",
    };
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
        e.message[0] = '\0';
        if (fs_config_check_self_destination(c, bad[i], FS_LANG_EN, &e)) {
            fprintf(stderr, "  accepted self path \"%s\"\n", bad[i] ? bad[i] : "(null)");
            CHECK(false);
        }
        CHECK(e.message[0] != '\0');
    }
    /* a path a user moved Luma's own files to is refused too */
    strcpy(c->luma.boot3dsx_path, "sdmc:/3ds/Launcher.3dsx");
    CHECK(!fs_config_check_self_destination(c, "sdmc:/3ds/Launcher.3dsx", FS_LANG_EN, &e));
    strcpy(c->gm9.gm9_folder_path, "sdmc:/3ds/gm9x");
    CHECK(!fs_config_check_self_destination(c, "sdmc:/3ds/gm9x/FirmSync.3dsx", FS_LANG_EN, &e));
    CHECK(!fs_config_check_self_destination(c, "", FS_LANG_ES, &e));
    CHECK(strstr(e.message, "FirmSync") != NULL);
    free(c);
}

/* keep (docs/superpowers/specs/2026-12-11-keep-settings-design.md): paths of an app's settings, checked when apps.ini loads */
static void test_keep_parsed(void)
{
    static fs_config_t cfg;
    fs_config_error_t err;
    CHECK(parse_apps("[A]\nrepo = a/b\nkeep = 3ds/Cloudpoint/user.key , red-viper/configs/\n", &cfg, &err));
    CHECK_EQ_INT((int)cfg.apps[0].nkeep, 2);
    CHECK_EQ_STR(cfg.apps[0].keep[0], "3ds/Cloudpoint/user.key");
    CHECK_EQ_STR(cfg.apps[0].keep[1], "red-viper/configs/");
    /* every format takes it */
    CHECK(parse_apps("[A]\nrepo = a/b\nformat = cia\nkeep = x/y\n[B]\nrepo = c/d\nformat = zip\nkeep = z/w\n", &cfg, &err));
    CHECK_EQ_INT((int)cfg.apps[1].nkeep, 1);
    /* eight is the limit */
    CHECK(parse_apps("[A]\nrepo = a/b\nkeep = a1,a2,a3,a4,a5,a6,a7,a8\n", &cfg, &err));
    CHECK_EQ_INT((int)cfg.apps[0].nkeep, 8);
}

static void test_keep_errors(void)
{
    expect_apps_error("[A]\nrepo = a/b\nkeep =\n", 3, "[A] keep");
    expect_apps_error("[A]\nrepo = a/b\nkeep = a,,b\n", 3, "[A] keep");
    expect_apps_error("[A]\nrepo = a/b\nkeep = a,\n", 3, "[A] keep");
    expect_apps_error("[A]\nrepo = a/b\nkeep = /3ds/a\n", 3, "[A] keep");
    expect_apps_error("[A]\nrepo = a/b\nkeep = sdmc:/3ds/a\n", 3, "[A] keep");
    expect_apps_error("[A]\nrepo = a/b\nkeep = a/../b\n", 3, "[A] keep");
    expect_apps_error("[A]\nrepo = a/b\nkeep = PROGRA~1/x\n", 3, "short name");
    expect_apps_error("[A]\nrepo = a/b\nkeep = boot.firm\n", 0, "[A] keep");
    expect_apps_error("[A]\nrepo = a/b\nkeep = 3ds/firmsync/x\n", 0, "[A] keep");
    expect_apps_error("[A]\nrepo = a/b\nkeep = luma/config.ini\n", 0, "[A] keep");
    expect_apps_error("[A]\nrepo = a/b\nkeep = luma/payloads/\n", 0, "[A] keep"); /* a folder holding only forbidden files */
    expect_apps_error("[A]\nrepo = a/b\nkeep = a, a\n", 0, "[A] keep");
    expect_apps_error("[A]\nrepo = a/b\nkeep = a, A\n", 0, "[A] keep");
    expect_apps_error("[A]\nrepo = a/b\nkeep = d/, d/x\n", 0, "[A] keep"); /* inside the same section's folder */
    expect_apps_error("[A]\nrepo = a/b\nkeep = a1,a2,a3,a4,a5,a6,a7,a8,a9\n", 3, "[A] keep");
    expect_apps_error("[A]\nrepo = a/b\nkeep = 3ds/A/x\n[B]\nrepo = c/d\nkeep = 3DS/a/X\n", 0, "[B] keep");
    expect_apps_error("[A]\nrepo = a/b\nkeep = red-viper/configs/\n[B]\nrepo = c/d\nkeep = red-viper/configs/g.ini\n", 0, "[B] keep");
    expect_apps_error("[A]\nrepo = a/b\nkeep = red-viper/configs/g.ini\n[B]\nrepo = c/d\nkeep = red-viper/configs/\n", 0, "[A] keep");
    expect_apps_error("[A]\nrepo = a/b\npath = sdmc:/3ds/x.3dsx\nkeep = 3ds/x.3dsx\n", 0, "[A] keep");
    /* another section's install path, and an app path inside a kept folder */
    expect_apps_error("[A]\nrepo = a/b\npath = sdmc:/3ds/x.3dsx\n[B]\nrepo = c/d\nkeep = 3ds/x.3dsx\n", 0, "[B] keep");
    expect_apps_error("[A]\nrepo = a/b\npath = sdmc:/3ds/x/x.3dsx\n[B]\nrepo = c/d\nkeep = 3ds/x/\n", 0, "[B] keep");
}

static void test_keep_absent(void)
{
    static fs_config_t cfg;
    fs_config_error_t err;
    CHECK(parse_apps("[A]\nrepo = a/b\n", &cfg, &err));
    CHECK_EQ_INT((int)cfg.apps[0].nkeep, 0);
    /* two sections, different folders */
    CHECK(parse_apps("[A]\nrepo = a/b\nkeep = a/\n[B]\nrepo = c/d\nkeep = b/\n", &cfg, &err));
}

int main(void)
{
    test_defaults();
    test_default_text_round_trip();
    test_spec_example_and_line_endings();
    test_values();
    test_syntax_errors();
    test_path_errors();
    test_destination_conflicts();
    test_language();
    test_messages_follow_language();
    test_peek_language();
    test_set_language();
    test_browser_switch();
    test_sound_switch();
    test_failure_leaves_nothing_enabled();
    test_apps();
    test_app_sources();
    test_app_destination_recheck();
    test_app_formats();
    test_zip_format();
    test_same_repo_pinned_files();
    test_app_errors();
    test_app_destination_conflicts();
    test_app_messages();
    test_apps_example();
    test_rewriter_bom_eol_sections();
    test_self_destination();
    test_keep_parsed();
    test_keep_errors();
    test_keep_absent();
    return CHECK_DONE();
}
