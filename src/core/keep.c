/* Kept settings: decision table, path rules, records (include/core/keep.h). */
#include "core/keep.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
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

/* ---- the plan ---- */

#define SD_PREFIX "sdmc:/"
#define SD_PREFIX_LEN 6u
#define SAFE_WRITE_SUFFIX_MAX 8u /* ".bak.old": the longest name fs_safe_write makes next to a file */
#define MiB (1024u * 1024u)

static const char *const SIDE_SUFFIXES[] = {".bak.old", ".tmp", ".bak"};

/* `rel` is the .tmp/.bak/.bak.old of a file `a` keeps. */
static bool is_side_of_kept(const fs_app_entry_t *a, const char *rel)
{
    size_t rl = strlen(rel);
    for (size_t k = 0; k < sizeof(SIDE_SUFFIXES) / sizeof(SIDE_SUFFIXES[0]); k++) {
        size_t sl = strlen(SIDE_SUFFIXES[k]);
        if (rl > sl && rl - sl < FS_PATH_MAX && fs_path_same(rel + rl - sl, SIDE_SUFFIXES[k])) {
            char base[FS_PATH_MAX];
            memcpy(base, rel, rl - sl);
            base[rl - sl] = '\0';
            if (fs_keep_covers(a, base)) {
                return true;
            }
        }
    }
    return false;
}

size_t fs_keep_filter_scan(const fs_app_entry_t *a, fs_extras_scan *scan)
{
    size_t out = 0;
    for (size_t i = 0; i < scan->n; i++) {
        if (fs_keep_covers(a, scan->files[i].rel) || is_side_of_kept(a, scan->files[i].rel)) {
            continue;
        }
        if (out != i) {
            scan->files[out] = scan->files[i];
        }
        out++;
    }
    size_t removed = scan->n - out;
    scan->n = out;
    return removed;
}

bool fs_keep_zip_skips(const fs_app_entry_t *a, const char *rel, bool s_exists, bool e_exists)
{
    return (s_exists || e_exists) && fs_keep_covers(a, rel);
}

static void msgf(char *out, size_t cap, const char *fmt, ...) __attribute__((format(printf, 3, 4)));
static void msgf(char *out, size_t cap, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(out, cap, fmt, ap);
    va_end(ap);
}

static unsigned depth_of(const char *rel)
{
    unsigned d = 0;
    for (const char *p = rel; *p != '\0'; p++) {
        d += *p == '/';
    }
    return d;
}

static fs_keep_plan_result refuse(fs_keep_plan *plan, fs_keep_plan_result r, const char *shortmsg, const char *reason)
{
    plan->n = 0;
    plan->saves = plan->applies = plan->conflicts = plan->same = 0;
    snprintf(plan->error, sizeof(plan->error), "%s", shortmsg);
    snprintf(plan->detail, sizeof(plan->detail), "%s%s%s", shortmsg, reason != NULL ? " " : "", reason != NULL ? reason : "");
    return r;
}

