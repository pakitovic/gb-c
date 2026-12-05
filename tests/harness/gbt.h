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
void gbt_record_(gbt_ctx *t, int cond, const char *expr, const char *file,
                 int line);

/* Implementation detail of GBT_CHECK; returns cond so callers can bail out.
 * Inline in the header so that a static analyser reading one file at a
 * time (clang-tidy) sees that the result is cond: on the path where cond
 * held, the check passed. */
static inline int gbt_check_(gbt_ctx *t, int cond, const char *expr,
                             const char *file, int line)
{
    gbt_record_(t, cond, expr, file, line);
    return cond;
}

#define GBT_CHECK(t, cond)                                                     \
    gbt_check_((t), (cond) ? 1 : 0, #cond, __FILE__, __LINE__)

#define GBT_COUNT(array) (sizeof(array) / sizeof((array)[0]))

#endif /* GBT_H */
