#include "core/ui_view_gm9.h"

#include <stdio.h>
#include <string.h>

#include "core/ui_text.h"

#define GM9_LINE_FIT 56 /* characters of a confirmation line that stay readable on the bottom screen */

static void short_hash(const uint8_t sha[FS_SHA256_SIZE], char out[9])
{
    snprintf(out, 9, "%02x%02x%02x%02x", sha[0], sha[1], sha[2], sha[3]);
}

static void version_or_none(fs_lang lang, bool have, const fs_version_t *v, char *out, size_t n)
{
    if (have) {
        fs_version_format(v, out, n);
    } else {
        snprintf(out, n, "%s", FS_TR(lang, "none", "ninguna"));
    }
}

static const fs_gm9_step *payload_step(const fs_gm9_plan *p)
{
    return &p->steps[p->n - 1]; /* the payload is the last step */
}

int fs_ui_build_gm9_confirm(fs_lang lang, const fs_ui_gm9_confirm *c, char *title, size_t tcap,
                            char lines[FS_UI_CONFIRM_MAX_LINES][FS_UI_CONFIRM_LINE_MAX])
{
    const fs_gm9_plan *p = c->plan;
    const fs_gm9_step *ps = payload_step(p);
    char tmp[512], nv[24], sv[24];
    int k = 0;
    version_or_none(lang, p->have_new, &p->new_version, nv, sizeof(nv));
    snprintf(tmp, sizeof(tmp), p->not_gm9_forced ? FS_TR(lang, "Replace the payload with %s?", "¿Reemplazar el payload por %s?")
                                                  : FS_TR(lang, "Install GodMode9 %s?", "¿Instalar GodMode9 %s?"),
             nv);
    fs_ui_sanitize(tmp, title, tcap);
    if (!c->have_sd && ps->old_exists) {
        snprintf(sv, sizeof(sv), "%s", FS_TR(lang, "not GodMode9", "no es GodMode9")); /* a payload that is not GodMode9 */
    } else {
        version_or_none(lang, c->have_sd, &c->sd, sv, sizeof(sv));
    }
    snprintf(tmp, sizeof(tmp), FS_TR(lang, "On the SD: %s. New: %s.", "En la SD: %s. Nueva: %s."), sv, nv);
    fs_ui_sanitize(tmp, lines[k++], FS_UI_CONFIRM_LINE_MAX);

    /* The payload: "old -> new  dest", hashes first; a destination too long for the line goes on its own line when the
     * lines still fit. */
    char nh[9], oh[9], hs[64];
    short_hash(ps->new_sha256, nh);
    if (!ps->write) {
        snprintf(hs, sizeof(hs), FS_TR(lang, "same %s (skipped)", "igual %s (se omite)"), nh);
    } else if (ps->old_exists) {
        short_hash(ps->old_sha256, oh);
        snprintf(hs, sizeof(hs), "%s -> %s", oh, nh);
    } else {
        snprintf(hs, sizeof(hs), FS_TR(lang, "none -> %s", "ninguno -> %s"), nh);
    }
    bool folder = p->n_copy + p->n_overwrite + p->n_conflict + p->n_skip > 0;
    int rest = (folder ? 2 : 0) + 1 + (c->dry_run ? 1 : 0); /* gm9/ lines, the note, the dry-run line */
    bool fold = strlen(hs) + 2 + strlen(ps->dest) > GM9_LINE_FIT && k + 2 + rest <= FS_UI_CONFIRM_MAX_LINES;
    if (fold) {
        fs_ui_sanitize(hs, lines[k++], FS_UI_CONFIRM_LINE_MAX);
        snprintf(tmp, sizeof(tmp), "  %s", ps->dest);
    } else {
        snprintf(tmp, sizeof(tmp), "%s  %s", hs, ps->dest);
    }
    fs_ui_sanitize(tmp, lines[k++], FS_UI_CONFIRM_LINE_MAX);

    if (folder) {
        snprintf(tmp, sizeof(tmp), FS_TR(lang, "gm9/: copied %u, overwritten %u.", "gm9/: copiados %u, sobrescritos %u."), p->n_copy, p->n_overwrite);
        fs_ui_sanitize(tmp, lines[k++], FS_UI_CONFIRM_LINE_MAX);
        snprintf(tmp, sizeof(tmp), FS_TR(lang, "Conflicts (kept as .new): %u. Identical: %u.", "Conflictos (quedan como .new): %u. Iguales: %u."), p->n_conflict, p->n_skip);
        fs_ui_sanitize(tmp, lines[k++], FS_UI_CONFIRM_LINE_MAX);
    }
    if (p->not_gm9_forced) {
        fs_ui_sanitize(FS_TR(lang, "The SD payload is NOT GodMode9; kept as .bak", "El payload de la SD NO es GodMode9; queda como .bak"), lines[k++], FS_UI_CONFIRM_LINE_MAX);
    } else if (p->payload_sd_missing) {
        fs_ui_sanitize(FS_TR(lang, "No payload on the SD yet: this adds one (payload last)", "Aún no hay payload en la SD: esto añade uno (el payload el último)"), lines[k++],
                       FS_UI_CONFIRM_LINE_MAX);
    } else {
        fs_ui_sanitize(FS_TR(lang, "Old files are kept as .bak; the payload is written last", "Los archivos viejos quedan como .bak; el payload se escribe el último"), lines[k++],
                       FS_UI_CONFIRM_LINE_MAX);
    }
    if (c->dry_run) {
        fs_ui_sanitize(FS_TR(lang, "Dry run: checked, nothing is written", "Simulacro: se comprueba, no se escribe nada"), lines[k++], FS_UI_CONFIRM_LINE_MAX);
    }
    return k;
}