/* The extras limits on one listing; `name` says which ("Kept settings" / "Saved settings"). OK or the refusal. */
static fs_keep_plan_result check_scan(const fs_extras_scan *scan, fs_lang lang, fs_keep_plan *plan)
{
    char shortmsg[sizeof(plan->error)];
    if (scan->odd_entry[0] != '\0') {
        msgf(shortmsg, sizeof(shortmsg), FS_TR(lang, "Kept settings: %s is not a plain file or folder; none synced.", "Ajustes conservados: %s no es un archivo ni una carpeta normal; no se sincroniza nada."),
             scan->odd_entry);
        return refuse(plan, FS_KEEP_PLAN_ODD_ENTRY, shortmsg, FS_TR(lang, "Links and special entries are never followed or copied.", "Los enlaces y entradas especiales no se siguen ni se copian."));
    }
    if (scan->truncated || scan->n > FS_EXTRAS_MAX_FILES) {
        return refuse(plan, FS_KEEP_PLAN_TOO_MANY, FS_TR(lang, "Kept settings: more than 64 files; none synced.", "Ajustes conservados: más de 64 archivos; no se sincroniza nada."),
                      FS_TR(lang, "An app's folder (kept settings and extras together) is at most 64 files.", "La carpeta de una app (ajustes y extras juntos) son 64 archivos como máximo."));
    }
    uint64_t total = 0;
    for (size_t i = 0; i < scan->n; i++) {
        if (scan->files[i].size > FS_EXTRAS_MAX_FILE_BYTES) {
            return refuse(plan, FS_KEEP_PLAN_TOO_BIG, FS_TR(lang, "Kept settings: a file is over 4 MiB; none synced.", "Ajustes conservados: un archivo pasa de 4 MiB; no se sincroniza nada."),
                          FS_TR(lang, "Each file is read into memory to be written: at most 4 MiB.", "Cada archivo se lee en memoria para escribirlo: 4 MiB como máximo."));
        }
        total += scan->files[i].size;
        if (total > FS_EXTRAS_MAX_BYTES) {
            return refuse(plan, FS_KEEP_PLAN_TOO_BIG, FS_TR(lang, "Kept settings: over 16 MiB; none synced.", "Ajustes conservados: más de 16 MiB; no se sincroniza nada."),
                          FS_TR(lang, "An app's folder is at most 16 MiB in total.", "La carpeta de una app son 16 MiB como máximo en total."));
        }
    }
    bool deep = scan->too_deep;
    for (size_t i = 0; i < scan->n && !deep; i++) {
        deep = depth_of(scan->files[i].rel) > FS_EXTRAS_MAX_DEPTH;
    }
    if (deep) {
        if (scan->deep_dir[0] != '\0') {
            msgf(shortmsg, sizeof(shortmsg), FS_TR(lang, "Kept settings: folder %s is over 8 deep; none synced.", "Ajustes conservados: la carpeta %s pasa de 8 niveles; no se sincroniza nada."), scan->deep_dir);
        } else {
            msgf(shortmsg, sizeof(shortmsg), "%s", FS_TR(lang, "Kept settings: folders over 8 deep; none synced.", "Ajustes conservados: carpetas de más de 8 niveles; no se sincroniza nada."));
        }
        return refuse(plan, FS_KEEP_PLAN_TOO_DEEP, shortmsg,
                      FS_TR(lang, "Folders go at most 8 levels deep below the SD root.", "Las carpetas llegan como máximo a 8 niveles bajo la raíz de la SD."));
    }
    return FS_KEEP_PLAN_OK;
}

static int cmp_items(const void *x, const void *y)
{
    return strcmp(((const fs_keep_item *)x)->rel, ((const fs_keep_item *)y)->rel);
}

static fs_keep_item *find_item(fs_keep_plan *plan, const char *rel)
{
    for (size_t i = 0; i < plan->n; i++) {
        if (fs_path_same(plan->items[i].rel, rel)) {
            return &plan->items[i];
        }
    }
    return NULL;
}

