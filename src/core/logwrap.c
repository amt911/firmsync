#include "core/logwrap.h"

#include <string.h>

/* Length in bytes of the character starting at s[i]: the lead byte and its continuation bytes. */
static size_t char_len(const char *s, size_t i)
{
    size_t k = 1;
    while (s[i + k] != '\0' && ((unsigned char)s[i + k] & 0xC0) == 0x80)
        k++;
    return k;
}

/* Offset after `k` characters starting at `from` (or the end of the string). */
static size_t advance(const char *s, size_t from, size_t k)
{
    size_t i = from;
    while (k > 0 && s[i] != '\0') {
        i += char_len(s, i);
        k--;
    }
    return i;
}

static size_t count_chars(const char *s, size_t from)
{
    size_t n = 0;
    for (size_t i = from; s[i] != '\0'; i += char_len(s, i))
        n++;
    return n;
}

/* Wraps one line. `out` may be NULL (only counts). Returns the number of rows, at most
 * FS_WRAP_LINE_ROWS. */
static int wrap_one(const fs_wrap_cfg *cfg, const char *s, int line, fs_wrap_row *out)
{
    size_t len = strlen(s), p = 0;
    int rows = 0;
    bool first = true;

    for (;;) {
        float avail = first ? cfg->maxw : cfg->maxw - cfg->indent;
        if (rows == FS_WRAP_LINE_ROWS - 1) {
            if (out != NULL)
                out[rows] = (fs_wrap_row){FS_WRAP_CUT_REST, line, 0, 0, true};
            return rows + 1;
        }
        /* Most characters from p that fit (at least one, so every row makes progress). */
        size_t lo = 0, nchars = count_chars(s, p), hi = nchars;
        while (lo < hi) {
            size_t mid = (lo + hi + 1) / 2;
            if (cfg->measure(cfg->ctx, s + p, advance(s, p, mid) - p) <= avail)
                lo = mid;
            else
                hi = mid - 1;
        }
        if (lo == 0 && nchars > 0)
            lo = 1;
        size_t e = advance(s, p, lo), next = e, end = e;
        if (e < len) {
            /* The row ends before the end of the line: prefer the last space inside [p, e]. */
            size_t q = e + 1;
            while (q > p + 1 && s[q - 1] != ' ')
                q--;
            if (q > p + 1) {
                end = q - 1;
                next = q;
            }
        }
        while (end > p && s[end - 1] == ' ')
            end--;
        if (out != NULL)
            out[rows] = (fs_wrap_row){FS_WRAP_TEXT, line, (int)p, (int)(end - p), !first};
        rows++;
        if (next >= len)
            return rows;
        while (s[next] == ' ')
            next++;
        if (s[next] == '\0')
            return rows;
        p = next;
        first = false;
    }
}

static int wrap_from_start(const char *const *lines, int n, const fs_wrap_cfg *cfg, fs_wrap_row *rows)
{
    fs_wrap_row tmp[FS_WRAP_LINE_ROWS];
    int used = 0;
    for (int i = 0; i < n; i++) {
        int c = wrap_one(cfg, lines[i], i, tmp);
        if (used + c > FS_WRAP_MAX_ROWS) {
            /* one row for the marker, dropping the last kept line whole when there is none left */
            if (used == FS_WRAP_MAX_ROWS) {
                int line = rows[used - 1].line;
                while (used > 0 && rows[used - 1].line == line)
                    used--;
            }
            rows[used++] = (fs_wrap_row){FS_WRAP_CUT_NEWER, -1, 0, 0, false};
            return used;
        }
        memcpy(rows + used, tmp, (size_t)c * sizeof(*tmp));
        used += c;
    }
    return used;
}

int fs_wrap_lines(const char *const *lines, int n, const fs_wrap_cfg *cfg, fs_wrap_row *rows)
{
    fs_wrap_row tmp[FS_WRAP_LINE_ROWS];
    int used = 0, from, start = FS_WRAP_MAX_ROWS;

    if (lines == NULL || cfg == NULL || cfg->measure == NULL || rows == NULL || n <= 0)
        return 0;
    if (cfg->keep_first)
        return wrap_from_start(lines, n, cfg, rows);
    /* Newest lines first, each wrapped (measured) once, its rows stacked from the end of `rows`; the first line
     * that does not fit stops it. */
    for (from = n; from > 0 && n - from < FS_WRAP_MAX_ROWS; from--) {
        int c = wrap_one(cfg, lines[from - 1], from - 1, tmp);
        if (used + c > FS_WRAP_MAX_ROWS)
            break;
        start -= c;
        memcpy(rows + start, tmp, (size_t)c * sizeof(*tmp));
        used += c;
    }
    int lead = 0;
    if (from > 0) {
        /* Older lines are left out: one row for the marker, dropping the oldest kept lines whole until it fits. */
        while (used > FS_WRAP_MAX_ROWS - 1) {
            int line = rows[start].line;
            while (used > 0 && rows[start].line == line) {
                start++;
                used--;
            }
        }
        rows[0] = (fs_wrap_row){FS_WRAP_CUT_OLDER, -1, 0, 0, false};
        lead = 1;
    }
    memmove(rows + lead, rows + start, (size_t)used * sizeof(*rows));
    return lead + used;
}

bool fs_wrap_window_lines(const fs_wrap_row *rows, int nrows, int first, int visible, int *lo, int *hi)
{
    bool any = false;
    if (rows == NULL || lo == NULL || hi == NULL)
        return false;
    for (int i = first < 0 ? 0 : first; i < first + visible && i < nrows; i++) {
        if (rows[i].line < 0)
            continue;
        if (!any)
            *lo = rows[i].line;
        *hi = rows[i].line;
        any = true;
    }
    return any;
}
