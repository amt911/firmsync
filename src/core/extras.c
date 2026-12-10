#include "core/extras.h"

#include <stdio.h>
#include <string.h>

#define SD_PREFIX "sdmc:/"
#define SD_PREFIX_LEN 6u
#define SAFE_WRITE_SUFFIX_MAX 8u /* ".bak.old": the longest name fs_safe_write makes next to the file */

static const char *const SUFFIXES[] = {".tmp", ".bak", ".bak.old", ".new"};

fs_extras_dest_result fs_extras_dest_check(const fs_config_t *cfg, const char *dest)
{
    if (dest == NULL || fs_path_check_sd(dest) != FS_PATH_OK) {
        return FS_EXTRAS_DEST_BAD_PATH;
    }
    if (fs_path_same(dest, "sdmc:/boot.firm") || fs_path_same(dest, "sdmc:/boot.3dsx")) {
        return FS_EXTRAS_DEST_BOOT;
    }
    if (fs_path_same(dest, "sdmc:/luma/config.ini")) {
        return FS_EXTRAS_DEST_LUMA_CONFIG;
    }
    if (fs_path_same(dest, "sdmc:/luma/payloads") || fs_path_inside(dest, "sdmc:/luma/payloads")) {
        return FS_EXTRAS_DEST_PAYLOADS;
    }
    if (fs_path_same(dest, "sdmc:/3ds/firmsync") || fs_path_inside(dest, "sdmc:/3ds/firmsync")) {
        return FS_EXTRAS_DEST_FIRMSYNC;
    }
    if (fs_path_same(dest, "sdmc:/Nintendo 3DS") || fs_path_inside(dest, "sdmc:/Nintendo 3DS")) {
        return FS_EXTRAS_DEST_NINTENDO;
    }
    const char *names[FS_CONFIG_OWNED_FILES], *paths[FS_CONFIG_OWNED_FILES];
    fs_config_owned_files(cfg, names, paths);
    for (size_t i = 0; i < FS_CONFIG_OWNED_FILES; i++) {
        if (fs_path_same(dest, paths[i])) {
            return FS_EXTRAS_DEST_CONFIG_FILE;
        }
    }
    for (size_t a = 0; a < cfg->napps; a++) {
        if (cfg->apps[a].format != FS_APP_FMT_CIA && fs_path_same(dest, cfg->apps[a].path)) {
            return FS_EXTRAS_DEST_APP_PATH;
        }
    }
    return FS_EXTRAS_DEST_OK;
}

const char *fs_extras_dest_message(fs_extras_dest_result r, fs_lang lang)
{
    switch (r) {
    case FS_EXTRAS_DEST_OK:
        return FS_TR(lang, "allowed", "permitido");
    case FS_EXTRAS_DEST_BAD_PATH:
        return FS_TR(lang, "not a valid SD path", "no es una ruta válida de la SD");
    case FS_EXTRAS_DEST_BOOT:
        return FS_TR(lang, "boot.firm and boot.3dsx are never overwritten", "boot.firm y boot.3dsx no se sobrescriben nunca");
    case FS_EXTRAS_DEST_LUMA_CONFIG:
        return FS_TR(lang, "luma/config.ini is Luma's own", "luma/config.ini es de Luma");
    case FS_EXTRAS_DEST_PAYLOADS:
        return FS_TR(lang, "luma/payloads/ belongs to the Luma and GodMode9 updates", "luma/payloads/ es de las actualizaciones de Luma y GodMode9");
    case FS_EXTRAS_DEST_FIRMSYNC:
        return FS_TR(lang, "sdmc:/3ds/firmsync/ is FirmSync's own folder", "sdmc:/3ds/firmsync/ es la carpeta de FirmSync");
    case FS_EXTRAS_DEST_NINTENDO:
        return FS_TR(lang, "Nintendo 3DS/ holds the console's titles and data", "Nintendo 3DS/ guarda los títulos y datos de la consola");
    case FS_EXTRAS_DEST_CONFIG_FILE:
        return FS_TR(lang, "a file Luma or GodMode9 own according to config.ini", "un archivo de Luma o GodMode9 según config.ini");
    case FS_EXTRAS_DEST_APP_PATH:
        return FS_TR(lang, "an app's install path", "la ruta de instalación de una app");
    }
    return "";
}

