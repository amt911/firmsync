#include "core/config.h"

#include "core/ctrnand.h"
#include "core/extras.h"
#include "core/ini.h"
#include "core/keep.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#define MAX_LINE 511 /* bytes per line, without the line ending */

/* SEC_APPS is config.ini's [apps] (settings about apps.ini); SEC_APP is every section of apps.ini: one per app, its keys go into cfg->apps[i]. */
typedef enum { SEC_GENERAL, SEC_LUMA, SEC_GM9, SEC_APPS, SEC_APP, SEC_COUNT } section_id;
static const char *const SECTION_NAMES[SEC_APP] = {"general", "luma", "godmode9", "apps"};
#define FIRMSYNC_DIR "sdmc:/3ds/firmsync"
#define APP_DEFAULT_ASSET "*.3dsx"
#define APP_DEFAULT_CIA_ASSET "*.cia"
#define APP_DEFAULT_ZIP_ASSET "*.zip"
#define APP_DEFAULT_DIR "sdmc:/3ds/"

typedef enum { T_BOOL, T_PERCENT, T_LANG, T_SD_FILE, T_SD_DIR, T_CTRNAND, T_REPO, T_ASSET, T_FORMAT, T_KEEP } value_type;

/* Extra rules on top of the type. */
#define R_FIRM 1u          /* must end in .firm */
#define R_BOOT_FIRM 2u     /* must be exactly /boot.firm */
#define R_UNDER_LUMA 4u    /* must be under /rw/luma/ */
#define R_3DSX 8u          /* must end in .3dsx */
#define R_REQUIRED 16u     /* an app without it does not load */
#define R_CIA 32u          /* must end in .cia */
#define R_ZIP 64u          /* must end in .zip or .7z */
#define R_PAYLOAD 128u     /* the exact name of a .firm Luma's menu lists */
#define PAYLOAD_NAME_MAX 52 /* Luma skips longer names (arm9/source/fs.c, payloadMenu) */

typedef struct {
    section_id section;
    const char *key;
    value_type type;
    size_t offset;
    unsigned rules;
} key_def;

#define F(field) offsetof(fs_config_t, field)
static const key_def KEYS[] = {
    {SEC_GENERAL, "language", T_LANG, F(language), 0},
    {SEC_GENERAL, "include_prereleases", T_BOOL, F(include_prereleases), 0},
    {SEC_GENERAL, "min_battery_percent", T_PERCENT, F(min_battery_percent), 0},
    {SEC_GENERAL, "dry_run", T_BOOL, F(dry_run), 0},
    {SEC_GENERAL, "sound", T_BOOL, F(sound), 0},
    {SEC_LUMA, "enabled", T_BOOL, F(luma.enabled), 0},
    {SEC_LUMA, "sd_path", T_SD_FILE, F(luma.sd_path), R_FIRM},
    {SEC_LUMA, "ctrnand_sync", T_BOOL, F(luma.ctrnand_sync), 0},
    {SEC_LUMA, "ctrnand_path", T_CTRNAND, F(luma.ctrnand_path), R_BOOT_FIRM},
    {SEC_LUMA, "update_boot3dsx", T_BOOL, F(luma.update_boot3dsx), 0},
    {SEC_LUMA, "boot3dsx_path", T_SD_FILE, F(luma.boot3dsx_path), 0},
    {SEC_LUMA, "update_cacert", T_BOOL, F(luma.update_cacert), 0},
    {SEC_LUMA, "cacert_path", T_SD_FILE, F(luma.cacert_path), 0},
    {SEC_GM9, "enabled", T_BOOL, F(gm9.enabled), 0},
    {SEC_GM9, "sd_payload_path", T_SD_FILE, F(gm9.sd_payload_path), R_FIRM},
    {SEC_GM9, "update_gm9_folder", T_BOOL, F(gm9.update_gm9_folder), 0},
    {SEC_GM9, "gm9_folder_path", T_SD_DIR, F(gm9.gm9_folder_path), 0},
    {SEC_GM9, "ctrnand_payload_sync", T_BOOL, F(gm9.ctrnand_payload_sync), 0},
    {SEC_GM9, "ctrnand_payload_path", T_CTRNAND, F(gm9.ctrnand_payload_path), R_FIRM | R_UNDER_LUMA},
    {SEC_APPS, "universal_db_browser", T_BOOL, F(universal_db_browser), 0},
#undef F
#define F(field) offsetof(fs_app_entry_t, field)
    {SEC_APP, "enabled", T_BOOL, F(enabled), 0},
    {SEC_APP, "repo", T_REPO, F(repo), R_REQUIRED},
    {SEC_APP, "asset", T_ASSET, F(asset), R_3DSX},
    {SEC_APP, "path", T_SD_FILE, F(path), R_3DSX},
    {SEC_APP, "format", T_FORMAT, F(format), 0},
    {SEC_APP, "cia_asset", T_ASSET, F(cia_asset), R_CIA},
    {SEC_APP, "zip_asset", T_ASSET, F(zip_asset), R_ZIP},
    {SEC_APP, "payload", T_ASSET, F(payload), R_PAYLOAD},
    {SEC_APP, "only_cia", T_BOOL, F(only_cia), 0},
    {SEC_APP, "keep", T_KEEP, F(nkeep), 0}, /* offset of the count: the list is read into nkeep and keep[] */
};
#undef F
#define NKEYS (sizeof(KEYS) / sizeof(KEYS[0]))

void fs_config_defaults(fs_config_t *cfg)
{
    memset(cfg, 0, sizeof(*cfg));
    cfg->language = FS_LANG_EN;
    cfg->include_prereleases = false;
    cfg->min_battery_percent = 20;
    cfg->dry_run = false;
    cfg->sound = true;
    cfg->universal_db_browser = false;
    cfg->luma.enabled = true;
    strcpy(cfg->luma.sd_path, "sdmc:/boot.firm");
    cfg->luma.ctrnand_sync = true;
    strcpy(cfg->luma.ctrnand_path, "/boot.firm");
    cfg->luma.update_boot3dsx = true;
    strcpy(cfg->luma.boot3dsx_path, "sdmc:/boot.3dsx");
    cfg->luma.update_cacert = true;
    strcpy(cfg->luma.cacert_path, "sdmc:/config/ssl/cacert.pem");
    cfg->gm9.enabled = true;
    strcpy(cfg->gm9.sd_payload_path, "sdmc:/luma/payloads/GodMode9.firm");
    cfg->gm9.update_gm9_folder = true;
    strcpy(cfg->gm9.gm9_folder_path, "sdmc:/gm9");
    cfg->gm9.ctrnand_payload_sync = true;
    strcpy(cfg->gm9.ctrnand_payload_path, "/rw/luma/payloads/GodMode9.firm");
}

