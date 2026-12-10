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
    /* the fixed lines come first, the sentence after them */
    CHECK_EQ_STR(lines[0], "File: sdmc:/luma/payloads/GodMode9.firm");
    CHECK_EQ_STR(lines[1], "Now a0a0a0a0 -> new b0b0b0b0");
    CHECK_EQ_STR(lines[2], "Detected: no GodMode9 version. New: v2.2.3.");
    CHECK(strstr(lines[3], "The SD payload is not GodMode9") != NULL);
    n = fs_ui_build_notgm9_confirm(FS_LANG_ES, &plan, title, sizeof(title), lines);
    CHECK_EQ_STR(title, "El payload no es GodMode9");
    CHECK_EQ_STR(lines[0], "Archivo: sdmc:/luma/payloads/GodMode9.firm");
    CHECK_EQ_STR(lines[1], "Ahora a0a0a0a0 -> nuevo b0b0b0b0");
    CHECK_EQ_STR(lines[2], "Detectado: sin versión de GodMode9. Nueva: v2.2.3.");
    CHECK(strstr(lines[3], "El payload de la SD no es GodMode9") != NULL);
    /* the shipped sentences leave room in both languages; one that does not fails, and never drops a fixed line */
    n = fs_ui_build_notgm9_confirm(FS_LANG_EN, &plan, title, sizeof(title), lines);
    CHECK(n > 3 && n <= FS_UI_CONFIRM_MAX_LINES);
    const char *longtext = "one two three four five six seven eight nine ten eleven twelve thirteen fourteen fifteen sixteen "
                           "seventeen eighteen nineteen twenty twenty-one twenty-two twenty-three twenty-four twenty-five";
    CHECK_EQ_INT(fs_ui_build_notgm9_confirm_text(FS_LANG_EN, &plan, longtext, title, sizeof(title), lines), -1);
    /* a sentence that just fits keeps all three fixed lines */
    n = fs_ui_build_notgm9_confirm_text(FS_LANG_EN, &plan, "Short sentence.", title, sizeof(title), lines);
    CHECK_EQ_INT(n, 4);
    CHECK_EQ_STR(lines[3], "Short sentence.");
    plan.n = 0;
    CHECK_EQ_INT(fs_ui_build_notgm9_confirm(FS_LANG_EN, &plan, title, sizeof(title), lines), -1);
}

/* `n` conflicting files named scripts/c0.gm9, scripts/c1.gm9, ... (a .new each), the first `blocked` of them blocked instead */
static void conflicts_plan(unsigned n, unsigned blocked)
{
    mk(1, 0, n, 0, true, true, false);
    unsigned seen = 0;
    for (size_t i = 0; i < plan.n; i++) {
        if (plan.steps[i].action == FS_GM9_WRITE_NEW) {
            snprintf(plan.steps[i].rel, sizeof(plan.steps[i].rel), "scripts/c%u.gm9", seen);
            if (seen < blocked) {
                plan.steps[i].block = FS_GM9_BLOCK_TMP;
            }
            seen++;
        }
    }
}

static void test_result(void)
{
    char out[400];
    mk(2, 0, 0, 0, true, true, false);
    fs_ui_build_gm9_result(FS_LANG_EN, "v2.2.3", true, &plan, out, sizeof(out));
    CHECK_EQ_STR(out, "GodMode9 v2.2.3 installed.");
    conflicts_plan(2, 0);
    fs_ui_build_gm9_result(FS_LANG_EN, "v2.2.3", true, &plan, out, sizeof(out));
    CHECK_EQ_STR(out, "GodMode9 v2.2.3 installed. Conflicts (2): scripts/c0.gm9, scripts/c1.gm9 (see log.txt).");
    fs_ui_build_gm9_result(FS_LANG_ES, "v2.2.3", true, &plan, out, sizeof(out));
    CHECK_EQ_STR(out, "GodMode9 v2.2.3 instalado. Conflictos (2): scripts/c0.gm9, scripts/c1.gm9 (ver log.txt).");
    /* exactly three are all named; more are counted */
    conflicts_plan(3, 0);
    fs_ui_build_gm9_result(FS_LANG_EN, "v2.2.3", true, &plan, out, sizeof(out));
    CHECK_EQ_STR(out, "GodMode9 v2.2.3 installed. Conflicts (3): scripts/c0.gm9, scripts/c1.gm9, scripts/c2.gm9 (see log.txt).");
    conflicts_plan(7, 0);
    fs_ui_build_gm9_result(FS_LANG_EN, "v2.2.3", true, &plan, out, sizeof(out));
    CHECK_EQ_STR(out, "GodMode9 v2.2.3 installed. Conflicts (7): scripts/c0.gm9, scripts/c1.gm9, scripts/c2.gm9 and 4 more (see log.txt).");
    fs_ui_build_gm9_result(FS_LANG_ES, "v2.2.3", true, &plan, out, sizeof(out));
    CHECK_EQ_STR(out, "GodMode9 v2.2.3 instalado. Conflictos (7): scripts/c0.gm9, scripts/c1.gm9, scripts/c2.gm9 y 4 más (ver log.txt).");
    /* blocked files count as conflicts too; copied/identical rows and the payload never do */
    conflicts_plan(2, 2);
    fs_ui_build_gm9_result(FS_LANG_EN, "v2.2.3", false, &plan, out, sizeof(out));
    CHECK_EQ_STR(out, "GodMode9: gm9/ folder updated. Conflicts (2): scripts/c0.gm9, scripts/c1.gm9 (see log.txt).");
    mk(0, 0, 0, 0, false, true, false);
    fs_ui_build_gm9_result(FS_LANG_ES, "v2.2.3", false, &plan, out, sizeof(out));
    CHECK_EQ_STR(out, "GodMode9: carpeta gm9/ actualizada.");
    /* a very long path is cut, and the end of the sentence survives */
    conflicts_plan(5, 0);
    for (size_t i = 0; i < plan.n; i++) {
        if (plan.steps[i].action == FS_GM9_WRITE_NEW) {
            memset(plan.steps[i].rel, 'x', 90);
            plan.steps[i].rel[90] = '\0';
        }
    }
    fs_ui_build_gm9_result(FS_LANG_EN, "v2.2.3", true, &plan, out, sizeof(out));
    CHECK(strlen(out) < 260);
    CHECK(strstr(out, "and 2 more (see log.txt).") != NULL);
    char tiny[12];
    fs_ui_build_gm9_result(FS_LANG_EN, "v2.2.3", true, &plan, tiny, sizeof(tiny));
    CHECK_EQ_INT(strlen(tiny), 11); /* cut, never overrun */
}

