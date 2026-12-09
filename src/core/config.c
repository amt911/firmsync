#include "core/config.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#define MAX_LINE 511 /* bytes per line, without the line ending */

/* SEC_APP is every [app:<name>] section: one per extra app, its keys go into cfg->apps[i]. */
typedef enum { SEC_GENERAL, SEC_LUMA, SEC_GM9, SEC_APP, SEC_COUNT } section_id;
static const char *const SECTION_NAMES[SEC_APP] = {"general", "luma", "godmode9"};
#define APP_PREFIX "app:"
#define FIRMSYNC_DIR "sdmc:/3ds/firmsync"

typedef enum { T_BOOL, T_PERCENT, T_LANG, T_SD_FILE, T_SD_DIR, T_CTRNAND, T_REPO, T_ASSET } value_type;

/* Extra rules on top of the type. */
#define R_FIRM 1u          /* must end in .firm */
#define R_BOOT_FIRM 2u     /* must be exactly /boot.firm */
#define R_UNDER_LUMA 4u    /* must be under /rw/luma/ */
#define R_3DSX 8u          /* must end in .3dsx */
#define R_REQUIRED 16u     /* an [app:] section without it does not load */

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
#undef F
#define F(field) offsetof(fs_app_entry_t, field)
    {SEC_APP, "enabled", T_BOOL, F(enabled), 0},
    {SEC_APP, "repo", T_REPO, F(repo), R_REQUIRED},
    {SEC_APP, "asset", T_ASSET, F(asset), R_3DSX | R_REQUIRED},
    {SEC_APP, "path", T_SD_FILE, F(path), R_3DSX | R_REQUIRED},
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

/* Trims spaces and tabs at both ends of [*s, *s + *n). */
static void trim(const char **s, size_t *n)
{
    while (*n > 0 && is_space(**s)) {
        (*s)++;
        (*n)--;
    }
    while (*n > 0 && is_space((*s)[*n - 1])) {
        (*n)--;
    }
}

static bool equals(const char *s, size_t n, const char *word)
{
    return strlen(word) == n && memcmp(s, word, n) == 0;
}

/* `base` is the fs_config_t, or the fs_app_entry_t of an [app:] key; `sec` names the section in
 * messages ("luma", "app:Anemone3DS"). */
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

    if (k->type == T_REPO) {
        char repo[FS_REPO_MAX];
        bool fits = n < sizeof(repo);
        if (fits) {
            memcpy(repo, v, n);
            repo[n] = '\0';
        }
        if (!fits || !fs_github_repo_valid(repo)) {
            return fail(err, line,
                        FS_TR(lang, "[%s] %s = %.*s: must be owner/name, as in the GitHub address",
                              "[%s] %s = %.*s: tiene que ser propietario/nombre, como en la dirección de GitHub"),
                        sec, k->key, (int)n, v);
        }
        strcpy(field, repo);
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
        strcpy(field, asset);
        return true;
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
    if ((k->rules & R_BOOT_FIRM) && strcmp(path, "/boot.firm") != 0) {
        return fail(err, line,
                    FS_TR(lang, "[%s] %s: the CTRNAND boot.firm can only be /boot.firm",
                          "[%s] %s: el boot.firm de CTRNAND solo puede ser /boot.firm"),
                    sec, k->key);
    }
    if ((k->rules & R_UNDER_LUMA) && strncmp(path, "/rw/luma/", 9) != 0) {
        return fail(err, line,
                    FS_TR(lang, "[%s] %s = %s: must be inside /rw/luma/", "[%s] %s = %s: tiene que estar dentro de /rw/luma/"),
                    sec, k->key, path);
    }
    strcpy(field, path);
    return true;
}

static bool same_file(const char *a, const char *b)
{
    /* FAT names are case-insensitive. */
    for (; *a && *b; a++, b++) {
        char ca = (*a >= 'A' && *a <= 'Z') ? (char)(*a - 'A' + 'a') : *a;
        char cb = (*b >= 'A' && *b <= 'Z') ? (char)(*b - 'A' + 'a') : *b;
        if (ca != cb) {
            return false;
        }
    }
    return *a == *b;
}

