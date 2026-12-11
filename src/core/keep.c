/* Kept settings: decision table, path rules, records (include/core/keep.h). */
#include "core/keep.h"

#include <string.h>

#include "core/extras.h"
#include "core/paths.h"

fs_keep_action fs_keep_decide(bool s_exists, const uint8_t s_sha[FS_SHA256_SIZE], bool e_exists, const uint8_t e_sha[FS_SHA256_SIZE],
                              const uint8_t *base)
{
    if (!s_exists && !e_exists) {
        return FS_KEEP_NONE;
    }
    if (!e_exists) {
        return FS_KEEP_SAVE;
    }
    if (!s_exists) {
        return FS_KEEP_APPLY;
    }
    if (memcmp(s_sha, e_sha, FS_SHA256_SIZE) == 0) {
        return FS_KEEP_SAME;
    }
    if (base != NULL && memcmp(e_sha, base, FS_SHA256_SIZE) == 0) {
        return FS_KEEP_SAVE; /* only the SD changed */
    }
    if (base != NULL && memcmp(s_sha, base, FS_SHA256_SIZE) == 0) {
        return FS_KEEP_APPLY; /* only the extras changed */
    }
    return FS_KEEP_CONFLICT;
}

bool fs_keep_path_ok(const char *rel)
{
    if (rel == NULL || rel[0] == '\0' || strlen(rel) >= FS_PATH_MAX) {
        return false;
    }
    bool start = true; /* at the start of a component */
    for (const char *p = rel; *p != '\0'; p++) {
        unsigned char c = (unsigned char)*p;
        if (c >= 0x80 || c < 0x20 || c == 0x7f || c == '\\' || c == ':' || c == ',' || strchr("\"*<>?|", c) != NULL) {
            return false;
        }
        if (c == '/') {
            if (start) { /* absolute, or an empty component */
                return false;
            }
            start = true;
            continue;
        }
        if (c == '~' && p[1] >= '0' && p[1] <= '9') {
            return false; /* a FAT short name alias ("PROGRA~1"): wherever it is in a component, not only at its start */
        }
        if (start) {
            if (c == ' ') {
                return false;
            }
            if (c == '.' && (p[1] == '\0' || p[1] == '/' || (p[1] == '.' && (p[2] == '\0' || p[2] == '/')))) {
                return false; /* "." and ".." */
            }
        }
        start = false;
    }
    return true;
}

static char lower(char c)
{
    return (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
}

/* Does `s` start with the first `n` bytes of `prefix`, without case? */
static bool prefix_nocase(const char *s, const char *prefix, size_t n)
{
    for (size_t i = 0; i < n; i++) {
        if (s[i] == '\0' || lower(s[i]) != lower(prefix[i])) {
            return false;
        }
    }
    return true;
}

bool fs_keep_covers(const fs_app_entry_t *a, const char *rel)
{
    size_t rl = strlen(rel);
    for (size_t i = 0; i < a->nkeep && i < FS_KEEP_MAX_PATHS; i++) {
        size_t kl = strlen(a->keep[i]);
        if (kl == 0 || !prefix_nocase(rel, a->keep[i], kl)) {
            continue;
        }
        if (a->keep[i][kl - 1] == '/' ? rl > kl : rl == kl) {
            return true;
        }
    }
    return false;
}

bool fs_keep_extras_target_ok(const fs_config_t *cfg, size_t app, const char *target)
{
    if (cfg == NULL || target == NULL || app >= cfg->napps || app >= FS_APPS_MAX) {
        return false;
    }
    const char *name = cfg->apps[app].name;
    size_t dl = strlen(FS_EXTRAS_DIR), nl = strlen(name);
    if (nl == 0 || !prefix_nocase(target, FS_EXTRAS_DIR, dl) || target[dl] != '/' || !prefix_nocase(target + dl + 1, name, nl) ||
        target[dl + 1 + nl] != '/') {
        return false;
    }
    const char *rest = target + dl + 1 + nl + 1;
    size_t rl = strlen(rest);
    return fs_keep_path_ok(rest) && rest[rl - 1] != '/' && fs_keep_covers(&cfg->apps[app], rest);
}

size_t fs_keep_prune_records(fs_state_t *st, const fs_config_t *cfg)
{
    size_t dropped = 0;
    for (size_t i = 0; i < st->nkept;) {
        const char *rel = st->kept[i].path + 6; /* after "sdmc:/" */
        bool covered = false;
        if (prefix_nocase(st->kept[i].path, "sdmc:/", 6)) {
            for (size_t a = 0; !covered && a < cfg->napps && a < FS_APPS_MAX; a++) {
                covered = fs_keep_covers(&cfg->apps[a], rel);
            }
        }
        if (covered) {
            i++;
        } else {
            fs_state_drop_kept(st, st->kept[i].path);
            dropped++;
        }
    }
    return dropped;
}
