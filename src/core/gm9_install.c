#include "core/gm9_install.h"

#include <stdio.h>
#include <string.h>

#include "core/content.h"

#define PAYLOAD_NAME "GodMode9.firm"
#define PAYLOAD_SHA_NAME "GodMode9.firm.sha"
#define FOLDER_PREFIX "gm9/"

static void fail(fs_gm9_plan *p, fs_gm9_verdict v, const char *bad)
{
    p->verdict = v;
    p->n = 0;
    p->n_copy = p->n_overwrite = p->n_conflict = p->n_skip = 0;
    snprintf(p->bad, sizeof(p->bad), "%s", bad != NULL ? bad : "");
}

bool fs_gm9_dest_unchanged(const fs_gm9_step *s, bool exists, const uint8_t *sha256)
{
    if (exists != s->old_exists) {
        return false;
    }
    return !exists || (sha256 != NULL && memcmp(sha256, s->old_sha256, FS_SHA256_SIZE) == 0);
}

size_t fs_gm9_plan_writes(const fs_gm9_plan *p)
{
    size_t w = 0;
    for (size_t i = 0; i < p->n; i++) {
        w += p->steps[i].write;
    }
    return w;
}

/* "<folder>/<rel>" and "<folder>/<rel>.new", both must fit a path and pass the SD rules. */
static bool folder_dest(const fs_gm9_input *in, const char *rel, char *out, size_t cap)
{
    if (fs_path_check_relative(rel) != FS_PATH_OK) {
        return false;
    }
    int n = snprintf(out, cap, "%s/%s", in->folder_dest, rel);
    if (n < 0 || (size_t)n + 4 >= cap || fs_path_check_sd(out) != FS_PATH_OK) {
        return false;
    }
    char with_new[FS_PATH_MAX];
    snprintf(with_new, sizeof(with_new), "%s.new", out);
    return fs_path_check_sd(with_new) == FS_PATH_OK;
}

/* Is `a` (or `a`.new) the same file as `b` (or `b`.new)? Case-insensitive, as FAT. */
static bool dests_clash(const char *a, const char *b)
{
    char an[FS_PATH_MAX], bn[FS_PATH_MAX];
    snprintf(an, sizeof(an), "%s.new", a);
    snprintf(bn, sizeof(bn), "%s.new", b);
    return fs_path_same(a, b) || fs_path_same(an, b) || fs_path_same(a, bn) || fs_path_same(an, bn);
}

static const fs_gm9_file_in *find_input(const fs_gm9_input *in, const char *rel)
{
    for (size_t i = 0; i < in->nfolder; i++) {
        if (strcmp(in->folder[i].rel, rel) == 0) {
            return &in->folder[i];
        }
    }
    return NULL;
}

