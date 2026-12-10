/* testutil.h - a tiny test framework: just counters and macros.
 *
 * Each tests/test_*.c file is its own program. It calls CHECK(...) many
 * times and ends with `return test_summary("name");`.
 */
#ifndef TESTUTIL_H
#define TESTUTIL_H

#include <stdio.h>
#include <string.h>

static int tests_run = 0;
static int tests_failed = 0;

/* Plain condition. */
#define CHECK(cond)                                                          \
    do {                                                                     \
        tests_run++;                                                         \
        if (!(cond)) {                                                       \
            tests_failed++;                                                  \
            printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);         \
        }                                                                    \
    } while (0)

/* Compare two integers (as long long) and show both on failure. */
#define CHECK_EQ(actual, expected)                                           \
    do {                                                                     \
        long long a_ = (long long)(actual);                                  \
        long long e_ = (long long)(expected);                                \
        tests_run++;                                                         \
        if (a_ != e_) {                                                      \
            tests_failed++;                                                  \
            printf("  FAIL %s:%d: %s == %lld, expected %lld\n", __FILE__,    \
                   __LINE__, #actual, a_, e_);                               \
        }                                                                    \
    } while (0)

/* Compare two strings. */
#define CHECK_STR(actual, expected)                                          \
    do {                                                                     \
        const char *a_ = (actual);                                           \
        const char *e_ = (expected);                                         \
        tests_run++;                                                         \
        if (strcmp(a_, e_) != 0) {                                           \
            tests_failed++;                                                  \
            printf("  FAIL %s:%d: %s is \"%s\", expected \"%s\"\n",          \
                   __FILE__, __LINE__, #actual, a_, e_);                     \
        }                                                                    \
    } while (0)

/* Print the totals; returns the process exit code (0 = all passed). */
static int test_summary(const char *name)
{
    printf("%s: %d checks, %d passed, %d failed\n", name, tests_run,
           tests_run - tests_failed, tests_failed);
    return tests_failed == 0 ? 0 : 1;
}

#endif
