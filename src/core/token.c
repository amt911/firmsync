#include "core/token.h"

#include <string.h>

static bool blank(char c)
{
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

static bool token_char(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
}

fs_token_result fs_github_token_parse(const char *text, size_t len, char *out, size_t cap)
{
    out[0] = '\0';
    if (len >= 3 && memcmp(text, "\xEF\xBB\xBF", 3) == 0) {
        text += 3;
        len -= 3;
    }
    while (len > 0 && blank(text[0])) {
        text++;
        len--;
    }
    while (len > 0 && blank(text[len - 1])) {
        len--;
    }
    if (len == 0) {
        return FS_TOKEN_NONE;
    }
    if (len < FS_GITHUB_TOKEN_MIN || len >= FS_GITHUB_TOKEN_MAX || len >= cap) {
        return FS_TOKEN_BAD;
    }
    for (size_t i = 0; i < len; i++) {
        if (!token_char(text[i])) {
            return FS_TOKEN_BAD;
        }
    }
    memcpy(out, text, len);
    out[len] = '\0';
    return FS_TOKEN_OK;
}

bool fs_github_token_url_ok(const char *url)
{
    static const char api[] = "https://api.github.com/";
    return strncmp(url, api, sizeof(api) - 1) == 0;
}