void fs_gm9_plan_build(const fs_gm9_input *in, fs_gm9_plan *out)
{
    memset(out, 0, sizeof(*out));
    out->verdict = FS_GM9_V_OK;

    /* 1. The marker: the unpack finished and is for this release. */
    if (in->marker == NULL) {
        fail(out, FS_GM9_V_NO_MARKER, NULL);
        return;
    }
    if (strcmp(in->marker->component, "gm9") != 0 || in->tag == NULL || strcmp(in->marker->tag, in->tag) != 0) {
        fail(out, FS_GM9_V_MARKER_TAG, NULL);
        return;
    }
    if (in->folder_wanted && in->nfolder > FS_GM9_MAX_FOLDER) {
        fail(out, FS_GM9_V_TOO_MANY, NULL);
        return;
    }

    /* 2. The marker lists the payload, its .sha and gm9/ files, nothing else: GodMode9_dev.firm (never on a retail
     * console), ntrboot/, docs and samples are not part of an install, so a marker that names them is refused. */
    size_t marker_folder = 0;
    for (size_t i = 0; i < in->marker->nfiles; i++) {
        const char *name = in->marker->files[i].path;
        bool payload = strcmp(name, PAYLOAD_NAME) == 0 || strcmp(name, PAYLOAD_SHA_NAME) == 0;
        bool folder = strncmp(name, FOLDER_PREFIX, strlen(FOLDER_PREFIX)) == 0 &&
                      fs_path_check_relative(name + strlen(FOLDER_PREFIX)) == FS_PATH_OK;
        if (!payload && !folder) {
            fail(out, FS_GM9_V_MARKER_EXTRA, name);
            return;
        }
        marker_folder += folder;
    }

    /* 3. Destinations: plain SD paths, none shared, none that clash with another file or its .new. */
    if (fs_path_check_sd(in->payload_dest) != FS_PATH_OK) {
        fail(out, FS_GM9_V_BAD_DEST, in->payload_dest);
        return;
    }
    size_t nfolder = in->folder_wanted ? in->nfolder : 0;
    if (nfolder > 0 && fs_path_check_sd(in->folder_dest) != FS_PATH_OK) {
        fail(out, FS_GM9_V_BAD_DEST, in->folder_dest);
        return;
    }
    for (size_t i = 0; i < nfolder; i++) {
        const fs_gm9_file_in *f = &in->folder[i];
        /* the destinations wait in steps[i].dest (the plan is on the heap; 126 paths would not fit the 3DS stack) */
        char *dest = out->steps[i].dest;
        bool bad = !folder_dest(in, f->rel, dest, sizeof(out->steps[i].dest)) || dests_clash(dest, in->payload_dest);
        for (size_t j = 0; !bad && j < i; j++) {
            bad = dests_clash(out->steps[j].dest, dest);
        }
        if (bad) {
            fail(out, FS_GM9_V_BAD_DEST, f->rel);
            return;
        }
    }

    /* 4. Every file is there and is exactly what the unpack validated. */
    if (in->firm == NULL || in->sha_file == NULL) {
        fail(out, FS_GM9_V_MISSING, in->firm == NULL ? PAYLOAD_NAME : PAYLOAD_SHA_NAME);
        return;
    }
    const struct { const char *name; const uint8_t *data; size_t len; } two[2] = {
        {PAYLOAD_NAME, in->firm, in->firm_len}, {PAYLOAD_SHA_NAME, in->sha_file, in->sha_len}};
    for (int k = 0; k < 2; k++) {
        const uint8_t *want = fs_marker_find(in->marker, two[k].name);
        if (want == NULL) {
            fail(out, FS_GM9_V_MISSING, two[k].name);
            return;
        }
        uint8_t got[FS_SHA256_SIZE];
        fs_sha256(two[k].data, two[k].len, got);
        if (memcmp(got, want, FS_SHA256_SIZE) != 0) {
            fail(out, FS_GM9_V_TAMPERED, two[k].name);
            return;
        }
    }
    if (in->folder_wanted) {
        for (size_t i = 0; i < nfolder; i++) {
            const fs_gm9_file_in *f = &in->folder[i];
            char name[FS_PATH_MAX + 8];
            snprintf(name, sizeof(name), FOLDER_PREFIX "%s", f->rel);
            const uint8_t *want = fs_marker_find(in->marker, name);
            if (!f->present || want == NULL) {
                fail(out, FS_GM9_V_MISSING, name);
                return;
            }
            if (memcmp(f->tmp_sha256, want, FS_SHA256_SIZE) != 0) {
                fail(out, FS_GM9_V_TAMPERED, name);
                return;
            }
        }
        /* a gm9/ file the marker lists but the app did not read is a half unpack too */
        for (size_t i = 0; marker_folder > 0 && i < in->marker->nfiles; i++) {
            const char *name = in->marker->files[i].path;
            if (strncmp(name, FOLDER_PREFIX, strlen(FOLDER_PREFIX)) == 0 && find_input(in, name + strlen(FOLDER_PREFIX)) == NULL) {
                fail(out, FS_GM9_V_MISSING, name);
                return;
            }
        }
        if (nfolder == 0) {
            fail(out, FS_GM9_V_MISSING, FOLDER_PREFIX);
            return;
        }
    }

    /* 5. Content checks: the same ones fs_safe_write repeats at write time, plus the release's own .sha. */
    out->firm_result = fs_firm_validate(in->firm, in->firm_len, NULL);
    if (out->firm_result != FS_FIRM_OK) {
        fail(out, FS_GM9_V_INVALID, PAYLOAD_NAME);
        return;
    }
    if (!fs_check_gm9_sha(in->firm, in->firm_len, in->sha_file, in->sha_len)) {
        fail(out, FS_GM9_V_SHA, PAYLOAD_NAME);
        return;
    }
    fs_version_t file_version;
    if (!fs_find_version_after(in->firm, in->firm_len, "GodMode9 v", &file_version)) {
        fail(out, FS_GM9_V_NEW_NOT_GM9, PAYLOAD_NAME);
        return;
    }

    /* 6. The steps: the gm9/ files in release order, the payload LAST. */
    for (size_t i = 0; i < nfolder; i++) {
        const fs_gm9_file_in *f = &in->folder[i];
        fs_gm9_step *s = &out->steps[out->n++]; /* n == i: s->dest already holds the file's destination */
        s->index = i;
        snprintf(s->rel, sizeof(s->rel), "%s", f->rel);
        memcpy(s->new_sha256, f->tmp_sha256, FS_SHA256_SIZE);
        s->len = f->len;
        fs_gm9_file_t pf;
        memset(&pf, 0, sizeof(pf));
        pf.exists_on_sd = f->sd_exists;
        memcpy(pf.sd_hash, f->sd_sha256, FS_SHA256_SIZE);
        pf.prev_release_hash = in->prev != NULL ? fs_state_gm9_release_hash(in->prev, f->rel) : NULL;
        memcpy(pf.new_hash, f->tmp_sha256, FS_SHA256_SIZE);
        s->action = fs_gm9_decide(&pf);
        switch (s->action) {
        case FS_GM9_COPY:
            out->n_copy++;
            break;
        case FS_GM9_OVERWRITE:
            out->n_overwrite++;
            break;
        case FS_GM9_WRITE_NEW:
            out->n_conflict++;
            break;
        case FS_GM9_SKIP:
            out->n_skip++;
            break;
        }
        if (s->action == FS_GM9_WRITE_NEW) {
            strcat(s->dest, ".new"); /* it fits: folder_dest() left room for it */
            s->old_exists = f->new_exists;
            memcpy(s->old_sha256, f->new_sha256, FS_SHA256_SIZE);
            s->write = !(f->new_exists && memcmp(f->new_sha256, f->tmp_sha256, FS_SHA256_SIZE) == 0); /* already there */
        } else {
            s->old_exists = f->sd_exists;
            memcpy(s->old_sha256, f->sd_sha256, FS_SHA256_SIZE);
            s->write = s->action != FS_GM9_SKIP;
        }
    }
    fs_gm9_step *ps = &out->steps[out->n++];
    ps->is_payload = true;
    snprintf(ps->dest, sizeof(ps->dest), "%s", in->payload_dest);
    fs_sha256(in->firm, in->firm_len, ps->new_sha256);
    ps->len = in->firm_len;
    ps->old_exists = in->payload_sd_exists;
    memcpy(ps->old_sha256, in->payload_sd_sha256, FS_SHA256_SIZE);
    if (!ps->old_exists) {
        ps->action = FS_GM9_COPY;
    } else if (memcmp(ps->old_sha256, ps->new_sha256, FS_SHA256_SIZE) == 0) {
        ps->action = FS_GM9_SKIP;
    } else {
        ps->action = FS_GM9_OVERWRITE;
    }
    ps->write = ps->action != FS_GM9_SKIP;
    out->payload_sd_missing = !in->payload_sd_exists;
    out->have_new = true;
    out->new_version = file_version; /* what the file says is what runs: it is the version that counts */
    fs_version_t tag_v;
    out->have_tag_version = fs_version_parse(in->tag, &tag_v);
    if (out->have_tag_version) {
        out->tag_version = tag_v;
    }
    if (fs_gm9_plan_writes(out) == 0) {
        out->verdict = FS_GM9_V_NOTHING;
        return;
    }
    if (!ps->write) {
        return; /* only gm9/ files change: a normal confirmation, no question about the payload's version */
    }

    /* 7. Another FIRM at the payload path: refused unless the user forced it. */
    if (in->payload_sd_exists && !in->sd_is_gm9) {
        if (!in->force_not_gm9) {
            out->verdict = FS_GM9_V_NOT_GM9;
            return;
        }
        out->not_gm9_forced = true;
    }

    /* 8. Versions, compared with the SD payload when it is GodMode9. */
    if (in->payload_sd_exists && in->sd_is_gm9) {
        out->have_base = true;
        out->base_version = in->sd_version;
    }
    int c = out->have_base ? fs_version_compare(&out->new_version, &out->base_version) : 1;
    if (out->have_base && c < 0) {
        out->ask = FS_GM9_ASK_OLDER_THAN_SD;
    } else if (out->have_base && c == 0) {
        out->ask = FS_GM9_ASK_SAME_VERSION;
    } else if (out->have_tag_version && fs_version_compare(&out->tag_version, &out->new_version) != 0) {
        out->ask = FS_GM9_ASK_TAG_MISMATCH;
    } else if (!out->have_tag_version) {
        out->ask = FS_GM9_ASK_TAG_UNPARSED;
    }
}

