/* Text for the libctru console, whose font is CP437 (docs/RESEARCH.md, E). */
#ifndef FIRMSYNC_CORE_TEXT_H
#define FIRMSYNC_CORE_TEXT_H

#include <stddef.h>

/* Converts UTF-8 to CP437 for the console font: printable ASCII and '\n' as is, other control
 * characters (ESC, CR, TAB, DEL...) to '?' so no text can move the cursor; the Spanish letters the font has
 * (á é í ó ú ñ Ñ ü Ü ¿ ¡ É ç Ç ª º « ») to their CP437 bytes, Á Í Ó Ú to A I O U (the font lacks
 * them), anything else, and every invalid UTF-8 sequence, to one '?'. Always NUL-terminates when
 * outlen > 0. Returns the bytes written, not counting the NUL. */
size_t fs_utf8_to_cp437(const char *in, char *out, size_t outlen);

#endif
