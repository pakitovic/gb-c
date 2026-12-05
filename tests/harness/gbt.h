/*
 * gbt: minimal in-house test harness for gb-c.
 *
 * No external dependencies and no global state: every test receives a
 * gbt_ctx pointer and reports through it. A test executable declares an
 * array of gbt_case and returns gbt_run() from main(); the exit status is
 * what CTest checks.
 */
#ifndef GBT_H
#define GBT_H

#include <stddef.h>

typedef struct gbt_ctx {
    const char *test_name;
    unsigned long checks;
    unsigned long failures;
} gbt_ctx;

typedef void (*gbt_fn)(gbt_ctx *t);

typedef struct gbt_case {
    const char *name;
    gbt_fn fn;
} gbt_case;

/* Runs every case, prints a summary and returns 0 if all checks passed. */
int gbt_run(const gbt_case *cases, size_t count);

/* Implementation detail of GBT_CHECK: records one check. */
int gbt_check_(gbt_ctx *t, int cond, const char *expr, const char *file,
               int line);

/* Evaluates cond once and yields 1 or 0, so callers can bail out. The
 * value is the macro's own, not gbt_check_()'s: a static analyser that
 * looks at one file at a time then knows that the check passed on the
 * path where cond held. */
#define GBT_CHECK(t, cond)                                                     \
    ((cond) ? (gbt_check_((t), 1, #cond, __FILE__, __LINE__), 1)               \
            : (gbt_check_((t), 0, #cond, __FILE__, __LINE__), 0))

#define GBT_COUNT(array) (sizeof(array) / sizeof((array)[0]))

#endif /* GBT_H */