static bool fail(fs_config_error_t *err, int line, const char *fmt, ...) __attribute__((format(printf, 3, 4)));
static bool fail(fs_config_error_t *err, int line, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    err->line = line;
    vsnprintf(err->message, sizeof(err->message), fmt, ap);
    va_end(ap);
    return false;
}

static bool is_space(char c)
{
    return c == ' ' || c == '\t';
}

static void trim(const char **s, size_t *n)
{
    fs_ini_trim(s, n);
}

static bool equals(const char *s, size_t n, const char *word)
{
    return strlen(word) == n && memcmp(s, word, n) == 0;
}

/* `keep = a, b/`: at most FS_KEEP_MAX_PATHS paths, each one fs_keep_path_ok. Whole-file checks (duplicates, destinations) are
 * check_keep's, once every section is read. */
static bool set_keep(fs_app_entry_t *app, const char *v, size_t n, const char *sec, const char *key, int line, fs_lang lang,
                     fs_config_error_t *err)
{
    app->nkeep = 0;
    const char *end = v + n;
    for (;;) {
        const char *comma = memchr(v, ',', (size_t)(end - v));
        const char *item = v;
        size_t in = (size_t)((comma ? comma : end) - v);
        trim(&item, &in);
        if (in == 0) {
            return fail(err, line, FS_TR(lang, "[%s] %s: an empty path in the list", "[%s] %s: hay una ruta vacía en la lista"), sec, key);
        }
        if (app->nkeep == FS_KEEP_MAX_PATHS) {
            return fail(err, line, FS_TR(lang, "[%s] %s: at most %d paths", "[%s] %s: como máximo %d rutas"), sec, key, FS_KEEP_MAX_PATHS);
        }
        if (in >= FS_PATH_MAX) {
            return fail(err, line, "[%s] %s: %s", sec, key, fs_path_result_message(FS_PATH_TOO_LONG, lang));
        }
        char *dst = app->keep[app->nkeep];
        memcpy(dst, item, in);
        dst[in] = '\0';
        if (!fs_keep_path_ok(dst)) {
            for (const char *p = dst; *p != '\0'; p++) {
                if (*p == '~' && p[1] >= '0' && p[1] <= '9') {
                    return fail(err, line,
                                FS_TR(lang, "[%s] %s = %s: \"~\" followed by a digit looks like a FAT short name",
                                      "[%s] %s = %s: \"~\" seguido de una cifra parece un nombre corto de FAT"),
                                sec, key, dst);
                }
            }
            return fail(err, line,
                        FS_TR(lang, "[%s] %s = %s: not a path relative to the SD root (no leading /, sdmc:, .., \\ : , or ASCII-only names; a trailing / means a folder)",
                              "[%s] %s = %s: no es una ruta relativa a la raíz de la SD (sin / inicial, sdmc:, .., \\ : , y nombres solo ASCII; una / final es una carpeta)"),
                        sec, key, dst);
        }
        app->nkeep++;
        if (comma == NULL) {
            return true;
        }
        v = comma + 1;
    }
}

/* `base` is the fs_config_t, or the fs_app_entry_t of an apps.ini key; `sec` names the section in
 * messages ("luma", "Anemone3DS"). */