static unsigned depth_of(const char *rel)
{
    unsigned d = 0;
    for (const char *p = rel; *p != '\0'; p++) {
        d += *p == '/';
    }
    return d;
}

/* Nothing is planned. `shortmsg` is the one-line version, `reason` (may be NULL) is added to the log's detail. */
static fs_extras_result refuse(fs_extras_plan *plan, fs_extras_result r, const char *shortmsg, const char *reason)
{
    plan->n = 0;
    plan->writes = plan->replaced = plan->conflicts = plan->skipped = 0;
    snprintf(plan->error, sizeof(plan->error), "%s", shortmsg);
    snprintf(plan->detail, sizeof(plan->detail), "%s%s%s", shortmsg, reason != NULL ? " " : "", reason != NULL ? reason : "");
    return r;
}

size_t fs_extras_to_write(const fs_extras_plan *plan)
{
    return plan->writes + plan->replaced + plan->conflicts;
}

fs_extras_result fs_extras_plan_build(const fs_config_t *cfg, bool fresh, const fs_extras_scan *scan, fs_extras_disk_fn disk,
                                      void *ctx, fs_lang lang, fs_extras_plan *plan)
{
    memset(plan, 0, sizeof(*plan));
    /* Limits first: nothing is looked at beyond them. */
    if (scan->truncated || scan->n > FS_EXTRAS_MAX_FILES) {
        return refuse(plan, FS_EXTRAS_TOO_MANY, FS_TR(lang, "Extras: more than 64 files; none copied.", "Extras: más de 64 archivos; no se copia nada."),
                      FS_TR(lang, "An app's extras are at most 64 files.", "Los extras de una app son 64 archivos como máximo."));
    }
    uint64_t total = 0;
    for (size_t i = 0; i < scan->n; i++) {
        if (scan->files[i].size > FS_EXTRAS_MAX_BYTES || total + scan->files[i].size > FS_EXTRAS_MAX_BYTES) {
            return refuse(plan, FS_EXTRAS_TOO_BIG, FS_TR(lang, "Extras: over 16 MiB; none copied.", "Extras: más de 16 MiB; no se copia nada."),
                          FS_TR(lang, "An app's extras are at most 16 MiB in total.", "Los extras de una app son 16 MiB como máximo en total."));
        }
        total += scan->files[i].size;
    }
    bool deep = scan->too_deep;
    for (size_t i = 0; i < scan->n && !deep; i++) {
        deep = depth_of(scan->files[i].rel) > FS_EXTRAS_MAX_DEPTH;
    }
    if (deep) {
        return refuse(plan, FS_EXTRAS_TOO_DEEP, FS_TR(lang, "Extras: folders over 8 deep; none copied.", "Extras: carpetas de más de 8 niveles; no se copia nada."),
                      FS_TR(lang, "Folders go at most 8 levels deep below the app's folder.", "Las carpetas llegan como máximo a 8 niveles bajo la carpeta de la app."));
    }

    /* Every path, then every destination. */
    for (size_t i = 0; i < scan->n; i++) {
        const fs_extra_file *f = &scan->files[i];
        fs_path_result pr = fs_path_check_relative(f->rel);
        if (pr == FS_PATH_OK && SD_PREFIX_LEN + strlen(f->rel) + SAFE_WRITE_SUFFIX_MAX >= FS_PATH_MAX) {
            pr = FS_PATH_TOO_LONG; /* the safe write makes .bak.old next to it */
        }
        if (pr != FS_PATH_OK) {
            char what[FS_EXTRAS_REL_MAX + 8];
            snprintf(what, sizeof(what), "%s", f->rel[0] != '\0' ? f->rel : "(empty name)");
            char shortmsg[sizeof(plan->error)];
            snprintf(shortmsg, sizeof(shortmsg), FS_TR(lang, "Extras: bad path %s; none copied.", "Extras: ruta no válida %s; no se copia nada."), what);
            return refuse(plan, FS_EXTRAS_BAD_PATH, shortmsg, fs_path_result_message(pr, lang));
        }
        fs_extra_item *it = &plan->items[i];
        /* the length was checked above: SD_PREFIX + rel + ".bak.old" fits FS_PATH_MAX */
        memcpy(it->dest, SD_PREFIX, SD_PREFIX_LEN);
        memcpy(it->dest + SD_PREFIX_LEN, f->rel, strlen(f->rel) + 1);
        fs_extras_dest_result dr = fs_extras_dest_check(cfg, it->dest);
        if (dr != FS_EXTRAS_DEST_OK) {
            char shortmsg[sizeof(plan->error)];
            snprintf(shortmsg, sizeof(shortmsg), FS_TR(lang, "Extras: %s not allowed; none copied.", "Extras: %s no permitido; no se copia nada."), f->rel);
            return refuse(plan, FS_EXTRAS_FORBIDDEN, shortmsg, fs_extras_dest_message(dr, lang));
        }
    }
    /* Two files for one destination, or one that the safe write's work files (or a .new) would trample. */
    for (size_t i = 0; i < scan->n; i++) {
        for (size_t j = 0; j < scan->n; j++) {
            if (i == j) {
                continue;
            }
            const char *a = plan->items[i].dest, *b = plan->items[j].dest;
            bool clash = i < j && fs_path_same(a, b);
            size_t la = strlen(a);
            for (size_t k = 0; !clash && k < sizeof(SUFFIXES) / sizeof(SUFFIXES[0]); k++) {
                size_t ls = strlen(SUFFIXES[k]);
                clash = strlen(b) == la + ls && strncmp(b + la, SUFFIXES[k], ls) == 0 && fs_path_same_n(a, b, la);
            }
            if (clash) {
                char shortmsg[sizeof(plan->error)];
                snprintf(shortmsg, sizeof(shortmsg), FS_TR(lang, "Extras: %s clashes with %s; none copied.", "Extras: %s choca con %s; no se copia nada."), scan->files[i].rel,
                         scan->files[j].rel);
                return refuse(plan, FS_EXTRAS_COLLISION, shortmsg,
                              FS_TR(lang, "They would write the same file, or one the safe write uses (.tmp, .bak, .bak.old) or a .new.", "Escribirían el mismo archivo, o uno que usa la escritura segura (.tmp, .bak, .bak.old) o un .new."));
            }
        }
    }

    /* The plan itself. */
    for (size_t i = 0; i < scan->n; i++) {
        fs_extra_item *it = &plan->items[i];
        bool exists = false;
        uint8_t have[FS_SHA256_SIZE] = {0};
        if (!disk(it->dest, &exists, have, ctx)) {
            char shortmsg[sizeof(plan->error)];
            snprintf(shortmsg, sizeof(shortmsg), FS_TR(lang, "Extras: cannot read %s; none copied.", "Extras: no se lee %s; no se copia nada."), scan->files[i].rel);
            return refuse(plan, FS_EXTRAS_DISK, shortmsg, FS_TR(lang, "The file on the SD at that place could not be read (a folder in the way?).", "No se pudo leer el archivo de la SD en ese sitio (¿hay una carpeta?)."));
        }
        it->size = scan->files[i].size;
        memcpy(it->sha256, scan->files[i].sha256, FS_SHA256_SIZE);
        if (!exists) {
            it->action = FS_EXTRA_WRITE;
            memcpy(it->target, it->dest, sizeof(it->target));
            plan->writes++;
        } else if (memcmp(have, it->sha256, FS_SHA256_SIZE) == 0) {
            it->action = FS_EXTRA_SKIP;
            it->target[0] = '\0';
            plan->skipped++;
        } else if (fresh) {
            it->action = FS_EXTRA_REPLACE;
            memcpy(it->target, it->dest, sizeof(it->target));
            plan->replaced++;
        } else {
            it->action = FS_EXTRA_NEW;
            memcpy(it->target, it->dest, sizeof(it->target));
            memcpy(it->target + strlen(it->dest), ".new", 5); /* dest is at most FS_PATH_MAX - 9 long */
            plan->conflicts++;
        }
        plan->n = i + 1;
    }
    return FS_EXTRAS_OK;
}