fs_keep_plan_result fs_keep_plan_build(const fs_config_t *cfg, const fs_state_t *st, size_t app, const fs_extras_scan *extras,
                                       const fs_extras_scan *sd, fs_lang lang, fs_keep_plan *plan)
{
    memset(plan, 0, sizeof(*plan));
    const fs_app_entry_t *a = &cfg->apps[app];
    char shortmsg[sizeof(plan->error)];
    fs_keep_plan_result r = check_scan(extras, lang, plan);
    if (r != FS_KEEP_PLAN_OK) {
        return r;
    }
    r = check_scan(sd, lang, plan);
    if (r != FS_KEEP_PLAN_OK) {
        return r;
    }

    /* The items: covered files of both listings, paired without case. The SD listing goes first so that its spelling wins. */
    uint64_t plain_bytes = 0;
    size_t plain = 0;
    for (int side = 0; side < 2; side++) {
        const fs_extras_scan *scan = side == 0 ? sd : extras;
        for (size_t i = 0; i < scan->n; i++) {
            const fs_extra_file *f = &scan->files[i];
            bool covered = fs_keep_covers(a, f->rel);
            bool is_side = is_side_of_kept(a, f->rel);
            if (side == 1 && (!covered || is_side)) {
                if (!covered && !is_side) {
                    plain++;
                    plain_bytes += f->size;
                }
                continue; /* a plain extra, or a side file: not an item */
            }
            if (!covered || is_side) {
                continue; /* the SD listing: only kept files count */
            }
            fs_keep_item *it = find_item(plan, f->rel);
            if (it == NULL) {
                if (plan->n >= FS_EXTRAS_MAX_FILES) {
                    return refuse(plan, FS_KEEP_PLAN_TOO_MANY, FS_TR(lang, "Kept settings: more than 64 files; none synced.", "Ajustes conservados: más de 64 archivos; no se sincroniza nada."),
                                  FS_TR(lang, "An app's folder (kept settings and extras together) is at most 64 files.", "La carpeta de una app (ajustes y extras juntos) son 64 archivos como máximo."));
                }
                it = &plan->items[plan->n++];
                memset(it, 0, sizeof(*it));
                snprintf(it->rel, sizeof(it->rel), "%s", f->rel);
            }
            if (side == 0) {
                it->s_exists = true;
                it->s_size = f->size;
                memcpy(it->s_sha, f->sha256, FS_SHA256_SIZE);
            } else {
                it->e_exists = true;
                it->e_size = f->size;
                memcpy(it->e_sha, f->sha256, FS_SHA256_SIZE);
            }
        }
    }
    qsort(plan->items, plan->n, sizeof(plan->items[0]), cmp_items);

    /* Every path, then every destination. */
    for (size_t i = 0; i < plan->n; i++) {
        const char *rel = plan->items[i].rel;
        if (!fs_keep_path_ok(rel) || SD_PREFIX_LEN + strlen(rel) + SAFE_WRITE_SUFFIX_MAX >= FS_PATH_MAX) {
            msgf(shortmsg, sizeof(shortmsg), FS_TR(lang, "Kept settings: bad path %s; none synced.", "Ajustes conservados: ruta no válida %s; no se sincroniza nada."), rel);
            return refuse(plan, FS_KEEP_PLAN_BAD_PATH, shortmsg, FS_TR(lang, "The name has a character or length FAT or FirmSync does not allow.", "El nombre tiene un carácter o una longitud que FAT o FirmSync no admiten."));
        }
        char dest[SD_PREFIX_LEN + FS_EXTRAS_REL_MAX];
        snprintf(dest, sizeof(dest), SD_PREFIX "%s", rel);
        fs_extras_dest_result dr = fs_extras_dest_check(cfg, st, dest);
        if (dr != FS_EXTRAS_DEST_OK) {
            msgf(shortmsg, sizeof(shortmsg), FS_TR(lang, "Kept settings: %s not allowed; none synced.", "Ajustes conservados: %s no permitido; no se sincroniza nada."), rel);
            return refuse(plan, FS_KEEP_PLAN_FORBIDDEN, shortmsg, fs_extras_dest_message(dr, lang));
        }
    }

    /* The decisions, and the folder as it will be after the plan. */
    uint64_t bytes = plain_bytes;
    size_t new_records = 0;
    for (size_t i = 0; i < plan->n; i++) {
        fs_keep_item *it = &plan->items[i];
        char abs[SD_PREFIX_LEN + FS_EXTRAS_REL_MAX];
        snprintf(abs, sizeof(abs), SD_PREFIX "%s", it->rel);
        const uint8_t *base = st != NULL ? fs_state_kept_hash(st, abs) : NULL;
        it->action = fs_keep_decide(it->s_exists, it->s_sha, it->e_exists, it->e_sha, base);
        uint64_t size;
        switch (it->action) {
        case FS_KEEP_SAVE:
            size = it->s_size;
            plan->saves++;
            break;
        case FS_KEEP_APPLY:
            size = it->e_size;
            plan->applies++;
            break;
        case FS_KEEP_SAME:
            size = it->s_size > it->e_size ? it->s_size : it->e_size;
            plan->same++;
            break;
        default:
            size = it->s_size > it->e_size ? it->s_size : it->e_size;
            plan->conflicts++;
            break;
        }
        bytes += size;
        if (base == NULL) {
            new_records++;
        }
    }
    if (plain + plan->n > FS_EXTRAS_MAX_FILES) {
        return refuse(plan, FS_KEEP_PLAN_TOO_MANY, FS_TR(lang, "Kept settings: would make more than 64 files; none synced.", "Ajustes conservados: serían más de 64 archivos; no se sincroniza nada."),
                      FS_TR(lang, "An app's folder (kept settings and extras together) is at most 64 files.", "La carpeta de una app (ajustes y extras juntos) son 64 archivos como máximo."));
    }
    if (bytes > FS_EXTRAS_MAX_BYTES) {
        return refuse(plan, FS_KEEP_PLAN_TOO_BIG, FS_TR(lang, "Kept settings: would be over 16 MiB; none synced.", "Ajustes conservados: pasarían de 16 MiB; no se sincroniza nada."),
                      FS_TR(lang, "An app's folder is at most 16 MiB in total.", "La carpeta de una app son 16 MiB como máximo en total."));
    }
    if ((st != NULL ? st->nkept : 0) + new_records > FS_STATE_MAX_KEPT) {
        return refuse(plan, FS_KEEP_PLAN_RECORDS_FULL, FS_TR(lang, "Kept settings: too many records; none synced.", "Ajustes conservados: demasiados registros; no se sincroniza nada."),
                      FS_TR(lang, "state.json records at most 256 kept files, all apps together.", "state.json guarda como máximo 256 archivos conservados, todas las apps juntas."));
    }
    return FS_KEEP_PLAN_OK;
}

