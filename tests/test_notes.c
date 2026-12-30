#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "check.h"
#include "core/notes.h"

/* `md` in plain text, "" when nothing is left. */
static const char *plain(const char *md)
{
    static char b[20000];
    fs_notes n = fs_notes_copy(md);
    char *p = fs_notes_plain(&n, FS_LANG_EN);
    snprintf(b, sizeof(b), "%s", p != NULL ? p : "");
    free(p);
    fs_notes_free(&n);
    CHECK(n.text == NULL);
    return b;
}

static void test_marks(void)
{
    CHECK_EQ_STR(plain("## Title"), "Title");
    CHECK_EQ_STR(plain("#hashtag, #2245"), "#hashtag, #2245");
    CHECK_EQ_STR(plain("**a** and `b`"), "a and b");
    CHECK_EQ_STR(plain("__a__ and _b_, *c*."), "a and b, c.");
    CHECK_EQ_STR(plain("snake_case_name and a__b"), "snake_case_name and a__b");
    CHECK_EQ_STR(plain("2 * 3 _ 4"), "2 * 3 _ 4");
    CHECK_EQ_STR(plain("`_nds/**/x_`"), "_nds/**/x_");
    CHECK_EQ_STR(plain("a \\*b\\* c\\d"), "a *b* c\\d");
    CHECK_EQ_STR(plain("a\n---\nb\n* * *\nc"), "a\n\nb\n\nc");
    CHECK_EQ_STR(plain("```foo``` is fixed\n- **b** [x](y)\nend"), "foo is fixed\n- b x\nend"); /* code in a line, not a fence */
    /* a code block is shown as it is, set apart */
    CHECK_EQ_STR(plain("```c\n__init__ *.3dsx a_b* <!-- [x](y)\n---\n# no\n```\n**b**"), "__init__ *.3dsx a_b* <!-- [x](y)\n---\n# no\n\nb");
}

static void test_links_and_html(void)
{
    CHECK_EQ_STR(plain("see [the **text**](https://x/a(b)) now"), "see the text now");
    CHECK_EQ_STR(plain("a ![i](u) b"), "a  b");
    CHECK_EQ_STR(plain("[![badge](u)](v)end"), "end");
    CHECK_EQ_STR(plain("[fixed] it (#12)"), "[fixed] it (#12)");
    CHECK_EQ_STR(plain("a<!-- c\nc2 -->b"), "ab");
    CHECK_EQ_STR(plain("a<br>b</p><BR/>c<bravo>"), "a\nb\nc");
    CHECK_EQ_STR(plain("a <img\n  src=\"u\"> b"), "a  b");
    CHECK_EQ_STR(plain("a <b\n\nc > d"), "a <b\n\nc > d"); /* a tag does not cross a blank line */
    CHECK_EQ_STR(plain("a &amp;&lt;b&gt; &quot;c&#39; &nbsp;&x"), "a &<b> \"c'  &x");
    CHECK_EQ_STR(plain("- speed <v2\n- second\n  * third\n- menu -> list"), "- speed <v2\n- second\n  - third\n- menu -> list");
    CHECK_EQ_STR(plain("a <http://x\nb> c"), "a <http://x\nb> c"); /* only a tag's name may be followed by more lines */
    CHECK_EQ_STR(plain("a<br>\nb<br/> \r\nc"), "a\nb\nc"); /* one break, not two */
    /* a link whose text has an escape or a tag, and the links after it */
    CHECK_EQ_STR(plain("[a\\]b](u) x [c](v)\n[d](w)"), "a]b x c\nd");
    CHECK_EQ_STR(plain("[a\\](u) x [c](v)\n[d](w)"), "[a](u) x c\nd");
    CHECK_EQ_STR(plain("[x <i](u) > y](z)\n[q](r)"), "x  y](z)\nq");
    CHECK_EQ_STR(plain("<https://x.y>"), "https://x.y");
    CHECK_EQ_STR(plain("a < b > c <3"), "a < b > c <3");
}

static void test_lines(void)
{
    CHECK_EQ_STR(plain("* x\n    + y\n- z"), "- x\n    - y\n- z");
    CHECK_EQ_STR(plain("\r\n\r\na  \r\nb\r\n\r\n\r\n\r\nc\r\n"), "a\nb\n\nc");
    CHECK_EQ_STR(plain("a\n<p>\n \n</p>\nb"), "a\n\nb");
}