const char *fs_gm9_verdict_message(fs_gm9_verdict v, fs_lang lang)
{
    switch (v) {
    case FS_GM9_V_OK:
        return "";
    case FS_GM9_V_NOTHING:
        return FS_TR(lang, "GodMode9 on the SD is already this release: nothing to install.", "GodMode9 de la SD ya es esta versión: nada que instalar.");
    case FS_GM9_V_NO_MARKER:
        return FS_TR(lang, "The download is not complete: download it again.", "La descarga no está completa: descárgala otra vez.");
    case FS_GM9_V_MARKER_TAG:
        return FS_TR(lang, "tmp/ holds another release: download it again.", "tmp/ tiene otra versión: descárgala otra vez.");
    case FS_GM9_V_MARKER_EXTRA:
        return FS_TR(lang, "The download has an unexpected file: nothing was written.", "La descarga tiene un archivo inesperado: no se escribió nada.");
    case FS_GM9_V_MISSING:
        return FS_TR(lang, "A downloaded file is missing: download it again.", "Falta un archivo descargado: descárgalo otra vez.");
    case FS_GM9_V_TAMPERED:
        return FS_TR(lang, "A file in tmp/ changed since the check: download again.", "Un archivo de tmp/ cambió tras la comprobación: descarga de nuevo.");
    case FS_GM9_V_INVALID:
        return FS_TR(lang, "GodMode9.firm is not a valid FIRM: nothing was written.", "GodMode9.firm no es un FIRM válido: no se escribió nada.");
    case FS_GM9_V_SHA:
        return FS_TR(lang, "GodMode9.firm does not match its .sha: not installed.", "GodMode9.firm no coincide con su .sha: no se instala.");
    case FS_GM9_V_NEW_NOT_GM9:
        return FS_TR(lang, "The new payload is not GodMode9: not installed.", "El payload nuevo no es GodMode9: no se instala.");
    case FS_GM9_V_TOO_MANY:
        return FS_TR(lang, "The release has too many files for GodMode9/gm9.", "La versión tiene demasiados archivos para gm9/.");
    case FS_GM9_V_BAD_DEST:
        return FS_TR(lang, "A path in config.ini is invalid or repeated: nothing written.", "Una ruta de config.ini no vale o se repite: no se escribió nada.");
    case FS_GM9_V_NOT_GM9:
        return FS_TR(lang, "The SD payload is not GodMode9: it is left as it is.", "El payload de la SD no es GodMode9: se deja como está.");
    }
    return "";
}

