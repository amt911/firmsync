#include "core/extras.h"

#include "core/gm9_policy.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#define SD_PREFIX "sdmc:/"
#define SD_PREFIX_LEN 6u
#define SAFE_WRITE_SUFFIX_MAX 8u /* ".bak.old": the longest name fs_safe_write makes next to the file */

static const char *const SUFFIXES[] = {".tmp", ".bak", ".bak.old", ".new"};
static const char *const SIDE_SUFFIXES[] = {".tmp", ".bak", ".bak.old"};

/* The gm9/ folder as configured, without a trailing '/'. */
static void gm9_folder(const fs_config_t *cfg, char *out, size_t cap)
{
    snprintf(out, cap, "%s", cfg->gm9.gm9_folder_path);
    size_t n = strlen(out);
    while (n > 0 && out[n - 1] == '/') {
        out[--n] = '\0';
    }
}

static bool tracked_by_gm9(const fs_config_t *cfg, const fs_state_t *st, const char *dest)
{
    if (st == NULL) {
        return false;
    }
    for (size_t i = 0; i < st->gm9.nfiles; i++) {
        if (fs_path_same(dest, st->gm9.files[i].path)) {
            return true;
        }
    }
    char folder[FS_PATH_MAX];
    gm9_folder(cfg, folder, sizeof(folder));
    for (size_t i = 0; i < st->ngm9_release; i++) {
        char abs[2 * FS_PATH_MAX + 2];
        snprintf(abs, sizeof(abs), "%s/%s", folder, st->gm9_release[i].path);
        if (fs_path_same(dest, abs)) {
            return true;
        }
    }
    return false;
}

fs_extras_dest_result fs_extras_dest_check(const fs_config_t *cfg, const fs_state_t *st, const char *dest)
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
        if (cfg->apps[a].format != FS_APP_FMT_CIA && cfg->apps[a].format != FS_APP_FMT_ZIP && fs_path_same(dest, cfg->apps[a].path)) {
            return FS_EXTRAS_DEST_APP_PATH;
        }
    }
    if (tracked_by_gm9(cfg, st, dest)) {
        return FS_EXTRAS_DEST_GM9_FILE;
    }
    return FS_EXTRAS_DEST_OK;
}

fs_extras_dest_result fs_extras_payload_check(const fs_config_t *cfg, const fs_state_t *st, const char *dest)
{
    if (dest == NULL || fs_path_check_sd(dest) != FS_PATH_OK) {
        return FS_EXTRAS_DEST_BAD_PATH;
    }
    bool named = false;
    for (size_t a = 0; a < cfg->napps && !named; a++) {
        char want[FS_PATH_MAX];
        snprintf(want, sizeof(want), FS_PAYLOADS_DIR "/%s", cfg->apps[a].payload);
        named = cfg->apps[a].format == FS_APP_FMT_ZIP && cfg->apps[a].payload[0] != '\0' && fs_path_same(dest, want);
    }
    if (!named) {
        return FS_EXTRAS_DEST_PAYLOADS;
    }
    const char *names[FS_CONFIG_OWNED_FILES], *paths[FS_CONFIG_OWNED_FILES];
    fs_config_owned_files(cfg, names, paths);
    for (size_t i = 0; i < FS_CONFIG_OWNED_FILES; i++) {
        if (fs_path_same(dest, paths[i])) {
            return FS_EXTRAS_DEST_CONFIG_FILE;
        }
    }
    return tracked_by_gm9(cfg, st, dest) ? FS_EXTRAS_DEST_GM9_FILE : FS_EXTRAS_DEST_OK;
}

static fs_extras_dest_result dest_rule(const fs_config_t *cfg, const fs_state_t *st, bool payload, const char *dest)
{
    return payload ? fs_extras_payload_check(cfg, st, dest) : fs_extras_dest_check(cfg, st, dest);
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
    case FS_EXTRAS_DEST_GM9_FILE:
        return FS_TR(lang, "GodMode9's file (its release tracks it in state.json)", "archivo de GodMode9 (su versión lo registra en state.json)");
    }
    return "";
}

/* snprintf, truncating on purpose: a long name must not make the one-line message overflow. */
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

