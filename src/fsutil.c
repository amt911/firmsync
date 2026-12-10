#include "fsutil.h"

#include <3ds.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <dirent.h>
#include <string.h>
#include <sys/stat.h>

#include "core/content.h"
#include "core/firm.h"
#include "core/logrot.h"
#include "core/paths.h"
#include "core/writeplan.h"
#include "log.h"

bool fs_file_exists(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0 && S_ISREG(st.st_mode);
}

bool fs_read_file(const char *path, size_t max_len, uint8_t **data, size_t *len)
{
    FILE *f = fopen(path, "rb");
    if (f == NULL) {
        return false;
    }
    bool ok = false;
    uint8_t *buf = NULL;
    if (fseek(f, 0, SEEK_END) == 0) {
        long size = ftell(f);
        if (size >= 0 && (size_t)size <= max_len && fseek(f, 0, SEEK_SET) == 0) {
            buf = malloc(size > 0 ? (size_t)size : 1);
            ok = buf != NULL && fread(buf, 1, (size_t)size, f) == (size_t)size;
            if (ok) {
                *data = buf;
                *len = (size_t)size;
            }
        }
    }
    fclose(f);
    if (!ok) {
        free(buf);
    }
    return ok;
}

bool fs_make_parents(const char *path)
{
    char buf[FS_PATH_MAX];
    if (fs_path_check_sd(path) != FS_PATH_OK || strlen(path) >= sizeof(buf)) {
        return false; /* same path rules as fs_safe_write: no "..", no FAT-illegal names */
    }
    strcpy(buf, path);
    for (char *p = buf + 6; *p != '\0'; p++) {
        if (*p == '/') {
            *p = '\0';
            if (mkdir(buf, 0777) != 0 && errno != EEXIST) {
                return false;
            }
            *p = '/';
        }
    }
    return true;
}

static bool content_ok(fs_content_kind kind, const uint8_t *data, size_t len, fs_lang lang, char *err, size_t errlen)
{
    switch (kind) {
    case FS_KIND_FIRM: {
        fs_firm_result r = fs_firm_validate(data, len, NULL);
        if (r != FS_FIRM_OK) {
            snprintf(err, errlen, "%s", fs_firm_result_message(r, lang));
            return false;
        }
        return true;
    }
    case FS_KIND_3DSX:
        if (!fs_check_3dsx(data, len)) {
            snprintf(err, errlen, "%s", FS_TR(lang, "Not a valid 3DSX executable.", "No es un ejecutable 3DSX válido."));
            return false;
        }
        return true;
    case FS_KIND_PEM:
        if (fs_check_pem_bundle(data, len) == 0) {
            snprintf(err, errlen, "%s", FS_TR(lang, "Not a valid certificate bundle.", "No es un paquete de certificados válido."));
            return false;
        }
        return true;
    case FS_KIND_SHA:
        if (len != FS_SHA256_SIZE) {
            snprintf(err, errlen, "%s", FS_TR(lang, "The .sha file is not 32 bytes long.", "El archivo .sha no mide 32 bytes."));
            return false;
        }
        return true;
    case FS_KIND_FILE:
        return true;
    }
    snprintf(err, errlen, "%s", FS_TR(lang, "Unknown file type.", "Tipo de archivo desconocido."));
    return false;
}

static bool write_all(const char *path, const uint8_t *data, size_t len)
{
    FILE *f = fopen(path, "wb");
    if (f == NULL) {
        return false;
    }
    bool ok = (len == 0 || fwrite(data, 1, len, f) == len) && fflush(f) == 0;
    ok = (fclose(f) == 0) && ok;
    return ok;
}

/* SHA-256 of a file, streamed in 64 KiB chunks: its size never counts against memory. */
static bool hash_file(const char *path, uint8_t out[FS_SHA256_SIZE], uint64_t *size_out)
{
    FILE *f = fopen(path, "rb");
    if (f == NULL) {
        return false;
    }
    uint8_t *buf = malloc(64 * 1024);
    bool ok = buf != NULL;
    uint64_t total = 0;
    fs_sha256_ctx c;
    fs_sha256_init(&c);
    while (ok) {
        size_t got = fread(buf, 1, 64 * 1024, f);
        if (got > 0) {
            fs_sha256_update(&c, buf, got);
            total += got;
        }
        if (got < 64 * 1024) {
            ok = feof(f) && !ferror(f);
            break;
        }
    }
    fclose(f);
    free(buf);
    if (ok) {
        fs_sha256_final(&c, out);
        if (size_out != NULL) {
            *size_out = total;
        }
    }
    return ok;
}

bool fs_safe_write(const fs_write_req *req, char *err, size_t errlen)
{
    return fs_safe_write_ex(req, err, errlen, NULL);
}

typedef struct {
    const char *path, *tmp, *bak, *old_bak;
} rename_ctx;

