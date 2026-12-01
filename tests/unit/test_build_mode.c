/*
 * Guards the build contract from AGENTS.md: strict ISO C (no GNU dialect)
 * at the configured standard. CMake can silently fall back to the
 * compiler's default dialect (e.g. gnu17) when it considers a requested
 * standard already satisfied, so the flags are checked from inside a
 * translation unit rather than trusted.
 *
 * GB_EXPECTED_STDC_VERSION is set by tests/CMakeLists.txt from GB_C_STANDARD.
 */
#include "gbt.h"

#ifndef GB_EXPECTED_STDC_VERSION
#error "GB_EXPECTED_STDC_VERSION must be defined by the build"
#endif

static void test_iso_standard_version(gbt_ctx *t)
{
#if defined(__STDC_VERSION__)
    GBT_CHECK(t, __STDC_VERSION__ == GB_EXPECTED_STDC_VERSION);
#else
    GBT_CHECK(t, 0 && "__STDC_VERSION__ is not defined");
#endif
}

static void test_no_gnu_dialect(gbt_ctx *t)
{
    /* GCC and Clang define __STRICT_ANSI__ for -std=cNN, never for -std=gnuNN. */
#if defined(__STRICT_ANSI__)
    GBT_CHECK(t, 1);
#else
    GBT_CHECK(t, 0 && "compiled in a GNU dialect (no __STRICT_ANSI__)");
#endif
}

int main(void)
{
    static const gbt_case cases[] = {
        { "iso_standard_version", test_iso_standard_version },
        { "no_gnu_dialect", test_no_gnu_dialect },
    };
    return gbt_run(cases, GBT_COUNT(cases));
}