int fs_ui_build_notgm9_confirm(fs_lang lang, const fs_gm9_plan *p, char *title, size_t tcap,
                               char lines[FS_UI_CONFIRM_MAX_LINES][FS_UI_CONFIRM_LINE_MAX])
{
    int k = fs_ui_build_sentence_confirm(FS_TR(lang, "Payload is not GodMode9", "El payload no es GodMode9"),
                                         FS_TR(lang, "The SD payload is not GodMode9 (another FIRM that someone boots). Replace it anyway? It is kept as .bak.",
                                               "El payload de la SD no es GodMode9 (otro FIRM que alguien arranca). ¿Reemplazarlo igualmente? Queda como .bak."),
                                         title, tcap, lines);
    if (p->n == 0 || k > FS_UI_CONFIRM_MAX_LINES - 3) {
        return k;
    }
    const fs_gm9_step *st = payload_step(p);
    char tmp[512], oh[9], nh[9], nv[24];
    short_hash(st->old_sha256, oh);
    short_hash(st->new_sha256, nh);
    snprintf(tmp, sizeof(tmp), FS_TR(lang, "File: %s", "Archivo: %s"), st->dest);
    fs_ui_sanitize(tmp, lines[k++], FS_UI_CONFIRM_LINE_MAX);
    snprintf(tmp, sizeof(tmp), FS_TR(lang, "Now %s -> new %s", "Ahora %s -> nuevo %s"), oh, nh);
    fs_ui_sanitize(tmp, lines[k++], FS_UI_CONFIRM_LINE_MAX);
    version_or_none(lang, p->have_new, &p->new_version, nv, sizeof(nv));
    snprintf(tmp, sizeof(tmp), FS_TR(lang, "Detected: no GodMode9 version text. The release is %s.", "Detectado: sin texto de versión de GodMode9. La nueva es %s."), nv);
    fs_ui_sanitize(tmp, lines[k++], FS_UI_CONFIRM_LINE_MAX);
    return k;
}

void fs_ui_build_gm9_result(fs_lang lang, const char *version, bool payload, unsigned conflicts, char *out, size_t cap)
{
    if (cap == 0) {
        return;
    }
    char head[96], tail[128] = "";
    if (payload) {
        snprintf(head, sizeof(head), FS_TR(lang, "GodMode9 %s installed.", "GodMode9 %s instalado."), version);
    } else {
        snprintf(head, sizeof(head), "%s", FS_TR(lang, "GodMode9: gm9/ folder updated.", "GodMode9: carpeta gm9/ actualizada."));
    }
    if (conflicts > 0) {
        snprintf(tail, sizeof(tail), FS_TR(lang, " Conflicts saved as .new: %u (see the log).", " Conflictos guardados como .new: %u (mira el registro)."), conflicts);
    }
    snprintf(out, cap, "%s%s", head, tail);
}
