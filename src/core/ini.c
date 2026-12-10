#include "core/ini.h"

#include <string.h>

bool fs_ini_next_line(const char *text, size_t len, size_t *pos, fs_ini_line *l)
{
    if (*pos >= len) {
        return false;
    }
    l->start = *pos;
    l->bom = 0;
    l->s = text + *pos;
    const char *nl = memchr(l->s, '\n', len - *pos);
    l->n = nl ? (size_t)(nl - l->s) : len - *pos;
    *pos += l->n + (nl ? 1 : 0);
    l->end = *pos;
    if (l->n > 0 && l->s[l->n - 1] == '\r') {
        l->n--;
    }
    if (l->start == 0 && l->n >= 3 && memcmp(l->s, "\xEF\xBB\xBF", 3) == 0) {
        l->bom = 3;
        l->s += 3;
        l->n -= 3;
    }
    return true;
}

static bool is_space(char c)
{
    return c == ' ' || c == '\t';
}

void fs_ini_trim(const char **s, size_t *n)
{
    while (*n > 0 && is_space(**s)) {
        (*s)++;
        (*n)--;
    }
    while (*n > 0 && is_space((*s)[*n - 1])) {
        (*n)--;
    }
}

bool fs_ini_header(const fs_ini_line *l, const char **name, size_t *nn)
{
    const char *s = l->s;
    size_t n = l->n;
    fs_ini_trim(&s, &n);
    if (n < 2 || s[0] != '[' || s[n - 1] != ']') {
        return false;
    }
    *name = s + 1;
    *nn = n - 2;
    fs_ini_trim(name, nn);
    return true;
}

bool fs_ini_blank_or_comment(const fs_ini_line *l)
{
    const char *s = l->s;
    size_t n = l->n;
    fs_ini_trim(&s, &n);
    return n == 0 || s[0] == ';' || s[0] == '#';
}

const char *fs_ini_eol(const char *text, size_t len)
{
    const char *nl = text != NULL ? memchr(text, '\n', len) : NULL;
    return nl != NULL && nl > text && nl[-1] == '\r' ? "\r\n" : "\n";
}

bool fs_ini_ends_blank(const char *text, size_t len)
{
    if (len == 0 || text[len - 1] != '\n') {
        return false;
    }
    size_t k = len - 1; /* the final '\n' */
    if (k > 0 && text[k - 1] == '\r') {
        k--;
    }
    return k == 0 || text[k - 1] == '\n';
}