/* FAT's own quirks that would make two names one, or a name vanish: why `rel` is refused, or NULL. */
static const char *name_problem(const char *rel, bool zip, fs_lang lang)
{
    bool start = true;
    for (const unsigned char *p = (const unsigned char *)rel; *p != '\0'; p++) {
        if (zip && p[0] == 0xC3 && p[1] >= 0xA0 && p[1] <= 0xBE && p[1] != 0xB7) { /* U+00E0..U+00FE but the division sign */
            p++;
            start = false;
            continue;
        }
        if (*p >= 0x80) {
            return FS_TR(lang, "Only plain ASCII names are copied (FAT folds other letters its own way).",
                         "Solo se copian nombres ASCII sencillos (FAT trata las demás letras a su manera).");
        }
        if (*p == '~' && p[1] >= '0' && p[1] <= '9') {
            return FS_TR(lang, "A name with ~ and a digit may be a FAT short-name alias of another file.",
                         "Un nombre con ~ y un dígito puede ser el alias corto FAT de otro archivo.");
        }
        if (start && *p == ' ') {
            return FS_TR(lang, "A name may not start with a space.", "Un nombre no puede empezar por un espacio.");
        }
        start = *p == '/';
    }
    return NULL;
}

static bool is_side_of(const char *target, const char *other)
{
    size_t lt = strlen(target);
    for (size_t k = 0; k < sizeof(SIDE_SUFFIXES) / sizeof(SIDE_SUFFIXES[0]); k++) {
        size_t ls = strlen(SIDE_SUFFIXES[k]);
        if (strlen(other) == lt + ls && fs_path_same_n(target, other, lt) && strcmp(other + lt, SIDE_SUFFIXES[k]) == 0) {
            return true;
        }
    }
    return false;
}

/* The refusal for "something on the SD is in the way of `rel`". */
static fs_extras_result blocked(fs_extras_plan *plan, const char *rel, fs_lang lang, const char *reason)
{
    char shortmsg[sizeof(plan->error)];
    msgf(shortmsg, sizeof(shortmsg), FS_TR(lang, "Extras: %s is blocked on the SD; none copied.", "Extras: %s está bloqueado en la SD; no se copia nada."), rel);
    return refuse(plan, FS_EXTRAS_BLOCKED, shortmsg, reason);
}

/* Is anything in the way of writing `target`: a folder at it, or at one of the safe write's side files? */
static fs_extras_result probe_target(const char *target, const char *rel, fs_extras_disk_fn disk, void *ctx, fs_lang lang, fs_extras_plan *plan,
                                     fs_extras_disk_info *tinfo)
{
    if (!disk(target, true, tinfo, ctx)) {
        char shortmsg[sizeof(plan->error)];
        msgf(shortmsg, sizeof(shortmsg), FS_TR(lang, "Extras: cannot read %s; none copied.", "Extras: no se lee %s; no se copia nada."), rel);
        return refuse(plan, FS_EXTRAS_DISK, shortmsg, FS_TR(lang, "The file on the SD at that place could not be read.", "No se pudo leer el archivo de la SD en ese sitio."));
    }
    if (tinfo->exists && tinfo->is_dir) {
        return blocked(plan, rel, lang, FS_TR(lang, "There is a folder where this file goes.", "Hay una carpeta donde va este archivo."));
    }
    for (size_t k = 0; k < sizeof(SIDE_SUFFIXES) / sizeof(SIDE_SUFFIXES[0]); k++) {
        char side[FS_PATH_MAX];
        size_t n = strlen(target);
        /* the caller checked target + ".bak.old" fits */
        memcpy(side, target, n);
        memcpy(side + n, SIDE_SUFFIXES[k], strlen(SIDE_SUFFIXES[k]) + 1);
        fs_extras_disk_info sinfo;
        if (!disk(side, false, &sinfo, ctx)) {
            char shortmsg[sizeof(plan->error)];
            msgf(shortmsg, sizeof(shortmsg), FS_TR(lang, "Extras: cannot read %s; none copied.", "Extras: no se lee %s; no se copia nada."), rel);
            return refuse(plan, FS_EXTRAS_DISK, shortmsg, FS_TR(lang, "A side file of that place could not be read.", "No se pudo leer un archivo auxiliar de ese sitio."));
        }
        if (sinfo.exists && sinfo.is_dir) {
            return blocked(plan, rel, lang,
                           FS_TR(lang, "There is a folder where the safe write keeps a work file (.tmp, .bak, .bak.old).",
                                 "Hay una carpeta donde la escritura segura guarda un archivo auxiliar (.tmp, .bak, .bak.old)."));
        }
        (void)sinfo;
    }
    return FS_EXTRAS_OK;
}