/* One step of core/writeplan.c on the real file system. */
static bool rename_exec(fs_ws_step step, void *vctx)
{
    const rename_ctx *c = vctx;
    switch (step) {
    case FS_WS_DROP_STALE_OLD:
    case FS_WS_DROP_OLD:
        remove(c->old_bak);
        return true;
    case FS_WS_BAK_TO_OLD:
        return rename(c->bak, c->old_bak) == 0;
    case FS_WS_PATH_TO_BAK:
        return rename(c->path, c->bak) == 0;
    case FS_WS_TMP_TO_PATH:
        return rename(c->tmp, c->path) == 0;
    case FS_WS_UNDO_PATH_TO_BAK:
        return rename(c->bak, c->path) == 0;
    case FS_WS_UNDO_BAK_TO_OLD:
        return rename(c->old_bak, c->bak) == 0;
    }
    return false;
}

bool fs_safe_write_ex(const fs_write_req *req, char *err, size_t errlen, bool *io_failed)
{
    bool io_fail = false; /* set once the SD is touched: every failure after that point is the SD's */
    if (io_failed != NULL) {
        *io_failed = false;
    }
    char tmp[FS_PATH_MAX + 8], bak[FS_PATH_MAX + 8], old_bak[FS_PATH_MAX + 12];
    char new_hex[FS_SHA256_HEX_SIZE], old_hex[FS_SHA256_HEX_SIZE] = "-";
    uint8_t digest[FS_SHA256_SIZE];
    bool ok = false, keep_tmp = false;

    /* 1. Validate before touching anything. */
    fs_path_result pr = fs_path_check_sd(req->path);
    if (pr != FS_PATH_OK) {
        snprintf(err, errlen, "%s%s",
                 req->path[0] == '/' ? FS_TR(req->lang, "CTRNAND is not written yet (milestone 6). ", "CTRNAND todavía no se escribe (hito 6). ") : "",
                 fs_path_result_message(pr, req->lang));
        return false;
    }
    snprintf(tmp, sizeof(tmp), "%s.tmp", req->path);
    snprintf(bak, sizeof(bak), "%s.bak", req->path);
    snprintf(old_bak, sizeof(old_bak), "%s.bak.old", req->path);
    if (fs_path_check_sd(tmp) != FS_PATH_OK || fs_path_check_sd(bak) != FS_PATH_OK ||
        fs_path_check_sd(old_bak) != FS_PATH_OK) {
        snprintf(err, errlen, "%s", fs_path_result_message(FS_PATH_TOO_LONG, req->lang));
        return false;
    }
    if (!content_ok(req->kind, req->data, req->len, req->lang, err, errlen)) {
        return false;
    }
    fs_sha256(req->data, req->len, digest);
    fs_sha256_to_hex(digest, new_hex);
    if (req->expected != NULL && memcmp(digest, req->expected, FS_SHA256_SIZE) != 0) {
        snprintf(err, errlen, "%s",
                 FS_TR(req->lang, "The SHA-256 does not match the expected one: corrupt file.", "El SHA-256 no coincide con el esperado: archivo corrupto."));
        return false;
    }
    /* Parent folders are created even under dry_run: a dry run does everything but the final rename (it writes and verifies
     * <path>.tmp, which needs the folder), so it can leave EMPTY folders such as config/ssl/ behind; never a file. */
    if (!fs_make_parents(req->path)) {
        snprintf(err, errlen, "%s", FS_TR(req->lang, "Could not create the destination folder.", "No se pudo crear la carpeta de destino."));
        if (io_failed != NULL) {
            *io_failed = true;
        }
        return false;
    }

    /* 2. Nothing may interrupt from here on. */
    bool home_was = aptIsHomeAllowed(), sleep_was = aptIsSleepAllowed();
    aptSetHomeAllowed(false);
    aptSetSleepAllowed(false);
    io_fail = true;

    /* 3. Write the temporary file. */
    if (!write_all(tmp, req->data, req->len)) {
        snprintf(err, errlen, FS_TR(req->lang, "Error writing %s.", "Error al escribir %s."), tmp);
        goto out_remove_tmp;
    }

    /* 4. Read it back and compare. */
    uint8_t *back = NULL;
    size_t back_len = 0;
    if (!fs_read_file(tmp, req->len, &back, &back_len)) {
        snprintf(err, errlen, FS_TR(req->lang, "Could not read %s back.", "No se pudo releer %s."), tmp);
        goto out_remove_tmp;
    }
    uint8_t back_digest[FS_SHA256_SIZE];
    fs_sha256(back, back_len, back_digest);
    free(back);
    if (back_len != req->len || memcmp(back_digest, digest, FS_SHA256_SIZE) != 0) {
        snprintf(err, errlen, "%s",
                 FS_TR(req->lang, "What was written does not match (faulty or full SD card).", "Lo escrito no coincide con lo esperado (SD defectuosa o llena)."));
        goto out_remove_tmp;
    }

    if (req->dry_run) {
        fs_log(FS_TR(req->lang, "dry-run %s: would write sha256 %s (not renamed)", "dry-run %s: se escribiría sha256 %s (no se renombra)"), req->path, new_hex);
        ok = true;
        goto out_remove_tmp;
    }

    /* 5-6. Keep one backup, put the new file in place: the steps and their order come from core/writeplan.c (tested);
     * a failure runs the planned undo, and the old backup is dropped only after the new file is in place. */
    bool target_exists = fs_file_exists(req->path);
    if (target_exists) {
        uint8_t od[FS_SHA256_SIZE];
        if (hash_file(req->path, od, NULL)) { /* streamed: an old file of any size costs no memory */
            fs_sha256_to_hex(od, old_hex);
        }
    }
    rename_ctx rc = {req->path, tmp, bak, old_bak};
    fs_ws_result wr = fs_writeplan_run(target_exists, target_exists && fs_file_exists(bak), rename_exec, &rc);
    if (wr.status != FS_WS_OK) {
        if (wr.status == FS_WS_STRANDED) {
            /* The file is MISSING and the user must act: the verified new file stays as .tmp, the old one is .bak. */
            keep_tmp = true;
            snprintf(err, errlen,
                     FS_TR(req->lang, "STOPPED: %s is MISSING. The verified new file is %s, the old one %s: rename one to %s (GodMode9 or a PC).",
                           "PARADA: FALTA %s. El archivo nuevo verificado es %s y el viejo %s: renombra uno a %s (GodMode9 o un PC)."),
                     req->path, tmp, bak, req->path);
            fs_log(FS_TR(req->lang, "ERROR: restoring %s failed; the original is %s, the verified new file %s", "ERROR: no se pudo restaurar %s; el original es %s y el nuevo verificado %s"), req->path, bak, tmp);
        } else {
            if (wr.status == FS_WS_OLD_BAK_LOST) {
                fs_log(FS_TR(req->lang, "ERROR: the previous backup stays as %s", "ERROR: la copia anterior queda como %s"), old_bak);
            }
            if (wr.failed == FS_WS_TMP_TO_PATH) {
                snprintf(err, errlen, FS_TR(req->lang, "Could not put %s in place.", "No se pudo colocar %s."), req->path);
            } else {
                snprintf(err, errlen, FS_TR(req->lang, "Could not keep the backup %s.", "No se pudo guardar la copia de seguridad %s."), bak);
            }
        }
        goto out_remove_tmp;
    }

    /* 7. Record it. */
    fs_log(FS_TR(req->lang, "wrote %s: sha256 %s -> %s", "escrito %s: sha256 %s -> %s"), req->path, old_hex, new_hex);
    ok = true;
    goto out;

out_remove_tmp:
    if (!keep_tmp) {
        remove(tmp);
    }
out:
    aptSetSleepAllowed(sleep_was);
    aptSetHomeAllowed(home_was);
    if (io_failed != NULL) {
        *io_failed = !ok && io_fail;
    }
    if (!ok) {
        fs_log(FS_TR(req->lang, "ERROR writing %s: %s", "ERROR al escribir %s: %s"), req->path, err);
    }
    return ok;
}


