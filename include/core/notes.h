/* A release's notes: the author's Markdown reduced to plain text for the notes page (pure logic). Untrusted text: it is only shown. */
#ifndef FIRMSYNC_CORE_NOTES_H
#define FIRMSYNC_CORE_NOTES_H

#include <stdbool.h>
#include <stddef.h>

#include "core/i18n.h"

#define FS_NOTES_MAX 8192      /* bytes kept of one release's notes */
#define FS_NOTES_LINE_MAX 600  /* bytes of one line of fs_notes_plain: the viewer cuts lines of more than 16 rows */

/* The notes of a release as its author wrote them. */
typedef struct {
    char *text; /* malloc'd, never blank; NULL = the release has none */
    bool cut;   /* there was more than FS_NOTES_MAX */
} fs_notes;

void fs_notes_free(fs_notes *n);

/* A copy of `text` (may be NULL) of at most FS_NOTES_MAX bytes, cut on a UTF-8 boundary. Blank, or no memory: no notes. */
fs_notes fs_notes_copy(const char *text);

/* Plain lines separated by '\n' (malloc'd): headings, emphasis, code marks, link targets, images, HTML and repeated blank lines go; bullets
 * become "- "; a code block stays as it is; a line of more than FS_NOTES_LINE_MAX bytes is split. Cut notes end with a line that says so. NULL when nothing
 * is left to show or there is no memory. */
char *fs_notes_plain(const fs_notes *n, fs_lang lang);

#endif
