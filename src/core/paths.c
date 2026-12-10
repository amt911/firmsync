#include "core/paths.h"

#include <stddef.h>
#include <string.h>

#define SD_PREFIX "sdmc:/"
#define CTRNAND_BOOT_FIRM "/boot.firm"
#define CTRNAND_LUMA_DIR "/rw/luma/"

/* Length up to FS_PATH_MAX (stops scanning there). */
static size_t bounded_len(const char *s)
{
    size_t n = 0;
    while (n < FS_PATH_MAX && s[n] != '\0') {
        n++;
    }
    return n;
}

/* Control bytes, DEL, backslash and the characters FAT names cannot hold are never valid; ':' is
 * checked by the callers (it is part of the "sdmc:" prefix). */
static bool has_bad_byte(const char *s)
{
    for (const unsigned char *p = (const unsigned char *)s; *p != '\0'; p++) {
        if (*p < 0x20 || *p == 0x7F || strchr("\\\"*<>?|", *p) != NULL) {
            return true;
        }
    }
    return false;
}

/* Components of `s` split on '/': "." and ".." are traversal, an empty component is traversal,
 * except the last one, which means the path names a directory. */
static fs_path_result check_components(const char *s)
{
    const char *start = s;
    for (;;) {
        const char *end = strchr(start, '/');
        size_t len = end ? (size_t)(end - start) : strlen(start);
        if (len == 0) {
            return end ? FS_PATH_TRAVERSAL : FS_PATH_NOT_FILE;
        }
        if ((len == 1 && start[0] == '.') || (len == 2 && start[0] == '.' && start[1] == '.')) {
            return FS_PATH_TRAVERSAL;
        }
        if (start[len - 1] == '.' || start[len - 1] == ' ') {
            return FS_PATH_BAD_CHAR; /* FAT drops trailing dots and spaces: "a." would alias "a" */
        }
        if (end == NULL) {
            return FS_PATH_OK;
        }
        start = end + 1;
    }
}

static fs_path_result common_checks(const char *path)
{
    if (path == NULL || path[0] == '\0') {
        return FS_PATH_EMPTY;
    }
    if (bounded_len(path) >= FS_PATH_MAX) {
        return FS_PATH_TOO_LONG;
    }
    if (has_bad_byte(path)) {
        return FS_PATH_BAD_CHAR;
    }
    return FS_PATH_OK;
}

fs_path_result fs_path_check_sd(const char *path)
{
    fs_path_result r = common_checks(path);
    if (r != FS_PATH_OK) {
        return r;
    }
    size_t plen = strlen(SD_PREFIX);
    if (strncmp(path, SD_PREFIX, plen) != 0) {
        return FS_PATH_NOT_SD;
    }
    const char *rest = path + plen;
    if (strchr(rest, ':') != NULL) {
        return FS_PATH_BAD_CHAR;
    }
    return check_components(rest);
}

fs_path_result fs_path_check_ctrnand(const char *path)
{
    fs_path_result r = common_checks(path);
    if (r != FS_PATH_OK) {
        return r;
    }
    if (path[0] != '/') {
        return FS_PATH_NOT_CTRNAND_ALLOWED;
    }
    if (strchr(path, ':') != NULL) {
        return FS_PATH_BAD_CHAR;
    }
    for (const unsigned char *p = (const unsigned char *)path; *p != '\0'; p++) {
        if (*p >= 0x80) { /* CTRNAND names are plain ASCII; the SD may hold UTF-8, the NAND whitelist never does */
            return FS_PATH_BAD_CHAR;
        }
    }
    r = check_components(path + 1);
    if (r != FS_PATH_OK) {
        return r;
    }
    if (strcmp(path, CTRNAND_BOOT_FIRM) == 0 ||
        strncmp(path, CTRNAND_LUMA_DIR, strlen(CTRNAND_LUMA_DIR)) == 0) {
        return FS_PATH_OK;
    }
    return FS_PATH_NOT_CTRNAND_ALLOWED;
}

fs_path_result fs_path_check_relative(const char *rel)
{
    fs_path_result r = common_checks(rel);
    if (r != FS_PATH_OK) {
        return r;
    }
    if (strchr(rel, ':') != NULL) {
        return FS_PATH_BAD_CHAR;
    }
    return check_components(rel); /* a leading '/' is an empty first component: traversal */
}

static char ascii_lower(char c)
{
    return (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
}

bool fs_path_has_suffix(const char *path, const char *suffix)
{
    if (path == NULL || suffix == NULL) {
        return false;
    }
    size_t plen = strlen(path), slen = strlen(suffix);
    if (slen > plen) {
        return false;
    }
    const char *tail = path + plen - slen;
    for (size_t i = 0; i < slen; i++) {
        if (ascii_lower(tail[i]) != ascii_lower(suffix[i])) {
            return false;
        }
    }
    return true;
}

bool fs_path_same(const char *a, const char *b)
{
    for (; *a && *b; a++, b++) {
        if (ascii_lower(*a) != ascii_lower(*b)) {
            return false;
        }
    }
    return *a == *b;
}

bool fs_path_same_n(const char *a, const char *b, size_t n)
{
    for (size_t i = 0; i < n; i++) {
        if (ascii_lower(a[i]) != ascii_lower(b[i])) {
            return false;
        }
    }
    return true;
}

bool fs_path_inside(const char *path, const char *folder)
{
    size_t n = strlen(folder);
    if (strlen(path) <= n || path[n] != '/') {
        return false;
    }
    for (size_t i = 0; i < n; i++) {
        if (ascii_lower(path[i]) != ascii_lower(folder[i])) {
            return false;
        }
    }
    return true;
}

const char *fs_path_result_message(fs_path_result r, fs_lang lang)
{
    switch (r) {
    case FS_PATH_OK:
        return FS_TR(lang, "Valid path.",
                     "Ruta válida.");
    case FS_PATH_EMPTY:
        return FS_TR(lang, "The path is empty.",
                     "La ruta está vacía.");
    case FS_PATH_TOO_LONG:
        return FS_TR(lang, "The path is too long (255 characters at most).",
                     "La ruta es demasiado larga (máximo 255 caracteres).");
    case FS_PATH_BAD_CHAR:
        return FS_TR(lang, "The path has a forbidden character (control, \\ : \" * < > ? |) or a name ending in a dot or space.",
                     "La ruta tiene un carácter no permitido (control, \\ : \" * < > ? |) o un nombre que acaba en punto o espacio.");
    case FS_PATH_NOT_SD:
        return FS_TR(lang, "SD paths must start with sdmc:/",
                     "Las rutas de la SD tienen que empezar por sdmc:/");
    case FS_PATH_NOT_CTRNAND_ALLOWED:
        return FS_TR(lang, "On CTRNAND only /boot.firm or a path inside /rw/luma/ is allowed.",
                     "En CTRNAND solo se permite /boot.firm o una ruta dentro de /rw/luma/.");
    case FS_PATH_TRAVERSAL:
        return FS_TR(lang, "The path has '..', '.', '//' or is absolute where it must not be.",
                     "La ruta tiene '..', '.', '//' o es absoluta donde no debe.");
    case FS_PATH_NOT_FILE:
        return FS_TR(lang, "The path ends in '/': it must name a file.",
                     "La ruta termina en '/': tiene que nombrar un archivo.");
    }
    return FS_TR(lang, "Invalid path.", "Ruta no válida.");
}
