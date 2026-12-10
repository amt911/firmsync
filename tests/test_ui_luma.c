#include <stdio.h>
#include <string.h>

#include "check.h"
#include "core/ui_view.h"

static fs_luma_plan plan3(bool skip3dsx, bool sd_exists, bool forced)
{
    fs_luma_plan p;
    memset(&p, 0, sizeof(p));
    p.verdict = FS_LUMA_OK;
    p.n = 3;
    const char *d[3] = {"sdmc:/boot.3dsx", "sdmc:/config/ssl/cacert.pem", "sdmc:/boot.firm"};
    for (int i = 0; i < 3; i++) {
        snprintf(p.steps[i].dest, sizeof(p.steps[i].dest), "%s", d[i]);
        p.steps[i].write = true;
        p.steps[i].old_exists = sd_exists;
        memset(p.steps[i].new_sha256, 0xB0 + i, 32);
        memset(p.steps[i].old_sha256, 0xA0 + i, 32);
    }
    p.steps[0].write = !skip3dsx;
    p.sd_firm_missing = !sd_exists;
    p.not_luma_forced = forced;
    p.have_new = true;
    p.new_version = (fs_version_t){13, 5, 0, 2};
    return p;
}

static void test_confirm(void)
{
    char title[64], lines[FS_UI_CONFIRM_MAX_LINES][FS_UI_CONFIRM_LINE_MAX];
    fs_luma_plan p = plan3(false, true, false);
    fs_ui_luma_confirm c = {&p, true, {13, 4, 0, 2}, true, {13, 4, 0, 2}, false};
    int n = fs_ui_build_luma_confirm(FS_LANG_EN, &c, title, sizeof(title), lines);
    CHECK_EQ_STR(title, "Install Luma3DS v13.5?");
    CHECK_EQ_INT(n, 5);
    CHECK_EQ_STR(lines[0], "On the SD: v13.4. Running: v13.4. New: v13.5.");
    CHECK_EQ_STR(lines[1], "a0a0a0a0 -> b0b0b0b0  sdmc:/boot.3dsx");
    CHECK_EQ_STR(lines[2], "a1a1a1a1 -> b1b1b1b1  sdmc:/config/ssl/cacert.pem");
    CHECK_EQ_STR(lines[3], "a2a2a2a2 -> b2b2b2b2  sdmc:/boot.firm");
    CHECK(strstr(lines[4], "boot.firm is written last") != NULL);
    /* skipped file, dry run, ES */
    p = plan3(true, true, false);
    c.dry_run = true;
    n = fs_ui_build_luma_confirm(FS_LANG_EN, &c, title, sizeof(title), lines);
    CHECK_EQ_INT(n, 6);
    CHECK_EQ_STR(lines[1], "same b0b0b0b0 (skipped)  sdmc:/boot.3dsx");
    CHECK_EQ_STR(lines[5], "Dry run: checked, nothing is written");
    n = fs_ui_build_luma_confirm(FS_LANG_ES, &c, title, sizeof(title), lines);
    CHECK_EQ_STR(title, "¿Instalar Luma3DS v13.5?");
    CHECK(strstr(lines[0], "En la SD: v13.4") != NULL);
    CHECK(strstr(lines[5], "Simulacro") != NULL);
    /* fresh: no SD file, nothing running */
    p = plan3(false, false, false);
    fs_ui_luma_confirm f = {&p, false, {0, 0, 0, 0}, false, {0, 0, 0, 0}, false};
    n = fs_ui_build_luma_confirm(FS_LANG_EN, &f, title, sizeof(title), lines);
    CHECK_EQ_STR(lines[0], "On the SD: none. Running: none. New: v13.5.");
    CHECK_EQ_STR(lines[1], "none -> b0b0b0b0  sdmc:/boot.3dsx");
    CHECK(strstr(lines[4], "No boot.firm on the SD yet") != NULL);
    CHECK_EQ_INT(n, 5);
    /* forced over a non-Luma boot.firm */
    p = plan3(false, true, true);
    c.have_sd = false; /* the SD file exists (old hashes) but is not Luma */
    n = fs_ui_build_luma_confirm(FS_LANG_EN, &c, title, sizeof(title), lines);
    CHECK_EQ_STR(title, "Replace boot.firm with v13.5?");
    CHECK(strstr(lines[4], "NOT Luma3DS") != NULL);
    CHECK_EQ_STR(lines[0], "On the SD: not Luma. Running: v13.4. New: v13.5.");
    n = fs_ui_build_luma_confirm(FS_LANG_ES, &c, title, sizeof(title), lines);
    CHECK(strstr(lines[4], "NO es Luma3DS") != NULL);
    /* a long destination: the hashes stay first, the destination goes on its own line while the lines fit */
    p = plan3(false, true, false);
    snprintf(p.steps[2].dest, sizeof(p.steps[2].dest), "sdmc:/%0100d", 0);
    c.have_sd = true;
    c.dry_run = false;
    n = fs_ui_build_luma_confirm(FS_LANG_EN, &c, title, sizeof(title), lines);
    CHECK_EQ_INT(n, 6);
    CHECK_EQ_STR(lines[3], "a2a2a2a2 -> b2b2b2b2");
    CHECK(strncmp(lines[4], "  sdmc:/000", 11) == 0);
    /* three long destinations and a dry run do not fit when folded: the hashes are still first, nothing is dropped but folding */
    for (int i = 0; i < 3; i++) {
        snprintf(p.steps[i].dest, sizeof(p.steps[i].dest), "sdmc:/%0100d", i);
    }
    c.dry_run = true;
    n = fs_ui_build_luma_confirm(FS_LANG_EN, &c, title, sizeof(title), lines);
    CHECK(n <= FS_UI_CONFIRM_MAX_LINES);
    CHECK(strncmp(lines[1], "a0a0a0a0 -> b0b0b0b0  sdmc:/", 28) == 0);
    CHECK_EQ_STR(lines[n - 1], "Dry run: checked, nothing is written");
    for (int i = 0; i < n; i++) {
        CHECK(strlen(lines[i]) < FS_UI_CONFIRM_LINE_MAX);
    }
}

