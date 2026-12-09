#include <stdlib.h>
#include <string.h>

#include "check.h"
#include "core/config.h"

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
    test_failure_leaves_nothing_enabled();
    return CHECK_DONE();
}