/* ===== big downloads ===================================================================================== */

struct fs_chunk_writer {
    FILE *f;
    char path[FS_PATH_MAX];
    bool failed;
};

static bool in_tmp_dir(const char *path)
{
    size_t d = strlen(FS_TMP_DIR);
    return fs_path_check_sd(path) == FS_PATH_OK && strncmp(path, FS_TMP_DIR "/", d + 1) == 0 && strchr(path + d + 1, '/') == NULL &&
           path[d + 1] != '\0';
}

fs_chunk_writer *fs_chunk_open(const char *path, fs_lang lang, char *err, size_t errlen)
{
    if (!in_tmp_dir(path)) {
        snprintf(err, errlen, "%s", FS_TR(lang, "A download goes to FirmSync's tmp folder only.", "Una descarga solo va a la carpeta tmp de FirmSync."));
        return NULL;
    }
    fs_chunk_writer *w = calloc(1, sizeof(*w));
    if (w == NULL) {
        snprintf(err, errlen, "%s", FS_TR(lang, "Out of memory.", "Sin memoria."));
        return NULL;
    }
    if (!fs_make_parents(path) || (w->f = fopen(path, "wb")) == NULL) {
        snprintf(err, errlen, FS_TR(lang, "Could not create %s.", "No se pudo crear %s."), path);
        free(w);
        return NULL;
    }
    snprintf(w->path, sizeof(w->path), "%s", path);
    return w;
}

bool fs_chunk_write(fs_chunk_writer *w, const uint8_t *data, size_t n)
{
    if (w->failed || (n > 0 && fwrite(data, 1, n, w->f) != n)) {
        w->failed = true;
        return false;
    }
    return true;
}

bool fs_chunk_close(fs_chunk_writer *w, bool keep)
{
    bool ok = !w->failed && fflush(w->f) == 0;
    ok = (fclose(w->f) == 0) && ok;
    if (!keep || !ok) {
        remove(w->path);
    }
    free(w);
    return ok;
}

bool fs_file_sha256(const char *path, uint8_t out[FS_SHA256_SIZE])
{
    return hash_file(path, out, NULL);
}

bool fs_remove_tmp_file(const char *path)
{
    return in_tmp_dir(path) && remove(path) == 0;
}

/* The same rename dance as a safe write (core/writeplan.c), so log.old.txt is never lost: the previous one is moved aside to
 * log.old.txt.old first and dropped only after the log has become log.old.txt; the "new file" is simply not created. */
typedef struct {
    const char *old_path, *prev_path;
} rotate_ctx;

