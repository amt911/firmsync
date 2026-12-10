#include <string.h>

#include "check.h"
#include "core/ctrnand_text.h"

static fs_cn_confirm_in conf(void)
{
    fs_cn_confirm_in c;
    memset(&c, 0, sizeof(c));
    c.comp = FS_CN_LUMA;
    c.src = "sdmc:/boot.firm";
    c.dest = "/boot.firm";
    for (int i = 0; i < 32; i++) {
        c.sd_hash[i] = (uint8_t)(0xA0 + i);
        c.ctr_hash[i] = (uint8_t)(0x10 + i);
    }
    c.sd_size = 307712;
    c.ctr_present = true;
    c.battery_percent = 80;
    return c;
}

static bool any_line_has(char lines[FS_UI_CONFIRM_MAX_LINES][FS_UI_CONFIRM_LINE_MAX], int n, const char *needle)
{
    for (int i = 0; i < n; i++) {
        if (strstr(lines[i], needle) != NULL) {
            return true;
        }
    }
    return false;
}

static void test_confirm(void)
{
    char title[64], lines[FS_UI_CONFIRM_MAX_LINES][FS_UI_CONFIRM_LINE_MAX];
    fs_cn_confirm_in c = conf();
    int n = fs_cn_build_confirm(FS_LANG_EN, &c, title, sizeof(title), lines);
    CHECK_EQ_INT(n, FS_UI_CONFIRM_MAX_LINES);
    CHECK(strstr(title, "Luma3DS") != NULL);
    CHECK(any_line_has(lines, n, "sdmc:/boot.firm"));
    CHECK(any_line_has(lines, n, "nand:/boot.firm"));
    CHECK(any_line_has(lines, n, "a0a1a2a3a4a5a6a7")); /* SD hash, first 16 digits */
    CHECK(!any_line_has(lines, n, "a0a1a2a3a4a5a6a7a8"));
    CHECK(any_line_has(lines, n, "10111213141516"));  /* the CTRNAND hash being replaced */
    CHECK(any_line_has(lines, n, "301 KiB"));
    CHECK(any_line_has(lines, n, "80 %"));
    CHECK(any_line_has(lines, n, "NAND backup"));
    CHECK(any_line_has(lines, n, ".bak"));
    CHECK(!any_line_has(lines, n, "Dry run"));
    for (int i = 0; i < n; i++) {
        CHECK(strlen(lines[i]) > 0 && strlen(lines[i]) < FS_UI_CONFIRM_LINE_MAX - 1);
    }

    /* dry run: says it still writes and deletes a temporary file on CTRNAND */
    c.dry_run = true;
    n = fs_cn_build_confirm(FS_LANG_EN, &c, title, sizeof(title), lines);
    CHECK(any_line_has(lines, n, "Dry run"));
    CHECK(any_line_has(lines, n, "temporary file"));
    CHECK(any_line_has(lines, n, "CTRNAND"));
    n = fs_cn_build_confirm(FS_LANG_ES, &c, title, sizeof(title), lines);
    CHECK(any_line_has(lines, n, "Simulacro"));
    CHECK(any_line_has(lines, n, "temporal"));

    /* missing CTRNAND file, unknown battery, charger */
    c = conf();
    c.ctr_present = false;
    c.battery_percent = -1;
    n = fs_cn_build_confirm(FS_LANG_EN, &c, title, sizeof(title), lines);
    CHECK(any_line_has(lines, n, "missing"));
    CHECK(any_line_has(lines, n, "unknown"));
    CHECK(!any_line_has(lines, n, "10111213"));
    c.battery_percent = 15;
    c.charger = true;
    n = fs_cn_build_confirm(FS_LANG_ES, &c, title, sizeof(title), lines);
    CHECK(any_line_has(lines, n, "15 %"));
    CHECK(any_line_has(lines, n, "cargador"));
    CHECK(any_line_has(lines, n, "copia de seguridad de la NAND"));
    CHECK(any_line_has(lines, n, "no existe"));

    /* GodMode9 */
    c = conf();
    c.comp = FS_CN_GM9;
    c.src = "sdmc:/luma/payloads/GodMode9.firm";
    c.dest = "/rw/luma/payloads/GodMode9.firm";
    n = fs_cn_build_confirm(FS_LANG_EN, &c, title, sizeof(title), lines);
    CHECK(strstr(title, "GodMode9") != NULL);
    CHECK(any_line_has(lines, n, "nand:/rw/luma/payloads/GodMode9.firm"));
    /* the EN and ES texts differ line by line */
    char t2[64], l2[FS_UI_CONFIRM_MAX_LINES][FS_UI_CONFIRM_LINE_MAX];
    fs_cn_build_confirm(FS_LANG_ES, &c, t2, sizeof(t2), l2);
    CHECK(strcmp(title, t2) != 0);
    CHECK(strcmp(lines[6], l2[6]) != 0);
}

