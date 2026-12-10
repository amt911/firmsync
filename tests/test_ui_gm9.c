#include <stdio.h>
#include <string.h>

#include "check.h"
#include "core/ui_view_gm9.h"

static fs_gm9_plan plan;

/* A plan with `nfolder` gm9/ files (the first `copy` copied, the next `over` overwritten, `conf` conflicts, `skip` skipped)
 * and the payload last. Hashes are made of one repeated byte so that the short hashes can be written by hand. */
static void mk(unsigned copy, unsigned over, unsigned conf, unsigned skip, bool payload_write, bool payload_old, bool forced)
{
    memset(&plan, 0, sizeof(plan));
    plan.verdict = FS_GM9_V_OK;
    unsigned counts[4] = {copy, over, conf, skip};
    fs_gm9_action acts[4] = {FS_GM9_COPY, FS_GM9_OVERWRITE, FS_GM9_WRITE_NEW, FS_GM9_SKIP};
    for (int a = 0; a < 4; a++) {
        for (unsigned k = 0; k < counts[a]; k++) {
            fs_gm9_step *s = &plan.steps[plan.n++];
            char rel[64], dest[96];
            snprintf(rel, sizeof(rel), "scripts/f%d%u.gm9", a, k);
            snprintf(dest, sizeof(dest), "sdmc:/gm9/%s", rel);
            strcpy(s->rel, rel);
            strcpy(s->dest, dest);
            s->action = acts[a];
            s->write = a != 3;
        }
    }
    plan.n_copy = copy;
    plan.n_overwrite = over;
    plan.n_conflict = conf;
    plan.n_skip = skip;
    fs_gm9_step *p = &plan.steps[plan.n++];
    p->is_payload = true;
    snprintf(p->dest, sizeof(p->dest), "sdmc:/luma/payloads/GodMode9.firm");
    p->write = payload_write;
    p->old_exists = payload_old;
    memset(p->new_sha256, 0xB0, 32);
    memset(p->old_sha256, 0xA0, 32);
    plan.payload_sd_missing = !payload_old;
    plan.not_gm9_forced = forced;
    plan.have_new = true;
    plan.new_version = (fs_version_t){2, 2, 3, 3};
}

