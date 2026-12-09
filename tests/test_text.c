#include <string.h>

#include "check.h"
#include "core/text.h"

static void conv(const char *in, const char *expected)
{
    char out[128];
    size_t n = fs_utf8_to_cp437(in, out, sizeof(out));
    CHECK_EQ_STR(out, expected);
    CHECK_EQ_INT(n, strlen(expected));
}

static void test_spanish(void)
{
    conv("Configuración", "Configuraci\xA2n");
    conv("¿Sincronizar?", "\xA8Sincronizar?");
    conv("¡Hecho!", "\xADHecho!");
    conv("áéíóú ñÑ üÜ", "\xA0\x82\xA1\xA2\xA3 \xA4\xA5 \x81\x9A");
    conv("ÁÉÍÓÚ", "A\x90IOU");
    conv("çÇ ªº «»", "\x87\x80 \xA6\xA7 \xAE\xAF");
    conv("plain ASCII 123 ~", "plain ASCII 123 ~");
    conv("", "");
}

static void test_unmapped_and_invalid(void)
{
    conv("€", "?");                    /* U+20AC, not in the font */
    conv("\xF0\x9F\x98\x80", "?");     /* emoji, 4 bytes */
    conv("a\xC3", "a?");               /* truncated at the end */
    conv("\xC3(", "?(");               /* lead byte without continuation */
    conv("\xC0\xAF", "?");             /* overlong '/' */
    conv("\xE0\x80\x80", "?");         /* overlong 3-byte NUL */
    conv("\xED\xA0\x80", "?");         /* UTF-16 surrogate */
    conv("\xF4\x90\x80\x80", "?");     /* above U+10FFFF */
    conv("a\x80" "b", "a?b");          /* stray continuation byte */
    conv("\xFF", "?");
}

/* Control characters could move the console cursor and hide or overwrite text (a release name
 * with ESC[2J would clear a confirmation screen). Only '\n' passes. */
static void test_control_characters(void)
{
    conv("a\x1b[2Jb", "a?[2Jb");
    conv("over\rwrite", "over?write");
    conv("tab\there", "tab?here");
    conv("bell\a", "bell?");
    conv("del\x7f", "del?");
    conv("line1\nline2", "line1\nline2");
}

static void test_truncation(void)
{
    char out[8];
    memset(out, 'X', sizeof(out));
    CHECK_EQ_INT(fs_utf8_to_cp437("abc", out, 1), 0);
    CHECK_EQ_STR(out, "");
    CHECK_EQ_INT(fs_utf8_to_cp437("aáb", out, 4), 3);
    CHECK_EQ_STR(out, "a\xA0" "b");
    CHECK_EQ_INT(fs_utf8_to_cp437("aáb", out, 3), 2);
    CHECK_EQ_STR(out, "a\xA0");
    memset(out, 'X', sizeof(out));
    CHECK_EQ_INT(fs_utf8_to_cp437("abc", out, 0), 0);
    CHECK_EQ_INT(out[0], 'X'); /* outlen 0: nothing written */
    CHECK_EQ_INT(fs_utf8_to_cp437(NULL, out, sizeof(out)), 0);
    CHECK_EQ_STR(out, "");
}

int main(void)
{
    test_spanish();
    test_unmapped_and_invalid();
    test_control_characters();
    test_truncation();
    return CHECK_DONE();
}
