/* Reads a test fixture (tests/fixtures/...) into a NUL-terminated malloc'd buffer. */
#ifndef FIRMSYNC_TESTS_FIXTURE_H
#define FIRMSYNC_TESTS_FIXTURE_H

#include <stddef.h>

char *fixture_read(const char *name, size_t *len); /* NULL if missing; caller frees */

#endif
