/* Word wrap of log lines into display rows (pure logic: the UI supplies the width measure). */
#ifndef FIRMSYNC_CORE_LOGWRAP_H
#define FIRMSYNC_CORE_LOGWRAP_H

#include <stdbool.h>
#include <stddef.h>

/* Caps, so memory is bounded and a cap reached is shown, never silent:
 * - one log line takes at most FS_WRAP_LINE_ROWS rows: FS_WRAP_LINE_ROWS - 1 of text, then a
 *   FS_WRAP_CUT_REST row when text is left over;
 * - the whole list takes at most FS_WRAP_MAX_ROWS rows; when the newest lines fill it, the older
 *   lines that do not fit are dropped whole and the first row is a FS_WRAP_CUT_OLDER row (with keep_first: the last
 *   lines, and the last row is a FS_WRAP_CUT_NEWER row). */
#define FS_WRAP_LINE_ROWS 16
#define FS_WRAP_MAX_ROWS 256

typedef enum {
    FS_WRAP_TEXT = 0,      /* text: line[off, off + len) */
    FS_WRAP_CUT_OLDER = 1, /* marker: older lines are not shown */
    FS_WRAP_CUT_REST = 2,  /* marker: the rest of `line` is not shown */
    FS_WRAP_CUT_NEWER = 3  /* marker: the lines after this one are not shown (keep_first) */
} fs_wrap_kind;

typedef struct {
    int kind;  /* fs_wrap_kind */
    int line;  /* index in the lines passed in; -1 for FS_WRAP_CUT_OLDER and FS_WRAP_CUT_NEWER */
    int off;   /* TEXT: first byte of the row in its line */
    int len;   /* TEXT: bytes of the row (no trailing spaces) */
    bool cont; /* TEXT: a continuation row (the UI indents it); CUT_REST rows are also indented */
} fs_wrap_row;

/* Width in pixels of s[0, len). `s` is valid UTF-8 cut on a character boundary (or as invalid as the input). */
typedef float (*fs_wrap_measure_fn)(void *ctx, const char *s, size_t len);

typedef struct {
    float maxw;   /* width of a first row */
    float indent; /* continuation rows are indent narrower */
    fs_wrap_measure_fn measure;
    void *ctx;
    bool keep_first; /* a text read from its beginning: when it does not fit, the last lines go, not the older ones */
} fs_wrap_cfg;

/* Wraps `lines[0..n)` (NUL-terminated, no control characters: the caller sanitizes them) into
 * `rows` (capacity FS_WRAP_MAX_ROWS), oldest first. A row never exceeds its width except a single
 * character wider than the row. Breaks at spaces (runs of spaces at a break are dropped); a word
 * longer than a row breaks on a UTF-8 character boundary. An empty line is one empty row.
 * Returns the number of rows; 0 for n <= 0 or invalid arguments. */
int fs_wrap_lines(const char *const *lines, int n, const fs_wrap_cfg *cfg, fs_wrap_row *rows);

/* The log lines (0-based indexes) with text in rows[first, first + visible): sets *lo and *hi to
 * the first and last one. False when no text row is in the window. */
bool fs_wrap_window_lines(const fs_wrap_row *rows, int nrows, int first, int visible, int *lo, int *hi);

#endif