static bool inside_folder(const char *path, const char *folder)
{
    size_t n = strlen(folder);
    char prefix[FS_PATH_MAX + 1];
    if (n + 1 >= sizeof(prefix) || strlen(path) <= n) {
        return false;
    }
    memcpy(prefix, path, n);
    prefix[n] = '\0';
    return path[n] == '/' && same_file(prefix, folder);
}

static bool check_destinations(const fs_config_t *cfg, fs_lang lang, fs_config_error_t *err)
{
    const struct {
        const char *name;
        const char *path;
    } files[] = {
        {"[luma] sd_path", cfg->luma.sd_path},
        {"[luma] boot3dsx_path", cfg->luma.boot3dsx_path},
        {"[luma] cacert_path", cfg->luma.cacert_path},
        {"[godmode9] sd_payload_path", cfg->gm9.sd_payload_path},
    };
    const size_t nfiles = sizeof(files) / sizeof(files[0]);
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
    for (size_t a = 0; a < cfg->napps; a++) {
        const fs_app_entry_t *app = &cfg->apps[a];
        for (size_t i = 0; i < nfiles; i++) {
            if (same_file(app->path, files[i].path)) {
                return fail(err, 0,
                            FS_TR(lang, "%s and [app:%s] path name the same file (%s)",
                                  "%s y [app:%s] path apuntan al mismo archivo (%s)"),
                            files[i].name, app->name, app->path);
            }
        }
        for (size_t b = 0; b < a; b++) {
            if (same_file(app->path, cfg->apps[b].path)) {
                return fail(err, 0,
                            FS_TR(lang, "[app:%s] path and [app:%s] path name the same file (%s)",
                                  "[app:%s] path y [app:%s] path apuntan al mismo archivo (%s)"),
                            cfg->apps[b].name, app->name, app->path);
            }
        }
        if (inside_folder(app->path, cfg->gm9.gm9_folder_path)) {
            return fail(err, 0,
                        FS_TR(lang, "[app:%s] path (%s) is inside [godmode9] gm9_folder_path (%s)",
                              "[app:%s] path (%s) está dentro de [godmode9] gm9_folder_path (%s)"),
                        app->name, app->path, cfg->gm9.gm9_folder_path);
        }
        if (inside_folder(app->path, FIRMSYNC_DIR)) {
            return fail(err, 0,
                        FS_TR(lang, "[app:%s] path (%s) is inside " FIRMSYNC_DIR ", FirmSync's own folder",
                              "[app:%s] path (%s) está dentro de " FIRMSYNC_DIR ", la carpeta de FirmSync"),
                        app->name, app->path);
        }
    }
    return true;
}

static bool app_name_char(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == ' ' || c == '.' ||
           c == '_' || c == '+' || c == '-';
}

/* [app:<name>] opens apps[napps]: a fresh entry, enabled until it says otherwise. */
static bool open_app(const char *name, size_t n, fs_config_t *cfg, int line, fs_lang lang, fs_config_error_t *err)
{
    trim(&name, &n);
    bool ok = n >= 1 && n < FS_APP_NAME_MAX;
    for (size_t i = 0; ok && i < n; i++) {
        ok = app_name_char(name[i]);
    }
    if (!ok) {
        return fail(err, line,
                    FS_TR(lang, "[" APP_PREFIX "%.*s]: an app name has 1 to %d characters: letters, digits, spaces and . _ + -",
                          "[" APP_PREFIX "%.*s]: el nombre de una app tiene de 1 a %d caracteres: letras, números, espacios y . _ + -"),
                    (int)n, name, FS_APP_NAME_MAX - 1);
    }
    if (cfg->napps == FS_APPS_MAX) {
        return fail(err, line, FS_TR(lang, "[" APP_PREFIX "%.*s]: at most %d apps", "[" APP_PREFIX "%.*s]: como mucho %d apps"),
                    (int)n, name, FS_APPS_MAX);
    }
    fs_app_entry_t *app = &cfg->apps[cfg->napps];
    memcpy(app->name, name, n);
    app->name[n] = '\0';
    for (size_t i = 0; i < cfg->napps; i++) {
        if (same_file(cfg->apps[i].name, app->name)) {
            return fail(err, line,
                        FS_TR(lang, "section [" APP_PREFIX "%s] appears twice (names ignore case)",
                              "la sección [" APP_PREFIX "%s] aparece dos veces (sin distinguir mayúsculas)"),
                        app->name);
        }
    }
    app->enabled = true;
    cfg->napps++;
    return true;
}

