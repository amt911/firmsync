#include <string.h>

#include "check.h"
#include "core/check_progress.h"

static void test_total(void)
{
    CHECK_EQ_INT(fs_check_total(2, 12, true), 15);
    CHECK_EQ_INT(fs_check_total(0, 0, false), 0);
    CHECK_EQ_INT(fs_check_total(1, 0, true), 2);
}

static void test_label(void)
{
    char b[128];
    fs_check_step_label(FS_LANG_EN, "Luma3DS", 1, 14, b, sizeof b);
    CHECK_EQ_STR(b, "Checking Luma3DS (1/14)\xE2\x80\xA6");
    fs_check_step_label(FS_LANG_ES, "Luma3DS", 1, 14, b, sizeof b);
    CHECK_EQ_STR(b, "Comprobando Luma3DS (1/14)\xE2\x80\xA6");
}

static void test_label_null_name(void)
{
    char b[128];
    fs_check_step_label(FS_LANG_EN, NULL, 2, 5, b, sizeof b);
    CHECK_EQ_STR(b, "Checking  (2/5)\xE2\x80\xA6");
}

static void test_label_cut(void)
{
    char b[128];
    /* full text is 23 bytes + 3 for the ellipsis */
    fs_check_step_label(FS_LANG_EN, "Luma3DS", 1, 14, b, 27);
    CHECK_EQ_STR(b, "Checking Luma3DS (1/14)\xE2\x80\xA6");
    fs_check_step_label(FS_LANG_EN, "Luma3DS", 1, 14, b, 26); /* 2 of 3 ellipsis bytes: dropped */
    CHECK_EQ_STR(b, "Checking Luma3DS (1/14)");
    fs_check_step_label(FS_LANG_EN, "Luma3DS", 1, 14, b, 25); /* 1 of 3 */
    CHECK_EQ_STR(b, "Checking Luma3DS (1/14)");
    fs_check_step_label(FS_LANG_EN, "Luma3DS", 1, 14, b, 24); /* clean boundary: nothing more dropped */
    CHECK_EQ_STR(b, "Checking Luma3DS (1/14)");
    fs_check_step_label(FS_LANG_EN, "Luma3DS", 1, 14, b, 13);
    CHECK_EQ_STR(b, "Checking Lum");
    fs_check_step_label(FS_LANG_EN, "Luma3DS", 1, 14, b, 1);
    CHECK_EQ_STR(b, "");
    b[0] = 'x';
    fs_check_step_label(FS_LANG_EN, "Luma3DS", 1, 14, b, 0); /* n == 0 writes nothing */
    CHECK_EQ_INT(b[0], 'x');
    /* a multibyte name cut inside its character */
    fs_check_step_label(FS_LANG_EN, "\xC3\xA1\xC3\xA1", 1, 2, b, 12); /* "Checking " = 9, then 2 of 4 name bytes + NUL */
    CHECK_EQ_STR(b, "Checking \xC3\xA1");
    fs_check_step_label(FS_LANG_EN, "\xC3\xA1\xC3\xA1", 1, 2, b, 11); /* 1 byte of the 1st char: dropped */
    CHECK_EQ_STR(b, "Checking ");
}

static void test_summary(void)
{
    char b[128];
    fs_check_cancel_summary(FS_LANG_EN, 5, 14, b, sizeof b);
    CHECK_EQ_STR(b, "Check cancelled: 5 of 14 checked.");
    fs_check_cancel_summary(FS_LANG_ES, 5, 14, b, sizeof b);
    CHECK_EQ_STR(b, "Comprobaci\xC3\xB3n cancelada: 5 de 14 comprobados.");
    fs_check_cancel_summary(FS_LANG_ES, 5, 14, b, 14); /* "Comprobaci" + ó + "n" fits exactly */
    CHECK_EQ_STR(b, "Comprobaci\xC3\xB3n");
    fs_check_cancel_summary(FS_LANG_ES, 5, 14, b, 12); /* ó cut after its lead byte: dropped */
    CHECK_EQ_STR(b, "Comprobaci");
}

static void test_permille(void)
{
    CHECK_EQ_INT(fs_check_permille(0, 0), 0);
    CHECK_EQ_INT(fs_check_permille(7, 14), 500);
    CHECK_EQ_INT(fs_check_permille(14, 14), 1000);
    CHECK_EQ_INT(fs_check_permille(20, 14), 1000);
    CHECK_EQ_INT(fs_check_permille(3, -1), 0);
    CHECK_EQ_INT(fs_check_permille(5, 0), 0);
    CHECK_EQ_INT(fs_check_permille(-2, 14), 0);
}

static void test_spinner(void)
{
    CHECK_EQ_INT(fs_check_spinner_phase(0, 8), 0);
    CHECK_EQ_INT(fs_check_spinner_phase(150, 8), 1);
    CHECK_EQ_INT(fs_check_spinner_phase(800, 8), 0);
    CHECK_EQ_INT(fs_check_spinner_phase(5, 0), 0);
    CHECK_EQ_INT(fs_check_spinner_phase(5, -3), 0);
}

int main(void)
{
    test_total();
    test_label();
    test_label_null_name();
    test_label_cut();
    test_summary();
    test_permille();
    test_spinner();
    return CHECK_DONE();
}