fs_keep_action fs_keep_effective_action(fs_keep_action action, fs_keep_choice choice)
{
    if (action == FS_KEEP_CONFLICT) {
        return choice == FS_KEEP_CHOICE_SAVED ? FS_KEEP_APPLY : choice == FS_KEEP_CHOICE_CONSOLE ? FS_KEEP_SAVE : FS_KEEP_NONE;
    }
    return action == FS_KEEP_SAVE || action == FS_KEEP_APPLY ? action : FS_KEEP_NONE;
}

const uint8_t *fs_keep_record_sha(const fs_keep_item *it, fs_keep_choice choice, bool done)
{
    if (it->action == FS_KEEP_SAME) {
        return it->s_sha;
    }
    if (!done) {
        return NULL;
    }
    fs_keep_action act = fs_keep_effective_action(it->action, choice);
    return act == FS_KEEP_SAVE ? it->s_sha : act == FS_KEEP_APPLY ? it->e_sha : NULL;
}

bool fs_keep_conflicts_match(const fs_keep_plan *p, size_t asked_count, const char (*asked)[96], size_t nasked)
{
    if (nasked > 4) {
        nasked = 4;
    }
    size_t count = 0;
    for (size_t k = 0; k < p->n; k++) {
        if (p->items[k].action != FS_KEEP_CONFLICT) {
            continue;
        }
        count++;
        if (asked_count <= nasked) { /* all were listed: this one must be among them */
            bool found = false;
            for (size_t j = 0; j < nasked && !found; j++) {
                found = strncmp(p->items[k].rel, asked[j], 95) == 0;
            }
            if (!found) {
                return false;
            }
        }
    }
    if (count != asked_count) {
        return false;
    }
    for (size_t j = 0; j < nasked; j++) { /* each listed name is still a conflict */
        bool found = false;
        for (size_t k = 0; k < p->n && !found; k++) {
            found = p->items[k].action == FS_KEEP_CONFLICT && strncmp(p->items[k].rel, asked[j], 95) == 0;
        }
        if (!found) {
            return false;
        }
    }
    return true;
}
