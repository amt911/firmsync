#include "core/msgfmt.h"

#include <stdio.h>
#include <string.h>

#define IS_CONT(c) ((((unsigned char)(c)) & 0xC0u) == 0x80u) /* a UTF-8 continuation byte */

void fs_msg_short_path(const char *path, char *out, size_t cap)
{
    if (cap == 0) {
        return;
    }
    size_t len = strlen(path);
    if (len < cap) {
        memcpy(out, path, len + 1);
        return;
    }
    if (cap < 16) { /* no room for a start, an end and the dots */
        snprintf(out, cap, "...");
        return;
    }
    size_t head = (cap - 4) / 3; /* the start of the path */
    size_t tail = cap - 4 - head; /* the file name side matters more */
    while (head > 0 && IS_CONT(path[head])) { /* back to the start of a character */
        head--;
    }
    size_t start = len - tail;
    while (path[start] != '\0' && IS_CONT(path[start])) { /* forward to the start of a character */
        start++;
    }
    memcpy(out, path, head);
    memcpy(out + head, "...", 3);
    strcpy(out + head + 3, path + start);
}

void fs_msg_short_path_of(const char *base, const char *path, char *out, size_t cap)
{
    size_t bl = strlen(base);
    if (strncmp(path, base, bl) == 0 && strlen(path + bl) <= 8) {
        char b[FS_MSG_PATH_MAX];
        fs_msg_short_path(base, b, sizeof(b));
        snprintf(out, cap, "%s%s", b, path + bl);
        return;
    }
    fs_msg_short_path(path, out, cap);
}

void fs_msg_stopped(fs_lang lang, const char *path, const char *tmp, const char *bak, char *out, size_t n)
{
    char p[FS_MSG_PATH_MAX + 8], t[FS_MSG_PATH_MAX + 8], b[FS_MSG_PATH_MAX + 8];
    fs_msg_short_path_of(path, path, p, sizeof(p));
    fs_msg_short_path_of(path, tmp, t, sizeof(t));
    fs_msg_short_path_of(path, bak, b, sizeof(b));
    snprintf(out, n,
             FS_TR(lang, "STOPPED: %s is MISSING. Rename %s to %s (GodMode9 or a PC). Old file: %s. Full paths: log.txt.",
                   "PARADA: FALTA %s. Renombra %s a %s (GodMode9 o un PC). Archivo viejo: %s. Rutas completas: log.txt."),
             p, t, p, b);
}

const char *fs_msg_stopped_log_fmt(fs_lang lang)
{
    return FS_TR(lang, "ERROR: restoring %s failed; the original is %s, the verified new file %s",
                 "ERROR: no se pudo restaurar %s; el original es %s y el nuevo verificado %s");
}

void fs_msg_write_failed(const char *dest, const char *why, char *out, size_t n)
{
    if (strncmp(why, "STOPPED:", 8) == 0 || strncmp(why, "PARADA:", 7) == 0) {
        snprintf(out, n, "%s", why);
        return;
    }
    char d[FS_MSG_PATH_MAX];
    fs_msg_short_path(dest, d, sizeof(d));
    snprintf(out, n, "%s: %s", d, why);
}

bool fs_msg_show_long(bool is_error, size_t len, unsigned seq, unsigned shown_seq)
{
    return is_error && len > FS_MSG_LINE_MAX && seq != shown_seq;
}
