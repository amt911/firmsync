#include <stdio.h>
#include <string.h>

#include "check.h"
#include "core/token.h"

#define T20 "ghp_4567890123456789" /* made up */

static fs_token_result parse(const char *text, char *out)
{
    return fs_github_token_parse(text, strlen(text), out, FS_GITHUB_TOKEN_MAX);
}

int main(void)
{
    char out[FS_GITHUB_TOKEN_MAX];
    CHECK_EQ_INT(parse(T20, out), FS_TOKEN_OK);
    CHECK_EQ_STR(out, T20);
    CHECK_EQ_INT(parse("\xEF\xBB\xBF \t" T20 " \r\n\r\n", out), FS_TOKEN_OK); /* saved by Notepad */
    CHECK_EQ_STR(out, T20);
    CHECK_EQ_INT(parse("github_pat_AZaz09_4567890", out), FS_TOKEN_OK);
    CHECK_EQ_STR(out, "github_pat_AZaz09_4567890");

    CHECK_EQ_INT(parse("", out), FS_TOKEN_NONE);
    CHECK_EQ_INT(parse("\xEF\xBB\xBF\r\n", out), FS_TOKEN_NONE);
    CHECK_EQ_STR(out, "");

    /* nothing that could end the header or add another one */
    const char *bad[] = {"ghp_456789012345678", /* 19 */ T20 "\r\nX-Evil: 1", T20 " " T20, T20 "\n" T20, "token=" T20,
                         "ghp_45678901234567\xC3\xB1", "ghp_456789012345678-", "ghp_456789012345678:", "ghp_456789012345678/",
                         "ghp_456789012345678@", "ghp_456789012345678[", "ghp_456789012345678`", "ghp_456789012345678{"};
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
        strcpy(out, "left over");
        CHECK_EQ_INT(parse(bad[i], out), FS_TOKEN_BAD);
        CHECK_EQ_STR(out, "");
    }
    CHECK_EQ_INT(fs_github_token_parse(T20 "\0x", 22, out, sizeof(out)), FS_TOKEN_BAD); /* a NUL inside */

    char big[300];
    memset(big, 'a', sizeof(big));
    CHECK_EQ_INT(fs_github_token_parse(big, 255, out, sizeof(out)), FS_TOKEN_OK);
    CHECK_EQ_INT(strlen(out), 255);
    CHECK_EQ_INT(fs_github_token_parse(big, 256, out, sizeof(out)), FS_TOKEN_BAD);
    char small[21];
    CHECK_EQ_INT(fs_github_token_parse(big, 20, small, sizeof(small)), FS_TOKEN_OK);
    CHECK_EQ_INT(fs_github_token_parse(big, 21, small, sizeof(small)), FS_TOKEN_BAD);

    CHECK(fs_github_token_url_ok("https://api.github.com/repos/a/b/releases"));
    CHECK(!fs_github_token_url_ok("http://api.github.com/repos/a/b"));
    CHECK(!fs_github_token_url_ok("https://api.github.com.evil.example/repos"));
    CHECK(!fs_github_token_url_ok("https://api.github.com@evil.example/"));
    CHECK(!fs_github_token_url_ok("https://github.com/a/b/releases/download/v1/x.zip"));
    CHECK(!fs_github_token_url_ok("https://gitlab.com/api/v4/projects"));
    CHECK(!fs_github_token_url_ok("https://evil.example/https://api.github.com/"));
    CHECK(!fs_github_token_url_ok("https://api.github.co"));
    return CHECK_DONE();
}
