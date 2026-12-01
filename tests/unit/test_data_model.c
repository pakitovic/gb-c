/*
 * Guards the CI contract that every job runs the C data model it claims
 * (docs/ROADMAP.md, Phase 0). AGENTS.md rule 2 forbids assuming the size of
 * int or long or the signedness of plain char; that rule is only enforced
 * if CI really builds for targets where those assumptions break:
 *
 *   LP64   int 32, long 64, pointer 64   Linux and macOS 64-bit
 *   ILP32  int 32, long 32, pointer 32   ARM32 (3DS), PowerPC (Wii U)
 *   LLP64  int 32, long 32, pointer 64   Windows 64-bit
 *
 * Plain char is signed on x86 and on Apple and Windows ARM64, and unsigned
 * on ARM and s390x Linux (each platform's ABI decides, C17 6.2.5p15).
 *
 * A misconfigured job (a cross preset that silently built for the host, a
 * wrong toolchain file) would otherwise pass every test without exercising
 * the model it was added for.
 *
 * GB_EXPECT_INT_BITS / GB_EXPECT_LONG_BITS / GB_EXPECT_POINTER_BITS and
 * GB_EXPECT_CHAR_SIGNED are set by tests/CMakeLists.txt from
 * GB_EXPECTED_DATA_MODEL and GB_EXPECTED_CHAR_SIGN. Either check is built
 * only when its expectation is given.
 */
#include <limits.h>
#include <stddef.h>
#include <stdint.h>

#include "gbt.h"

#if !defined(GB_EXPECT_LONG_BITS) && !defined(GB_EXPECT_CHAR_SIGNED)
#error "the build must give at least one data-model expectation"
#endif

#if defined(GB_EXPECT_LONG_BITS)
static void test_data_model(gbt_ctx *t)
{
    GBT_CHECK(t, sizeof(int) * CHAR_BIT == GB_EXPECT_INT_BITS);
    GBT_CHECK(t, sizeof(long) * CHAR_BIT == GB_EXPECT_LONG_BITS);
    GBT_CHECK(t, sizeof(void *) * CHAR_BIT == GB_EXPECT_POINTER_BITS);
    /* size_t follows the pointer width on every supported data model. */
    GBT_CHECK(t, sizeof(size_t) == sizeof(void *));
}
#endif

#if defined(GB_EXPECT_CHAR_SIGNED)
static void test_plain_char_signedness(gbt_ctx *t)
{
    GBT_CHECK(t, (CHAR_MIN < 0) == (GB_EXPECT_CHAR_SIGNED != 0));
}
#endif

int main(void)
{
    static const gbt_case cases[] = {
#if defined(GB_EXPECT_LONG_BITS)
        { "data_model", test_data_model },
#endif
#if defined(GB_EXPECT_CHAR_SIGNED)
        { "plain_char_signedness", test_plain_char_signedness },
#endif
    };
    return gbt_run(cases, GBT_COUNT(cases));
}