static bool rotate_exec(fs_ws_step step, void *vctx)
{
    const rotate_ctx *c = vctx;
    switch (step) {
    case FS_WS_DROP_STALE_OLD:
    case FS_WS_DROP_OLD:
        remove(c->prev_path);
        return true;
    case FS_WS_BAK_TO_OLD:
        return rename(c->old_path, c->prev_path) == 0;
    case FS_WS_PATH_TO_BAK:
        return rename(FS_LOG_PATH, c->old_path) == 0;
    case FS_WS_TMP_TO_PATH:
        return true; /* the new log is created by the next fs_log */
    case FS_WS_UNDO_PATH_TO_BAK:
        return rename(c->old_path, FS_LOG_PATH) == 0;
    case FS_WS_UNDO_BAK_TO_OLD:
        return rename(c->prev_path, c->old_path) == 0;
    }
    return false;
}

bool fs_log_rotate(void)
{
    struct stat st;
    if (stat(FS_LOG_PATH, &st) != 0 || !fs_logrot_needed((int64_t)st.st_size, FS_LOG_CAP_BYTES)) {
        return false;
    }
    rotate_ctx c = {FS_LOG_OLD_PATH, FS_LOG_OLD_PATH ".old"};
    return fs_writeplan_run(true, fs_file_exists(FS_LOG_OLD_PATH), rotate_exec, &c).status == FS_WS_OK;
}

/* ===== CIA: validate from the file ======================================================================= */

#define CIA_READ_CHUNK (256u * 1024u)

bool fs_cia_validate_file(const char *path, fs_lang lang, fs_cia_info *info, char *err, size_t errlen)
{
    return fs_cia_validate_file_ex(path, lang, false, info, err, errlen);
}

bool fs_cia_validate_file_ex(const char *path, fs_lang lang, bool self_update, fs_cia_info *info, char *err, size_t errlen)
{
    if (!in_tmp_dir(path)) {
        snprintf(err, errlen, "%s", FS_TR(lang, "A CIA is installed only from FirmSync's tmp folder.", "Un CIA solo se instala desde la carpeta tmp de FirmSync."));
        return false;
    }
    FILE *f = fopen(path, "rb");
    if (f == NULL) {
        snprintf(err, errlen, FS_TR(lang, "Could not open %s.", "No se pudo abrir %s."), path);
        return false;
    }
    bool ok = false;
    uint8_t *buf = malloc(CIA_READ_CHUNK);
    long size = fseek(f, 0, SEEK_END) == 0 ? ftell(f) : -1;
    if (buf == NULL || size < 0 || fseek(f, 0, SEEK_SET) != 0) {
        snprintf(err, errlen, FS_TR(lang, "Could not read %s.", "No se pudo leer %s."), path);
        goto out;
    }
    size_t head = (size_t)size < FS_CIA_HEAD_MAX ? (size_t)size : FS_CIA_HEAD_MAX;
    if (fread(buf, 1, head, f) != head) {
        snprintf(err, errlen, FS_TR(lang, "Could not read %s.", "No se pudo leer %s."), path);
        goto out;
    }
    fs_cia_result r = fs_cia_parse_head(buf, head, (uint64_t)size, info);
    if (r != FS_CIA_OK) {
        snprintf(err, errlen, "%s", fs_cia_result_message(r, lang));
        goto out;
    }
    fs_cia_refusal why = fs_cia_title_check(info->title_id, FS_SELF_UNIQUE_ID, self_update);
    if (why != FS_CIA_ALLOWED) {
        snprintf(err, errlen, "%s", fs_cia_refusal_message(why, info->title_id, lang));
        goto out;
    }
    if (fseek(f, (long)info->content_off, SEEK_SET) != 0) {
        snprintf(err, errlen, FS_TR(lang, "Could not read %s.", "No se pudo leer %s."), path);
        goto out;
    }
    fs_cia_verifier v;
    fs_cia_verifier_init(&v, info);
    for (uint64_t left = info->content_size; left > 0;) {
        size_t want = left < CIA_READ_CHUNK ? (size_t)left : CIA_READ_CHUNK;
        if (fread(buf, 1, want, f) != want) {
            snprintf(err, errlen, FS_TR(lang, "Could not read %s.", "No se pudo leer %s."), path);
            goto out;
        }
        fs_cia_verifier_feed(&v, buf, want);
        left -= want;
    }
    unsigned bad = 0;
    r = fs_cia_verifier_finish(&v, &bad);
    if (r != FS_CIA_OK) {
        snprintf(err, errlen, "%s", fs_cia_result_message(r, lang));
        goto out;
    }
    ok = true;
out:
    free(buf);
    fclose(f);
    return ok;
}

/* ===== CIA: install through AM =========================================================================== */

fs_am_title fs_am_query_title(uint64_t title_id)
{
    fs_am_title a = {false, false, 0};
    if (R_FAILED(amInit())) {
        return a;
    }
    AM_TitleInfo info;
    memset(&info, 0, sizeof(info));
    a.queried = true;
    if (R_SUCCEEDED(AM_GetTitleInfo(MEDIATYPE_SD, 1, &title_id, &info))) {
        a.installed = true;
        a.version = info.version;
    }
    amExit();
    return a;
}

