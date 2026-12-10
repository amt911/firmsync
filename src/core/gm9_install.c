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
    p->n_copy = p->n_overwrite = p->n_conflict = p->n_skip = p->n_blocked = 0;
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

/* "<folder>/<rel>": a plain SD path (fs_path_check_sd also refuses "..", empty or FAT-illegal components in `rel`), with room
 * left for ".new" and the longest name the safe write derives from it (".bak.old"). */
#define DERIVED_ROOM 12
static bool folder_dest(const fs_gm9_input *in, const char *rel, char *out, size_t cap)
{
    int n = snprintf(out, cap, "%s/%s", in->folder_dest, rel);
    return n > 0 && (size_t)n + DERIVED_ROOM < cap && fs_path_check_sd(out) == FS_PATH_OK;
}

/* A name with "~" and a digit may be the FAT short-name alias of another file (the extras refuse it the same way). */
static bool has_tilde_digit(const char *s)
{
    for (; *s != '\0'; s++) {
        if (*s == '~' && s[1] >= '0' && s[1] <= '9') {
            return true;
        }
    }
    return false;
}

static const char *const TARGET_SUFFIX[2] = {"", ".new"};
static const char *const DERIVED_SUFFIX[3] = {".tmp", ".bak", ".bak.old"};

/* Do `a` and `b` touch a common file? Each one's targets are the file and its .new; the safe write also uses <target>.tmp,
 * .bak and .bak.old. Case-insensitive, as FAT. */
static bool dests_clash(const char *a, const char *b)
{
    for (int pass = 0; pass < 2; pass++) {
        const char *x = pass == 0 ? a : b, *y = pass == 0 ? b : a; /* x's targets against everything of y */
        for (int i = 0; i < 2; i++) {
            char xt[FS_PATH_MAX];
            snprintf(xt, sizeof(xt), "%s%s", x, TARGET_SUFFIX[i]);
            for (int j = 0; j < 2; j++) {
                char yt[FS_PATH_MAX + 12];
                snprintf(yt, sizeof(yt), "%s%s", y, TARGET_SUFFIX[j]);
                if (fs_path_same(xt, yt)) {
                    return true;
                }
                for (int k = 0; k < 3; k++) {
                    char yd[FS_PATH_MAX + 12];
                    snprintf(yd, sizeof(yd), "%s%s", yt, DERIVED_SUFFIX[k]);
                    if (fs_path_same(xt, yd)) {
                        return true;
                    }
                }
            }
        }
    }
    return false;
}

bool fs_gm9_recognize(const uint8_t *data, size_t len, fs_version_t *version)
{
    fs_version_t v;
    if (data == NULL || fs_firm_validate(data, len, NULL) != FS_FIRM_OK || !fs_find_version_after(data, len, "GodMode9 v", &v)) {
        return false;
    }
    if (version != NULL) {
        *version = v;
    }
    return true;
}

bool fs_gm9_block_path(const fs_gm9_step *s, char *out, size_t n)
{
    static const char *const suffix[] = {"", ".tmp", ".bak.old", ".bak", ""};
    return (s->block != FS_GM9_BLOCK_NONE) && (size_t)snprintf(out, n, "%s%s", s->dest, suffix[s->block]) < n;
}

bool fs_gm9_step_conflicts(const fs_gm9_step *s)
{
    return !s->is_payload && (s->block != FS_GM9_BLOCK_NONE || s->action == FS_GM9_WRITE_NEW);
}

void fs_gm9_conflict_text(const fs_gm9_step *s, fs_lang lang, char *out, size_t n)
{
    out[0] = '\0';
    if (!fs_gm9_step_conflicts(s)) {
        return;
    }
    if (s->block == FS_GM9_BLOCK_NONE) {
        snprintf(out, n, FS_TR(lang, "gm9/%s was changed (or has no record): kept; the release's version is %s", "gm9/%s está cambiado (o sin registro): se conserva; la versión de la release está en %s"),
                 s->rel, s->dest);
        return;
    }
    char path[FS_PATH_MAX + 12];
    if (!fs_gm9_block_path(s, path, sizeof(path))) {
        snprintf(path, sizeof(path), "%s", s->dest);
    }
    if (s->block == FS_GM9_BLOCK_NEW_EDITED) {
        snprintf(out, n, FS_TR(lang, "gm9/%s not written: %s is not the .new FirmSync made. Rename or move it, then update again", "gm9/%s no se escribió: %s no es el .new que hizo FirmSync. Renómbralo o muévelo y actualiza de nuevo"),
                 s->rel, path);
    } else {
        snprintf(out, n, FS_TR(lang, "gm9/%s not written: %s is not a backup FirmSync made. Rename or move it, then update again", "gm9/%s no se escribió: %s no es una copia que hizo FirmSync. Renómbrala o muévela y actualiza de nuevo"),
                 s->rel, path);
    }
}