/* A 3DS runs at 268 MHz: no text of the maximum size may take time that grows with its square. Bounded here by the clock, with room. */
static void test_hostile(void)
{
    static const char *const units[] = {"[", "![", "<a", "[(", "\\[", "[a](", "`", "_", "*a", "<!--", "&"};
    for (size_t u = 0; u < sizeof(units) / sizeof(units[0]); u++) {
        static char big[FS_NOTES_MAX + 1];
        size_t n = strlen(units[u]), k = 0;
        for (; k + n <= FS_NOTES_MAX; k += n) {
            memcpy(big + k, units[u], n);
        }
        big[k] = '\0';
        clock_t t = clock();
        for (int i = 0; i < 20; i++) {
            fs_notes notes = {big, false};
            free(fs_notes_plain(&notes, FS_LANG_EN));
        }
        double ms = (double)(clock() - t) * 1000.0 / CLOCKS_PER_SEC / 20;
        CHECK(ms < 30);
        if (getenv("NOTES_TIMES") != NULL) {
            printf("%-6s %.2f ms\n", units[u], ms);
        }
    }
}

/* One character the bundled font lacks sends its whole row to the system font, so common typography becomes ASCII. */
static void test_typography(void)
{
    CHECK_EQ_STR(plain("Settings \xe2\x86\x92 Start, `a\xe2\x86\x92" "b`"), "Settings -> Start, a->b");
    CHECK_EQ_STR(plain("\xe2\x80\x9cit\xe2\x80\x99s\xe2\x80\x9d \xe2\x80\x94 ok"), "\"it's\" - ok");
    CHECK_EQ_STR(plain("\xe2\x80\xa2 x"), "- x");
    CHECK_EQ_STR(plain("\xc3\xb1 \xd0\xb0 \xe2"), "\xc3\xb1 \xd0\xb0 \xe2"); /* the rest stays, a broken end too */
}

/* Nothing is read past the end, whatever is left open. */
static void test_unclosed(void)
{
    CHECK_EQ_STR(plain("a **"), "a");
    CHECK_EQ_STR(plain("a ["), "a [");
    CHECK_EQ_STR(plain("a [b]("), "a [b](");
    CHECK_EQ_STR(plain("a !["), "a ![");
    CHECK_EQ_STR(plain("a <!-- b"), "a");
    CHECK_EQ_STR(plain("a <b"), "a <b");
    CHECK_EQ_STR(plain("a `_b"), "a _b");
    CHECK_EQ_STR(plain("a \\"), "a \\");
    CHECK_EQ_STR(plain("#"), "#");
}

static void test_nothing(void)
{
    CHECK(fs_notes_copy(NULL).text == NULL);
    CHECK(fs_notes_copy("").text == NULL);
    CHECK(fs_notes_copy(" \r\n\t").text == NULL);
    CHECK_EQ_STR(plain("![only](an-image)"), "");
    fs_notes none = {NULL, false};
    CHECK(fs_notes_plain(&none, FS_LANG_EN) == NULL);
}

static void test_long_line(void)
{
    char md[2001];
    memset(md, 'a', 2000);
    md[2000] = '\0';
    md[500] = ' '; /* the first piece ends at the space, the next ones have none */
    const char *p = plain(md);
    CHECK_EQ_INT(strcspn(p, "\n"), 500);
    CHECK_EQ_INT(strcspn(p + 501, "\n"), 600);
    CHECK_EQ_INT(strcspn(p + 1102, "\n"), 600);
    CHECK_EQ_INT(strlen(p + 1703), 299);
    /* a character is never split: 'a' and then two-byte ones, so byte 600 falls inside one */
    strcpy(md, "a");
    for (int i = 0; i < 400; i++) {
        strcat(md, "\xc3\xa9");
    }
    p = plain(md);
    CHECK_EQ_INT(strcspn(p, "\n"), 599);
    CHECK_EQ_INT(strlen(p + 600), 202);
}

static void test_cut(void)
{
    static char big[FS_NOTES_MAX + 100];
    memset(big, 'x', FS_NOTES_MAX);
    big[FS_NOTES_MAX] = '\0';
    fs_notes n = fs_notes_copy(big);
    CHECK(!n.cut); /* exactly the limit fits */
    CHECK_EQ_INT(strlen(n.text), FS_NOTES_MAX);
    fs_notes_free(&n);
    memcpy(big + FS_NOTES_MAX - 1, "\xc3\xa9z", 4); /* the limit falls inside this character */
    n = fs_notes_copy(big);
    CHECK(n.cut);
    CHECK_EQ_INT(strlen(n.text), FS_NOTES_MAX - 1);
    char *p = fs_notes_plain(&n, FS_LANG_EN), *q = fs_notes_plain(&n, FS_LANG_ES);
    CHECK(p != NULL && q != NULL);
    if (p != NULL && q != NULL) {
        CHECK_EQ_STR(strrchr(p, '\n') + 1, "(The text goes on: see the release's page.)");
        CHECK_EQ_STR(strrchr(q, '\n') + 1, "(El texto sigue: mira la página de la versión.)");
    }
    free(p);
    free(q);
    fs_notes_free(&n);
}

int main(void)
{
    test_marks();
    test_links_and_html();
    test_lines();
    test_typography();
    test_hostile();
    test_unclosed();
    test_nothing();
    test_long_line();
    test_cut();
    return CHECK_DONE();
}
