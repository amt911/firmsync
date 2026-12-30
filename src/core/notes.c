#include "core/notes.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

void fs_notes_free(fs_notes *n)
{
    free(n->text);
    n->text = NULL;
    n->cut = false;
}

/* The longest prefix of s[0, len) of at most `max` bytes that does not end inside a UTF-8 character. */
static size_t whole(const char *s, size_t len, size_t max)
{
    if (len <= max) {
        return len;
    }
    size_t k = max;
    while (k > 0 && ((unsigned char)s[k] & 0xC0) == 0x80) {
        k--;
    }
    return k > 0 ? k : max; /* only continuation bytes: not UTF-8, cut anywhere */
}

fs_notes fs_notes_copy(const char *text)
{
    fs_notes n = {NULL, false};
    if (text == NULL || text[strspn(text, " \t\r\n")] == '\0') {
        return n;
    }
    size_t len = strlen(text), keep = whole(text, len, FS_NOTES_MAX);
    n.text = malloc(keep + 1);
    if (n.text != NULL) {
        memcpy(n.text, text, keep);
        n.text[keep] = '\0';
        n.cut = keep < len;
    }
    return n;
}

/* ---- Markdown to plain text ---- */

typedef struct {
    char *out; /* the finished lines */
    size_t n;
    char *line; /* the line being built */
    size_t len;
    bool blank; /* a blank line waits for the next line with text */
} sink;

static void put(sink *k, char c)
{
    k->line[k->len++] = c;
}

/* Ends the line being built: trailing spaces go, blank lines are joined, a long line is split at a space (or anywhere). */
static void end_line(sink *k)
{
    while (k->len > 0 && k->line[k->len - 1] == ' ') {
        k->len--;
    }
    if (k->len == 0) {
        k->blank = k->n > 0;
        return;
    }
    if (k->n > 0) {
        k->out[k->n++] = '\n';
    }
    if (k->blank) {
        k->out[k->n++] = '\n';
        k->blank = false;
    }
    const char *s = k->line;
    size_t left = k->len;
    while (left > FS_NOTES_LINE_MAX) {
        size_t e = FS_NOTES_LINE_MAX, skip = 1;
        while (e > 0 && s[e] != ' ') {
            e--;
        }
        if (e == 0) {
            e = whole(s, left, FS_NOTES_LINE_MAX);
            skip = 0;
        }
        memcpy(k->out + k->n, s, e);
        k->n += e;
        k->out[k->n++] = '\n';
        s += e + skip;
        left -= e + skip;
    }
    memcpy(k->out + k->n, s, left);
    k->n += left;
    k->len = 0;
}

static bool word(char c)
{
    return isalnum((unsigned char)c) || ((unsigned char)c & 0x80) != 0;
}