static void am_fail(const fs_cia_install_req *req, fs_cia_install_result *res, char *err, size_t errlen, const char *step, Result rc)
{
    const char *why = fs_cia_am_message((uint32_t)rc, req->lang);
    res->am_result = (uint32_t)rc;
    res->needs_reinstall = fs_cia_am_needs_reinstall((uint32_t)rc);
    snprintf(err, errlen, FS_TR(req->lang, "The system installer failed at %s (0x%08lX). %s", "El instalador del sistema falló en %s (0x%08lX). %s"), step,
             (unsigned long)rc, why != NULL ? why : "");
}

bool fs_cia_install(const fs_cia_install_req *req, fs_cia_install_result *res, char *err, size_t errlen)
{
    memset(res, 0, sizeof(*res));
    fs_cia_info info;
    if (!fs_cia_install_mode_ok(req->self_update, req->delete_first)) { /* never delete-first for FirmSync itself: a failure would leave no FirmSync */
        snprintf(err, errlen, "%s", FS_TR(req->lang, "FirmSync is never removed before its own update.", "FirmSync nunca se quita antes de su propia actualización."));
        return false;
    }
    if (!fs_cia_validate_file_ex(req->path, req->lang, req->self_update, &info, err, errlen)) {
        fs_log(FS_TR(req->lang, "ERROR CIA %s: %s", "ERROR CIA %s: %s"), req->path, err);
        return false;
    }
    res->title_id = info.title_id;
    res->title_version = info.title_version;
    char hex[17];
    fs_cia_title_hex(info.title_id, hex);
    if (req->dry_run) {
        fs_log(FS_TR(req->lang, "dry-run CIA %s: title %s downloaded to tmp and validated, AM not called", "dry-run CIA %s: título %s descargado a tmp y validado, no se llama a AM"), req->path, hex);
        return true;
    }

    bool ok = false, started = false;
    Handle cia = 0;
    FILE *f = NULL;
    uint8_t *buf = NULL, *head = NULL;
    bool home_was = aptIsHomeAllowed(), sleep_was = aptIsSleepAllowed();
    aptSetHomeAllowed(false);
    aptSetSleepAllowed(false);

    Result rc = amInit();
    if (R_FAILED(rc)) {
        am_fail(req, res, err, errlen, "amInit", rc);
        goto out_noam;
    }
    if (req->delete_first) {
        /* SD only; never a ticket, never NAND: the title was validated above (a normal application). */
        rc = AM_DeleteTitle(MEDIATYPE_SD, info.title_id);
        fs_log(FS_TR(req->lang, "CIA %s: removed the installed copy first: 0x%08lX", "CIA %s: se quitó antes la copia instalada: 0x%08lX"), hex, (unsigned long)rc);
        res->old_removed = R_SUCCEEDED(rc);
        if (R_FAILED(rc)) {
            am_fail(req, res, err, errlen, "AM_DeleteTitle", rc);
            res->needs_reinstall = false;
            goto out;
        }
    }
    rc = AM_InitializeExternalTitleDatabase(false);
    if (R_FAILED(rc)) {
        am_fail(req, res, err, errlen, "AM_InitializeExternalTitleDatabase", rc);
        res->needs_reinstall = false;
        goto out;
    }
#ifdef FIRMSYNC_FAKE_AM_REFUSAL
    /* Emulator test build only: Azahar's AM reinstalls the same version without complaint, a console says 0xC8E083FC.
     * Answers like the console for a first attempt (nothing is written); the retry after the second question is real. */
    rc = req->delete_first ? AM_StartCiaInstall(MEDIATYPE_SD, &cia) : (Result)0xC8E083FC;
#else
    rc = AM_StartCiaInstall(MEDIATYPE_SD, &cia);
#endif
    if (R_FAILED(rc)) {
        am_fail(req, res, err, errlen, "AM_StartCiaInstall", rc);
        goto out;
    }
    started = true;
    buf = malloc(CIA_READ_CHUNK);
    head = malloc((size_t)info.content_off);
    f = fopen(req->path, "rb");
    if (buf == NULL || head == NULL || f == NULL) {
        snprintf(err, errlen, FS_TR(req->lang, "Could not read %s.", "No se pudo leer %s."), req->path);
        goto out;
    }
    /* What AM receives is what gets checked: the head is kept as it is streamed and the contents are hashed
     * from the same chunks, so a file changed since the validation cannot get past. */
    fs_cia_verifier ver;
    fs_cia_verifier_init(&ver, &info);
    fs_sha256_ctx whole; /* the whole file as AM receives it, against the source's SHA-256 when there is one */
    fs_sha256_init(&whole);
    uint64_t content_end = info.content_off + info.content_size;
    for (uint64_t off = 0; off < info.total;) {
        size_t want = info.total - off < CIA_READ_CHUNK ? (size_t)(info.total - off) : CIA_READ_CHUNK;
        if (fread(buf, 1, want, f) != want) {
            snprintf(err, errlen, FS_TR(req->lang, "Could not read %s.", "No se pudo leer %s."), req->path);
            goto out;
        }
        fs_sha256_update(&whole, buf, want);
        if (off < info.content_off) {
            size_t n = info.content_off - off < want ? (size_t)(info.content_off - off) : want;
            memcpy(head + off, buf, n);
        }
        if (off + want > info.content_off && off < content_end) {
            uint64_t from = off > info.content_off ? off : info.content_off;
            uint64_t to = off + want < content_end ? off + want : content_end;
            fs_cia_verifier_feed(&ver, buf + (from - off), (size_t)(to - from));
        }
        u32 written = 0;
        rc = FSFILE_Write(cia, &written, off, buf, (u32)want, FS_WRITE_FLUSH);
        if (R_FAILED(rc) || written != want) {
            if (R_SUCCEEDED(rc)) {
                snprintf(err, errlen, FS_TR(req->lang, "The system installer took %lu of %zu bytes.", "El instalador del sistema aceptó %lu de %zu bytes."),
                         (unsigned long)written, want);
            } else {
                am_fail(req, res, err, errlen, "FSFILE_Write", rc);
                res->needs_reinstall = false;
            }
            goto out;
        }
        off += want;
    }
    {
        fs_cia_info seen;
        fs_cia_result r = fs_cia_parse_head(head, (size_t)info.content_off, info.total, &seen);
        bool same = r == FS_CIA_OK && seen.title_id == info.title_id && seen.title_version == info.title_version &&
                    seen.total == info.total && seen.content_off == info.content_off && seen.content_size == info.content_size &&
                    seen.ncontents == info.ncontents;
        for (unsigned k = 0; same && k < info.ncontents; k++) {
            same = seen.contents[k].size == info.contents[k].size && seen.contents[k].index == info.contents[k].index &&
                   memcmp(seen.contents[k].sha256, info.contents[k].sha256, FS_SHA256_SIZE) == 0;
        }
        if (!same) {
            snprintf(err, errlen, "%s", FS_TR(req->lang, "The CIA changed on the SD while it was being installed: install cancelled.",
                                              "El CIA cambió en la SD mientras se instalaba: instalación cancelada."));
            goto out;
        }
        r = fs_cia_verifier_finish(&ver, NULL);
        if (r != FS_CIA_OK) {
            snprintf(err, errlen, FS_TR(req->lang, "%s Install cancelled.", "%s Instalación cancelada."), fs_cia_result_message(r, req->lang));
            goto out;
        }
        uint8_t got[FS_SHA256_SIZE];
        fs_sha256_final(&whole, got);
        if (!fs_cia_whole_digest_ok(req->expected_sha256, got)) {
            snprintf(err, errlen, "%s", FS_TR(req->lang, "The SHA-256 of the CIA streamed to the installer does not match the published one: install cancelled.",
                                              "El SHA-256 del CIA enviado al instalador no coincide con el publicado: instalación cancelada."));
            goto out;
        }
    }
    started = false; /* Finish moves the handle to AM whatever it answers */
    rc = AM_FinishCiaInstall(cia);
    if (R_FAILED(rc)) {
        am_fail(req, res, err, errlen, "AM_FinishCiaInstall", rc);
        goto out;
    }
    fs_log(FS_TR(req->lang, "installed CIA %s: title %s version %u", "CIA instalado %s: título %s versión %u"), req->path, hex, (unsigned)info.title_version);
    ok = true;

out:
    if (started) {
        Result cr = AM_CancelCIAInstall(cia);
        fs_log(FS_TR(req->lang, "CIA %s: install cancelled: 0x%08lX", "CIA %s: instalación cancelada: 0x%08lX"), hex, (unsigned long)cr);
    }
    amExit();
out_noam:
    if (f != NULL) {
        fclose(f);
    }
    free(buf);
    free(head);
    aptSetSleepAllowed(sleep_was);
    aptSetHomeAllowed(home_was);
    if (!ok) {
        fs_log(FS_TR(req->lang, "ERROR installing CIA %s: %s", "ERROR al instalar CIA %s: %s"), req->path, err);
    }
    return ok;
}