static void test_confirm(void)
{
    char title[64], lines[FS_UI_CONFIRM_MAX_LINES][FS_UI_CONFIRM_LINE_MAX];
    mk(3, 1, 2, 4, true, true, false);
    fs_ui_gm9_confirm c = {&plan, true, {2, 2, 2, 3}, false};
    int n = fs_ui_build_gm9_confirm(FS_LANG_EN, &c, title, sizeof(title), lines);
    CHECK_EQ_STR(title, "Install GodMode9 v2.2.3?");
    CHECK_EQ_INT(n, 6);
    CHECK_EQ_STR(lines[0], "On the SD: v2.2.2. New: v2.2.3.");
    CHECK_EQ_STR(lines[1], "a0a0a0a0 -> b0b0b0b0"); /* 55 characters with the path: the path goes on its own line */
    CHECK_EQ_STR(lines[2], "  sdmc:/luma/payloads/GodMode9.firm");
    CHECK_EQ_STR(lines[3], "gm9/: copied 3, overwritten 1.");
    CHECK_EQ_STR(lines[4], "Conflicts (kept as .new): 2. Identical: 4.");
    CHECK_EQ_STR(lines[5], "Old files kept as .bak; payload written last");
    /* dry run and Spanish */
    c.dry_run = true;
    n = fs_ui_build_gm9_confirm(FS_LANG_EN, &c, title, sizeof(title), lines);
    CHECK_EQ_INT(n, 7);
    CHECK_EQ_STR(lines[6], "Dry run: checked, nothing is written");
    n = fs_ui_build_gm9_confirm(FS_LANG_ES, &c, title, sizeof(title), lines);
    CHECK_EQ_STR(title, "¿Instalar GodMode9 v2.2.3?");
    CHECK_EQ_STR(lines[0], "En la SD: v2.2.2. Nueva: v2.2.3.");
    CHECK_EQ_STR(lines[3], "gm9/: copiados 3, sobrescritos 1.");
    CHECK_EQ_STR(lines[4], "Conflictos (quedan como .new): 2. Iguales: 4.");
    CHECK_EQ_STR(lines[5], "Los viejos quedan como .bak; el payload va el último");
    CHECK_EQ_STR(lines[6], "Simulacro: se comprueba, no se escribe nada");
    /* payload only (folder off): no gm9/ lines; fresh SD: no payload yet */
    mk(0, 0, 0, 0, true, false, false);
    fs_ui_gm9_confirm f = {&plan, false, {0, 0, 0, 0}, false};
    n = fs_ui_build_gm9_confirm(FS_LANG_EN, &f, title, sizeof(title), lines);
    CHECK_EQ_INT(n, 4);
    CHECK_EQ_STR(lines[0], "On the SD: none. New: v2.2.3.");
    CHECK_EQ_STR(lines[1], "none -> b0b0b0b0");
    CHECK_EQ_STR(lines[2], "  sdmc:/luma/payloads/GodMode9.firm");
    CHECK_EQ_STR(lines[3], "No payload on the SD yet; it is added last");
    /* identical payload, only gm9/ files change */
    mk(2, 0, 0, 0, false, true, false);
    n = fs_ui_build_gm9_confirm(FS_LANG_EN, &c, title, sizeof(title), lines);
    CHECK_EQ_STR(lines[1], "same b0b0b0b0 (skipped)");
    CHECK_EQ_STR(lines[2], "  sdmc:/luma/payloads/GodMode9.firm");
    /* forced over a payload that is not GodMode9 */
    mk(0, 0, 0, 0, true, true, true);
    c.have_sd = false;
    c.dry_run = false;
    n = fs_ui_build_gm9_confirm(FS_LANG_EN, &c, title, sizeof(title), lines);
    CHECK_EQ_STR(title, "Replace the payload with v2.2.3?");
    CHECK_EQ_STR(lines[0], "On the SD: not GodMode9. New: v2.2.3.");
    CHECK_EQ_STR(lines[n - 1], "The SD payload is NOT GodMode9; kept as .bak");
    n = fs_ui_build_gm9_confirm(FS_LANG_ES, &c, title, sizeof(title), lines);
    CHECK_EQ_STR(lines[n - 1], "El payload de la SD NO es GodMode9; queda como .bak");
    CHECK_EQ_STR(title, "¿Reemplazar el payload por v2.2.3?");
}

static void test_long_destination(void)
{
    char title[64], lines[FS_UI_CONFIRM_MAX_LINES][FS_UI_CONFIRM_LINE_MAX];
    mk(1, 1, 1, 1, true, true, false);
    snprintf(plan.steps[plan.n - 1].dest, sizeof(plan.steps[0].dest), "sdmc:/%0100d", 0);
    fs_ui_gm9_confirm c = {&plan, true, {2, 2, 2, 3}, true};
    int n = fs_ui_build_gm9_confirm(FS_LANG_EN, &c, title, sizeof(title), lines);
    /* the hashes come first, the destination on a line of its own while everything fits in 7 lines */
    CHECK_EQ_INT(n, 7);
    CHECK_EQ_STR(lines[1], "a0a0a0a0 -> b0b0b0b0");
    CHECK(strncmp(lines[2], "  sdmc:/000", 11) == 0);
    CHECK_EQ_STR(lines[n - 1], "Dry run: checked, nothing is written");
    for (int i = 0; i < n; i++) {
        CHECK(strlen(lines[i]) < FS_UI_CONFIRM_LINE_MAX);
    }
}

