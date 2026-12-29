/* The user's optional GitHub token (sdmc:/3ds/firmsync/github-token.txt): 5000 API requests an hour instead of 60.
 * It is a secret: no message, log line or error ever contains it. */
#ifndef FIRMSYNC_CORE_TOKEN_H
#define FIRMSYNC_CORE_TOKEN_H

#include <stdbool.h>
#include <stddef.h>

#define FS_GITHUB_TOKEN_MIN 20
#define FS_GITHUB_TOKEN_MAX 256 /* with the NUL */

typedef enum {
    FS_TOKEN_NONE = 0, /* an empty file: as no file */
    FS_TOKEN_OK,
    FS_TOKEN_BAD,      /* not one word of letters, digits and '_' of a possible length */
} fs_token_result;

/* The token in the text of the file: one line; a UTF-8 BOM and blanks or line ends around it are skipped. `out` is "" unless
 * FS_TOKEN_OK. Its characters cannot break an HTTP header. */
fs_token_result fs_github_token_parse(const char *text, size_t len, char *out, size_t cap);

/* May the token go with a request to this URL? Only https://api.github.com/ (never the asset hosts, never another site). */
bool fs_github_token_url_ok(const char *url);

#endif