/* ===== Per-app extra files =============================================================================== */

/* The extras folder's own path plus the longest relative path (the SD paths themselves stay under FS_PATH_MAX). */
#define EXTRAS_SRC_MAX 512
#define EXTRAS_MAX_ENTRIES 4096 /* directory entries looked at in one listing: a bound for a folder full of folders */

typedef struct {
    fs_extras_scan *scan;
    unsigned entries;
    bool failed;
    char err[200];
    fs_lang lang;
} walk_ctx;

static void walk(walk_ctx *w, const char *dir, const char *rel_dir, unsigned depth)
{
    DIR *d = opendir(dir);
    if (d == NULL) {
        w->failed = true;
        snprintf(w->err, sizeof(w->err), FS_TR(w->lang, "Extras: could not read the folder %s.", "Extras: no se pudo leer la carpeta %s."), dir);
        return;
    }
    struct dirent *e;
    while (!w->failed && !w->scan->truncated && (e = readdir(d)) != NULL) {
        if (strcmp(e->d_name, ".") == 0 || strcmp(e->d_name, "..") == 0) {
            continue;
        }
        if (++w->entries > EXTRAS_MAX_ENTRIES) {
            w->failed = true;
            snprintf(w->err, sizeof(w->err), "%s", FS_TR(w->lang, "Extras: too many folders and files to look at; nothing is copied.", "Extras: demasiadas carpetas y archivos para mirar; no se copia nada."));
            break;
        }
        char path[EXTRAS_SRC_MAX], rel[FS_EXTRAS_REL_MAX];
        int pn = snprintf(path, sizeof(path), "%s/%s", dir, e->d_name);
        int rn = snprintf(rel, sizeof(rel), "%s%s%s", rel_dir, rel_dir[0] != '\0' ? "/" : "", e->d_name);
        if (pn < 0 || (size_t)pn >= sizeof(path) || rn < 0 || (size_t)rn >= sizeof(rel)) {
            w->failed = true;
            snprintf(w->err, sizeof(w->err), "%s", FS_TR(w->lang, "Extras: a path is too long; nothing is copied.", "Extras: una ruta es demasiado larga; no se copia nada."));
            break;
        }
        struct stat st;
        if (lstat(path, &st) != 0) { /* lstat: a link is not followed */
            w->failed = true;
            snprintf(w->err, sizeof(w->err), FS_TR(w->lang, "Extras: could not read %s.", "Extras: no se pudo leer %s."), path);
            break;
        }
        if (S_ISDIR(st.st_mode)) {
            if (depth + 1 > FS_EXTRAS_MAX_DEPTH) {
                if (!w->scan->too_deep) {
                    memcpy(w->scan->deep_dir, rel, (size_t)rn + 1); /* the first one, for the message; not entered */
                }
                w->scan->too_deep = true;
            } else {
                walk(w, path, rel, depth + 1);
            }
        } else if (S_ISREG(st.st_mode)) {
            if (w->scan->n >= FS_EXTRAS_MAX_FILES + 1) {
                w->scan->truncated = true;
            } else {
                fs_extra_file *f = &w->scan->files[w->scan->n++];
                memcpy(f->rel, rel, (size_t)rn + 1);
                f->size = (uint64_t)st.st_size;
            }
        } else if (w->scan->odd_entry[0] == '\0') {
            memcpy(w->scan->odd_entry, rel, (size_t)rn + 1); /* a link or a special entry: the plan refuses it */
        }
    }
    closedir(d);
}