static void test_dry_and_stopped(void)
{
    char out[200];
    fs_ui_build_gm9_dry_result(FS_LANG_EN, "v2.2.3", 1, out, sizeof(out));
    CHECK_EQ_STR(out, "Dry run: GodMode9 v2.2.3 would write 1 file; nothing was written.");
    fs_ui_build_gm9_dry_result(FS_LANG_EN, "v2.2.3", 27, out, sizeof(out));
    CHECK_EQ_STR(out, "Dry run: GodMode9 v2.2.3 would write 27 files; nothing was written.");
    fs_ui_build_gm9_dry_result(FS_LANG_ES, "v2.2.3", 1, out, sizeof(out));
    CHECK_EQ_STR(out, "Simulacro: GodMode9 v2.2.3 escribiría 1 archivo; no se escribió nada.");
    fs_ui_build_gm9_dry_result(FS_LANG_ES, "v2.2.3", 0, out, sizeof(out));
    CHECK_EQ_STR(out, "Simulacro: GodMode9 v2.2.3 escribiría 0 archivos; no se escribió nada.");
    fs_ui_build_gm9_stopped(FS_LANG_EN, 22, 27, "sdmc:/gm9/scripts: boom", out, sizeof(out));
    CHECK_EQ_STR(out, "GodMode9: 22 of 27 files written; stopped at sdmc:/gm9/scripts: boom");
    fs_ui_build_gm9_stopped(FS_LANG_ES, 0, 3, "x", out, sizeof(out));
    CHECK_EQ_STR(out, "GodMode9: 0 de 3 archivos escritos; se paró en x");
    char tiny[10];
    fs_ui_build_gm9_stopped(FS_LANG_EN, 1, 2, "abcdef", tiny, sizeof(tiny));
    CHECK_EQ_INT(strlen(tiny), 9);
}

static void test_blocked_and_note(void)
{
    char title[64], lines[FS_UI_CONFIRM_MAX_LINES][FS_UI_CONFIRM_LINE_MAX];
    mk(3, 1, 2, 4, true, true, false);
    plan.n_conflict = 1;
    plan.n_blocked = 1;
    fs_ui_gm9_confirm c = {&plan, true, {2, 2, 2, 3}, false};
    int n = fs_ui_build_gm9_confirm(FS_LANG_EN, &c, title, sizeof(title), lines);
    CHECK_EQ_INT(n, 6);
    CHECK_EQ_STR(lines[4], "Conflicts: 1 as .new, 1 blocked. Same: 4.");
    n = fs_ui_build_gm9_confirm(FS_LANG_ES, &c, title, sizeof(title), lines);
    CHECK_EQ_STR(lines[4], "Conflictos: 1 como .new, 1 bloqueados. Iguales: 4.");
    /* only blocked files: the gm9/ lines are still there */
    mk(0, 0, 0, 0, true, true, false);
    plan.n_blocked = 2;
    n = fs_ui_build_gm9_confirm(FS_LANG_EN, &c, title, sizeof(title), lines);
    CHECK_EQ_STR(lines[4], "Conflicts: 0 as .new, 2 blocked. Same: 0.");
    /* the payload is identical (skipped): the note does not say it is written last */
    mk(2, 0, 0, 0, false, true, false);
    n = fs_ui_build_gm9_confirm(FS_LANG_EN, &c, title, sizeof(title), lines);
    CHECK_EQ_STR(lines[n - 1], "Old files are kept as .bak");
    n = fs_ui_build_gm9_confirm(FS_LANG_ES, &c, title, sizeof(title), lines);
    CHECK_EQ_STR(lines[n - 1], "Los viejos quedan como .bak");
    mk(2, 0, 0, 0, true, true, false);
    n = fs_ui_build_gm9_confirm(FS_LANG_EN, &c, title, sizeof(title), lines);
    CHECK_EQ_STR(lines[n - 1], "Old files kept as .bak; payload written last");
}

int main(void)
{
    test_confirm();
    test_long_destination();
    test_short_destination();
    test_notgm9();
    test_result();
    test_blocked_and_note();
    test_dry_and_stopped();
    return CHECK_DONE();
}