static void test_result(void)
{
    char out[300];
    fs_cn_file_result r[2] = {
        {FS_CN_LUMA, "/boot.firm", FS_CN_O_WRITTEN, NULL},
        {FS_CN_GM9, "/rw/luma/payloads/GodMode9.firm", FS_CN_O_WRITTEN, NULL},
    };
    fs_cn_build_result(FS_LANG_EN, r, 2, false, out, sizeof(out));
    CHECK(strstr(out, "2 of 2 written") != NULL);
    CHECK(strstr(out, "Failed") == NULL);

    /* the second fails: 1 of 2, its name and reason */
    r[1].outcome = FS_CN_O_FAILED;
    r[1].detail = "Could not put x in place.";
    fs_cn_build_result(FS_LANG_EN, r, 2, false, out, sizeof(out));
    CHECK(strstr(out, "1 of 2 written") != NULL);
    CHECK(strstr(out, "nand:/rw/luma/payloads/GodMode9.firm") != NULL);
    CHECK(strstr(out, "Could not put x in place.") != NULL);
    fs_cn_build_result(FS_LANG_ES, r, 2, false, out, sizeof(out));
    CHECK(strstr(out, "1 de 2 escritos") != NULL);
    CHECK(strstr(out, "Falló") != NULL);

    /* the first fails: nothing written, the second was not attempted and is named */
    r[0].outcome = FS_CN_O_FAILED;
    r[0].detail = "boom";
    r[1].outcome = FS_CN_O_NOT_RUN;
    r[1].detail = NULL;
    fs_cn_build_result(FS_LANG_EN, r, 2, false, out, sizeof(out));
    CHECK(strstr(out, "0 of 2 written") != NULL);
    CHECK(strstr(out, "nand:/boot.firm") != NULL);
    CHECK(strstr(out, "Not attempted: nand:/rw/luma/payloads/GodMode9.firm") != NULL);
    fs_cn_build_result(FS_LANG_ES, r, 2, false, out, sizeof(out));
    CHECK(strstr(out, "No se intentó: nand:/rw/luma/payloads/GodMode9.firm") != NULL);

    /* a failure without a detail still says it failed */
    r[0].detail = NULL;
    fs_cn_build_result(FS_LANG_EN, r, 1, false, out, sizeof(out));
    CHECK(strstr(out, "0 of 1 written") != NULL);
    CHECK(strstr(out, "Failed: nand:/boot.firm") != NULL);

    /* dry run */
    r[0].outcome = r[1].outcome = FS_CN_O_DRY_OK;
    fs_cn_build_result(FS_LANG_EN, r, 2, true, out, sizeof(out));
    CHECK(strstr(out, "Dry run") != NULL);
    CHECK(strstr(out, "2 of 2 checked") != NULL);
    CHECK(strstr(out, "nothing was replaced") != NULL);
    fs_cn_build_result(FS_LANG_ES, r, 2, true, out, sizeof(out));
    CHECK(strstr(out, "Simulacro") != NULL);
    CHECK(strstr(out, "2 de 2 comprobados") != NULL);

    /* a tiny buffer is cut, never overrun, always terminated */
    char tiny[12];
    fs_cn_build_result(FS_LANG_EN, r, 2, true, tiny, sizeof(tiny));
    CHECK(strlen(tiny) < sizeof(tiny));
}

static void test_log_line(void)
{
    char out[300];
    fs_cn_file_result r = {FS_CN_LUMA, "/boot.firm", FS_CN_O_WRITTEN, NULL};
    fs_cn_build_log_line(FS_LANG_EN, &r, out, sizeof(out));
    CHECK(strstr(out, "nand:/boot.firm") != NULL && strstr(out, "written") != NULL);
    r.outcome = FS_CN_O_FAILED;
    r.detail = "why";
    fs_cn_build_log_line(FS_LANG_EN, &r, out, sizeof(out));
    CHECK(strstr(out, "FAILED") != NULL && strstr(out, "why") != NULL);
    r.outcome = FS_CN_O_NOT_RUN;
    fs_cn_build_log_line(FS_LANG_ES, &r, out, sizeof(out));
    CHECK(strstr(out, "no se intentó") != NULL);
    r.outcome = FS_CN_O_DRY_OK;
    fs_cn_build_log_line(FS_LANG_ES, &r, out, sizeof(out));
    CHECK(strstr(out, "simulacro") != NULL);
}

int main(void)
{
    test_confirm();
    test_result();
    test_log_line();
    return CHECK_DONE();
}