static bool set_value(const key_def *k, const char *v, size_t n, char *base, const char *sec, int line, fs_lang lang,
                      fs_config_error_t *err)
{
    char *field = base + k->offset;

    if (k->type == T_BOOL) {
        if (equals(v, n, "true")) {
            *(bool *)field = true;
        } else if (equals(v, n, "false")) {
            *(bool *)field = false;
        } else {
            return fail(err, line, FS_TR(lang, "[%s] %s: must be true or false", "[%s] %s: tiene que ser true o false"),
                        sec, k->key);
        }
        return true;
    }

    if (k->type == T_LANG) {
        if (equals(v, n, "en")) {
            *(fs_lang *)field = FS_LANG_EN;
        } else if (equals(v, n, "es")) {
            *(fs_lang *)field = FS_LANG_ES;
        } else {
            return fail(err, line,
                        FS_TR(lang, "[%s] %s: must be en (English) or es (Spanish)",
                              "[%s] %s: tiene que ser en (inglés) o es (español)"),
                        sec, k->key);
        }
        return true;
    }

    if (k->type == T_PERCENT) {
        int value = 0;
        bool ok = n >= 1 && n <= 3 && !(n > 1 && v[0] == '0');
        for (size_t i = 0; ok && i < n; i++) {
            ok = v[i] >= '0' && v[i] <= '9';
            value = value * 10 + (v[i] - '0');
        }
        if (!ok || value > 100) {
            return fail(err, line,
                        FS_TR(lang, "[%s] %s: must be a number from 0 to 100",
                              "[%s] %s: tiene que ser un número entre 0 y 100"),
                        sec, k->key);
        }
        *(int *)field = value;
        return true;
    }

    if (k->type == T_FORMAT) {
        if (equals(v, n, "3dsx")) {
            *(fs_app_format *)field = FS_APP_FMT_3DSX;
        } else if (equals(v, n, "cia")) {
            *(fs_app_format *)field = FS_APP_FMT_CIA;
        } else if (equals(v, n, "zip")) {
            *(fs_app_format *)field = FS_APP_FMT_ZIP;
        } else if (equals(v, n, "both")) {
            *(fs_app_format *)field = FS_APP_FMT_BOTH;
        } else {
            return fail(err, line,
                        FS_TR(lang, "[%s] %s: must be 3dsx, cia, zip or both", "[%s] %s: tiene que ser 3dsx, cia, zip o both"), sec,
                        k->key);
        }
        return true;
    }

    if (k->type == T_REPO) {
        char repo[FS_REPO_MAX];
        bool fits = n < sizeof(repo);
        if (fits) {
            memcpy(repo, v, n);
            repo[n] = '\0';
        }
        fs_source_t source;
        char why[320] = "";
        if (!fits || !fs_source_parse(repo, lang, &source, why, sizeof(why))) {
            return fail(err, line, "[%s] %s: %s", sec, k->key,
                        fits ? why : FS_TR(lang, "too long", "demasiado largo"));
        }
        fs_source_canonical(&source, field, FS_REPO_MAX);
        return true;
    }

    if (k->type == T_ASSET) {
        char asset[FS_ASSET_NAME_MAX];
        bool fits = n < sizeof(asset);
        if (fits) {
            memcpy(asset, v, n);
            asset[n] = '\0';
        }
        if (!fits || !fs_github_asset_pattern_valid(asset)) {
            return fail(err, line,
                        FS_TR(lang, "[%s] %s = %.*s: an asset name has letters, digits, . _ - and * only",
                              "[%s] %s = %.*s: el nombre del archivo solo lleva letras, números, . _ - y *"),
                        sec, k->key, (int)n, v);
        }
        if ((k->rules & R_3DSX) && !fs_path_has_suffix(asset, ".3dsx")) {
            return fail(err, line, FS_TR(lang, "[%s] %s = %s: must end in .3dsx", "[%s] %s = %s: tiene que terminar en .3dsx"),
                        sec, k->key, asset);
        }
        if ((k->rules & R_CIA) && !fs_path_has_suffix(asset, ".cia")) {
            return fail(err, line, FS_TR(lang, "[%s] %s = %s: must end in .cia", "[%s] %s = %s: tiene que terminar en .cia"),
                        sec, k->key, asset);
        }
        if ((k->rules & R_ZIP) && !fs_path_has_suffix(asset, ".zip") && !fs_path_has_suffix(asset, ".7z")) {
            return fail(err, line, FS_TR(lang, "[%s] %s = %s: must end in .zip or .7z", "[%s] %s = %s: tiene que terminar en .zip o .7z"),
                        sec, k->key, asset);
        }
        if ((k->rules & R_PAYLOAD) && !fs_path_has_suffix(asset, ".firm")) {
            return fail(err, line, FS_TR(lang, "[%s] %s = %s: must end in .firm", "[%s] %s = %s: tiene que terminar en .firm"),
                        sec, k->key, asset);
        }
        if ((k->rules & R_PAYLOAD) && (strchr(asset, '*') != NULL || strlen(asset) > PAYLOAD_NAME_MAX)) {
            return fail(err, line,
                        FS_TR(lang, "[%s] %s = %s: the exact file name, without *, at most %d characters",
                              "[%s] %s = %s: el nombre exacto del archivo, sin *, como mucho %d caracteres"),
                        sec, k->key, asset, PAYLOAD_NAME_MAX);
        }
        strcpy(field, asset);
        return true;
    }

    if (k->type == T_KEEP) {
        return set_keep((fs_app_entry_t *)base, v, n, sec, k->key, line, lang, err);
    }

    /* Paths. */
    if (n >= FS_PATH_MAX) {
        return fail(err, line, "[%s] %s: %s", sec, k->key, fs_path_result_message(FS_PATH_TOO_LONG, lang));
    }
    char path[FS_PATH_MAX];
    memcpy(path, v, n);
    path[n] = '\0';
    if (k->type == T_SD_DIR && n > 0 && path[n - 1] == '/') {
        path[n - 1] = '\0'; /* "sdmc:/gm9/" names the same folder as "sdmc:/gm9" */
    }
    /* CTRNAND: the same rule fs_cn_dest_check applies again inside the NAND safe write (core/ctrnand.c). */
    fs_cn_comp cn_comp = (k->rules & R_BOOT_FIRM) ? FS_CN_LUMA : FS_CN_GM9;
    fs_path_result r = k->type == T_CTRNAND ? fs_path_check_ctrnand(path) : fs_path_check_sd(path);
    if (r != FS_PATH_OK) {
        return fail(err, line, "[%s] %s = %s: %s", sec, k->key, path, fs_path_result_message(r, lang));
    }
    if ((k->rules & R_FIRM) && !fs_path_has_suffix(path, ".firm")) {
        return fail(err, line, FS_TR(lang, "[%s] %s = %s: must end in .firm", "[%s] %s = %s: tiene que terminar en .firm"),
                    sec, k->key, path);
    }
    if ((k->rules & R_3DSX) && !fs_path_has_suffix(path, ".3dsx")) {
        return fail(err, line, FS_TR(lang, "[%s] %s = %s: must end in .3dsx", "[%s] %s = %s: tiene que terminar en .3dsx"),
                    sec, k->key, path);
    }
    if (k->type == T_CTRNAND && fs_cn_dest_check(cn_comp, path) != FS_PATH_OK) {
        return cn_comp == FS_CN_LUMA
                   ? fail(err, line,
                          FS_TR(lang, "[%s] %s: the CTRNAND boot.firm can only be /boot.firm",
                                "[%s] %s: el boot.firm de CTRNAND solo puede ser /boot.firm"),
                          sec, k->key)
                   : fail(err, line,
                          FS_TR(lang, "[%s] %s = %s: must be inside /rw/luma/", "[%s] %s = %s: tiene que estar dentro de /rw/luma/"),
                          sec, k->key, path);
    }
    strcpy(field, path);
    return true;
}

static bool same_file(const char *a, const char *b)
{
    return fs_path_same(a, b);
}

static bool inside_folder(const char *path, const char *folder)
{
    return fs_path_inside(path, folder);
}

typedef struct {
    const char *name;
    const char *path;
} named_file;

#define NFILES FS_CONFIG_OWNED_FILES

/* The SD files Luma and GodMode9 own. */
static void config_files(const fs_config_t *cfg, named_file files[NFILES])
{
    const char *names[FS_CONFIG_OWNED_FILES], *paths[FS_CONFIG_OWNED_FILES];
    fs_config_owned_files(cfg, names, paths);
    for (size_t i = 0; i < NFILES; i++) {
        files[i] = (named_file){names[i], paths[i]};
    }
}

void fs_config_owned_files(const fs_config_t *cfg, const char *names[FS_CONFIG_OWNED_FILES], const char *paths[FS_CONFIG_OWNED_FILES])
{
    names[0] = "[luma] sd_path", paths[0] = cfg->luma.sd_path;
    names[1] = "[luma] boot3dsx_path", paths[1] = cfg->luma.boot3dsx_path;
    names[2] = "[luma] cacert_path", paths[2] = cfg->luma.cacert_path;
    names[3] = "[godmode9] sd_payload_path", paths[3] = cfg->gm9.sd_payload_path;
}

