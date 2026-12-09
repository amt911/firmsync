#include <stdio.h>
#include <string.h>

#include "check.h"
#include "core/ui_text.h"

static void test_table_complete(void)
{
    for (int id = 0; id < FS_STR_COUNT; id++) {
        const char *en = fs_ui_text(0, (fs_ui_str)id), *es = fs_ui_text(1, (fs_ui_str)id);
        CHECK(en != NULL && en[0] != '\0');
        CHECK(es != NULL && es[0] != '\0');
        CHECK(strlen(en) < 64 && strlen(es) < 64);
    }
}

static void test_known_values(void)
{
    CHECK_EQ_STR(fs_ui_text(0, FS_STR_ACTIONS_TITLE), "Actions");
    CHECK_EQ_STR(fs_ui_text(1, FS_STR_ACTIONS_TITLE), "Acciones");
    CHECK_EQ_STR(fs_ui_text(0, FS_STR_YES), "Yes (A)");
    CHECK_EQ_STR(fs_ui_text(1, FS_STR_YES), "Sí (A)");
    CHECK_EQ_STR(fs_ui_text(0, FS_STR_BAR_EXIT), "START  Exit");
    CHECK_EQ_STR(fs_ui_text(1, FS_STR_BAR_EXIT), "START  Salir");
    CHECK_EQ_STR(fs_ui_text(0, FS_STR_NO), "No (B)");
}

static void test_lang_selection(void)
{
    CHECK_EQ_STR(fs_ui_text(-1, FS_STR_BAR_LOG), fs_ui_text(0, FS_STR_BAR_LOG));
    CHECK_EQ_STR(fs_ui_text(2, FS_STR_BAR_LOG), fs_ui_text(0, FS_STR_BAR_LOG));
    CHECK_EQ_STR(fs_ui_text(0, (fs_ui_str)-1), "");
    CHECK_EQ_STR(fs_ui_text(1, FS_STR_COUNT), "");
    /* the two languages really differ where the words differ */
    CHECK(strcmp(fs_ui_text(0, FS_STR_BAR_LOG), fs_ui_text(1, FS_STR_BAR_LOG)) != 0);
    CHECK(strcmp(fs_ui_text(0, FS_STR_BTN_CHECK_1), fs_ui_text(1, FS_STR_BTN_CHECK_1)) != 0);
}

static void test_format_strings(void)
{
    char buf[64];
    for (int lang = 0; lang < 2; lang++) {
        snprintf(buf, sizeof(buf), fs_ui_text(lang, FS_STR_LOG_RANGE), 1, 14, 30);
        CHECK(strstr(buf, "14") != NULL && strstr(buf, "30") != NULL);
        snprintf(buf, sizeof(buf), fs_ui_text(lang, FS_STR_CHARGING), 82);
        CHECK(strstr(buf, "82") != NULL);
    }
}

static void test_sanitize(void)
{
    char out[16];
    CHECK_EQ_INT(fs_ui_sanitize("abc\n", out, sizeof(out)), 4);
    CHECK_EQ_STR(out, "abc ");
    fs_ui_sanitize("a\tb\rc\x1b[2Jd\x7f", out, sizeof(out));
    CHECK_EQ_STR(out, "a b c [2Jd ");
    fs_ui_sanitize("Configuración", out, sizeof(out));
    CHECK_EQ_STR(out, "Configuración");
    fs_ui_sanitize(NULL, out, sizeof(out));
    CHECK_EQ_STR(out, "");
    out[0] = 'X';
    CHECK_EQ_INT(fs_ui_sanitize("abc", out, 0), 0);
    CHECK_EQ_INT(out[0], 'X'); /* cap 0: untouched */
}

static void test_sanitize_cuts_on_boundary(void)
{
    char out[6];
    /* "aáé": 1 + 2 + 2 bytes; cap 6 holds 5 bytes + NUL; "z" does not fit */
    CHECK_EQ_INT(fs_ui_sanitize("aáéz", out, sizeof(out)), 5);
    CHECK_EQ_STR(out, "aáé");
    char out5[5];
    CHECK_EQ_INT(fs_ui_sanitize("aáéz", out5, sizeof(out5)), 3); /* "é" would be cut in half */
    CHECK_EQ_STR(out5, "aá");
    char out3[4];
    CHECK_EQ_INT(fs_ui_sanitize("aáé", out3, sizeof(out3)), 3);
    CHECK_EQ_STR(out3, "aá");
    char out2[3];
    CHECK_EQ_INT(fs_ui_sanitize("\xE2\x82\xAC", out2, sizeof(out2)), 0); /* 3-byte char, 2 free */
    CHECK_EQ_STR(out2, "");
}

static void test_pop(void)
{
    char s[16] = "aé€";
    CHECK(fs_ui_utf8_pop(s));
    CHECK_EQ_STR(s, "aé");
    CHECK(fs_ui_utf8_pop(s));
    CHECK_EQ_STR(s, "a");
    CHECK(fs_ui_utf8_pop(s));
    CHECK_EQ_STR(s, "");
    CHECK(!fs_ui_utf8_pop(s));
}

int main(void)
{
    test_table_complete();
    test_known_values();
    test_lang_selection();
    test_format_strings();
    test_sanitize();
    test_sanitize_cuts_on_boundary();
    test_pop();
    return CHECK_DONE();
}