/* The [app:] section that started at `line` ends: it needs every R_REQUIRED key. */
static bool close_app(const fs_config_t *cfg, const bool *seen_key, int line, fs_lang lang, fs_config_error_t *err)
{
    for (size_t k = 0; k < NKEYS; k++) {
        if (KEYS[k].section == SEC_APP && (KEYS[k].rules & R_REQUIRED) && !seen_key[k]) {
            return fail(err, line, FS_TR(lang, "[" APP_PREFIX "%s]: missing %s", "[" APP_PREFIX "%s]: falta %s"),
                        cfg->apps[cfg->napps - 1].name, KEYS[k].key);
        }
    }
    return true;
}

static bool parse_into(const char *text, size_t len, fs_lang lang, fs_config_t *cfg, fs_config_error_t *err);

bool fs_config_parse(const char *text, size_t len, fs_lang lang, fs_config_t *cfg, fs_config_error_t *err)
{
    if (!parse_into(text, len, lang, cfg, err)) {
        memset(cfg, 0, sizeof(*cfg)); /* everything disabled, every path empty */
        return false;
    }
    return true;
}

static bool parse_into(const char *text, size_t len, fs_lang lang, fs_config_t *cfg, fs_config_error_t *err)
{
    fs_config_defaults(cfg);
    err->line = 0;
    err->message[0] = '\0';

    bool seen_section[SEC_COUNT] = {false};
    bool seen_key[NKEYS] = {false};
    int section = -1;
    int app_line = 0;                                 /* where the open [app:] section started */
    char label[sizeof(APP_PREFIX) + FS_APP_NAME_MAX] = ""; /* the open section, as messages name it */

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
            if (nn >= strlen(APP_PREFIX) && memcmp(name, APP_PREFIX, strlen(APP_PREFIX)) == 0) {
                if (!open_app(name + strlen(APP_PREFIX), nn - strlen(APP_PREFIX), cfg, line, lang, err)) {
                    return false;
                }
                section = SEC_APP;
                app_line = line;
                snprintf(label, sizeof(label), APP_PREFIX "%s", cfg->apps[cfg->napps - 1].name);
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
    return check_destinations(cfg, lang, err);
}

/* One line of the file: [s, s + n) without its ending; `end` is where the next line starts. */
typedef struct {
    const char *s;
    size_t n;
    size_t start, end;
} ini_line;

static bool next_line(const char *text, size_t len, size_t *pos, ini_line *l)
{
    if (*pos >= len) {
        return false;
    }
    l->start = *pos;
    l->s = text + *pos;
    const char *nl = memchr(l->s, '\n', len - *pos);
    l->n = nl ? (size_t)(nl - l->s) : len - *pos;
    *pos += l->n + (nl ? 1 : 0);
    l->end = *pos;
    if (l->n > 0 && l->s[l->n - 1] == '\r') {
        l->n--;
    }
    return true;
}

/* 1 = this line is [general], 0 = another section header, -1 = not a section header. */
static int section_header(const char *s, size_t n)
{
    trim(&s, &n);
    if (n < 2 || s[0] != '[' || s[n - 1] != ']') {
        return -1;
    }
    const char *name = s + 1;
    size_t nn = n - 2;
    trim(&name, &nn);
    return equals(name, nn, "general") ? 1 : 0;
}

/* When the line is `language = <value>`, stores the value (inline comment and spaces removed). */
static bool language_line(const char *s, size_t n, const char **v, size_t *vn)
{
    trim(&s, &n);
    const char *eq = memchr(s, '=', n);
    if (eq == NULL || s[0] == ';' || s[0] == '#') {
        return false;
    }
    const char *key = s;
    size_t kn = (size_t)(eq - s);
    trim(&key, &kn);
    if (!equals(key, kn, "language")) {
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
    while (next_line(text, len, &pos, &l)) {
        int h = section_header(l.s, l.n);
        if (h >= 0) {
            in_general = h == 1;
            continue;
        }
        const char *v;
        size_t vn;
        if (in_general && language_line(l.s, l.n, &v, &vn)) {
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

size_t fs_config_set_language(const char *text, size_t len, fs_lang lang, char *out, size_t n)
{
    const char *setting = lang == FS_LANG_ES ? "language = es" : "language = en";

    /* First pass: where the setting goes. */
    size_t pos = 0;
    ini_line l, header = {NULL, 0, 0, 0}, target = {NULL, 0, 0, 0};
    const char *value = NULL; /* the target's value inside `text` */
    size_t value_len = 0;
    bool in_general = false, have_header = false, have_target = false;
    while (!have_target && next_line(text, len, &pos, &l)) {
        int h = section_header(l.s, l.n);
        const char *v;
        size_t vn;
        if (h >= 0) {
            in_general = h == 1;
            if (in_general && !have_header) {
                header = l;
                have_header = true;
            }
        } else if (in_general && language_line(l.s, l.n, &v, &vn)) {
            target = l;
            value = v;
            value_len = vn;
            have_target = true;
        }
    }

    size_t used = 0;
    if (have_target && value_len > 0) { /* only the value changes: spacing and comment stay */
        size_t at = (size_t)(value - text);
        put(out, n, &used, text, at);
        put(out, n, &used, setting + strlen(setting) - 2, 2); /* "en" or "es" */
        put(out, n, &used, value + value_len, len - (at + value_len));
    } else if (have_target) { /* no value: rewrite the line, keep its ending */
        put(out, n, &used, text, target.start);
        put(out, n, &used, setting, strlen(setting));
        put(out, n, &used, target.s + target.n, len - (target.start + target.n));
    } else if (have_header) { /* new line right after [general], with the same ending */
        size_t ending = header.end - header.start - header.n;
        put(out, n, &used, text, header.end);
        if (ending == 0) {
            put(out, n, &used, "\n", 1);
        }
        put(out, n, &used, setting, strlen(setting));
        put(out, n, &used, ending ? header.s + header.n : "\n", ending ? ending : 1);
        put(out, n, &used, text + header.end, len - header.end);
    } else { /* no [general]: one goes at the top */
        put(out, n, &used, "[general]\n", 10);
        put(out, n, &used, setting, strlen(setting));
        put(out, n, &used, "\n\n", 2);
        put(out, n, &used, text, len);
    }
    if (n > 0) {
        out[used < n ? used : n - 1] = '\0';
    }
    return used;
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
        "; Other homebrew apps to keep up to date, at most 16: FirmSync only replaces each app's .3dsx\n"
        "; on the SD with the one from the latest release of its GitHub repo, and only when the file\n"
        "; is already there. One [app:<name>] section per app; to use this example, remove the ';'\n"
        "; at the start of its lines.\n"
        ";[app:Anemone3DS]\n"
        ";enabled = true\n"
        ";repo = astronautlevel2/Anemone3DS     ; owner/name, as in github.com/owner/name\n"
        ";asset = Anemone3DS.3dsx              ; the release file; * matches anything\n"
        ";path = sdmc:/3ds/Anemone3DS.3dsx\n";
    if (n > 0) {
        snprintf(buf, n, "%s", TEXT);
    }
    return sizeof(TEXT) - 1;
}