static int cmp_extra(const void *a, const void *b)
{
    return strcmp(((const fs_extra_file *)a)->rel, ((const fs_extra_file *)b)->rel);
}

fs_extras_list_result fs_extras_list(const char *app_name, fs_extras_scan *scan, fs_lang lang, char *err, size_t errlen)
{
    memset(scan, 0, sizeof(*scan));
    char root[EXTRAS_SRC_MAX];
    if (snprintf(root, sizeof(root), FS_EXTRAS_DIR "/%s", app_name) >= (int)sizeof(root) / 2) {
        snprintf(err, errlen, "%s", FS_TR(lang, "Extras: the app's name is too long.", "Extras: el nombre de la app es demasiado largo."));
        return FS_EXTRAS_LIST_FAILED;
    }
    struct stat st;
    if (lstat(root, &st) != 0 || !S_ISDIR(st.st_mode)) {
        return FS_EXTRAS_LIST_ABSENT;
    }
    walk_ctx w = {scan, 0, false, "", lang};
    walk(&w, root, "", 0);
    if (w.failed) {
        snprintf(err, errlen, "%s", w.err);
        return FS_EXTRAS_LIST_FAILED;
    }
    qsort(scan->files, scan->n, sizeof(scan->files[0]), cmp_extra);
    if (scan->truncated || scan->odd_entry[0] != '\0') {
        return FS_EXTRAS_LIST_OK; /* the plan refuses it: nothing is hashed */
    }
    uint64_t total = 0;
    for (size_t i = 0; i < scan->n; i++) {
        total += scan->files[i].size;
        if (scan->files[i].size > FS_EXTRAS_MAX_FILE_BYTES || total > FS_EXTRAS_MAX_BYTES) {
            break; /* over the limit: the plan refuses it, no more reading */
        }
        char path[EXTRAS_SRC_MAX];
        uint64_t got = 0;
        if (snprintf(path, sizeof(path), "%s/%s", root, scan->files[i].rel) >= (int)sizeof(path) ||
            !hash_file(path, scan->files[i].sha256, &got) || got != scan->files[i].size) {
            snprintf(err, errlen, FS_TR(lang, "Extras: could not read %s.", "Extras: no se pudo leer %s."), path);
            return FS_EXTRAS_LIST_FAILED;
        }
    }
    return FS_EXTRAS_LIST_OK;
}

bool fs_extras_disk_state(const char *path, bool want_hash, fs_extras_disk_info *info, void *ctx)
{
    (void)ctx;
    memset(info, 0, sizeof(*info));
    struct stat st;
    if (lstat(path, &st) != 0) {
        return true; /* nothing there */
    }
    info->exists = true;
    if (S_ISDIR(st.st_mode)) {
        info->is_dir = true;
        return true;
    }
    if (!S_ISREG(st.st_mode)) {
        return false; /* a link or a special entry: cannot be told */
    }
    return !want_hash || hash_file(path, info->sha256, NULL);
}

/* After a failure: every file the run did not get to is in the log, so the log lists every file. */
static void log_not_copied(const char *app_name, const fs_extras_plan *plan, size_t from, fs_lang lang)
{
    for (size_t k = from; k < plan->n; k++) {
        if (plan->items[k].action != FS_EXTRA_SKIP) {
            fs_log(FS_TR(lang, "extras %s: %s NOT copied (stopped at the first error)", "extras %s: %s NO copiado (se paró en el primer error)"), app_name,
                   plan->items[k].target);
        }
    }
}

