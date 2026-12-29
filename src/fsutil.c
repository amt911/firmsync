#include "core/ioreason.h"
#include "core/msgfmt.h"
#include "fsutil.h"

#include <3ds.h>
#include <errno.h>
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <dirent.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#include "core/content.h"
#include "core/ctrnand.h"
#include "core/firm.h"
#include "core/logrot.h"
#include "core/paths.h"
#include "core/writeplan.h"
#include "log.h"
#include "work.h"

bool fs_file_exists(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0 && S_ISREG(st.st_mode);
}

bool fs_read_file_ex(const char *path, size_t max_len, uint8_t **data, size_t *len, fs_io_fail *why)
{
    fs_io_fail local;
    if (why == NULL) {
        why = &local;
    }
    *why = (fs_io_fail){FS_IO_OK, 0};
    FILE *f = fopen(path, "rb");
    if (f == NULL) {
        *why = (fs_io_fail){FS_IO_SYSCALL, errno};
        return false;
    }
    bool ok = false;
    uint8_t *buf = NULL;
    if (fseek(f, 0, SEEK_END) != 0) {
        *why = (fs_io_fail){FS_IO_SYSCALL, errno};
    } else {
        long size = ftell(f);
        if (size < 0) {
            *why = (fs_io_fail){FS_IO_SYSCALL, errno};
        } else if ((size_t)size > max_len) {
            *why = (fs_io_fail){FS_IO_TOO_BIG, 0};
        } else if (fseek(f, 0, SEEK_SET) != 0) {
            *why = (fs_io_fail){FS_IO_SYSCALL, errno};
        } else {
            buf = malloc(size > 0 ? (size_t)size : 1);
            if (buf == NULL) {
                *why = (fs_io_fail){FS_IO_NO_MEMORY, 0};
            } else if ((errno = 0, fread(buf, 1, (size_t)size, f)) != (size_t)size) { /* errno cleared: only a real error leaves one */
                *why = (fs_io_fail){ferror(f) ? FS_IO_SYSCALL : FS_IO_SHORT_READ, errno};
            } else {
                ok = true;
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

bool fs_read_file(const char *path, size_t max_len, uint8_t **data, size_t *len)
{
    return fs_read_file_ex(path, max_len, data, len, NULL);
}

bool fs_make_parents_ex(const char *path, fs_io_fail *why)
{
    fs_io_fail local;
    if (why == NULL) {
        why = &local;
    }
    *why = (fs_io_fail){FS_IO_OK, 0};
    char buf[FS_PATH_MAX];
    if (fs_path_check_sd(path) != FS_PATH_OK || strlen(path) >= sizeof(buf)) {
        *why = (fs_io_fail){FS_IO_BAD_PATH, 0}; /* same path rules as fs_safe_write: no "..", no FAT-illegal names */
        return false;
    }
    strcpy(buf, path);
    /* The folder itself first: it is usually there, and each level is one more trip to the card. */
    char *last = strrchr(buf + 6, '/');
    if (last == NULL) {
        return true; /* in the root */
    }
    *last = '\0';
    if (mkdir(buf, 0777) == 0 || errno == EEXIST) {
        return true;
    }
    *last = '/';
    for (char *p = buf + 6; *p != '\0'; p++) {
        if (*p == '/') {
            *p = '\0';
            if (mkdir(buf, 0777) != 0 && errno != EEXIST) {
                *why = (fs_io_fail){FS_IO_SYSCALL, errno};
                return false;
            }
            *p = '/';
        }
    }
    return true;
}

bool fs_make_parents(const char *path)
{
    return fs_make_parents_ex(path, NULL);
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
    errno = 0; /* so a failure that sets nothing is not blamed on an old error */
    FILE *f = fopen(path, "wb");
    if (f == NULL) {
        return false;
    }
    errno = 0; /* the open worked: anything left in errno is old news */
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
    int err; /* errno of the last failed rename */
} rename_ctx;

/* One step of core/writeplan.c on the real file system. */
static bool rename_step(rename_ctx *c, const char *from, const char *to)
{
    if (rename(from, to) == 0) {
        return true;
    }
    c->err = errno;
    fs_log("ERROR rename %s -> %s: errno %d", from, to, c->err); /* the same text in both languages: a path and a code */
    return false;
}

/* One step of core/writeplan.c on the real file system. */
static bool rename_exec(fs_ws_step step, void *vctx)
{
    rename_ctx *c = vctx;
    switch (step) {
    case FS_WS_DROP_STALE_OLD:
    case FS_WS_DROP_OLD:
        remove(c->old_bak);
        return true;
    case FS_WS_BAK_TO_OLD:
        return rename_step(c, c->bak, c->old_bak);
    case FS_WS_PATH_TO_BAK:
        return rename_step(c, c->path, c->bak);
    case FS_WS_TMP_TO_PATH:
        return rename_step(c, c->tmp, c->path);
    case FS_WS_UNDO_PATH_TO_BAK:
        return rename_step(c, c->bak, c->path);
    case FS_WS_UNDO_BAK_TO_OLD:
        return rename_step(c, c->old_bak, c->bak);
    }
    return false;
}

/* The functions that write run on the main thread only: the worker (src/work.c) is for work that waits or computes. */
static bool refuse_on_worker(fs_lang lang, char *err, size_t errlen)
{
    if (!fs_work_on_worker()) {
        return false;
    }
    snprintf(err, errlen, "%s",
             FS_TR(lang, "internal error: a write was asked for outside the main thread", "error interno: se pidió escribir fuera del hilo principal"));
    fs_log("ERROR %s", err);
    return true;
}

bool fs_safe_write_ex(const fs_write_req *req, char *err, size_t errlen, bool *io_failed)
{
    bool io_fail = false; /* set once the SD is touched: every failure after that point is the SD's */
    if (io_failed != NULL) {
        *io_failed = false;
    }
    if (refuse_on_worker(req->lang, err, errlen)) {
        return false;
    }
    char tmp[FS_PATH_MAX + 8], bak[FS_PATH_MAX + 8], old_bak[FS_PATH_MAX + 12];
    char new_hex[FS_SHA256_HEX_SIZE], old_hex[FS_SHA256_HEX_SIZE] = "-";
    uint8_t digest[FS_SHA256_SIZE];
    bool ok = false, keep_tmp = false;

    /* 1. Validate before touching anything. */
    fs_path_result pr = fs_path_check_sd(req->path);
    if (pr != FS_PATH_OK) {
        snprintf(err, errlen, "%s%s",
                 req->path[0] == '/' ? FS_TR(req->lang, "A CTRNAND path cannot be written as an SD file. ", "Una ruta de CTRNAND no se puede escribir como archivo de la SD. ") : "",
                 fs_path_result_message(pr, req->lang));
        fs_log(FS_TR(req->lang, "NOT WRITTEN %s: %s", "NO ESCRITO %s: %s"), req->path, err); /* nothing was touched */
        return false;
    }
    snprintf(tmp, sizeof(tmp), "%s.tmp", req->path);
    snprintf(bak, sizeof(bak), "%s.bak", req->path);
    snprintf(old_bak, sizeof(old_bak), "%s.bak.old", req->path);
    if (fs_path_check_sd(tmp) != FS_PATH_OK || fs_path_check_sd(bak) != FS_PATH_OK ||
        fs_path_check_sd(old_bak) != FS_PATH_OK) {
        snprintf(err, errlen, "%s", fs_path_result_message(FS_PATH_TOO_LONG, req->lang));
        fs_log(FS_TR(req->lang, "NOT WRITTEN %s: %s", "NO ESCRITO %s: %s"), req->path, err); /* nothing was touched */
        return false;
    }
    if (!content_ok(req->kind, req->data, req->len, req->lang, err, errlen)) {
        fs_log(FS_TR(req->lang, "NOT WRITTEN %s: %s", "NO ESCRITO %s: %s"), req->path, err); /* nothing was touched */
        return false;
    }
    fs_sha256(req->data, req->len, digest);
    fs_sha256_to_hex(digest, new_hex);
    if (req->expected != NULL && memcmp(digest, req->expected, FS_SHA256_SIZE) != 0) {
        snprintf(err, errlen, "%s",
                 FS_TR(req->lang, "The SHA-256 does not match the expected one: corrupt file.", "El SHA-256 no coincide con el esperado: archivo corrupto."));
        fs_log(FS_TR(req->lang, "NOT WRITTEN %s: %s", "NO ESCRITO %s: %s"), req->path, err); /* nothing was touched */
        return false;
    }
    /* Parent folders are created even under dry_run: a dry run does everything but the final rename (it writes and verifies
     * <path>.tmp, which needs the folder), so it can leave EMPTY folders such as config/ssl/ behind; never a file. */
    fs_io_fail io;
    if (!fs_make_parents_ex(req->path, &io)) {
        char reason[48], shown[FS_MSG_PATH_MAX];
        fs_io_fail_text(&io, req->lang, reason, sizeof(reason));
        fs_msg_short_path(req->path, shown, sizeof(shown)); /* the full path is in the NOT WRITTEN line below */
        snprintf(err, errlen, FS_TR(req->lang, "Could not create the folder for %s (%s). Is the SD card full or locked?", "No se pudo crear la carpeta de %s (%s). ¿La SD está llena o bloqueada?"), shown, reason);
        if (io_failed != NULL) {
            *io_failed = true;
        }
        fs_log(FS_TR(req->lang, "NOT WRITTEN %s: %s", "NO ESCRITO %s: %s"), req->path, err); /* nothing was touched */
        return false;
    }

    /* 2. Nothing may interrupt from here on. */
    bool home_was = aptIsHomeAllowed(), sleep_was = aptIsSleepAllowed();
    aptSetHomeAllowed(false);
    aptSetSleepAllowed(false);
    io_fail = true;

    /* 3. Write the temporary file. */
    if (!write_all(tmp, req->data, req->len)) {
        fs_io_fail wf = {FS_IO_SYSCALL, errno};
        char reason[48], shown[FS_MSG_PATH_MAX];
        fs_io_fail_text(&wf, req->lang, reason, sizeof(reason));
        fs_msg_short_path(tmp, shown, sizeof(shown));
        snprintf(err, errlen, FS_TR(req->lang, "Could not write %s (%s). Is the SD card full or locked?", "No se pudo escribir %s (%s). ¿La SD está llena o bloqueada?"), shown, reason);
        goto out_remove_tmp;
    }

    /* 4. Read it back and compare. */
    uint8_t *back = NULL;
    size_t back_len = 0;
    fs_io_fail rb;
    if (!fs_read_file_ex(tmp, req->len, &back, &back_len, &rb)) {
        char reason[48], shown[FS_MSG_PATH_MAX];
        fs_io_fail_text(&rb, req->lang, reason, sizeof(reason));
        fs_msg_short_path(tmp, shown, sizeof(shown));
        snprintf(err, errlen, FS_TR(req->lang, "Could not read %s back (%s). The SD card may be faulty.", "No se pudo releer %s (%s). Puede que la SD falle."), shown, reason);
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
    rename_ctx rc = {req->path, tmp, bak, old_bak, 0};
    fs_ws_result wr = fs_writeplan_run(target_exists, target_exists && fs_file_exists(bak), rename_exec, &rc);
    if (wr.status != FS_WS_OK) {
        if (wr.status == FS_WS_STRANDED) {
            /* The file is MISSING and the user must act: the verified new file stays as .tmp, the old one is .bak. */
            keep_tmp = true;
            fs_msg_stopped(req->lang, req->path, tmp, bak, err, errlen); /* the full paths are in the log line below */
            fs_log(fs_msg_stopped_log_fmt(req->lang), req->path, bak, tmp); /* all three paths in full: the screen shows them shortened */
        } else {
            if (wr.status == FS_WS_OLD_BAK_LOST) {
                fs_log(FS_TR(req->lang, "ERROR: the previous backup stays as %s", "ERROR: la copia anterior queda como %s"), old_bak);
            }
            fs_io_fail rf = {FS_IO_SYSCALL, rc.err};
            char reason[48], shown[FS_MSG_PATH_MAX];
            fs_io_fail_text(&rf, req->lang, reason, sizeof(reason)); /* errno 0 reads "unknown error" */
            if (wr.failed == FS_WS_TMP_TO_PATH) {
                fs_msg_short_path(req->path, shown, sizeof(shown));
                snprintf(err, errlen, FS_TR(req->lang, "Could not put %s in place (%s); the old file is kept.", "No se pudo colocar %s (%s); se conserva el archivo anterior."), shown, reason);
            } else {
                fs_msg_short_path(bak, shown, sizeof(shown));
                snprintf(err, errlen, FS_TR(req->lang, "Could not keep the backup %s (%s); nothing was replaced.", "No se pudo guardar la copia %s (%s); no se reemplazó nada."), shown, reason);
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

/* The SD card is slow per write, not per byte, and stdio's own buffer is 1 KiB here: each 16 KiB piece of a download made two writes. */
#define CHUNK_BUFFER (256u * 1024u)

struct fs_chunk_writer {
    FILE *f;
    char *buf; /* the file's stdio buffer: freed after fclose; NULL = stdio's own, only slower */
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
    w->buf = memalign(0x1000, CHUNK_BUFFER);
    if (w->buf != NULL && setvbuf(w->f, w->buf, _IOFBF, CHUNK_BUFFER) != 0) {
        free(w->buf);
        w->buf = NULL;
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
    free(w->buf);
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
    if (refuse_on_worker(req->lang, err, errlen)) {
        return false;
    }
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
    /* The SD title database (title.db + import.db) normally exists, and creating it again without overwrite fails
     * (0xC8A0802D on the user's console; Azahar accepts it). FBI never creates it. So: ask AM whether it is available
     * (3dbrew: AM:QueryAvailableTitleDatabase wraps AMPXI:ReloadDBS, which also reloads it) and create it only when it
     * is not. Never with overwrite = true: that would recreate the database and drop every installed SD title. */
    bool db_available = false;
    rc = AM_QueryAvailableExternalTitleDatabase(&db_available);
    if (R_FAILED(rc)) {
        am_fail(req, res, err, errlen, "AM_QueryAvailableExternalTitleDatabase", rc);
        res->needs_reinstall = false;
        goto out;
    }
    if (!db_available) {
        rc = AM_InitializeExternalTitleDatabase(false);
        fs_log(FS_TR(req->lang, "CIA %s: the SD title database was missing; creating it returned 0x%08lX", "CIA %s: faltaba la base de datos de títulos de la SD; crearla devolvió 0x%08lX"),
               hex, (unsigned long)rc);
        if (R_FAILED(rc)) {
            am_fail(req, res, err, errlen, "AM_InitializeExternalTitleDatabase", rc);
            res->needs_reinstall = false;
            goto out;
        }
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

/* Sorts a finished listing and hashes it (<root>/<rel> of each file, one at a time, streamed) while each file is within
 * FS_EXTRAS_MAX_FILE_BYTES and the total within FS_EXTRAS_MAX_BYTES; a listing the plan refuses is not read. Shared by the extras
 * listing and the SD listing of kept paths. */
static fs_extras_list_result finish_listing(fs_extras_scan *scan, const char *root, fs_lang lang, char *err, size_t errlen)
{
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
    return finish_listing(scan, root, lang, err, errlen);
}

/* The SD side of the kept settings: every kept file and every file below a kept folder, lstat, bounded and hashed like the extras
 * listing (rel below the SD root, the same walker). Folders count their depth from the SD root, as the extras mirror it. */
fs_extras_list_result fs_keep_list_sd(const fs_app_entry_t *a, fs_extras_scan *scan, fs_lang lang, char *err, size_t errlen)
{
    memset(scan, 0, sizeof(*scan));
    bool any = false;
    walk_ctx w = {scan, 0, false, "", lang};
    for (size_t k = 0; k < a->nkeep && !w.failed; k++) {
        char rel[FS_EXTRAS_REL_MAX], path[EXTRAS_SRC_MAX];
        size_t rl = strlen(a->keep[k]);
        bool folder = rl > 0 && a->keep[k][rl - 1] == '/';
        if (folder) {
            rl--;
        }
        if (rl == 0 || rl >= sizeof(rel)) {
            snprintf(err, errlen, "%s", FS_TR(lang, "Kept settings: a path is too long.", "Ajustes guardados: una ruta es demasiado larga."));
            return FS_EXTRAS_LIST_FAILED;
        }
        memcpy(rel, a->keep[k], rl);
        rel[rl] = '\0';
        unsigned comps = 1;
        for (size_t i = 0; i < rl; i++) {
            comps += rel[i] == '/';
        }
        if (snprintf(path, sizeof(path), "sdmc:/%s", rel) >= (int)sizeof(path)) {
            snprintf(err, errlen, "%s", FS_TR(lang, "Kept settings: a path is too long.", "Ajustes guardados: una ruta es demasiado larga."));
            return FS_EXTRAS_LIST_FAILED;
        }
        struct stat st;
        if (lstat(path, &st) != 0) {
            continue; /* absent: nothing to keep */
        }
        any = true;
        if (folder && S_ISDIR(st.st_mode)) {
            if (comps > FS_EXTRAS_MAX_DEPTH) {
                if (!scan->too_deep) {
                    memcpy(scan->deep_dir, rel, rl + 1);
                }
                scan->too_deep = true;
            } else {
                walk(&w, path, rel, comps);
            }
        } else if (!folder && S_ISREG(st.st_mode)) {
            if (comps - 1 > FS_EXTRAS_MAX_DEPTH) {
                if (!scan->too_deep) {
                    memcpy(scan->deep_dir, rel, rl + 1);
                }
                scan->too_deep = true;
            } else if (scan->n >= FS_EXTRAS_MAX_FILES + 1) {
                scan->truncated = true;
            } else {
                fs_extra_file *f = &scan->files[scan->n++];
                memcpy(f->rel, rel, rl + 1);
                f->size = (uint64_t)st.st_size;
            }
        } else if (scan->odd_entry[0] == '\0') {
            memcpy(scan->odd_entry, rel, rl + 1); /* a folder where a file is kept, a file where a folder is, a link: never written over */
        }
    }
    if (w.failed) {
        snprintf(err, errlen, "%s", w.err);
        return FS_EXTRAS_LIST_FAILED;
    }
    if (!any) {
        return FS_EXTRAS_LIST_ABSENT;
    }
    return finish_listing(scan, "sdmc:", lang, err, errlen);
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

void fs_files_in_folder(const char *const *paths, size_t n, bool *found)
{
    memset(found, 0, n * sizeof(*found));
    char dir[FS_PATH_MAX];
    const char *slash = n > 0 ? strrchr(paths[0], '/') : NULL;
    if (slash == NULL || (size_t)(slash - paths[0]) + 2 > sizeof(dir)) {
        return;
    }
    const size_t skip = (size_t)(slash - paths[0]) + 1;
    const size_t dirlen = paths[0][skip - 2] == ':' ? skip : skip - 1; /* the '/' only for the root, "sdmc:/" */
    memcpy(dir, paths[0], dirlen);
    dir[dirlen] = '\0';
    DIR *d = opendir(dir);
    if (d == NULL) {
        return;
    }
    const struct dirent *e;
    while ((e = readdir(d)) != NULL) {
        for (size_t i = 0; i < n && e->d_type == DT_REG; i++) {
            if (strcasecmp(e->d_name, paths[i] + skip) == 0) {
                found[i] = true;
                break;
            }
        }
    }
    closedir(d);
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

/* The extras of an app: files under FS_EXTRAS_DIR/<app>/. */
static bool load_extras_file(const fs_extra_item *it, uint8_t **data, size_t *len, fs_lang lang, char *err, size_t errlen, void *ctx)
{
    const char *app_name = ctx;
    char src[EXTRAS_SRC_MAX];
    if (snprintf(src, sizeof(src), FS_EXTRAS_DIR "/%s/%s", app_name, it->dest + 6) >= (int)sizeof(src)) {
        snprintf(err, errlen, "%s", FS_TR(lang, "Extras: a path is too long.", "Extras: una ruta es demasiado larga."));
        return false;
    }
    if (!fs_read_file(src, FS_EXTRAS_MAX_FILE_BYTES, data, len) || *len != it->size) {
        free(*data);
        *data = NULL;
        snprintf(err, errlen, FS_TR(lang, "Extras: could not read %s (or it changed).", "Extras: no se pudo leer %s (o cambió)."), src);
        return false;
    }
    return true;
}

bool fs_extras_apply(const fs_config_t *cfg, const fs_state_t *state, const char *app_name, const fs_extras_plan *plan, bool dry_run,
                     fs_lang lang, fs_extras_apply_result *res, char *err, size_t errlen)
{
    return fs_extras_apply_from(cfg, state, app_name, plan, dry_run, lang, load_extras_file, (void *)app_name, NULL, NULL, res, err, errlen);
}

bool fs_extras_apply_from(const fs_config_t *cfg, const fs_state_t *state, const char *app_name, const fs_extras_plan *plan, bool dry_run,
                          fs_lang lang, fs_extras_load_fn load, void *load_ctx, fs_extras_step_fn step, void *step_ctx, fs_extras_apply_result *res,
                          char *err, size_t errlen)
{
    memset(res, 0, sizeof(*res));
    const bool each = plan->n <= FS_EXTRAS_MAX_FILES; /* over that, only the safe write's own line per file: the log keeps 256 KiB */
    res->planned = (unsigned)fs_extras_to_write(plan);
    for (size_t i = 0; i < plan->n; i++) {
        const fs_extra_item *it = &plan->items[i];
        if (step != NULL && !step(step_ctx, i, plan->n)) {
            snprintf(err, errlen, "%s", FS_TR(lang, "Extras: stopped, the app is closing.", "Extras: parado, la app se está cerrando."));
            res->failed++;
            log_not_copied(app_name, plan, i, lang);
            return false;
        }
        if (it->action == FS_EXTRA_SKIP) {
            res->skipped++;
            if (each)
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
        /* The rules once more, right before this write, and the SD must still be what the plan saw. */
        fs_extras_dest_result dr = FS_EXTRAS_DEST_OK;
        fs_extras_pre_result pre = fs_extras_prewrite(cfg, state, it, fs_extras_disk_state, NULL, &dr);
        if (pre != FS_EXTRAS_PRE_OK) {
            if (pre == FS_EXTRAS_PRE_FORBIDDEN) {
                snprintf(err, errlen, FS_TR(lang, "Extras: %s is not allowed (%s).", "Extras: %s no está permitido (%s)."), it->dest, fs_extras_dest_message(dr, lang));
            } else if (pre == FS_EXTRAS_PRE_UNREADABLE) {
                snprintf(err, errlen, FS_TR(lang, "Extras: could not read %s.", "Extras: no se pudo leer %s."), it->dest);
            } else {
                snprintf(err, errlen, FS_TR(lang, "Extras: %s changed since the plan; left alone.", "Extras: %s cambió desde el plan; no se toca."), it->dest);
            }
            res->failed++;
            log_not_copied(app_name, plan, i, lang);
            return false;
        }
        uint8_t *data = NULL;
        size_t len = 0;
        if (!load(it, &data, &len, lang, err, errlen, load_ctx)) {
            res->failed++;
            log_not_copied(app_name, plan, i, lang);
            return false;
        }
        fs_write_req req = {it->target, data, len, it->payload ? FS_KIND_FIRM : FS_KIND_FILE, it->sha256, false, lang}; /* the bytes must be the planned ones */
        char werr[220] = "";
        bool ok = fs_safe_write(&req, werr, sizeof(werr));
        free(data);
        if (!ok) {
            snprintf(err, errlen, FS_TR(lang, "Extras: %s: %s", "Extras: %s: %s"), it->target, werr);
            res->failed++;
            log_not_copied(app_name, plan, i, lang);
            return false;
        }
        if (each)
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

/* ---- kept settings: SD <-> extras/<section>/ ---- */

typedef struct {
    bool exists;
    uint64_t size;
    const uint8_t *sha;
} keep_side;

/* Right before a write: `path` is still what the plan saw (absent, or a regular file with this SHA-256). */
static bool keep_side_is(const char *path, const keep_side *want)
{
    fs_extras_disk_info info;
    if (!fs_extras_disk_state(path, want->exists, &info, NULL) || info.is_dir || info.exists != want->exists) {
        return false;
    }
    return !want->exists || memcmp(info.sha256, want->sha, FS_SHA256_SIZE) == 0;
}

bool fs_keep_apply(const fs_config_t *cfg, const fs_state_t *st, size_t app, const fs_keep_plan *plan, fs_keep_choice choice, bool dry_run,
                   fs_lang lang, fs_keep_apply_result *res, bool done[FS_EXTRAS_MAX_FILES], char *err, size_t errlen)
{
    memset(res, 0, sizeof(*res));
    const char *section = cfg->apps[app].name;
    for (size_t k = 0; k < plan->n; k++) {
        const fs_keep_item *it = &plan->items[k];
        done[k] = false;
        if (it->action == FS_KEEP_CONFLICT && choice == FS_KEEP_CHOICE_NONE) {
            fs_log(FS_TR(lang, "keep %s: conflict left for the user %s", "keep %s: conflicto dejado al usuario %s"), section, it->rel);
            continue;
        }
        fs_keep_action act = fs_keep_effective_action(it->action, choice);
        if (act != FS_KEEP_SAVE && act != FS_KEEP_APPLY) {
            continue; /* NONE and SAME write nothing */
        }
        bool save = act == FS_KEEP_SAVE;
        char sd[EXTRAS_SRC_MAX], ex[EXTRAS_SRC_MAX];
        if (snprintf(sd, sizeof(sd), "sdmc:/%s", it->rel) >= (int)sizeof(sd) ||
            snprintf(ex, sizeof(ex), FS_EXTRAS_DIR "/%s/%s", section, it->rel) >= FS_PATH_MAX) { /* a target must fit the paths' limit */
            snprintf(err, errlen, "%s", FS_TR(lang, "Kept settings: a path is too long.", "Ajustes guardados: una ruta es demasiado larga."));
            res->failed++;
            return false;
        }
        const char *src = save ? sd : ex, *dst = save ? ex : sd;
        if (strlen(dst) >= sizeof(res->failed_file)) {
            snprintf(err, errlen, "%s", FS_TR(lang, "Kept settings: a path is too long.", "Ajustes guardados: una ruta es demasiado larga."));
            res->failed++;
            return false;
        }
        keep_side from = save ? (keep_side){it->s_exists, it->s_size, it->s_sha} : (keep_side){it->e_exists, it->e_size, it->e_sha};
        keep_side to = save ? (keep_side){it->e_exists, it->e_size, it->e_sha} : (keep_side){it->s_exists, it->s_size, it->s_sha};
        snprintf(res->failed_file, sizeof(res->failed_file), "%s", dst);
        /* The target rules once more, and both sides must still be as the plan saw them. */
        bool allowed = save ? fs_keep_extras_target_ok(cfg, app, dst) : fs_extras_dest_check(cfg, st, dst) == FS_EXTRAS_DEST_OK;
        if (!allowed) {
            snprintf(err, errlen, FS_TR(lang, "Kept settings: %s is not allowed.", "Ajustes guardados: %s no está permitido."), dst);
            res->failed++;
            return false;
        }
        if (!from.exists || !keep_side_is(src, &from) || !keep_side_is(dst, &to)) {
            snprintf(err, errlen, FS_TR(lang, "Kept settings: %s changed since the plan; left alone.", "Ajustes guardados: %s cambió desde el plan; no se toca."), it->rel);
            res->failed++;
            return false;
        }
        uint8_t *data = NULL;
        size_t len = 0;
        uint8_t sha[FS_SHA256_SIZE];
        if (!fs_read_file(src, FS_EXTRAS_MAX_FILE_BYTES, &data, &len)) {
            snprintf(err, errlen, FS_TR(lang, "Kept settings: could not read %s.", "Ajustes guardados: no se pudo leer %s."), src);
            res->failed++;
            return false;
        }
        fs_sha256(data, len, sha);
        if (len != from.size || memcmp(sha, from.sha, FS_SHA256_SIZE) != 0) {
            free(data);
            snprintf(err, errlen, FS_TR(lang, "Kept settings: %s changed since the plan; left alone.", "Ajustes guardados: %s cambió desde el plan; no se toca."), src);
            res->failed++;
            return false;
        }
        if (dry_run) { /* the checks above are read-only; nothing is created or written */
            free(data);
            fs_log(FS_TR(lang, "keep %s: would %s %s", "keep %s: se %s %s"), section, save ? FS_TR(lang, "save", "guardaría") : FS_TR(lang, "apply", "aplicaría"), it->rel);
            res->failed_file[0] = '\0';
            continue;
        }
        if (!fs_make_parents(dst)) {
            free(data);
            snprintf(err, errlen, FS_TR(lang, "Kept settings: could not create the folder for %s.", "Ajustes guardados: no se pudo crear la carpeta de %s."), dst);
            res->failed++;
            return false;
        }
        fs_write_req req = {dst, data, len, FS_KIND_FILE, sha, false, lang}; /* the bytes must be the planned ones */
        char werr[220] = "";
        bool ok = fs_safe_write(&req, werr, sizeof(werr));
        free(data);
        if (!ok) {
            snprintf(err, errlen, FS_TR(lang, "Kept settings: %s: %s", "Ajustes guardados: %s: %s"), dst, werr);
            res->failed++;
            return false;
        }
        fs_log(FS_TR(lang, "keep %s: %s %s", "keep %s: %s %s"), section, save ? FS_TR(lang, "saved", "guardado") : FS_TR(lang, "applied", "aplicado"), it->rel);
        res->failed_file[0] = '\0';
        done[k] = true;
        if (save) {
            res->saved++;
        } else {
            res->applied++;
        }
    }
    return true;
}

/* ===== CTRNAND (milestone 6) ============================================================================== */
/* Everything that touches the NAND is here. The paths come from core/ctrnand.c, never built by hand. The archive is opened
 * for one operation and closed on every path out of it; every Result is checked and a failure is logged with its code. */

#define NAND_CHUNK (64u * 1024u)

static void nand_log_rc(fs_lang lang, const char *what, const char *path, Result rc)
{
    fs_log(FS_TR(lang, "ERROR CTRNAND %s %s: 0x%08lX", "ERROR CTRNAND %s %s: 0x%08lX"), what, path, (unsigned long)rc);
}

static Result nand_open_archive(FS_Archive *out)
{
    FS_Archive arch = 0;
    Result rc = FSUSER_OpenArchive(&arch, ARCHIVE_NAND_CTR_FS, fsMakePath(PATH_EMPTY, ""));
    if (R_SUCCEEDED(rc)) {
        *out = arch;
    }
    return rc;
}

static void nand_close_archive(FS_Archive arch, fs_lang lang)
{
    Result rc = FSUSER_CloseArchive(arch);
    if (R_FAILED(rc)) {
        nand_log_rc(lang, "close archive", "", rc);
    }
}

static void nand_close_file(Handle h, const char *path, fs_lang lang)
{
    Result rc = FSFILE_Close(h);
    if (R_FAILED(rc)) {
        nand_log_rc(lang, "close", path, rc);
    }
}

typedef struct {
    bool open_ok;
    bool hashed;
    Result rc; /* of the first call that failed, 0 when none */
    uint8_t hash[FS_SHA256_SIZE];
    uint64_t size;
} nand_hash_res;

/* Opens `path` read-only and hashes it in 64 KiB chunks: its size never counts against memory. */
static void nand_hash(FS_Archive arch, const char *path, fs_lang lang, nand_hash_res *r)
{
    memset(r, 0, sizeof(*r));
    Handle h = 0;
    r->rc = FSUSER_OpenFile(&h, arch, fsMakePath(PATH_ASCII, path), FS_OPEN_READ, 0);
    if (R_FAILED(r->rc)) {
        if ((uint32_t)r->rc != FS_CN_RESULT_NOT_FOUND) { /* an absent file is an answer, not an error */
            nand_log_rc(lang, "open", path, r->rc);
        }
        return;
    }
    r->open_ok = true;
    uint8_t *buf = malloc(NAND_CHUNK);
    u64 size = 0;
    if (buf == NULL) {
        r->rc = (Result)FS_NAND_ERR_NO_MEMORY;
        fs_log(FS_TR(lang, "ERROR CTRNAND read %s: out of memory", "ERROR CTRNAND lectura %s: sin memoria"), path);
    } else if (R_FAILED(r->rc = FSFILE_GetSize(h, &size))) {
        nand_log_rc(lang, "size", path, r->rc);
    } else {
        fs_sha256_ctx c;
        fs_sha256_init(&c);
        uint64_t off = 0;
        bool ok = true;
        while (ok && off < size) {
            u32 want = size - off < NAND_CHUNK ? (u32)(size - off) : NAND_CHUNK, got = 0;
            r->rc = FSFILE_Read(h, &got, off, buf, want);
            if (R_FAILED(r->rc)) {
                nand_log_rc(lang, "read", path, r->rc);
                ok = false;
            } else if (got != want) {
                r->rc = (Result)FS_NAND_ERR_SHORT_READ;
                fs_log(FS_TR(lang, "ERROR CTRNAND read %s: short read at %llu", "ERROR CTRNAND lectura %s: lectura corta en %llu"), path, (unsigned long long)off);
                ok = false;
            } else {
                fs_sha256_update(&c, buf, got);
                off += got;
            }
        }
        if (ok) {
            fs_sha256_final(&c, r->hash);
            r->size = size;
            r->hashed = true;
        }
    }
    free(buf);
    nand_close_file(h, path, lang);
}

static void nand_ctr_from(const nand_hash_res *r, fs_cn_ctr *ctr, uint32_t *code)
{
    ctr->read = fs_cn_read_class(r->open_ok, r->rc, r->hashed);
    ctr->size = 0;
    memset(ctr->hash, 0, sizeof(ctr->hash));
    if (ctr->read == FS_CN_READ_OK) {
        memcpy(ctr->hash, r->hash, sizeof(ctr->hash));
        ctr->size = r->size;
    }
    if (code != NULL) {
        *code = ctr->read == FS_CN_READ_OK ? 0 : (r->rc != 0 ? (uint32_t)r->rc : FS_NAND_ERR_UNKNOWN);
    }
}

void fs_nand_read(fs_cn_comp comp, const char *path, fs_cn_ctr *ctr, uint32_t *code)
{
    memset(ctr, 0, sizeof(*ctr));
    ctr->read = FS_CN_READ_FAILED;
    if (code != NULL) {
        *code = 0;
    }
    if (fs_cn_dest_check(comp, path) != FS_PATH_OK) {
        return;
    }
    FS_Archive arch = 0;
    Result rc = nand_open_archive(&arch);
    if (R_FAILED(rc)) {
        nand_log_rc(FS_LANG_EN, "open archive", "", rc);
        if (code != NULL) {
            *code = (uint32_t)rc;
        }
        return;
    }
    nand_hash_res r;
    nand_hash(arch, path, FS_LANG_EN, &r);
    nand_close_archive(arch, FS_LANG_EN);
    nand_ctr_from(&r, ctr, code);
}

bool fs_nand_free_bytes(uint64_t *free_bytes, uint32_t *code)
{
    FS_ArchiveResource res;
    Result rc = FSUSER_GetArchiveResource(&res, SYSTEM_MEDIATYPE_CTR_NAND);
    if (code != NULL) {
        *code = (uint32_t)rc;
    }
    if (R_FAILED(rc)) {
        nand_log_rc(FS_LANG_EN, "free space", "", rc);
        return false;
    }
    *free_bytes = (uint64_t)res.freeClusters * res.clusterSize;
    return true;
}

static void cn_sd_fill(fs_cn_comp comp, const uint8_t *data, size_t len, fs_cn_sd *sd)
{
    const char *prefix = comp == FS_CN_LUMA ? "Luma3DS v" : "GodMode9 v";
    memset(sd, 0, sizeof(*sd));
    sd->present = true;
    fs_sha256(data, len, sd->hash);
    sd->size = len;
    sd->firm = fs_firm_validate(data, len, NULL);
    sd->recognised = fs_find_marker(data, len, prefix);
    sd->version_known = fs_find_version_after(data, len, prefix, &sd->version);
}

void fs_cn_read_sd(fs_cn_comp comp, const char *sd_path, fs_cn_sd *sd)
{
    memset(sd, 0, sizeof(*sd));
    uint8_t *data = NULL;
    size_t len = 0;
    if (fs_read_file(sd_path, FS_FIRM_MAX_SIZE, &data, &len)) {
        cn_sd_fill(comp, data, len, sd);
        free(data);
    } else if (fs_file_exists(sd_path)) { /* there, but too big or unreadable: present and not a FIRM */
        sd->present = true;
        sd->firm = FS_FIRM_ERR_SIZE;
    }
}

typedef struct {
    FS_Archive arch;
    const char *path, *tmp, *bak, *old_bak;
    fs_lang lang;
} nand_ctx;

static bool nand_rename(const nand_ctx *c, const char *from, const char *to)
{
    Result rc = FSUSER_RenameFile(c->arch, fsMakePath(PATH_ASCII, from), c->arch, fsMakePath(PATH_ASCII, to));
    if (R_FAILED(rc)) {
        fs_log(FS_TR(c->lang, "ERROR CTRNAND rename %s -> %s: 0x%08lX", "ERROR CTRNAND renombrar %s -> %s: 0x%08lX"), from, to, (unsigned long)rc);
        return false;
    }
    return true;
}

static bool nand_delete(const nand_ctx *c, const char *path)
{
    Result rc = FSUSER_DeleteFile(c->arch, fsMakePath(PATH_ASCII, path));
    if (R_FAILED(rc) && (uint32_t)rc != FS_CN_RESULT_NOT_FOUND) {
        nand_log_rc(c->lang, "delete", path, rc);
    }
    return R_SUCCEEDED(rc);
}

/* One step of core/writeplan.c on CTRNAND. */
static bool nand_exec(fs_ws_step step, void *vctx)
{
    const nand_ctx *c = vctx;
    switch (step) {
    case FS_WS_DROP_STALE_OLD:
    case FS_WS_DROP_OLD:
        nand_delete(c, c->old_bak); /* a cleanup: its failure is logged and ignored */
        return true;
    case FS_WS_BAK_TO_OLD:
        return nand_rename(c, c->bak, c->old_bak);
    case FS_WS_PATH_TO_BAK:
        return nand_rename(c, c->path, c->bak);
    case FS_WS_TMP_TO_PATH:
        return nand_rename(c, c->tmp, c->path);
    case FS_WS_UNDO_PATH_TO_BAK:
        return nand_rename(c, c->bak, c->path);
    case FS_WS_UNDO_BAK_TO_OLD:
        return nand_rename(c, c->old_bak, c->bak);
    }
    return false;
}

/* Does `path` exist? False (answer unknown) unless the open worked or failed with "not found". */
static bool nand_exists(const nand_ctx *c, const char *path, bool *exists)
{
    Handle h = 0;
    Result rc = FSUSER_OpenFile(&h, c->arch, fsMakePath(PATH_ASCII, path), FS_OPEN_READ, 0);
    if (R_SUCCEEDED(rc)) {
        nand_close_file(h, path, c->lang);
        *exists = true;
        return true;
    }
    if ((uint32_t)rc == FS_CN_RESULT_NOT_FOUND) {
        *exists = false;
        return true;
    }
    nand_log_rc(c->lang, "open", path, rc);
    return false;
}

/* Does the directory exist? Read-only. False (answer unknown) unless the open worked or failed with "not found". */
static bool nand_dir_exists(const nand_ctx *c, const char *path, bool *exists)
{
    Handle h = 0;
    Result rc = FSUSER_OpenDirectory(&h, c->arch, fsMakePath(PATH_ASCII, path));
    if (R_SUCCEEDED(rc)) {
        Result crc = FSDIR_Close(h);
        if (R_FAILED(crc)) {
            nand_log_rc(c->lang, "close folder", path, crc);
        }
        *exists = true;
        return true;
    }
    if ((uint32_t)rc == FS_CN_RESULT_NOT_FOUND) {
        *exists = false;
        return true;
    }
    nand_log_rc(c->lang, "open folder", path, rc);
    return false;
}

/* Creates <tmp> of `len` bytes and writes `data` in flushed chunks. */
static bool nand_write_tmp(const nand_ctx *c, const uint8_t *data, size_t len)
{
    Result rc = FSUSER_CreateFile(c->arch, fsMakePath(PATH_ASCII, c->tmp), 0, len);
    if (R_FAILED(rc)) {
        nand_log_rc(c->lang, "create", c->tmp, rc);
        return false;
    }
    Handle h = 0;
    rc = FSUSER_OpenFile(&h, c->arch, fsMakePath(PATH_ASCII, c->tmp), FS_OPEN_WRITE, 0);
    if (R_FAILED(rc)) {
        nand_log_rc(c->lang, "open for writing", c->tmp, rc);
        return false;
    }
    bool ok = true;
    for (size_t off = 0; ok && off < len;) {
        u32 want = len - off < NAND_CHUNK ? (u32)(len - off) : NAND_CHUNK, put = 0;
        rc = FSFILE_Write(h, &put, off, data + off, want, FS_WRITE_FLUSH);
        if (R_FAILED(rc) || put != want) {
            nand_log_rc(c->lang, "write", c->tmp, R_FAILED(rc) ? rc : (Result)put);
            ok = false;
        }
        off += want;
    }
    nand_close_file(h, c->tmp, c->lang);
    return ok;
}

/* Builds what the sync looks like NOW: the SD file from `sd`, CTRNAND read again, space, and the app's part. */
static void nand_now(const fs_nand_req *req, const nand_ctx *c, const fs_cn_sd *sd, fs_cn_input *now)
{
    memset(now, 0, sizeof(*now));
    now->comp = req->planned->comp;
    memcpy(now->dest, req->planned->dest, sizeof(now->dest));
    now->sync_enabled = req->planned->sync_enabled;
    now->min_battery_percent = req->planned->min_battery_percent;
    now->sd = *sd;
    nand_hash_res r;
    nand_hash(c->arch, req->dest, req->lang, &r);
    nand_ctr_from(&r, &now->ctr, NULL);
    uint32_t code = 0;
    now->free_known = fs_nand_free_bytes(&now->free_bytes, &code);
    if (req->env != NULL) {
        req->env(now, req->env_ctx);
    }
}

fs_cn_outcome fs_nand_sync(const fs_nand_req *req, uint8_t new_hash[FS_SHA256_SIZE], fs_cn_hint *hint, char *err, size_t errlen)
{
    fs_lang lang = req->lang;
    fs_cn_outcome outcome = FS_CN_O_FAILED;
    char tmp[FS_PATH_MAX], bak[FS_PATH_MAX], old_bak[FS_PATH_MAX], parent[FS_PATH_MAX];
    uint8_t *data = NULL;
    size_t len = 0;
    bool arch_open = false;
    nand_ctx c = {0, req->dest, tmp, bak, old_bak, lang};
    err[0] = '\0';
    *hint = FS_CN_HINT_STRANDED;
    memset(new_hash, 0, FS_SHA256_SIZE);
    if (refuse_on_worker(lang, err, errlen)) {
        return outcome;
    }

    /* 1. Only whitelisted names, and only the ones the user confirmed. */
    if (fs_cn_dest_check(req->comp, req->dest) != FS_PATH_OK || req->planned->comp != req->comp ||
        strcmp(req->planned->dest, req->dest) != 0 || !fs_cn_sibling(req->comp, req->dest, FS_CN_TMP, tmp, sizeof(tmp)) ||
        !fs_cn_sibling(req->comp, req->dest, FS_CN_BAK, bak, sizeof(bak)) ||
        !fs_cn_sibling(req->comp, req->dest, FS_CN_BAK_OLD, old_bak, sizeof(old_bak))) {
        snprintf(err, errlen, "%s", fs_cn_recheck_message(FS_CN_RECHECK_DEST_CHANGED, lang));
        goto out_log;
    }

    /* 2. The SD file, whole (4 MiB cap) because it is validated and written from memory. */
    if (!fs_read_file(req->src, FS_FIRM_MAX_SIZE, &data, &len)) {
        snprintf(err, errlen, FS_TR(lang, "Could not read %s.", "No se pudo leer %s."), req->src);
        goto out_log;
    }
    fs_cn_sd sd;
    cn_sd_fill(req->comp, data, len, &sd);
    memcpy(new_hash, sd.hash, FS_SHA256_SIZE);

    /* 3. Nothing may interrupt from here on (restored at out). */
    bool home_was = aptIsHomeAllowed(), sleep_was = aptIsSleepAllowed();
    aptSetHomeAllowed(false);
    aptSetSleepAllowed(false);

    Result rc = nand_open_archive(&c.arch);
    if (R_FAILED(rc)) {
        nand_log_rc(lang, "open archive", "", rc);
        snprintf(err, errlen, FS_TR(lang, "Could not open CTRNAND (0x%08lX); nothing was written.", "No se pudo abrir CTRNAND (0x%08lX); no se escribió nada."), (unsigned long)rc);
        goto out_apt;
    }
    arch_open = true;

    /* 4. Re-check everything right before the first write. */
    fs_cn_input now;
    nand_now(req, &c, &sd, &now);
    fs_cn_recheck_result rr = fs_cn_recheck(req->planned, &now, req->forced);
    if (rr != FS_CN_RECHECK_OK) {
        snprintf(err, errlen, "%s", fs_cn_recheck_message(rr, lang));
        goto out;
    }

    /* 5. <dest>.tmp: a leftover is removed, the folder (only its immediate parent, whitelisted) created, the file written.
     * A dry run creates nothing: a missing folder ends it, and says the real sync would create it. */
    if (fs_cn_parent_dir(req->comp, req->dest, parent, sizeof(parent))) {
        bool dir_ok = false;
        if (req->dry_run) {
            if (!nand_dir_exists(&c, parent, &dir_ok)) {
                snprintf(err, errlen, FS_TR(lang, "Could not tell whether the folder %s exists.", "No se pudo saber si existe la carpeta %s."), parent);
                goto out;
            }
            if (!dir_ok) {
                snprintf(err, errlen, FS_TR(lang, "folder %s is missing: the real sync would create it; nothing was written", "falta la carpeta %s: la copia real la crearía; no se escribió nada"), parent);
                fs_log(FS_TR(lang, "dry-run CTRNAND %s: %s", "dry-run CTRNAND %s: %s"), req->dest, err);
                outcome = FS_CN_O_DRY_OK;
                goto out;
            }
        } else {
            rc = FSUSER_CreateDirectory(c.arch, fsMakePath(PATH_ASCII, parent), 0);
            if (R_FAILED(rc)) { /* "already exists" is the normal case; a real problem shows when the file cannot be created */
                fs_log(FS_TR(lang, "CTRNAND folder %s: 0x%08lX (continuing)", "Carpeta CTRNAND %s: 0x%08lX (se continúa)"), parent, (unsigned long)rc);
            }
        }
    }
    nand_delete(&c, tmp);
    if (!nand_write_tmp(&c, data, len)) {
        snprintf(err, errlen, FS_TR(lang, "Error writing %s.", "Error al escribir %s."), tmp);
        nand_delete(&c, tmp);
        goto out;
    }

    /* 6. Read it back: the bytes on CTRNAND must be the SD file's. */
    nand_hash_res back;
    nand_hash(c.arch, tmp, lang, &back);
    if (!back.hashed || back.size != len || memcmp(back.hash, sd.hash, FS_SHA256_SIZE) != 0) {
        snprintf(err, errlen, "%s",
                 FS_TR(lang, "What was written to CTRNAND does not match the SD file; nothing was replaced.",
                       "Lo escrito en CTRNAND no coincide con el archivo de la SD; no se reemplazó nada."));
        nand_delete(&c, tmp);
        goto out;
    }

    if (req->dry_run) {
        if (!nand_delete(&c, tmp)) { /* a dry run must leave nothing: a leftover .tmp is a failure, named */
            snprintf(err, errlen, FS_TR(lang, "the temporary file nand:%s could not be deleted: delete it with GodMode9", "no se pudo borrar el archivo temporal nand:%s: bórralo con GodMode9"), tmp);
            goto out;
        }
        fs_log(FS_TR(lang, "dry-run CTRNAND %s: temporary file written, verified and deleted; no backup, no rename", "dry-run CTRNAND %s: archivo temporal escrito, verificado y borrado; sin copia ni renombrado"), req->dest);
        outcome = FS_CN_O_DRY_OK;
        goto out;
    }

    /* 7. Re-check once more (the SD file is read again), then the backup rotation and the rename of core/writeplan.c. */
    fs_cn_sd sd2;
    fs_cn_read_sd(req->comp, req->src, &sd2);
    nand_now(req, &c, &sd2, &now);
    if (now.free_known) { /* the .tmp already written uses room that the decision counts for the .tmp itself */
        now.free_bytes = fs_cn_free_with_tmp(now.free_bytes, len);
    }
    rr = fs_cn_recheck(req->planned, &now, req->forced);
    if (rr != FS_CN_RECHECK_OK) {
        snprintf(err, errlen, "%s", fs_cn_recheck_message(rr, lang));
        nand_delete(&c, tmp);
        goto out;
    }
    bool target_exists = false, bak_exists = false;
    if (!nand_exists(&c, req->dest, &target_exists) || (target_exists && !nand_exists(&c, bak, &bak_exists))) {
        snprintf(err, errlen, FS_TR(lang, "Could not tell what is on CTRNAND; nothing was replaced.", "No se pudo saber qué hay en CTRNAND; no se reemplazó nada."));
        nand_delete(&c, tmp);
        goto out;
    }
    char old_hex[FS_SHA256_HEX_SIZE] = "-", new_hex[FS_SHA256_HEX_SIZE];
    if (now.ctr.read == FS_CN_READ_OK) {
        fs_sha256_to_hex(now.ctr.hash, old_hex);
    }
    fs_sha256_to_hex(sd.hash, new_hex);
    fs_ws_result wr = fs_writeplan_run(target_exists, bak_exists, nand_exec, &c);
    if (wr.status == FS_WS_STRANDED) {
        /* The file is MISSING from CTRNAND and the user must act: the verified new file stays as .tmp, the old one is .bak. */
        outcome = FS_CN_O_FAILED_RESTORE_FAILED;
        *hint = FS_CN_HINT_STRANDED;
        snprintf(err, errlen, "%s", FS_TR(lang, "the file is missing from CTRNAND", "el archivo falta en CTRNAND"));
        fs_log(FS_TR(lang, "ERROR CTRNAND: restoring %s failed; the original is %s, the verified new file %s", "ERROR CTRNAND: no se pudo restaurar %s; el original es %s y el nuevo verificado %s"), req->dest, bak, tmp);
        goto out;
    }
    if (wr.status != FS_WS_OK) {
        if (wr.status == FS_WS_OLD_BAK_LOST) {
            fs_log(FS_TR(lang, "ERROR CTRNAND: the previous backup stays as %s", "ERROR CTRNAND: la copia anterior queda como %s"), old_bak);
        }
        /* Nothing was replaced when the first step failed or the file never moved; after the backup it was put back. */
        bool moved = wr.failed == FS_WS_TMP_TO_PATH && target_exists;
        outcome = moved || wr.status == FS_WS_OLD_BAK_LOST ? FS_CN_O_FAILED_RESTORED : FS_CN_O_FAILED;
        snprintf(err, errlen, FS_TR(lang, "Could not put %s in place.", "No se pudo colocar %s."), req->dest);
        nand_delete(&c, tmp);
        goto out;
    }

    /* 8. The file in place is read back too (core/ctrnand.c decides what a mismatch or a failed read means). */
    nand_hash(c.arch, req->dest, lang, &back);
    switch (fs_cn_postcheck(back.hashed, back.hashed && memcmp(back.hash, sd.hash, FS_SHA256_SIZE) == 0, target_exists)) {
    case FS_CN_POST_OK:
        break;
    case FS_CN_POST_UNKNOWN: /* the state is unknown: NAND is not touched again */
        outcome = FS_CN_O_FAILED_RESTORE_FAILED;
        *hint = target_exists ? FS_CN_HINT_UNVERIFIED : FS_CN_HINT_UNVERIFIED_NO_BAK;
        snprintf(err, errlen, "%s", FS_TR(lang, "the new file could not be read back", "no se pudo releer el archivo nuevo"));
        goto out;
    case FS_CN_POST_RESTORE: /* the new file is moved away (its name is free again), the backup goes back */
        if (!nand_rename(&c, req->dest, tmp)) {
            outcome = FS_CN_O_FAILED_RESTORE_FAILED;
            *hint = FS_CN_HINT_BAD_AT_DEST;
            snprintf(err, errlen, "%s", FS_TR(lang, "the new file does not match the SD file", "el archivo nuevo no coincide con el de la SD"));
            goto out;
        }
        if (!nand_rename(&c, bak, req->dest)) {
            outcome = FS_CN_O_FAILED_RESTORE_FAILED;
            *hint = FS_CN_HINT_RESTORE_STRANDED;
            snprintf(err, errlen, "%s", FS_TR(lang, "the new file does not match the SD file", "el archivo nuevo no coincide con el de la SD"));
            goto out;
        }
        nand_delete(&c, tmp);
        outcome = FS_CN_O_FAILED_RESTORED;
        snprintf(err, errlen, "%s", FS_TR(lang, "the new file did not match the SD file", "el archivo nuevo no coincidía con el de la SD"));
        goto out;
    case FS_CN_POST_REMOVE_NEW: /* nothing was replaced: CTRNAND goes back to "no file" */
        if (!nand_rename(&c, req->dest, tmp)) {
            outcome = FS_CN_O_FAILED_RESTORE_FAILED;
            *hint = FS_CN_HINT_BAD_AT_DEST_NO_BAK;
            snprintf(err, errlen, "%s", FS_TR(lang, "the new file does not match the SD file", "el archivo nuevo no coincide con el de la SD"));
            goto out;
        }
        nand_delete(&c, tmp);
        outcome = FS_CN_O_FAILED;
        snprintf(err, errlen, "%s", FS_TR(lang, "the new file did not match the SD file and was removed: CTRNAND has no file there again (it had none before)", "el archivo nuevo no coincidía con el de la SD y se quitó: CTRNAND vuelve a no tener archivo (antes no había)"));
        goto out;
    }
    fs_log(FS_TR(lang, "wrote CTRNAND %s: sha256 %s -> %s", "escrito CTRNAND %s: sha256 %s -> %s"), req->dest, old_hex, new_hex);
    outcome = FS_CN_O_WRITTEN;

out:
    if (arch_open) {
        nand_close_archive(c.arch, lang);
    }
out_apt:
    aptSetSleepAllowed(sleep_was);
    aptSetHomeAllowed(home_was);
out_log:
    free(data);
    if (outcome != FS_CN_O_WRITTEN && outcome != FS_CN_O_DRY_OK) {
        fs_log(FS_TR(lang, "ERROR CTRNAND %s: %s", "ERROR CTRNAND %s: %s"), req->dest, err);
    }
    return outcome;
}