static bool check_destinations(const fs_config_t *cfg, fs_lang lang, fs_config_error_t *err)
{
    named_file files[NFILES];
    config_files(cfg, files);
    const size_t nfiles = NFILES;
    for (size_t i = 0; i < nfiles; i++) {
        for (size_t j = i + 1; j < nfiles; j++) {
            if (same_file(files[i].path, files[j].path)) {
                return fail(err, 0, FS_TR(lang, "%s and %s name the same file (%s)", "%s y %s apuntan al mismo archivo (%s)"),
                            files[i].name, files[j].name, files[i].path);
            }
        }
        if (inside_folder(files[i].path, cfg->gm9.gm9_folder_path)) {
            return fail(err, 0,
                        FS_TR(lang, "%s (%s) is inside [godmode9] gm9_folder_path (%s)",
                              "%s (%s) está dentro de [godmode9] gm9_folder_path (%s)"),
                        files[i].name, files[i].path, cfg->gm9.gm9_folder_path);
        }
    }
    return true;
}

/* An app's file may not be one Luma, GodMode9 or an earlier app owns, nor sit in gm9/ or FirmSync's folder. */
bool fs_config_check_app_destination(const fs_config_t *cfg, size_t a, fs_lang lang, fs_config_error_t *err)
{
    if (a >= cfg->napps) {
        return fail(err, 0, "%s", FS_TR(lang, "no such app", "esa app no existe"));
    }
    named_file files[NFILES];
    config_files(cfg, files);
    const size_t nfiles = NFILES;
    const fs_app_entry_t *app = &cfg->apps[a];
    if (app->format == FS_APP_FMT_CIA || app->format == FS_APP_FMT_ZIP) {
        return true; /* no .3dsx is written: its path is never used */
    }
    for (size_t i = 0; i < nfiles; i++) {
        if (same_file(app->path, files[i].path)) {
            return fail(err, 0,
                        FS_TR(lang, "%s and [%s] path name the same file (%s)", "%s y [%s] path apuntan al mismo archivo (%s)"),
                        files[i].name, app->name, app->path);
        }
    }
    for (size_t b = 0; b < a; b++) {
        if (cfg->apps[b].format != FS_APP_FMT_CIA && cfg->apps[b].format != FS_APP_FMT_ZIP && same_file(app->path, cfg->apps[b].path)) {
            return fail(err, 0,
                        FS_TR(lang, "[%s] path and [%s] path name the same file (%s)",
                              "[%s] path y [%s] path apuntan al mismo archivo (%s)"),
                        cfg->apps[b].name, app->name, app->path);
        }
    }
    if (inside_folder(app->path, cfg->gm9.gm9_folder_path)) {
        return fail(err, 0,
                    FS_TR(lang, "[%s] path (%s) is inside [godmode9] gm9_folder_path (%s)",
                          "[%s] path (%s) está dentro de [godmode9] gm9_folder_path (%s)"),
                    app->name, app->path, cfg->gm9.gm9_folder_path);
    }
    if (inside_folder(app->path, FIRMSYNC_DIR)) {
        return fail(err, 0,
                    FS_TR(lang, "[%s] path (%s) is inside " FIRMSYNC_DIR ", FirmSync's own folder",
                          "[%s] path (%s) está dentro de " FIRMSYNC_DIR ", la carpeta de FirmSync"),
                    app->name, app->path);
    }
    return true;
}

bool fs_config_check_self_destination(const fs_config_t *cfg, const char *path, fs_lang lang, fs_config_error_t *err)
{
    if (path == NULL || path[0] == '\0') {
        return fail(err, 0, "%s", FS_TR(lang, "FirmSync does not know the file it runs from (the launcher gave no path)", "FirmSync no sabe de qué archivo se ejecuta (el lanzador no dio ruta)"));
    }
    fs_path_result pr = fs_path_check_sd(path);
    if (pr != FS_PATH_OK) {
        return fail(err, 0, "%s: %s", path, fs_path_result_message(pr, lang));
    }
    if (!fs_path_has_suffix(path, ".3dsx") || !fs_path_inside(path, "sdmc:/3ds")) {
        return fail(err, 0, FS_TR(lang, "FirmSync runs from %s: self-update replaces only a .3dsx under sdmc:/3ds/", "FirmSync se ejecuta desde %s: la autoactualización solo reemplaza un .3dsx dentro de sdmc:/3ds/"), path);
    }
    /* The HBL layout puts FirmSync.3dsx next to its own data (sdmc:/3ds/firmsync/): a direct child is fine, anything
     * deeper (tmp/, extras/, fake-self/) is a folder FirmSync keeps other files in. */
    bool in_own = inside_folder(path, FIRMSYNC_DIR);
    bool direct_child = in_own && strchr(path + strlen(FIRMSYNC_DIR) + 1, '/') == NULL;
    if ((in_own && !direct_child) || inside_folder(path, cfg->gm9.gm9_folder_path)) {
        return fail(err, 0, FS_TR(lang, "FirmSync runs from %s, a folder self-update never writes to", "FirmSync se ejecuta desde %s, una carpeta donde la autoactualización nunca escribe"), path);
    }
    named_file files[NFILES];
    config_files(cfg, files);
    for (size_t i = 0; i < NFILES; i++) {
        if (same_file(path, files[i].path)) {
            return fail(err, 0, FS_TR(lang, "FirmSync runs from %s, the file %s owns", "FirmSync se ejecuta desde %s, el archivo de %s"), path, files[i].name);
        }
    }
    return true;
}

const char *fs_app_pinned_pattern(const fs_app_entry_t *a)
{
    if (a->format == FS_APP_FMT_ZIP) {
        return a->zip_asset;
    }
    return a->format == FS_APP_FMT_3DSX ? NULL : a->cia_asset;
}

/* Two sections on one repo, one of them installing a CIA or a zip: the CIA record and the title ID are shared, so each
 * must name its own exact file (no wildcard) and the two must differ (design 2026-12-10: several files of one release). */
static bool check_app_repos(const fs_config_t *cfg, fs_lang lang, fs_config_error_t *err)
{
    for (size_t a = 0; a < cfg->napps; a++) {
        for (size_t b = a + 1; b < cfg->napps; b++) {
            const fs_app_entry_t *x = &cfg->apps[a], *y = &cfg->apps[b];
            if (x->source.kind != y->source.kind || !same_file(x->source.path, y->source.path) ||
                (x->format == FS_APP_FMT_3DSX && y->format == FS_APP_FMT_3DSX)) {
                continue;
            }
            const char *px = fs_app_pinned_pattern(x), *py = fs_app_pinned_pattern(y);
            if (px == NULL || py == NULL || strchr(px, '*') != NULL || strchr(py, '*') != NULL || strcmp(px, py) == 0) {
                return fail(err, 0, FS_TR(lang, "[%s] and [%s] use the same repo and one of them installs a CIA or zip: each must name its own exact file (cia_asset or zip_asset, no *)",
                                          "[%s] y [%s] usan el mismo repo y una de ellas instala un CIA o un zip: cada una debe nombrar su archivo exacto (cia_asset o zip_asset, sin *)"),
                            x->name, y->name);
            }
        }
    }
    return true;
}