bool fs_extras_apply(const fs_config_t *cfg, const fs_state_t *state, const char *app_name, const fs_extras_plan *plan, bool dry_run,
                     fs_lang lang, fs_extras_apply_result *res, char *err, size_t errlen)
{
    memset(res, 0, sizeof(*res));
    res->planned = (unsigned)fs_extras_to_write(plan);
    for (size_t i = 0; i < plan->n; i++) {
        const fs_extra_item *it = &plan->items[i];
        if (it->action == FS_EXTRA_SKIP) {
            res->skipped++;
            fs_log(FS_TR(lang, "extras %s: %s is identical, skipped", "extras %s: %s es idéntico, se omite"), app_name, it->dest);
            continue;
        }
        if (dry_run) {
            const char *would = it->action == FS_EXTRA_NEW ? FS_TR(lang, "would be kept as .new", "se guardaría como .new")
                                : it->action == FS_EXTRA_REPLACE ? FS_TR(lang, "would be replaced (old kept as .bak)", "se reemplazaría (el viejo queda como .bak)")
                                                                 : FS_TR(lang, "would be written", "se escribiría");
            fs_log(FS_TR(lang, "dry-run extras %s: %s %s", "dry-run extras %s: %s %s"), app_name, it->target, would);
            continue;
        }
        const char *what = it->action == FS_EXTRA_NEW ? FS_TR(lang, "kept as .new", "guardado como .new")
                           : it->action == FS_EXTRA_REPLACE ? FS_TR(lang, "replaced", "reemplazado")
                                                            : FS_TR(lang, "written", "escrito");
        snprintf(res->failed_file, sizeof(res->failed_file), "%s", it->dest);
        /* The rules once more, right before this write. */
        fs_extras_dest_result dr = fs_extras_dest_check(cfg, state, it->dest);
        if (dr != FS_EXTRAS_DEST_OK) {
            snprintf(err, errlen, FS_TR(lang, "Extras: %s is not allowed (%s).", "Extras: %s no está permitido (%s)."), it->dest, fs_extras_dest_message(dr, lang));
            res->failed++;
            log_not_copied(app_name, plan, i, lang);
            return false;
        }
        /* And what is on the SD must still be what the plan saw: never replace bytes it did not plan for. */
        fs_extras_disk_info dnow = {0}, tnow = {0};
        if (!fs_extras_disk_state(it->dest, true, &dnow, NULL) || dnow.is_dir ||
            (it->action == FS_EXTRA_NEW && (!fs_extras_disk_state(it->target, true, &tnow, NULL) || tnow.is_dir))) {
            snprintf(err, errlen, FS_TR(lang, "Extras: could not read %s.", "Extras: no se pudo leer %s."), it->dest);
            res->failed++;
            log_not_copied(app_name, plan, i, lang);
            return false;
        }
        if (fs_extras_state_changed(it, dnow.exists, dnow.sha256, tnow.exists, tnow.sha256)) {
            snprintf(err, errlen, FS_TR(lang, "Extras: %s changed since the plan; left alone.", "Extras: %s cambió desde el plan; no se toca."), it->dest);
            res->failed++;
            log_not_copied(app_name, plan, i, lang);
            return false;
        }
        char src[EXTRAS_SRC_MAX];
        if (snprintf(src, sizeof(src), FS_EXTRAS_DIR "/%s/%s", app_name, it->dest + 6) >= (int)sizeof(src)) {
            snprintf(err, errlen, "%s", FS_TR(lang, "Extras: a path is too long.", "Extras: una ruta es demasiado larga."));
            res->failed++;
            log_not_copied(app_name, plan, i, lang);
            return false;
        }
        uint8_t *data = NULL;
        size_t len = 0;
        if (!fs_read_file(src, FS_EXTRAS_MAX_FILE_BYTES, &data, &len) || len != it->size) {
            free(data);
            snprintf(err, errlen, FS_TR(lang, "Extras: could not read %s (or it changed).", "Extras: no se pudo leer %s (o cambió)."), src);
            res->failed++;
            log_not_copied(app_name, plan, i, lang);
            return false;
        }
        fs_write_req req = {it->target, data, len, FS_KIND_FILE, it->sha256, false, lang}; /* the bytes must be the planned ones */
        char werr[220] = "";
        bool ok = fs_safe_write(&req, werr, sizeof(werr));
        free(data);
        if (!ok) {
            snprintf(err, errlen, FS_TR(lang, "Extras: %s: %s", "Extras: %s: %s"), it->target, werr);
            res->failed++;
            log_not_copied(app_name, plan, i, lang);
            return false;
        }
        fs_log(FS_TR(lang, "extras %s: %s %s", "extras %s: %s %s"), app_name, what, it->target);
        res->failed_file[0] = '\0';
        if (it->action == FS_EXTRA_NEW) {
            res->conflicts++;
        } else if (it->action == FS_EXTRA_REPLACE) {
            res->replaced++;
        } else {
            res->written++;
        }
    }
    return true;
}