fs_extras_result fs_extras_plan_build(const fs_config_t *cfg, const fs_state_t *st, bool fresh, const fs_extras_scan *scan, fs_extras_disk_fn disk,
                                      void *ctx, fs_lang lang, fs_extras_plan *plan)
{
    return fs_extras_plan_build_ex(cfg, st, fresh, scan, disk, ctx, NULL, NULL, lang, plan);
}

fs_extras_result fs_extras_plan_build_ex(const fs_config_t *cfg, const fs_state_t *st, bool fresh, const fs_extras_scan *scan,
                                         fs_extras_disk_fn disk, void *ctx, fs_extras_prev_fn prev, void *prev_ctx, fs_lang lang,
                                         fs_extras_plan *plan)
{
    memset(plan, 0, sizeof(*plan));
    char shortmsg[sizeof(plan->error)];
    if (scan->odd_entry[0] != '\0') {
        msgf(shortmsg, sizeof(shortmsg), FS_TR(lang, "Extras: %s is not a plain file or folder; none copied.", "Extras: %s no es un archivo ni una carpeta normal; no se copia nada."),
                 scan->odd_entry);
        return refuse(plan, FS_EXTRAS_ODD_ENTRY, shortmsg, FS_TR(lang, "Links and special entries are never followed or copied.", "Los enlaces y entradas especiales no se siguen ni se copian."));
    }
    /* Limits first: nothing is looked at beyond them. */
    const bool zip = prev != NULL;
    if (zip) {
        uint64_t sum = 0;
        bool over = scan->truncated || scan->n > FS_ZIPAPP_MAX_FILES;
        for (size_t i = 0; i < scan->n && !over; i++) {
            over = scan->files[i].size > FS_ZIPAPP_MAX_FILE_BYTES;
            sum += scan->files[i].size;
        }
        if (over || sum > FS_ZIPAPP_MAX_BYTES) {
            return refuse(plan, scan->truncated || scan->n > FS_ZIPAPP_MAX_FILES ? FS_EXTRAS_TOO_MANY : FS_EXTRAS_TOO_BIG,
                          FS_TR(lang, "Zip: over the limits; none copied.", "Zip: pasa de los límites; no se copia nada."),
                          FS_TR(lang, "At most 480 files, 8 MiB each and 32 MiB together.", "Como máximo 480 archivos, 8 MiB cada uno y 32 MiB en total."));
        }
    }
    if (!zip && (scan->truncated || scan->n > FS_EXTRAS_MAX_FILES)) {
        return refuse(plan, FS_EXTRAS_TOO_MANY, FS_TR(lang, "Extras: more than 64 files; none copied.", "Extras: más de 64 archivos; no se copia nada."),
                      FS_TR(lang, "An app's extras are at most 64 files.", "Los extras de una app son 64 archivos como máximo."));
    }
    uint64_t total = 0;
    for (size_t i = 0; i < scan->n && !zip; i++) {
        if (scan->files[i].size > FS_EXTRAS_MAX_FILE_BYTES) {
            return refuse(plan, FS_EXTRAS_TOO_BIG, FS_TR(lang, "Extras: a file is over 4 MiB; none copied.", "Extras: un archivo pasa de 4 MiB; no se copia nada."),
                          FS_TR(lang, "Each extra is read into memory to be written: at most 4 MiB.", "Cada extra se lee en memoria para escribirlo: 4 MiB como máximo."));
        }
        if (total + scan->files[i].size > FS_EXTRAS_MAX_BYTES) {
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
        if (scan->deep_dir[0] != '\0') {
            msgf(shortmsg, sizeof(shortmsg), FS_TR(lang, "Extras: folder %s is over 8 deep; none copied.", "Extras: la carpeta %s pasa de 8 niveles; no se copia nada."), scan->deep_dir);
        } else {
            msgf(shortmsg, sizeof(shortmsg), "%s", FS_TR(lang, "Extras: folders over 8 deep; none copied.", "Extras: carpetas de más de 8 niveles; no se copia nada."));
        }
        return refuse(plan, FS_EXTRAS_TOO_DEEP, shortmsg,
                      FS_TR(lang, "Folders go at most 8 levels deep below the app's folder.", "Las carpetas llegan como máximo a 8 niveles bajo la carpeta de la app."));
    }

    /* Every path, then every destination. */
    char folder[FS_PATH_MAX];
    gm9_folder(cfg, folder, sizeof(folder));
    for (size_t i = 0; i < scan->n; i++) {
        const fs_extra_file *f = &scan->files[i];
        fs_path_result pr = fs_path_check_relative(f->rel);
        const char *why = fs_path_result_message(pr, lang);
        if (pr == FS_PATH_OK && SD_PREFIX_LEN + strlen(f->rel) + SAFE_WRITE_SUFFIX_MAX >= FS_PATH_MAX) {
            pr = FS_PATH_TOO_LONG; /* the safe write makes .bak.old next to it */
            why = fs_path_result_message(pr, lang);
        }
        if (pr == FS_PATH_OK) {
            why = name_problem(f->rel, zip, lang);
            if (why != NULL) {
                pr = FS_PATH_BAD_CHAR;
            }
        }
        if (pr != FS_PATH_OK) {
            char what[FS_EXTRAS_REL_MAX + 8];
            snprintf(what, sizeof(what), "%s", f->rel[0] != '\0' ? f->rel : "(empty name)");
            msgf(shortmsg, sizeof(shortmsg), FS_TR(lang, "Extras: bad path %s; none copied.", "Extras: ruta no válida %s; no se copia nada."), what);
            return refuse(plan, FS_EXTRAS_BAD_PATH, shortmsg, why);
        }
        fs_extra_item *it = &plan->items[i];
        /* the length was checked above: SD_PREFIX + rel + ".bak.old" fits FS_PATH_MAX */
        memcpy(it->dest, SD_PREFIX, SD_PREFIX_LEN);
        memcpy(it->dest + SD_PREFIX_LEN, f->rel, strlen(f->rel) + 1);
        it->payload = f->payload;
        fs_extras_dest_result dr = dest_rule(cfg, st, it->payload, it->dest);
        if (dr != FS_EXTRAS_DEST_OK) {
            msgf(shortmsg, sizeof(shortmsg), FS_TR(lang, "Extras: %s not allowed; none copied.", "Extras: %s no permitido; no se copia nada."), f->rel);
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
                msgf(shortmsg, sizeof(shortmsg), FS_TR(lang, "Extras: %s clashes with %s; none copied.", "Extras: %s choca con %s; no se copia nada."), scan->files[i].rel,
                         scan->files[j].rel);
                return refuse(plan, FS_EXTRAS_COLLISION, shortmsg,
                              FS_TR(lang, "They would write the same file, or one the safe write uses (.tmp, .bak, .bak.old) or a .new.", "Escribirían el mismo archivo, o uno que usa la escritura segura (.tmp, .bak, .bak.old) o un .new."));
            }
        }
    }

    /* The plan itself, with what the SD has at every place it will touch. */
    bool no_dir = false; /* the folder of this file does not exist: neither does anything in it (each look costs about 12 ms) */
    for (size_t i = 0; i < scan->n; i++) {
        fs_extra_item *it = &plan->items[i];
        const char *rel = scan->files[i].rel;
        it->size = scan->files[i].size;
        memcpy(it->sha256, scan->files[i].sha256, FS_SHA256_SIZE);

        /* a file where a folder of the path should be (the previous file's folder has just been looked at) */
        const size_t dirlen = (size_t)(strrchr(it->dest, '/') - it->dest);
        const bool same_dir = i > 0 && strncmp(plan->items[i - 1].dest, it->dest, dirlen + 1) == 0 && strchr(plan->items[i - 1].dest + dirlen + 1, '/') == NULL;
        no_dir = same_dir && no_dir;
        for (const char *slash = same_dir ? NULL : strchr(it->dest + SD_PREFIX_LEN, '/'); slash != NULL; slash = strchr(slash + 1, '/')) {
            char parent[FS_PATH_MAX];
            size_t n = (size_t)(slash - it->dest);
            memcpy(parent, it->dest, n);
            parent[n] = '\0';
            fs_extras_disk_info pinfo;
            if (!disk(parent, false, &pinfo, ctx)) {
                msgf(shortmsg, sizeof(shortmsg), FS_TR(lang, "Extras: cannot read %s; none copied.", "Extras: no se lee %s; no se copia nada."), rel);
                return refuse(plan, FS_EXTRAS_DISK, shortmsg, FS_TR(lang, "A folder above that place could not be read.", "No se pudo leer una carpeta de ese sitio."));
            }
            if (pinfo.exists && !pinfo.is_dir) {
                return blocked(plan, rel, lang, FS_TR(lang, "A file is where a folder of this path should be.", "Hay un archivo donde debería haber una carpeta de esta ruta."));
            }
            if (!pinfo.exists) {
                no_dir = true;
                break;
            }
        }

        fs_extras_disk_info dinfo;
        memset(&dinfo, 0, sizeof(dinfo));
        fs_extras_result r = no_dir ? FS_EXTRAS_OK : probe_target(it->dest, rel, disk, ctx, lang, plan, &dinfo);
        if (r != FS_EXTRAS_OK) {
            return r;
        }
        it->dest_exists = dinfo.exists;
        memcpy(it->dest_sha, dinfo.sha256, FS_SHA256_SIZE);

        bool in_gm9 = fs_path_inside(it->dest, folder);
        if (it->payload && dinfo.exists && memcmp(dinfo.sha256, it->sha256, FS_SHA256_SIZE) != 0) {
            it->action = FS_EXTRA_REPLACE; /* Luma would never start a .new */
        } else if (prev != NULL) {
            /* a zip app: the gm9/ policy, keyed on the hash FirmSync wrote here last time */
            fs_gm9_file_t g = {dinfo.exists, {0}, prev(it->dest, prev_ctx), {0}};
            memcpy(g.sd_hash, dinfo.sha256, FS_SHA256_SIZE);
            memcpy(g.new_hash, it->sha256, FS_SHA256_SIZE);
            switch (fs_gm9_decide(&g)) {
            case FS_GM9_COPY:
                it->action = FS_EXTRA_WRITE;
                break;
            case FS_GM9_SKIP:
                it->action = FS_EXTRA_SKIP;
                break;
            case FS_GM9_OVERWRITE:
                it->action = FS_EXTRA_REPLACE;
                break;
            case FS_GM9_WRITE_NEW:
                it->action = FS_EXTRA_NEW;
                break;
            }
        } else if (!dinfo.exists) {
            it->action = FS_EXTRA_WRITE;
        } else if (memcmp(dinfo.sha256, it->sha256, FS_SHA256_SIZE) == 0) {
            it->action = FS_EXTRA_SKIP;
        } else if (fresh && !in_gm9) {
            it->action = FS_EXTRA_REPLACE;
        } else {
            it->action = FS_EXTRA_NEW;
        }

        if (it->action == FS_EXTRA_SKIP) {
            it->target[0] = '\0';
            plan->skipped++;
        } else if (it->action == FS_EXTRA_NEW) {
            /* dest.new needs room for dest.new.bak.old */
            if (strlen(it->dest) + 4 + SAFE_WRITE_SUFFIX_MAX >= FS_PATH_MAX) {
                msgf(shortmsg, sizeof(shortmsg), FS_TR(lang, "Extras: %s too long for a .new copy; none copied.", "Extras: %s es demasiado largo para una copia .new; no se copia nada."), rel);
                return refuse(plan, FS_EXTRAS_BAD_PATH, shortmsg,
                              FS_TR(lang, "The .new file and its .bak.old must fit in 255 bytes.", "El archivo .new y su .bak.old deben caber en 255 bytes."));
            }
            memcpy(it->target, it->dest, strlen(it->dest) + 1);
            memcpy(it->target + strlen(it->dest), ".new", 5);
            fs_extras_dest_result tr = fs_extras_dest_check(cfg, st, it->target); /* the .new file is a write of its own */
            if (tr != FS_EXTRAS_DEST_OK) {
                msgf(shortmsg, sizeof(shortmsg), FS_TR(lang, "Extras: %s.new not allowed; none copied.", "Extras: %s.new no permitido; no se copia nada."), rel);
                return refuse(plan, FS_EXTRAS_FORBIDDEN, shortmsg, fs_extras_dest_message(tr, lang));
            }
            fs_extras_disk_info tinfo;
            r = probe_target(it->target, rel, disk, ctx, lang, plan, &tinfo);
            if (r != FS_EXTRAS_OK) {
                return r;
            }
            it->target_exists = tinfo.exists;
            memcpy(it->target_sha, tinfo.sha256, FS_SHA256_SIZE);
            if (tinfo.exists && memcmp(tinfo.sha256, it->sha256, FS_SHA256_SIZE) == 0) {
                /* an earlier update left exactly this: nothing to write, not a conflict again */
                it->action = FS_EXTRA_SKIP;
                it->target[0] = '\0';
                plan->skipped++;
            } else {
                plan->conflicts++;
            }
        } else {
            memcpy(it->target, it->dest, strlen(it->dest) + 1);
            it->target_exists = it->dest_exists;
            memcpy(it->target_sha, it->dest_sha, FS_SHA256_SIZE);
            if (it->action == FS_EXTRA_REPLACE) {
                plan->replaced++;
            } else {
                plan->writes++;
            }
        }
        plan->n = i + 1;
    }

    /* A target's work files (.tmp, .bak, .bak.old) may not be another extra's destination: a .new's are not
     * next to its dest, so this needs the actions. */
    for (size_t i = 0; i < scan->n; i++) {
        if (plan->items[i].action == FS_EXTRA_SKIP) {
            continue;
        }
        for (size_t j = 0; j < scan->n; j++) {
            if (i != j && is_side_of(plan->items[i].target, plan->items[j].dest)) {
                msgf(shortmsg, sizeof(shortmsg), FS_TR(lang, "Extras: %s clashes with %s; none copied.", "Extras: %s choca con %s; no se copia nada."), scan->files[j].rel,
                         scan->files[i].rel);
                return refuse(plan, FS_EXTRAS_COLLISION, shortmsg,
                              FS_TR(lang, "It is a work file (.tmp, .bak, .bak.old) of what the plan writes.", "Es un archivo auxiliar (.tmp, .bak, .bak.old) de lo que escribe el plan."));
            }
        }
    }
    return FS_EXTRAS_OK;
}

