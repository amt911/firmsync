#include "fsutil.h"

#include <3ds.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "core/content.h"
#include "core/firm.h"
#include "core/paths.h"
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

bool fs_safe_write(const fs_write_req *req, char *err, size_t errlen)
{
    char tmp[FS_PATH_MAX + 8], bak[FS_PATH_MAX + 8], old_bak[FS_PATH_MAX + 12];
    char new_hex[FS_SHA256_HEX_SIZE], old_hex[FS_SHA256_HEX_SIZE] = "-";
    uint8_t digest[FS_SHA256_SIZE];
    bool ok = false, backed_up = false, keep_tmp = false;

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
    if (!fs_make_parents(req->path)) {
        snprintf(err, errlen, "%s", FS_TR(req->lang, "Could not create the destination folder.", "No se pudo crear la carpeta de destino."));
        return false;
    }

    /* 2. Nothing may interrupt from here on. */
    bool home_was = aptIsHomeAllowed(), sleep_was = aptIsSleepAllowed();
    aptSetHomeAllowed(false);
    aptSetSleepAllowed(false);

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

    /* 5. Keep one backup of what was there. */
    if (fs_file_exists(req->path)) {
        uint8_t *old = NULL;
        size_t old_len = 0;
        if (fs_read_file(req->path, 64u * 1024u * 1024u, &old, &old_len)) {
            uint8_t od[FS_SHA256_SIZE];
            fs_sha256(old, old_len, od);
            fs_sha256_to_hex(od, old_hex);
            free(old);
        }
        /* Only one .bak per file, but the previous one goes only once the new backup exists. */
        bool had_bak = fs_file_exists(bak);
        if (had_bak) {
            remove(old_bak); /* a leftover from an interrupted run */
            if (rename(bak, old_bak) != 0) {
                snprintf(err, errlen, FS_TR(req->lang, "Could not keep the backup %s.", "No se pudo guardar la copia de seguridad %s."), bak);
                goto out_remove_tmp;
            }
        }
        if (rename(req->path, bak) != 0) {
            snprintf(err, errlen, FS_TR(req->lang, "Could not keep the backup %s.", "No se pudo guardar la copia de seguridad %s."), bak);
            if (had_bak && rename(old_bak, bak) != 0) {
                fs_log(FS_TR(req->lang, "ERROR: the previous backup stays as %s", "ERROR: la copia anterior queda como %s"), old_bak);
            }
            goto out_remove_tmp;
        }
        if (had_bak) {
            remove(old_bak);
        }
        backed_up = true;
    }

    /* 6. Put the new file in place; on failure bring the backup back. */
    if (rename(tmp, req->path) != 0) {
        snprintf(err, errlen, FS_TR(req->lang, "Could not put %s in place.", "No se pudo colocar %s."), req->path);
        if (backed_up && rename(bak, req->path) != 0) {
            keep_tmp = true; /* nothing is at req->path now: the verified new file stays as .tmp */
            fs_log(FS_TR(req->lang, "ERROR: %s could not be restored from %s", "ERROR: %s no se pudo restaurar desde %s"), req->path, bak);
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
    if (!ok) {
        fs_log(FS_TR(req->lang, "ERROR writing %s: %s", "ERROR al escribir %s: %s"), req->path, err);
    }
    return ok;
}
