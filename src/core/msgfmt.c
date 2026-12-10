#include "core/msgfmt.h"

#include <stdio.h>
#include <string.h>

void fs_msg_short_path(const char *path, char *out, size_t cap)
{
    size_t len = strlen(path);
    if (len < cap) {
        memcpy(out, path, len + 1);
        return;
    }
    size_t head = (cap - 4) / 3;      /* "sdmc:/..." style start */
    size_t tail = cap - 4 - head;     /* the file name side matters more */
    memcpy(out, path, head);
    memcpy(out + head, "...", 3);
    memcpy(out + head + 3, path + len - tail, tail);
    out[head + 3 + tail] = '\0';
}

void fs_msg_stopped(fs_lang lang, const char *path, const char *tmp, const char *bak, char *out, size_t n)
{
    char p[FS_MSG_PATH_MAX], t[FS_MSG_PATH_MAX], b[FS_MSG_PATH_MAX];
    fs_msg_short_path(path, p, sizeof(p));
    fs_msg_short_path(tmp, t, sizeof(t));
    fs_msg_short_path(bak, b, sizeof(b));
    snprintf(out, n,
             FS_TR(lang, "STOPPED: %s is MISSING. Rename %s to %s (GodMode9 or a PC). Old file: %s.",
                   "PARADA: FALTA %s. Renombra %s a %s (GodMode9 o un PC). Archivo viejo: %s."),
             p, t, p, b);
}

bool fs_msg_show_long(bool is_error, size_t len, unsigned seq, unsigned shown_seq)
{
    return is_error && len > FS_MSG_LINE_MAX && seq != shown_seq;
}