fs_extras_pre_result fs_extras_prewrite(const fs_config_t *cfg, const fs_state_t *st, const fs_extra_item *it, fs_extras_disk_fn disk, void *ctx,
                                        fs_extras_dest_result *why)
{
    *why = dest_rule(cfg, st, it->payload, it->dest);
    if (*why == FS_EXTRAS_DEST_OK && it->action == FS_EXTRA_NEW) {
        *why = fs_extras_dest_check(cfg, st, it->target);
    }
    if (*why != FS_EXTRAS_DEST_OK) {
        return FS_EXTRAS_PRE_FORBIDDEN;
    }
    fs_extras_disk_info dnow, tnow;
    memset(&dnow, 0, sizeof(dnow));
    memset(&tnow, 0, sizeof(tnow));
    if (!disk(it->dest, true, &dnow, ctx) || dnow.is_dir || (it->action == FS_EXTRA_NEW && (!disk(it->target, true, &tnow, ctx) || tnow.is_dir))) {
        return FS_EXTRAS_PRE_UNREADABLE;
    }
    if (fs_extras_state_changed(it, dnow.exists, dnow.sha256, tnow.exists, tnow.sha256)) {
        return FS_EXTRAS_PRE_CHANGED;
    }
    return FS_EXTRAS_PRE_OK;
}

bool fs_extras_state_changed(const fs_extra_item *it, bool dest_exists, const uint8_t dest_sha[FS_SHA256_SIZE], bool target_exists,
                             const uint8_t target_sha[FS_SHA256_SIZE])
{
    if (dest_exists != it->dest_exists || (dest_exists && memcmp(dest_sha, it->dest_sha, FS_SHA256_SIZE) != 0)) {
        return true;
    }
    if (it->action == FS_EXTRA_NEW) {
        return target_exists != it->target_exists || (target_exists && memcmp(target_sha, it->target_sha, FS_SHA256_SIZE) != 0);
    }
    return false;
}
