/* Minimal check macros for FirmSync host tests.
 * Each tests/test_*.c is its own executable: include this once, call the CHECK_* macros, and
 * `return CHECK_DONE();` from main. Never use assert(): it vanishes under -DNDEBUG. */
#ifndef FIRMSYNC_TESTS_CHECK_H
#define FIRMSYNC_TESTS_CHECK_H

#include <stdio.h>
#include <string.h>

static int check_failures_;
static int check_count_;

#define CHECK(cond)                                                                       \
    do {                                                                                  \
        check_count_++;                                                                   \
        if (!(cond)) {                                                                    \
            check_failures_++;                                                            \
            fprintf(stderr, "%s:%d: CHECK(%s) failed\n", __FILE__, __LINE__, #cond);      \
        }                                                                                 \
    } while (0)

#define CHECK_EQ_INT(actual, expected)                                                    \
    do {                                                                                  \
        long long a_ = (long long)(actual), e_ = (long long)(expected);                   \
        check_count_++;                                                                   \
        if (a_ != e_) {                                                                   \
            check_failures_++;                                                            \
            fprintf(stderr, "%s:%d: %s: expected %lld, got %lld\n", __FILE__, __LINE__,   \
                    #actual, e_, a_);                                                     \
        }                                                                                 \
    } while (0)

#define CHECK_EQ_STR(actual, expected)                                                    \
    do {                                                                                  \
        const char *a_ = (actual), *e_ = (expected);                                      \
        check_count_++;                                                                   \
        if (a_ == NULL || e_ == NULL || strcmp(a_, e_) != 0) {                            \
            check_failures_++;                                                            \
            fprintf(stderr, "%s:%d: %s: expected \"%s\", got \"%s\"\n", __FILE__,         \
                    __LINE__, #actual, e_ ? e_ : "(null)", a_ ? a_ : "(null)");           \
        }                                                                                 \
    } while (0)

#define CHECK_EQ_MEM(actual, expected, n)                                                 \
    do {                                                                                  \
        check_count_++;                                                                   \
        if (memcmp((actual), (expected), (n)) != 0) {                                     \
            check_failures_++;                                                            \
            fprintf(stderr, "%s:%d: %s differs from %s over %zu bytes\n", __FILE__,       \
                    __LINE__, #actual, #expected, (size_t)(n));                           \
        }                                                                                 \
    } while (0)

#define CHECK_DONE()                                                                      \
    (fprintf(stderr, "%s: %d checks, %d failed\n", __FILE__, check_count_,                \
             check_failures_),                                                            \
     check_failures_ != 0)

#endif