static void test_short_destination(void)
{
    char title[64], lines[FS_UI_CONFIRM_MAX_LINES][FS_UI_CONFIRM_LINE_MAX];
    mk(0, 0, 0, 0, true, true, false);
    snprintf(plan.steps[plan.n - 1].dest, sizeof(plan.steps[0].dest), "sdmc:/x.firm");
    fs_ui_gm9_confirm c = {&plan, true, {2, 2, 2, 3}, false};
    int n = fs_ui_build_gm9_confirm(FS_LANG_EN, &c, title, sizeof(title), lines);
    CHECK_EQ_INT(n, 3);
    CHECK_EQ_STR(lines[1], "a0a0a0a0 -> b0b0b0b0  sdmc:/x.firm"); /* one line, the hashes first */
}

static void test_notgm9(void)
{
    char title[64], lines[FS_UI_CONFIRM_MAX_LINES][FS_UI_CONFIRM_LINE_MAX];
    mk(0, 0, 0, 0, true, true, false);
    plan.verdict = FS_GM9_V_NOT_GM9;
    int n = fs_ui_build_notgm9_confirm(FS_LANG_EN, &plan, title, sizeof(title), lines);
    CHECK_EQ_STR(title, "Payload is not GodMode9");
    CHECK(n >= 4 && n <= FS_UI_CONFIRM_MAX_LINES);
    CHECK_EQ_STR(lines[n - 3], "File: sdmc:/luma/payloads/GodMode9.firm");
    CHECK_EQ_STR(lines[n - 2], "Now a0a0a0a0 -> new b0b0b0b0");
    CHECK_EQ_STR(lines[n - 1], "Detected: no GodMode9 version text. The release is v2.2.3.");
    n = fs_ui_build_notgm9_confirm(FS_LANG_ES, &plan, title, sizeof(title), lines);
    CHECK_EQ_STR(title, "El payload no es GodMode9");
    CHECK_EQ_STR(lines[n - 3], "Archivo: sdmc:/luma/payloads/GodMode9.firm");
    CHECK_EQ_STR(lines[n - 2], "Ahora a0a0a0a0 -> nuevo b0b0b0b0");
    CHECK_EQ_STR(lines[n - 1], "Detectado: sin texto de versión de GodMode9. La nueva es v2.2.3.");
}

static void test_result(void)
{
    char out[200];
    fs_ui_build_gm9_result(FS_LANG_EN, "v2.2.3", true, 0, out, sizeof(out));
    CHECK_EQ_STR(out, "GodMode9 v2.2.3 installed.");
    fs_ui_build_gm9_result(FS_LANG_EN, "v2.2.3", true, 2, out, sizeof(out));
    CHECK_EQ_STR(out, "GodMode9 v2.2.3 installed. Conflicts saved as .new: 2 (see the log).");
    fs_ui_build_gm9_result(FS_LANG_ES, "v2.2.3", true, 2, out, sizeof(out));
    CHECK_EQ_STR(out, "GodMode9 v2.2.3 instalado. Conflictos guardados como .new: 2 (mira el registro).");
    fs_ui_build_gm9_result(FS_LANG_EN, "v2.2.3", false, 1, out, sizeof(out));
    CHECK_EQ_STR(out, "GodMode9: gm9/ folder updated. Conflicts saved as .new: 1 (see the log).");
    fs_ui_build_gm9_result(FS_LANG_ES, "v2.2.3", false, 0, out, sizeof(out));
    CHECK_EQ_STR(out, "GodMode9: carpeta gm9/ actualizada.");
    char tiny[12];
    fs_ui_build_gm9_result(FS_LANG_EN, "v2.2.3", true, 2, tiny, sizeof(tiny));
    CHECK_EQ_INT(strlen(tiny), 11); /* cut, never overrun */
}

int main(void)
{
    test_confirm();
    test_long_destination();
    test_short_destination();
    test_notgm9();
    test_result();
    return CHECK_DONE();
}
