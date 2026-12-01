/*
 * Phase 0 sample test: no emulation yet. It only proves that the build,
 * the harness and CTest are wired together under every compiler, C standard
 * and sanitizer profile.
 */
#include "gbt.h"

static void test_harness_is_wired(gbt_ctx *t)
{
    GBT_CHECK(t, 1 + 1 == 2);
}

int main(void)
{
    static const gbt_case cases[] = {
        { "harness_is_wired", test_harness_is_wired },
    };
    return gbt_run(cases, GBT_COUNT(cases));
}