static void test_notluma(void)
{
    char title[64], lines[FS_UI_CONFIRM_MAX_LINES][FS_UI_CONFIRM_LINE_MAX];
    fs_luma_plan p = plan3(false, true, false);
    p.verdict = FS_LUMA_NOT_LUMA;
    int n = fs_ui_build_notluma_confirm(FS_LANG_EN, &p, title, sizeof(title), lines);
    CHECK_EQ_STR(title, "boot.firm is not Luma3DS");
    CHECK(n >= 4 && n <= FS_UI_CONFIRM_MAX_LINES);
    CHECK_EQ_STR(lines[n - 3], "File: sdmc:/boot.firm");
    CHECK_EQ_STR(lines[n - 2], "Now a2a2a2a2 -> new b2b2b2b2");
    CHECK(strstr(lines[n - 1], "no Luma3DS version text") != NULL && strstr(lines[n - 1], "v13.5") != NULL);
    n = fs_ui_build_notluma_confirm(FS_LANG_ES, &p, title, sizeof(title), lines);
    CHECK_EQ_STR(lines[n - 3], "Archivo: sdmc:/boot.firm");
    CHECK(strstr(lines[n - 2], "Ahora a2a2a2a2") != NULL);
}

static void test_sentence(void)
{
    char title[64], lines[FS_UI_CONFIRM_MAX_LINES][FS_UI_CONFIRM_LINE_MAX];
    int n = fs_ui_build_sentence_confirm("Sure?", "Same version as the one on the SD, but the file is different. Replace it anyway?", title,
                                         sizeof(title), lines);
    CHECK_EQ_STR(title, "Sure?");
    CHECK_EQ_INT(n, 2);
    CHECK_EQ_STR(lines[0], "Same version as the one on the SD, but the");
    CHECK_EQ_STR(lines[1], "file is different. Replace it anyway?");
    n = fs_ui_build_sentence_confirm("T", "", title, sizeof(title), lines);
    CHECK_EQ_INT(n, 0);
    n = fs_ui_build_sentence_confirm("T", NULL, title, sizeof(title), lines);
    CHECK_EQ_INT(n, 0);
    char longword[300];
    memset(longword, 'x', sizeof(longword) - 1);
    longword[sizeof(longword) - 1] = '\0';
    n = fs_ui_build_sentence_confirm("T", longword, title, sizeof(title), lines);
    CHECK(n >= 1 && n <= FS_UI_CONFIRM_MAX_LINES);
    for (int i = 0; i < n; i++) {
        CHECK(strlen(lines[i]) <= 46);
    }
}

int main(void)
{
    test_confirm();
    test_sentence();
    test_notluma();
    return CHECK_DONE();
}
