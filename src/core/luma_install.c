#include "core/luma_install.h"

#include <stdio.h>
#include <string.h>

#include "core/content.h"
#include "core/state.h"

const char *fs_luma_file_rel(fs_luma_file f)
{
    switch (f) {
    case FS_LUMA_FILE_3DSX:
        return "boot.3dsx";
    case FS_LUMA_FILE_CACERT:
        return "config/ssl/cacert.pem";
    case FS_LUMA_FILE_FIRM:
    default:
        return "boot.firm";
    }
}

static fs_content_kind kind_of(fs_luma_file f)
{
    return f == FS_LUMA_FILE_3DSX ? FS_KIND_3DSX : (f == FS_LUMA_FILE_CACERT ? FS_KIND_PEM : FS_KIND_FIRM);
}

static bool same_path(const char *a, const char *b)
{
    for (; *a && *b; a++, b++) {
        char x = (*a >= 'A' && *a <= 'Z') ? (char)(*a - 'A' + 'a') : *a;
        char y = (*b >= 'A' && *b <= 'Z') ? (char)(*b - 'A' + 'a') : *b;
        if (x != y) {
            return false;
        }
    }
    return *a == *b;
}

static void fail(fs_luma_plan *p, fs_luma_verdict v)
{
    p->verdict = v;
    p->n = 0;
}

size_t fs_luma_plan_writes(const fs_luma_plan *p)
{
    size_t w = 0;
    for (size_t i = 0; i < p->n; i++) {
        w += p->steps[i].write;
    }
    return w;
}

