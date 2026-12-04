/*
 * Guards the build contract from AGENTS.md: strict ISO C (no GNU dialect,
 * no legacy MSVC mode) at the configured standard. CMake can silently fall
 * back to the compiler's default dialect (e.g. gnu17) when it considers a
 * requested standard already satisfied, so the flags are checked from
 * inside a translation unit rather than trusted.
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

static void test_conforming_mode(gbt_ctx *t)
{
#if defined(_MSC_VER) && !defined(__clang__)
    /* MSVC has no GNU dialect. /std:c11 and /std:c17 are proven by
     * __STDC_VERSION__ above (MSVC leaves it undefined without them), but
     * MSVC still leaves __STDC__ undefined unless /Zc:__STDC__ is given,
     * although C17 6.10.8.1 requires a conforming implementation to define
     * it to 1 (Microsoft "/Zc:__STDC__" documentation). */
#if defined(__STDC__) && __STDC__ == 1
    GBT_CHECK(t, 1);
#else
    GBT_CHECK(t, 0 && "MSVC without /Zc:__STDC__ (__STDC__ undefined)");
#endif
#else
    /* GCC and Clang define __STRICT_ANSI__ for -std=cNN, never for
     * -std=gnuNN. */
#if defined(__STRICT_ANSI__)
    GBT_CHECK(t, 1);
#else
    GBT_CHECK(t, 0 && "compiled in a GNU dialect (no __STRICT_ANSI__)");
#endif
#endif
}

int main(void)
{
    static const gbt_case cases[] = {
        { "iso_standard_version", test_iso_standard_version },
        { "conforming_mode", test_conforming_mode },
    };
    return gbt_run(cases, GBT_COUNT(cases));
}