const char *fs_gm9_ask_message(fs_gm9_ask a, fs_lang lang)
{
    switch (a) {
    case FS_GM9_ASK_TAG_UNPARSED:
        return FS_TR(lang, "This release's tag is not a version number, so it cannot be compared with yours. Install anyway?", "La etiqueta de esta versión no es un número de versión y no se puede comparar con la tuya. ¿Instalar igualmente?");
    case FS_GM9_ASK_TAG_MISMATCH:
        return FS_TR(lang, "The release tag and the version inside GodMode9.firm differ. Install anyway?", "La etiqueta de la versión y la versión dentro de GodMode9.firm no coinciden. ¿Instalar igualmente?");
    case FS_GM9_ASK_SAME_VERSION:
        return FS_TR(lang, "Same version as the one on the SD, but the file is different. Replace it anyway?", "Es la misma versión que la de la SD, pero el archivo es distinto. ¿Reemplazarlo igualmente?");
    case FS_GM9_ASK_OLDER_THAN_SD:
        return FS_TR(lang, "This is OLDER than the GodMode9 on the SD. Downgrade anyway?", "Es MÁS ANTIGUA que la GodMode9 de la SD. ¿Volver a una versión anterior igualmente?");
    case FS_GM9_ASK_NONE:
    default:
        return "";
    }
}