fs_gm9_target_result fs_gm9_check_target(const fs_gm9_step *s, const fs_gm9_facts *now, const fs_state_t *prev, fs_gm9_block *why)
{
    *why = FS_GM9_BLOCK_NONE;
    if (!fs_gm9_dest_unchanged(s, now->exists, now->have_sha ? now->sha256 : NULL)) {
        return FS_GM9_T_CHANGED;
    }
    if (s->is_payload) {
        return FS_GM9_T_OK;
    }
    char path[FS_PATH_MAX + 12];
    if (now->aux.tmp) {
        *why = FS_GM9_BLOCK_TMP;
    } else if (now->aux.bak_old) {
        *why = FS_GM9_BLOCK_BAK_OLD;
    } else if (now->aux.bak) {
        const uint8_t *rec = NULL;
        if (prev != NULL && (size_t)snprintf(path, sizeof(path), "%s.bak", s->dest) < sizeof(path)) {
            rec = fs_state_gm9_aux_hash(prev, path);
        }
        if (rec == NULL || memcmp(rec, now->aux.bak_sha256, FS_SHA256_SIZE) != 0) {
            *why = FS_GM9_BLOCK_BAK;
        }
    }
    if (*why == FS_GM9_BLOCK_NONE && s->action == FS_GM9_WRITE_NEW && now->exists) {
        const uint8_t *rec = prev != NULL ? fs_state_gm9_aux_hash(prev, s->dest) : NULL;
        if (rec == NULL || memcmp(rec, now->sha256, FS_SHA256_SIZE) != 0) {
            *why = FS_GM9_BLOCK_NEW_EDITED;
        }
    }
    return *why == FS_GM9_BLOCK_NONE ? FS_GM9_T_OK : FS_GM9_T_BLOCKED;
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
                      fs_path_check_relative(name + strlen(FOLDER_PREFIX)) == FS_PATH_OK && !has_tilde_digit(name);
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
        fs_gm9_facts now;
        memset(&now, 0, sizeof(now));
        if (s->action == FS_GM9_WRITE_NEW) {
            strcat(s->dest, ".new"); /* it fits: folder_dest() left room for it */
            s->old_exists = f->new_exists;
            memcpy(s->old_sha256, f->new_sha256, FS_SHA256_SIZE);
            s->write = !(f->new_exists && memcmp(f->new_sha256, f->tmp_sha256, FS_SHA256_SIZE) == 0); /* already there */
            now.aux = f->aux_new;
        } else {
            s->old_exists = f->sd_exists;
            memcpy(s->old_sha256, f->sd_sha256, FS_SHA256_SIZE);
            s->write = s->action != FS_GM9_SKIP;
            now.aux = f->aux_dest;
        }
        now.exists = s->old_exists;
        now.have_sha = true;
        memcpy(now.sha256, s->old_sha256, FS_SHA256_SIZE);
        if (s->write && fs_gm9_check_target(s, &now, in->prev, &s->block) == FS_GM9_T_BLOCKED) {
            s->write = false; /* the user's file sits where the safe write would rotate or remove one: nothing is written */
            out->n_blocked++;
            continue;
        }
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
    if (fs_gm9_plan_writes(out) == 0 && out->n_blocked == 0) {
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
        return FS_TR(lang, "The release has too many gm9/ files.", "La versión trae demasiados archivos en gm9/.");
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

/* What the handled step leaves around its target that is FirmSync's own: the .bak of what it replaced, and the .new itself. */
typedef struct {
    char path[FS_PATH_MAX + 12];
    const uint8_t *sha;
} aux_record;

static size_t step_aux(const fs_gm9_step *s, aux_record out[2])
{
    size_t k = 0;
    if (s->is_payload || s->block != FS_GM9_BLOCK_NONE) {
        return 0;
    }
    if (s->write && s->old_exists) {
        snprintf(out[k].path, sizeof(out[k].path), "%s.bak", s->dest);
        out[k++].sha = s->old_sha256;
    }
    if (s->action == FS_GM9_WRITE_NEW && (s->write || s->old_exists)) { /* written now, or already there with the release's bytes */
        snprintf(out[k].path, sizeof(out[k].path), "%s", s->dest);
        out[k++].sha = s->new_sha256;
    }
    return k;
}

bool fs_gm9_record_state(fs_state_t *st, const char *tag, const fs_gm9_plan *p, size_t upto)
{
    /* Validate everything first, then fill `st` in place: the state's lists are 36 KB each, too big for the 3DS stack. */
    if (tag == NULL || strlen(tag) >= FS_STATE_TAG_MAX || upto == 0 || upto > p->n || p->n > FS_STATE_MAX_FILES) {
        return false;
    }
    size_t nfolder = 0, new_aux = 0;
    for (size_t i = 0; i < p->n; i++) {
        const fs_gm9_step *s = &p->steps[i];
        if (fs_path_check_sd(s->dest) != FS_PATH_OK || (!s->is_payload && fs_path_check_relative(s->rel) != FS_PATH_OK)) {
            return false;
        }
        nfolder += !s->is_payload;
        aux_record ar[2];
        size_t na = i < upto ? step_aux(s, ar) : 0;
        for (size_t k = 0; k < na; k++) {
            if (fs_path_check_sd(ar[k].path) != FS_PATH_OK) {
                return false;
            }
            new_aux += fs_state_gm9_aux_hash(st, ar[k].path) == NULL;
        }
    }
    if (st->ngm9_aux + new_aux > FS_STATE_MAX_FILES) {
        return false;
    }
    if (nfolder > 0) {
        /* The previous hashes of the files not reached are read before the list is rebuilt. A blocked file stays what it was:
         * the SD still holds the old release's file (or none), so its recorded hash must not move to the new release. */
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
            bool handled = i < upto && s->block == FS_GM9_BLOCK_NONE;
            if (s->is_payload || (!handled && !have[i])) {
                continue;
            }
            fs_file_hash_t *e = &st->gm9_release[st->ngm9_release++];
            snprintf(e->path, sizeof(e->path), "%s", s->rel);
            memcpy(e->sha256, handled ? s->new_sha256 : prev[i], FS_SHA256_SIZE); /* the RELEASE hash, never the SD's */
        }
    }
    for (size_t i = 0; i < upto; i++) {
        aux_record ar[2];
        size_t na = step_aux(&p->steps[i], ar);
        for (size_t k = 0; k < na; k++) {
            fs_state_set_gm9_aux(st, ar[k].path, ar[k].sha); /* room and path were checked above */
        }
    }
    if (upto == p->n) {
        memset(&st->gm9, 0, sizeof(st->gm9));
        strcpy(st->gm9.tag, tag);
        for (size_t i = 0; i < p->n; i++) {
            if (p->steps[i].block != FS_GM9_BLOCK_NONE) {
                continue; /* the release's file is not on the SD */
            }
            strcpy(st->gm9.files[st->gm9.nfiles].path, p->steps[i].dest);
            memcpy(st->gm9.files[st->gm9.nfiles].sha256, p->steps[i].new_sha256, FS_SHA256_SIZE);
            st->gm9.nfiles++;
        }
    }
    return true;
}

bool fs_gm9_record_outcome(fs_state_t *st, const char *tag, const fs_gm9_plan *p, bool dry_run, size_t handled, bool *wanted)
{
    *wanted = !dry_run && handled > 0;
    return *wanted && fs_gm9_record_state(st, tag, p, handled);
}

void fs_gm9_input_from_config(fs_gm9_input *in, const fs_config_t *cfg)
{
    in->folder_wanted = cfg->gm9.update_gm9_folder;
    snprintf(in->folder_dest, sizeof(in->folder_dest), "%s", cfg->gm9.gm9_folder_path);
    snprintf(in->payload_dest, sizeof(in->payload_dest), "%s", cfg->gm9.sd_payload_path);
}
