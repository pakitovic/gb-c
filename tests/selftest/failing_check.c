/*
 * Harness self-test: a deliberately false check. CTest marks this test
 * WILL_FAIL, so it is green only if the harness turns a failed check into a
 * non-zero exit status.
 */
#include "gbt.h"

static void test_false_check_fails(gbt_ctx *t)
{
    GBT_CHECK(t, 1 + 1 == 3);
}

int main(void)
{
    static const gbt_case cases[] = {
        { "false_check_fails", test_false_check_fails },
    };
    return gbt_run(cases, GBT_COUNT(cases));
}