static bool space(char c)
{
    return c == '\0' || c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

/* How far a link's parts and an HTML tag are looked for. A text full of open brackets must not cost the square of its length. */
#define SCAN_MAX 400

/* s[0] opens a bracket: the index of the one that closes it on this line, 0 when none does (or it is too far). */
static size_t closing(const char *s, char open, char close)
{
    int depth = 0;
    for (size_t i = 0; i < SCAN_MAX && s[i] != '\0' && s[i] != '\n'; i++) {
        if (s[i] == '\\' && ispunct((unsigned char)s[i + 1])) {
            i++;
        } else if (s[i] == open) {
            depth++;
        } else if (s[i] == close && --depth == 0) {
            return i;
        }
    }
    return 0;
}

/* s starts with '[': the length of "[label](target)" (and the index of its ']' in *label_end), 0 when it is not a link. */
static size_t link_len(const char *s, size_t *label_end)
{
    size_t b = closing(s, '[', ']');
    if (b == 0 || s[b + 1] != '(') {
        return 0;
    }
    size_t p = closing(s + b + 1, '(', ')');
    *label_end = b;
    return p == 0 ? 0 : b + 1 + p + 1;
}

/* A line of three or more of the same -, * or _: a rule, not shown. */
static bool rule(const char *s)
{
    char c = *s;
    int n = 0;
    for (; *s != '\0' && *s != '\n'; s++) {
        if (*s == c) {
            n++;
        } else if (!space(*s)) {
            return false;
        }
    }
    return n >= 3 && (c == '-' || c == '*' || c == '_');
}

/* What starts a line: indent (kept), a heading's marks (dropped), a bullet ("- "). Returns the bytes read. */
static size_t line_start(sink *k, const char *s)
{
    size_t i = 0;
    while (s[i] == ' ' || s[i] == '\t') {
        put(k, ' ');
        i++;
    }
    if (rule(s + i)) {
        return i + strcspn(s + i, "\n");
    }
    size_t h = strspn(s + i, "#");
    if (h > 0 && h <= 6 && s[i + h] == ' ') {
        return i + h + strspn(s + i + h, " ");
    }
    if ((s[i] == '*' || s[i] == '+' || s[i] == '-') && s[i + 1] == ' ') {
        put(k, '-');
        put(k, ' ');
        i += 2;
    }
    return i;
}

/* The bytes of an emphasis mark at s[i] (**, __, * or _), 0 when it is ordinary text: 2 * 3, snake_case. */
static size_t emphasis(const char *s, size_t i)
{
    char c = s[i];
    if (c != '*' && c != '_') {
        return 0;
    }
    size_t n = s[i + 1] == c ? 2 : 1;
    char before = i > 0 ? s[i - 1] : ' ', after = s[i + n];
    if (n == 2 && c == '*') {
        return 2;
    }
    bool opens = !word(before) && !space(after), closes = !space(before) && !word(after);
    return opens || closes ? n : 0;
}

/* The line at s is blank or starts a list item: what was open before it is over. */
static bool ends_paragraph(const char *s)
{
    s += strspn(s, " \t\r");
    return *s == '\n' || ((*s == '-' || *s == '*' || *s == '+') && s[1] == ' ');
}

/* HTML at s ('<'): the bytes to skip, 0 when it is ordinary text. An unclosed comment hides the rest, as in a browser. */
static size_t html(const char *s)
{
    if (strncmp(s, "<!--", 4) == 0) {
        const char *e = strstr(s + 4, "-->");
        return e != NULL ? (size_t)(e - s) + 3 : strlen(s);
    }
    if (isalpha((unsigned char)s[1]) || s[1] == '/') {
        size_t name = 1;
        while (isalnum((unsigned char)s[name]) || s[name] == '/') {
            name++;
        }
        bool attributes = isspace((unsigned char)s[name]) != 0; /* only these may go on in the next line */
        for (size_t i = 1; i < SCAN_MAX && s[i] != '\0'; i++) {
            if (s[i] == '>') {
                return i + 1;
            }
            if (s[i] == '\n' && (!attributes || ends_paragraph(s + i + 1))) {
                return 0;
            }
        }
    }
    return 0;
}

static bool line_break_tag(const char *s)
{
    return (s[1] == 'b' || s[1] == 'B') && (s[2] == 'r' || s[2] == 'R') && (s[3] == '>' || s[3] == '/' || s[3] == ' ');
}

/* A character the bundled font lacks sends its whole row to the system font: these, common in notes, become ASCII. */
static const char *const TYPOGRAPHY[][2] = {{"\xe2\x86\x92", "->"}, {"\xe2\x86\x90", "<-"}, {"\xe2\x80\x98", "'"},  {"\xe2\x80\x99", "'"}, {"\xe2\x80\x9c", "\""},
                                            {"\xe2\x80\x9d", "\""}, {"\xe2\x80\x93", "-"},  {"\xe2\x80\x94", "-"}, {"\xe2\x80\xa2", "-"}};
static const char *const ENTITIES[][2] = {{"&amp;", "&"}, {"&lt;", "<"}, {"&gt;", ">"}, {"&quot;", "\""}, {"&#39;", "'"}, {"&nbsp;", " "}};

/* s starts with a row's first text: puts the second one (never longer) and returns the bytes read; 0 = none of them. */
static size_t swap(sink *k, const char *s, const char *const (*map)[2], size_t rows)
{
    for (size_t m = 0; m < rows; m++) {
        size_t n = strlen(map[m][0]);
        if (strncmp(s, map[m][0], n) == 0) {
            for (const char *t = map[m][1]; *t != '\0'; t++) {
                put(k, *t);
            }
            return n;
        }
    }
    return 0;
}

#define SWAP(k, s, map) swap((k), (s), (map), sizeof(map) / sizeof((map)[0]))

/* The line at s is a ``` fence: its length, else 0. More backticks after the first run: code inside a line of text. */
static size_t fence_len(const char *s)
{
    size_t i = strspn(s, " \t");
    size_t run = strspn(s + i, "`"), end = i + strcspn(s + i, "\n");
    return run >= 3 && i + run + strcspn(s + i + run, "`\n") == end ? end : 0;
}

/* The lines of a code block, as they are, up to its closing fence (or the end). s is after the opening one. Returns the bytes read. */
static size_t code_block(sink *k, const char *s)
{
    size_t i = 0, n;
    while (s[i] == '\n') {
        end_line(k);
        i++;
        if ((n = fence_len(s + i)) > 0) {
            return i + n;
        }
        while (s[i] != '\0' && s[i] != '\n') {
            if ((n = SWAP(k, s + i, TYPOGRAPHY)) == 0) {
                if (s[i] != '\r') {
                    put(k, s[i] == '\t' ? ' ' : s[i]);
                }
                n = 1;
            }
            i += n;
        }
    }
    return i;
}

/* The start of a line at s: a whole code block, or the marks of a line of text. Returns the bytes read. */
static size_t begin_line(sink *k, const char *s)
{
    size_t f = fence_len(s);
    return f > 0 ? f + code_block(k, s + f) : line_start(k, s);
}

static void convert(sink *k, const char *s)
{
    size_t label_end = 0, link_end = 0; /* of the link being read (link_end 0: none): its label is shown, the rest skipped */
    bool code = false;
    for (size_t i = begin_line(k, s); s[i] != '\0';) {
        char c = s[i];
        size_t end = 0, n;
        if (link_end > 0 && i >= label_end) { /* (a tag inside the label may have gone past its end) */
            i = i > link_end ? i : link_end;
            link_end = 0;
        } else if (c == '\n') {
            end_line(k);
            code = false;
            i++;
            i += begin_line(k, s + i);
        } else if ((n = SWAP(k, s + i, TYPOGRAPHY)) > 0) {
            i += n;
        } else if (c == '`') {
            code = !code;
            i++;
        } else if (code || c == '\r') {
            if (c != '\r') {
                put(k, c);
            }
            i++;
        } else if (c == '\\' && ispunct((unsigned char)s[i + 1])) {
            put(k, s[i + 1]);
            i += 2;
        } else if (c == '&' && (n = SWAP(k, s + i, ENTITIES)) > 0) {
            i += n;
        } else if (c == '!' && s[i + 1] == '[' && (n = link_len(s + i + 1, &end)) > 0) {
            i += 1 + n;
        } else if (c == '[' && link_end == 0 && (n = link_len(s + i, &end)) > 0) {
            label_end = i + end;
            link_end = i + n;
            i++;
        } else if (c == '<' && (n = html(s + i)) > 0) {
            if (strncmp(s + i, "<http://", 8) == 0 || strncmp(s + i, "<https://", 9) == 0) {
                for (size_t u = i + 1; u < i + n - 1; u++) {
                    put(k, s[u]);
                }
            } else if (line_break_tag(s + i) && s[i + n + strspn(s + i + n, " \r")] != '\n') { /* (a line that ends there breaks once) */
                end_line(k);
            }
            i += n;
        } else if ((n = emphasis(s, i)) > 0) {
            i += n;
        } else {
            if (c == '_' && s[i + 1] == '_') { /* a__b: both are text, the second is not looked at again */
                put(k, c);
                i++;
            }
            put(k, c == '\t' ? ' ' : c);
            i++;
        }
    }
    end_line(k);
}

char *fs_notes_plain(const fs_notes *n, fs_lang lang)
{
    if (n->text == NULL) {
        return NULL;
    }
    const char *more = FS_TR(lang, "(The text goes on: see the release's page.)", "(El texto sigue: mira la página de la versión.)");
    size_t len = strlen(n->text);
    /* The text never grows, but for the line breaks: one per FS_NOTES_LINE_MAX - 3 bytes at most where a line has no space. */
    sink k = {malloc(len + len / (FS_NOTES_LINE_MAX - 3) + strlen(more) + 4), 0, malloc(len + 1), 0, false};
    if (k.out == NULL || k.line == NULL) {
        free(k.out);
        free(k.line);
        return NULL;
    }
    convert(&k, n->text);
    free(k.line);
    if (n->cut) {
        if (k.n > 0) {
            k.out[k.n++] = '\n';
        }
        strcpy(k.out + k.n, more);
        k.n += strlen(more);
    }
    if (k.n == 0) {
        free(k.out);
        return NULL;
    }
    k.out[k.n] = '\0';
    return k.out;
}