static char lower_c(char c)
{
    return (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
}

/* Length of a kept path without its trailing '/'. */
static size_t keep_len(const char *k)
{
    size_t n = strlen(k);
    return n > 0 && k[n - 1] == '/' ? n - 1 : n;
}

/* Same file or folder, without case ("x" and "x/" are one name). */
static bool keep_same(const char *a, const char *b)
{
    size_t n = keep_len(a);
    if (n != keep_len(b)) {
        return false;
    }
    for (size_t i = 0; i < n; i++) {
        if (lower_c(a[i]) != lower_c(b[i])) {
            return false;
        }
    }
    return true;
}

/* `k` lies strictly under the kept folder `folder` (trailing '/'). */
static bool keep_under(const char *k, const char *folder)
{
    size_t fl = strlen(folder);
    if (fl == 0 || folder[fl - 1] != '/' || strlen(k) <= fl) {
        return false;
    }
    for (size_t i = 0; i < fl; i++) {
        if (lower_c(k[i]) != lower_c(folder[i])) {
            return false;
        }
    }
    return true;
}

/* Everything about `keep` that needs the whole file: no path twice (any section, any case), none inside another's folder, and
 * each one a place fs_extras_dest_check lets a file be written (for a folder: the folder itself and a child), which also
 * needs every app's path known. An app's install path may not lie in a kept folder either. */
static bool check_keep(const fs_config_t *cfg, fs_lang lang, fs_config_error_t *err)
{
    for (size_t a = 0; a < cfg->napps; a++) {
        const fs_app_entry_t *x = &cfg->apps[a];
        for (size_t i = 0; i < x->nkeep; i++) {
            const char *kp = x->keep[i];
            size_t kl = keep_len(kp);
            bool folder = kl != strlen(kp);
            char dest[FS_PATH_MAX + 16];
            for (int probe = 0; probe < (folder ? 2 : 1); probe++) {
                snprintf(dest, sizeof(dest), "sdmc:/%.*s%s", (int)kl, kp, probe ? "/x" : "");
                fs_extras_dest_result r = fs_extras_dest_check(cfg, NULL, dest);
                if (r != FS_EXTRAS_DEST_OK) {
                    return fail(err, 0, FS_TR(lang, "[%s] keep = %s: %s", "[%s] keep = %s: %s"), x->name, kp, fs_extras_dest_message(r, lang));
                }
            }
            for (size_t b = 0; b < cfg->napps; b++) {
                const fs_app_entry_t *y = &cfg->apps[b];
                for (size_t j = 0; j < y->nkeep; j++) {
                    if (a == b && i == j) {
                        continue;
                    }
                    if ((a < b || (a == b && i < j)) && keep_same(kp, y->keep[j])) {
                        return fail(err, 0, FS_TR(lang, "[%s] keep and [%s] keep both name %s", "[%s] keep y [%s] keep nombran las dos %s"),
                                    x->name, y->name, kp);
                    }
                    if (keep_under(y->keep[j], kp)) {
                        return fail(err, 0,
                                    FS_TR(lang, "[%s] keep = %s is inside the folder %s kept by [%s] keep",
                                          "[%s] keep = %s está dentro de la carpeta %s que guarda [%s] keep"),
                                    y->name, y->keep[j], kp, x->name);
                    }
                }
                if (y->format != FS_APP_FMT_CIA && y->format != FS_APP_FMT_ZIP && strncmp(y->path, "sdmc:/", 6) == 0 &&
                    (keep_same(y->path + 6, kp) || keep_under(y->path + 6, kp))) {
                    return fail(err, 0, FS_TR(lang, "[%s] keep = %s covers [%s] path (%s)", "[%s] keep = %s cubre el path de [%s] (%s)"),
                                x->name, kp, y->name, y->path);
                }
            }
        }
    }
    return true;
}

static bool check_app_destinations(const fs_config_t *cfg, fs_lang lang, fs_config_error_t *err)
{
    for (size_t a = 0; a < cfg->napps; a++) {
        if (!fs_config_check_app_destination(cfg, a, lang, err)) {
            return false;
        }
    }
    return true;
}

/* A payload (sdmc:/luma/payloads/<name>) has one owner: not a file Luma or GodMode9 own, not another section's. */
static bool check_payloads(const fs_config_t *cfg, fs_lang lang, fs_config_error_t *err)
{
    const char *names[FS_CONFIG_OWNED_FILES], *paths[FS_CONFIG_OWNED_FILES];
    fs_config_owned_files(cfg, names, paths);
    for (size_t a = 0; a < cfg->napps; a++) {
        const fs_app_entry_t *x = &cfg->apps[a];
        if (x->payload[0] == '\0') {
            continue;
        }
        char dest[FS_PATH_MAX];
        snprintf(dest, sizeof(dest), FS_PAYLOADS_DIR "/%s", x->payload);
        for (size_t i = 0; i < FS_CONFIG_OWNED_FILES; i++) {
            if (same_file(dest, paths[i])) {
                return fail(err, 0, FS_TR(lang, "[%s] payload = %s is the file of %s", "[%s] payload = %s es el archivo de %s"), x->name, x->payload, names[i]);
            }
        }
        for (size_t b = 0; b < a; b++) {
            if (same_file(x->payload, cfg->apps[b].payload)) {
                return fail(err, 0, FS_TR(lang, "[%s] and [%s] have the same payload = %s", "[%s] y [%s] tienen el mismo payload = %s"), cfg->apps[b].name, x->name,
                            x->payload);
            }
        }
    }
    return true;
}

static bool app_name_char(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == ' ' || c == '.' ||
           c == '_' || c == '+' || c == '-';
}

/* [<name>] opens apps[napps]: enabled, the release's one .3dsx, until its keys say otherwise. */
static bool open_app(const char *name, size_t n, fs_config_t *cfg, int line, fs_lang lang, fs_config_error_t *err)
{
    trim(&name, &n);
    /* The name also makes the default path, sdmc:/3ds/<name>.3dsx: these characters keep it a
     * plain, visible FAT file name. */
    bool ok = n >= 1 && n < FS_APP_NAME_MAX && name[0] != '.' && name[n - 1] != '.';
    for (size_t i = 0; ok && i < n; i++) {
        ok = app_name_char(name[i]);
    }
    if (!ok) {
        return fail(err, line,
                    FS_TR(lang, "[%.*s]: an app name has 1 to %d characters (letters, digits, spaces and . _ + -), not starting or ending with '.'",
                          "[%.*s]: el nombre de una app tiene de 1 a %d caracteres (letras, números, espacios y . _ + -) y no empieza ni acaba en '.'"),
                    (int)n, name, FS_APP_NAME_MAX - 1);
    }
    if (cfg->napps == FS_APPS_MAX) {
        return fail(err, line, FS_TR(lang, "[%.*s]: at most %d apps", "[%.*s]: como mucho %d apps"), (int)n, name, FS_APPS_MAX);
    }
    fs_app_entry_t *app = &cfg->apps[cfg->napps];
    memcpy(app->name, name, n);
    app->name[n] = '\0';
    for (size_t i = 0; i < cfg->napps; i++) {
        if (same_file(cfg->apps[i].name, app->name)) {
            return fail(err, line,
                        FS_TR(lang, "section [%s] appears twice (names ignore case)",
                              "la sección [%s] aparece dos veces (sin distinguir mayúsculas)"),
                        app->name);
        }
    }
    app->enabled = true;
    strcpy(app->asset, APP_DEFAULT_ASSET);
    strcpy(app->cia_asset, APP_DEFAULT_CIA_ASSET);
    strcpy(app->zip_asset, APP_DEFAULT_ZIP_ASSET);
    app->format = FS_APP_FMT_BOTH;
    cfg->napps++;
    return true;
}

/* The app section that started at `line` ends: it needs every R_REQUIRED key; a missing path
 * becomes sdmc:/3ds/<name>.3dsx (a valid SD path, given the name rules in open_app). */
static bool close_app(fs_config_t *cfg, const bool *seen_key, int line, fs_lang lang, fs_config_error_t *err)
{
    fs_app_entry_t *app = &cfg->apps[cfg->napps - 1];
    for (size_t k = 0; k < NKEYS; k++) {
        if (KEYS[k].section == SEC_APP && (KEYS[k].rules & R_REQUIRED) && !seen_key[k]) {
            return fail(err, line, FS_TR(lang, "[%s]: missing %s", "[%s]: falta %s"), app->name, KEYS[k].key);
        }
    }
    /* Keys the format makes useless are an error, not silently ignored. */
    for (size_t k = 0; k < NKEYS; k++) {
        if (KEYS[k].section != SEC_APP || !seen_key[k]) {
            continue;
        }
        bool is_zip = app->format == FS_APP_FMT_ZIP;
        bool zip_ignored = is_zip && (strcmp(KEYS[k].key, "asset") == 0 || strcmp(KEYS[k].key, "path") == 0 || strcmp(KEYS[k].key, "cia_asset") == 0);
        bool cia_only_ignored = app->format == FS_APP_FMT_CIA && (strcmp(KEYS[k].key, "asset") == 0 || strcmp(KEYS[k].key, "path") == 0);
        bool dsx_only_ignored = app->format == FS_APP_FMT_3DSX && strcmp(KEYS[k].key, "cia_asset") == 0;
        bool zip_key_ignored = !is_zip && (strcmp(KEYS[k].key, "zip_asset") == 0 || strcmp(KEYS[k].key, "payload") == 0 || strcmp(KEYS[k].key, "only_cia") == 0);
        if (zip_ignored || cia_only_ignored || dsx_only_ignored || zip_key_ignored) {
            const char *fmt = is_zip ? "zip" : app->format == FS_APP_FMT_CIA ? "cia" : app->format == FS_APP_FMT_3DSX ? "3dsx" : "both";
            return fail(err, line, FS_TR(lang, "[%s]: format = %s ignores %s; remove it or change the format",
                                         "[%s]: format = %s ignora %s; quítala o cambia el formato"),
                        app->name, fmt, KEYS[k].key);
        }
    }
    if (app->only_cia && app->payload[0] != '\0') {
        return fail(err, line, FS_TR(lang, "[%s]: only_cia leaves out the file that payload names; remove one of them",
                                     "[%s]: only_cia deja fuera el archivo que nombra payload; quita una de las dos"), app->name);
    }
    fs_source_parse(app->repo, lang, &app->source, NULL, 0); /* repo was checked when it was read */
    if (app->path[0] == '\0' && app->format != FS_APP_FMT_ZIP) {
        char path[FS_PATH_MAX];
        snprintf(path, sizeof(path), APP_DEFAULT_DIR "%s.3dsx", app->name);
        strcpy(app->path, path);
    }
    return true;
}

static bool parse_into(const char *text, size_t len, bool apps_file, fs_lang lang, fs_config_t *cfg,
                       fs_config_error_t *err);

bool fs_config_parse(const char *text, size_t len, fs_lang lang, fs_config_t *cfg, fs_config_error_t *err)
{
    fs_config_defaults(cfg);
    if (!parse_into(text, len, false, lang, cfg, err)) {
        memset(cfg, 0, sizeof(*cfg)); /* everything disabled, every path empty */
        return false;
    }
    return true;
}

static void clear_apps(fs_config_t *cfg)
{
    cfg->napps = 0;
    memset(cfg->apps, 0, sizeof(cfg->apps));
}

bool fs_config_parse_apps(const char *text, size_t len, fs_lang lang, fs_config_t *cfg, fs_config_error_t *err)
{
    clear_apps(cfg);
    if (!parse_into(text, len, true, lang, cfg, err) || !check_app_repos(cfg, lang, err) ||
        !check_app_destinations(cfg, lang, err) || !check_payloads(cfg, lang, err) || !check_keep(cfg, lang, err)) {
        clear_apps(cfg); /* no app at all; config.ini's settings stay */
        return false;
    }
    return true;
}

/* config.ini (fixed sections) or apps.ini (every section an app) into `cfg`. */
static bool parse_into(const char *text, size_t len, bool apps_file, fs_lang lang, fs_config_t *cfg,
                       fs_config_error_t *err)
{
    err->line = 0;
    err->message[0] = '\0';

    bool seen_section[SEC_COUNT] = {false};
    bool seen_key[NKEYS] = {false};
    int section = -1;
    int app_line = 0;                /* where the open app section started */
    char label[FS_APP_NAME_MAX] = ""; /* the open section, as messages name it */

    if (len >= 3 && memcmp(text, "\xEF\xBB\xBF", 3) == 0) {
        text += 3;
        len -= 3;
    }

    int line = 0;
    size_t pos = 0;
    while (pos < len) {
        line++;
        const char *s = text + pos;
        const char *nl = memchr(s, '\n', len - pos);
        size_t n = nl ? (size_t)(nl - s) : len - pos;
        pos += n + (nl ? 1 : 0);
        if (n > 0 && s[n - 1] == '\r') {
            n--;
        }
        if (n > MAX_LINE) {
            return fail(err, line, FS_TR(lang, "line too long (at most %d bytes)", "línea demasiado larga (el máximo son %d bytes)"),
                        MAX_LINE);
        }
        if (memchr(s, '\0', n) != NULL) {
            return fail(err, line, FS_TR(lang, "the line contains a NUL byte", "la línea contiene un byte nulo"));
        }
        trim(&s, &n);
        if (n == 0 || s[0] == ';' || s[0] == '#') {
            continue;
        }

        if (s[0] == '[') {
            if (s[n - 1] != ']') {
                return fail(err, line, FS_TR(lang, "malformed section: %.*s", "sección mal escrita: %.*s"), (int)n, s);
            }
            const char *name = s + 1;
            size_t nn = n - 2;
            trim(&name, &nn);
            if (section == SEC_APP && !close_app(cfg, seen_key, app_line, lang, err)) {
                return false;
            }
            section = -1;
            if (apps_file) {
                if (!open_app(name, nn, cfg, line, lang, err)) {
                    return false;
                }
                section = SEC_APP;
                app_line = line;
                snprintf(label, sizeof(label), "%s", cfg->apps[cfg->napps - 1].name);
                for (size_t k = 0; k < NKEYS; k++) {
                    if (KEYS[k].section == SEC_APP) {
                        seen_key[k] = false;
                    }
                }
                continue;
            }
            for (int i = 0; i < SEC_APP; i++) {
                if (equals(name, nn, SECTION_NAMES[i])) {
                    section = i;
                }
            }
            if (section < 0) {
                return fail(err, line, FS_TR(lang, "unknown section: [%.*s]", "sección desconocida: [%.*s]"), (int)nn, name);
            }
            if (seen_section[section]) {
                return fail(err, line, FS_TR(lang, "section [%s] appears twice", "la sección [%s] aparece dos veces"),
                            SECTION_NAMES[section]);
            }
            seen_section[section] = true;
            snprintf(label, sizeof(label), "%s", SECTION_NAMES[section]);
            continue;
        }

        const char *eq = memchr(s, '=', n);
        if (eq == NULL) {
            return fail(err, line, FS_TR(lang, "missing '=' in: %.*s", "falta el '=' en: %.*s"), (int)n, s);
        }
        const char *key = s;
        size_t kn = (size_t)(eq - s);
        trim(&key, &kn);
        if (section < 0) {
            return fail(err, line,
                        FS_TR(lang, "%.*s: the key comes before any [section]", "%.*s: la clave está antes de cualquier [sección]"),
                        (int)kn, key);
        }

        const char *value = eq + 1;
        size_t vn = n - (size_t)(value - s);
        for (size_t i = 0; i < vn; i++) {
            if ((value[i] == ';' || value[i] == '#') && (i == 0 || is_space(value[i - 1]))) {
                vn = i; /* inline comment */
                break;
            }
        }
        trim(&value, &vn);

        size_t k;
        for (k = 0; k < NKEYS; k++) {
            if ((int)KEYS[k].section == section && equals(key, kn, KEYS[k].key)) {
                break;
            }
        }
        if (k == NKEYS) {
            return fail(err, line, FS_TR(lang, "[%s] %.*s: unknown key", "[%s] %.*s: clave desconocida"), label, (int)kn, key);
        }
        if (seen_key[k]) {
            return fail(err, line, FS_TR(lang, "[%s] %s appears twice", "[%s] %s aparece dos veces"), label, KEYS[k].key);
        }
        seen_key[k] = true;
        if (vn == 0) {
            return fail(err, line, FS_TR(lang, "[%s] %s: missing value", "[%s] %s: falta el valor"), label, KEYS[k].key);
        }
        char *base = section == SEC_APP ? (char *)&cfg->apps[cfg->napps - 1] : (char *)cfg;
        if (!set_value(&KEYS[k], value, vn, base, label, line, lang, err)) {
            return false;
        }
    }
    if (section == SEC_APP && !close_app(cfg, seen_key, app_line, lang, err)) {
        return false;
    }
    return apps_file || check_destinations(cfg, lang, err);
}

/* One line of the file: [s, s + n) without its ending; `end` is where the next line starts. */
typedef fs_ini_line ini_line;

/* 1 = this line is the header of section `want`, 0 = another section header, -1 = not a section header. */
static int section_header(const ini_line *l, const char *want)
{
    const char *name;
    size_t nn;
    if (!fs_ini_header(l, &name, &nn)) {
        return -1;
    }
    return equals(name, nn, want) ? 1 : 0;
}

/* When the line is `<key> = <value>`, stores the value (inline comment and spaces removed). */
static bool key_line(const char *s, size_t n, const char *want, const char **v, size_t *vn)
{
    trim(&s, &n);
    const char *eq = memchr(s, '=', n);
    if (eq == NULL || s[0] == ';' || s[0] == '#') {
        return false;
    }
    const char *key = s;
    size_t kn = (size_t)(eq - s);
    trim(&key, &kn);
    if (!equals(key, kn, want)) {
        return false;
    }
    *v = eq + 1;
    *vn = n - (size_t)(*v - s);
    for (size_t i = 0; i < *vn; i++) {
        if (((*v)[i] == ';' || (*v)[i] == '#') && (i == 0 || is_space((*v)[i - 1]))) {
            *vn = i;
            break;
        }
    }
    trim(v, vn);
    return true;
}

fs_lang fs_config_peek_language(const char *text, size_t len)
{
    size_t pos = 0;
    ini_line l;
    bool in_general = false;
    while (fs_ini_next_line(text, len, &pos, &l)) {
        int h = section_header(&l, "general");
        if (h >= 0) {
            in_general = h == 1;
            continue;
        }
        const char *v;
        size_t vn;
        if (in_general && key_line(l.s, l.n, "language", &v, &vn)) {
            return equals(v, vn, "es") ? FS_LANG_ES : FS_LANG_EN;
        }
    }
    return FS_LANG_EN;
}

/* Appends [s, s + n) to out at *used, counting what does not fit. */
static void put(char *out, size_t cap, size_t *used, const char *s, size_t n)
{
    for (size_t i = 0; i < n; i++, (*used)++) {
        if (*used + 1 < cap) {
            out[*used] = s[i];
        }
    }
}

/* Copies text with `key = value` set in [section]: an existing line has only its value replaced (spacing and
 * comment stay), a line without a value is rewritten, a missing key goes right after the header, a missing
 * section is added (`top`: at the top, else at the end). Every other byte is kept. */
static size_t set_key(const char *text, size_t len, const char *section, const char *key, const char *value, bool top, char *out, size_t n)
{
    char setting[64];
    snprintf(setting, sizeof(setting), "%s = %s", key, value);
    size_t vlen = strlen(value);
    const char *eol = fs_ini_eol(text, len);
    size_t eoln = strlen(eol);

    /* First pass: where the setting goes. */
    size_t pos = 0;
    ini_line l, header = {NULL, 0, 0, 0, 0}, target = {NULL, 0, 0, 0, 0};
    const char *old_value = NULL; /* the target's value inside `text` */
    size_t old_len = 0;
    bool in_section = false, have_header = false, have_target = false;
    while (!have_target && fs_ini_next_line(text, len, &pos, &l)) {
        int h = section_header(&l, section);
        const char *v;
        size_t vn;
        if (h >= 0) {
            in_section = h == 1;
            if (in_section && !have_header) {
                header = l;
                have_header = true;
            }
        } else if (in_section && key_line(l.s, l.n, key, &v, &vn)) {
            target = l;
            old_value = v;
            old_len = vn;
            have_target = true;
        }
    }

    size_t used = 0;
    if (have_target && old_len > 0) { /* only the value changes */
        size_t at = (size_t)(old_value - text);
        put(out, n, &used, text, at);
        put(out, n, &used, value, vlen);
        put(out, n, &used, old_value + old_len, len - (at + old_len));
    } else if (have_target) { /* no value: rewrite the line, keep its ending */
        put(out, n, &used, text, target.start);
        put(out, n, &used, setting, strlen(setting));
        put(out, n, &used, target.s + target.n, len - (target.start + target.n));
    } else if (have_header) { /* new line right after the header, with the same ending */
        size_t ending = header.end - header.start - header.n - header.bom;
        put(out, n, &used, text, header.end);
        if (ending == 0) {
            put(out, n, &used, eol, eoln);
        }
        put(out, n, &used, setting, strlen(setting));
        put(out, n, &used, ending ? header.s + header.n : eol, ending ? ending : eoln);
        put(out, n, &used, text + header.end, len - header.end);
    } else if (top) { /* no section: one goes at the top (after a BOM, if any) */
        size_t bom = len >= 3 && memcmp(text, "\xEF\xBB\xBF", 3) == 0 ? 3 : 0;
        put(out, n, &used, text, bom);
        put(out, n, &used, "[", 1);
        put(out, n, &used, section, strlen(section));
        put(out, n, &used, "]", 1);
        put(out, n, &used, eol, eoln);
        put(out, n, &used, setting, strlen(setting));
        put(out, n, &used, eol, eoln);
        put(out, n, &used, eol, eoln);
        put(out, n, &used, text + bom, len - bom);
    } else { /* no section: at the end, after a blank line */
        put(out, n, &used, text, len);
        if (len > 0 && text[len - 1] != '\n') {
            put(out, n, &used, eol, eoln);
        }
        if (len > 0 && !fs_ini_ends_blank(text, len)) {
            put(out, n, &used, eol, eoln);
        }
        put(out, n, &used, "[", 1);
        put(out, n, &used, section, strlen(section));
        put(out, n, &used, "]", 1);
        put(out, n, &used, eol, eoln);
        put(out, n, &used, setting, strlen(setting));
        put(out, n, &used, eol, eoln);
    }
    if (n > 0) {
        out[used < n ? used : n - 1] = '\0';
    }
    return used;
}

size_t fs_config_set_language(const char *text, size_t len, fs_lang lang, char *out, size_t n)
{
    return set_key(text, len, "general", "language", lang == FS_LANG_ES ? "es" : "en", true, out, n);
}

size_t fs_config_set_browser(const char *text, size_t len, bool on, char *out, size_t n)
{
    return set_key(text, len, "apps", "universal_db_browser", on ? "true" : "false", false, out, n);
}

size_t fs_config_set_sound(const char *text, size_t len, bool on, char *out, size_t n)
{
    return set_key(text, len, "general", "sound", on ? "true" : "false", true, out, n);
}

size_t fs_config_default_text(char *buf, size_t n)
{
    static const char TEXT[] =
        "; FirmSync settings. Delete this file to get these defaults back.\n"
        "; SD paths start with sdmc:/. On CTRNAND only /boot.firm or a path inside /rw/luma/\n"
        "; is allowed.\n"
        "\n"
        "[general]\n"
        "language = en                 ; en = English, es = Español\n"
        "include_prereleases = false\n"
        "min_battery_percent = 20      ; no NAND writes below this unless charging\n"
        "dry_run = false               ; true: do everything except the final rename\n"
        "sound = true                  ; menu sounds (they need sdmc:/3ds/dspfirm.cdc)\n"
        "\n"
        "[luma]\n"
        "enabled = true\n"
        "sd_path = sdmc:/boot.firm\n"
        "ctrnand_sync = true\n"
        "ctrnand_path = /boot.firm     ; path inside CTRNAND\n"
        "update_boot3dsx = true        ; also update the release's Homebrew Menu\n"
        "boot3dsx_path = sdmc:/boot.3dsx\n"
        "update_cacert = true          ; also update the release's cacert.pem\n"
        "cacert_path = sdmc:/config/ssl/cacert.pem\n"
        "\n"
        "[godmode9]\n"
        "enabled = true\n"
        "sd_payload_path = sdmc:/luma/payloads/GodMode9.firm\n"
        "update_gm9_folder = true\n"
        "gm9_folder_path = sdmc:/gm9\n"
        "ctrnand_payload_sync = true   ; also keep a copy in CTRNAND (used when booting without SD)\n"
        "ctrnand_payload_path = /rw/luma/payloads/GodMode9.firm\n"
        "\n"
        "[apps]\n"
        "universal_db_browser = false ; true: search Universal-DB from the Apps page (Y)\n"
        "\n"
        "; Other homebrew apps to install and keep up to date go in sdmc:/3ds/firmsync/apps.ini\n"
        "; (one [name] section with repo = owner/name per app; see the README).\n";
    if (n > 0) {
        snprintf(buf, n, "%s", TEXT);
    }
    return sizeof(TEXT) - 1;
}