void fs_luma_plan_build(const fs_luma_input *in, fs_luma_plan *out)
{
    memset(out, 0, sizeof(*out));
    out->verdict = FS_LUMA_OK;
    const fs_luma_file_in *firm = &in->files[FS_LUMA_FILE_FIRM];

    /* 1. The marker: the unpack finished and is for this release. */
    if (in->marker == NULL) {
        fail(out, FS_LUMA_ERR_NO_MARKER);
        return;
    }
    if (strcmp(in->marker->component, "luma") != 0 || in->tag == NULL || strcmp(in->marker->tag, in->tag) != 0) {
        fail(out, FS_LUMA_ERR_MARKER_TAG);
        return;
    }

    /* 2. Every wanted file is there and is exactly what the unpack validated. */
    for (int f = 0; f < FS_LUMA_NFILES; f++) {
        const fs_luma_file_in *fi = &in->files[f];
        if (f != FS_LUMA_FILE_FIRM && !fi->wanted) {
            continue;
        }
        const uint8_t *want = fs_marker_find(in->marker, fs_luma_file_rel((fs_luma_file)f));
        out->bad_file = (fs_luma_file)f;
        if (want == NULL || fi->data == NULL) {
            fail(out, FS_LUMA_ERR_MISSING);
            return;
        }
        uint8_t got[FS_SHA256_SIZE];
        fs_sha256(fi->data, fi->len, got);
        if (memcmp(got, want, FS_SHA256_SIZE) != 0) {
            fail(out, FS_LUMA_ERR_TAMPERED);
            return;
        }
    }

    /* 3. Content checks (the same ones fs_safe_write repeats at write time). */
    for (int f = 0; f < FS_LUMA_NFILES; f++) {
        const fs_luma_file_in *fi = &in->files[f];
        if (f != FS_LUMA_FILE_FIRM && !fi->wanted) {
            continue;
        }
        out->bad_file = (fs_luma_file)f;
        bool ok = true;
        if (f == FS_LUMA_FILE_FIRM) {
            out->firm_result = fs_firm_validate(fi->data, fi->len, NULL);
            ok = out->firm_result == FS_FIRM_OK;
        } else if (f == FS_LUMA_FILE_3DSX) {
            ok = fs_check_3dsx(fi->data, fi->len);
        } else {
            ok = fs_check_pem_bundle(fi->data, fi->len) > 0;
        }
        if (!ok) {
            fail(out, FS_LUMA_ERR_INVALID);
            return;
        }
    }
    fs_version_t file_version;
    bool file_has_version = fs_find_version_after(firm->data, firm->len, "Luma3DS v", &file_version);
    if (!file_has_version) {
        out->bad_file = FS_LUMA_FILE_FIRM;
        fail(out, FS_LUMA_ERR_NEW_NOT_LUMA);
        return;
    }

    /* 4. Destinations: plain SD paths, none shared. */
    for (int f = 0; f < FS_LUMA_NFILES; f++) {
        if (f != FS_LUMA_FILE_FIRM && !in->files[f].wanted) {
            continue;
        }
        bool bad = fs_path_check_sd(in->files[f].dest) != FS_PATH_OK;
        for (int g = 0; !bad && g < f; g++) {
            if ((g == FS_LUMA_FILE_FIRM || in->files[g].wanted) && same_path(in->files[g].dest, in->files[f].dest)) {
                bad = true;
            }
        }
        if (bad) {
            out->bad_file = (fs_luma_file)f;
            fail(out, FS_LUMA_ERR_BAD_DEST);
            return;
        }
    }

    /* 5. The steps, in write order; identical files are skipped. */
    for (int f = 0; f < FS_LUMA_NFILES; f++) {
        const fs_luma_file_in *fi = &in->files[f];
        if (f != FS_LUMA_FILE_FIRM && !fi->wanted) {
            continue;
        }
        fs_luma_step *s = &out->steps[out->n++];
        s->file = (fs_luma_file)f;
        snprintf(s->dest, sizeof(s->dest), "%s", fi->dest);
        s->kind = kind_of((fs_luma_file)f);
        s->len = fi->len;
        fs_sha256(fi->data, fi->len, s->new_sha256);
        s->old_exists = fi->sd_exists;
        if (fi->sd_exists) {
            memcpy(s->old_sha256, fi->sd_sha256, FS_SHA256_SIZE);
        }
        s->write = !(fi->sd_exists && memcmp(fi->sd_sha256, s->new_sha256, FS_SHA256_SIZE) == 0);
    }
    const fs_luma_step *fs_ = &out->steps[out->n - 1]; /* boot.firm is always the last step */
    if (!fs_->write) {
        out->verdict = FS_LUMA_NOTHING;
        return;
    }
    out->sd_firm_missing = !firm->sd_exists;

    /* 6. Another FIRM on the SD: refused unless the user forced it. */
    if (firm->sd_exists && !in->sd_firm_is_luma) {
        if (!in->force_not_luma) {
            out->verdict = FS_LUMA_NOT_LUMA;
            return;
        }
        out->not_luma_forced = true;
    }

    /* 7. Versions: what the new one is, what it is compared with. */
    fs_version_t tag_v;
    if (in->tag != NULL && fs_version_parse(in->tag, &tag_v)) {
        out->have_new = true;
        out->new_version = tag_v;
    } else {
        out->have_new = true;
        out->new_version = file_version; /* the file says it; the tag did not parse */
        out->ask = FS_LUMA_ASK_TAG_UNPARSED;
    }
    if (in->sd_firm_is_luma && firm->sd_exists) {
        out->have_base = true;
        out->base_version = in->sd_firm_version;
    } else if (!firm->sd_exists && in->have_running) {
        out->have_base = true;
        out->base_version = in->running;
    }
    if (out->ask == FS_LUMA_ASK_NONE && out->have_base) {
        int c = fs_version_compare(&out->new_version, &out->base_version);
        if (c == 0) {
            out->ask = FS_LUMA_ASK_SAME_VERSION;
        } else if (c < 0) {
            out->ask = FS_LUMA_ASK_OLDER_THAN_SD;
        }
    }
    if (out->ask == FS_LUMA_ASK_NONE && in->have_running && fs_version_compare(&out->new_version, &in->running) < 0) {
        out->ask = FS_LUMA_ASK_OLDER_THAN_RUNNING;
    }
}

