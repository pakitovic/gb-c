#include "gbt.h"

#include <stdio.h>
#include <stdlib.h>

int gbt_check_(gbt_ctx *t, int cond, const char *expr, const char *file,
               int line)
{
    t->checks++;
    if (!cond) {
        t->failures++;
        fprintf(stderr, "%s:%d: [%s] check failed: %s\n", file, line,
                t->test_name, expr);
    }
    return cond;
}

int gbt_run(const gbt_case *cases, size_t count)
{
    size_t i;
    unsigned long failed_cases = 0;

    for (i = 0; i < count; i++) {
        gbt_ctx t;
        t.test_name = cases[i].name;
        t.checks = 0;
        t.failures = 0;

        cases[i].fn(&t);

        if (t.failures != 0) {
            failed_cases++;
            printf("FAIL %s (%lu/%lu checks failed)\n", t.test_name,
                   t.failures, t.checks);
        } else {
            printf("PASS %s (%lu checks)\n", t.test_name, t.checks);
        }
    }

    printf("%lu/%lu cases passed\n", (unsigned long)count - failed_cases,
           (unsigned long)count);
    return failed_cases == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