void fs_gm9_ask_text(const fs_gm9_plan *p, fs_lang lang, char *out, size_t n)
{
    if (p->ask == FS_GM9_ASK_TAG_MISMATCH && p->have_tag_version && p->have_new) {
        char tv[24], fv[24];
        fs_version_format(&p->tag_version, tv, sizeof(tv));
        fs_version_format(&p->new_version, fv, sizeof(fv));
        snprintf(out, n, FS_TR(lang, "The release tag says %s but the GodMode9.firm inside is %s. Install anyway?", "La etiqueta dice %s pero el GodMode9.firm de dentro es %s. ¿Instalar igualmente?"), tv, fv);
        return;
    }
    snprintf(out, n, "%s", fs_gm9_ask_message(p->ask, lang));
}

bool fs_gm9_record_state(fs_state_t *st, const char *tag, const fs_gm9_plan *p, size_t upto)
{
    /* Validate everything first, then fill `st` in place: the state's lists are 36 KB each, too big for the 3DS stack. */
    if (tag == NULL || strlen(tag) >= FS_STATE_TAG_MAX || upto == 0 || upto > p->n || p->n > FS_STATE_MAX_FILES) {
        return false;
    }
    size_t nfolder = 0;
    for (size_t i = 0; i < p->n; i++) {
        const fs_gm9_step *s = &p->steps[i];
        if (fs_path_check_sd(s->dest) != FS_PATH_OK || (!s->is_payload && fs_path_check_relative(s->rel) != FS_PATH_OK)) {
            return false;
        }
        nfolder += !s->is_payload;
    }
    if (nfolder > 0) {
        /* The previous hashes of the files not reached are read before the list is rebuilt. */
        uint8_t have[FS_PLAN_MAX], prev[FS_PLAN_MAX][FS_SHA256_SIZE];
        for (size_t i = 0; i < p->n; i++) {
            const uint8_t *h = p->steps[i].is_payload ? NULL : fs_state_gm9_release_hash(st, p->steps[i].rel);
            have[i] = h != NULL;
            if (h != NULL) {
                memcpy(prev[i], h, FS_SHA256_SIZE);
            }
        }
        memset(st->gm9_release, 0, sizeof(st->gm9_release));
        st->ngm9_release = 0;
        for (size_t i = 0; i < p->n; i++) {
            const fs_gm9_step *s = &p->steps[i];
            if (s->is_payload || (i >= upto && !have[i])) {
                continue;
            }
            fs_file_hash_t *e = &st->gm9_release[st->ngm9_release++];
            snprintf(e->path, sizeof(e->path), "%s", s->rel);
            memcpy(e->sha256, i < upto ? s->new_sha256 : prev[i], FS_SHA256_SIZE); /* the RELEASE hash, never the SD's */
        }
    }
    if (upto == p->n) {
        memset(&st->gm9, 0, sizeof(st->gm9));
        strcpy(st->gm9.tag, tag);
        for (size_t i = 0; i < p->n; i++) {
            strcpy(st->gm9.files[i].path, p->steps[i].dest);
            memcpy(st->gm9.files[i].sha256, p->steps[i].new_sha256, FS_SHA256_SIZE);
            st->gm9.nfiles++;
        }
    }
    return true;
}