const char *fs_luma_verdict_message(fs_luma_verdict v, fs_lang lang)
{
    switch (v) {
    case FS_LUMA_OK:
        return "";
    case FS_LUMA_NOTHING:
        return FS_TR(lang, "The boot.firm on the SD already is this release's: nothing to install.", "El boot.firm de la SD ya es el de esta versión: no hay nada que instalar.");
    case FS_LUMA_ERR_NO_MARKER:
        return FS_TR(lang, "The download in tmp/ is not complete: download it again.", "La descarga de tmp/ no está completa: descárgala otra vez.");
    case FS_LUMA_ERR_MARKER_TAG:
        return FS_TR(lang, "The download in tmp/ belongs to another release: download it again.", "La descarga de tmp/ es de otra versión: descárgala otra vez.");
    case FS_LUMA_ERR_MISSING:
        return FS_TR(lang, "A downloaded file is missing from tmp/: download it again.", "Falta un archivo descargado en tmp/: descárgalo otra vez.");
    case FS_LUMA_ERR_TAMPERED:
        return FS_TR(lang, "A downloaded file in tmp/ changed since it was checked: download it again. Nothing was written.", "Un archivo descargado en tmp/ cambió después de comprobarse: descárgalo otra vez. No se escribió nada.");
    case FS_LUMA_ERR_INVALID:
        return FS_TR(lang, "A downloaded file is not valid: download it again. Nothing was written.", "Un archivo descargado no es válido: descárgalo otra vez. No se escribió nada.");
    case FS_LUMA_ERR_NEW_NOT_LUMA:
        return FS_TR(lang, "The downloaded boot.firm does not identify itself as Luma3DS: not installed.", "El boot.firm descargado no se identifica como Luma3DS: no se instala.");
    case FS_LUMA_ERR_BAD_DEST:
        return FS_TR(lang, "A destination path in config.ini is not valid or is used twice: nothing was written.", "Una ruta de destino de config.ini no es válida o se usa dos veces: no se escribió nada.");
    case FS_LUMA_NOT_LUMA:
        return FS_TR(lang, "The boot.firm on the SD is not Luma3DS (another FIRM that someone boots): it is not replaced.", "El boot.firm de la SD no es Luma3DS (otro FIRM que alguien arranca): no se reemplaza.");
    }
    return "";
}

const char *fs_luma_ask_message(fs_luma_ask a, fs_lang lang)
{
    switch (a) {
    case FS_LUMA_ASK_TAG_UNPARSED:
        return FS_TR(lang, "This release's tag is not a version number, so it cannot be compared with yours. Install anyway?", "La etiqueta de esta versión no es un número de versión y no se puede comparar con la tuya. ¿Instalar igualmente?");
    case FS_LUMA_ASK_SAME_VERSION:
        return FS_TR(lang, "Same version as the one on the SD, but the file is different. Replace it anyway?", "Es la misma versión que la de la SD, pero el archivo es distinto. ¿Reemplazarlo igualmente?");
    case FS_LUMA_ASK_OLDER_THAN_SD:
        return FS_TR(lang, "This is OLDER than the Luma3DS on the SD. Downgrade anyway?", "Es MÁS ANTIGUA que la Luma3DS de la SD. ¿Volver a una versión anterior igualmente?");
    case FS_LUMA_ASK_OLDER_THAN_RUNNING:
        return FS_TR(lang, "This is OLDER than the Luma3DS that is running now. Install anyway?", "Es MÁS ANTIGUA que la Luma3DS que se está ejecutando. ¿Instalar igualmente?");
    case FS_LUMA_ASK_NONE:
    default:
        return "";
    }
}

bool fs_luma_record_state(fs_state_t *st, const char *tag, const fs_luma_plan *p)
{
    /* Validate everything first, then fill st->luma in place: a fs_component_state_t is 36 KB, too big for the 3DS stack. */
    if (tag == NULL || strlen(tag) >= FS_STATE_TAG_MAX || p->n == 0 || p->n > FS_STATE_MAX_FILES) {
        return false;
    }
    for (size_t i = 0; i < p->n; i++) {
        if (fs_path_check_sd(p->steps[i].dest) != FS_PATH_OK) {
            return false;
        }
    }
    memset(&st->luma, 0, sizeof(st->luma));
    strcpy(st->luma.tag, tag);
    for (size_t i = 0; i < p->n; i++) {
        strcpy(st->luma.files[i].path, p->steps[i].dest);
        memcpy(st->luma.files[i].sha256, p->steps[i].new_sha256, FS_SHA256_SIZE);
        st->luma.nfiles++;
    }
    return true;
}
