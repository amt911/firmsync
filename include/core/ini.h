/* The line, trim and section-header reading shared by the config.ini / apps.ini parser and by every rewriter
 * (config.c set_key, appslist.c), so that all of them see the same headers. Pure, host-tested through them. */
#ifndef FIRMSYNC_CORE_INI_H
#define FIRMSYNC_CORE_INI_H

#include <stdbool.h>
#include <stddef.h>

typedef struct {
    const char *s;     /* the line without its ending (a trailing '\r' removed) and without a BOM on the first line */
    size_t n;
    size_t start, end; /* [start, end) in the text: the line with its ending and, on the first line, its BOM */
    size_t bom;        /* 3 on a first line that starts with a UTF-8 BOM, else 0 */
} fs_ini_line;

/* Next line from *pos; false at the end of the text. */
bool fs_ini_next_line(const char *text, size_t len, size_t *pos, fs_ini_line *l);

/* Trims spaces and tabs (only those) at both ends. */
void fs_ini_trim(const char **s, size_t *n);

/* A section header `[name]` (trimmed, name trimmed too): true with the name. */
bool fs_ini_header(const fs_ini_line *l, const char **name, size_t *nn);

/* A line that is empty or a ';' / '#' comment (after trimming). */
bool fs_ini_blank_or_comment(const fs_ini_line *l);

/* The file's line ending: "\r\n" when its first line ends that way, else "\n". */
const char *fs_ini_eol(const char *text, size_t len);

/* The text ends with a blank line (an empty last line ending in '\n', with or without '\r'). */
bool fs_ini_ends_blank(const char *text, size_t len);

#endif
