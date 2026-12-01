/*
 * Guards the CI contract from AGENTS.md rule 4: one CI target must really be
 * big-endian. A cross build that silently ran on the host, or a misconfigured
 * emulator, would otherwise pass every test without exercising big-endian
 * memory at all.
 *
 * The byte order is observed at run time through the object representation
 * of a uint16_t (C17 6.2.6.1), never through a compiler macro: the point is
 * to check the machine that executes the tests.
 *
 * GB_EXPECT_BIG_ENDIAN (0 or 1) is set by tests/CMakeLists.txt from
 * GB_EXPECTED_BYTE_ORDER.
 */
#include <stdint.h>
#include <string.h>

#include "gbt.h"

#ifndef GB_EXPECT_BIG_ENDIAN
#error "GB_EXPECT_BIG_ENDIAN must be defined by the build"
#endif

static void test_runtime_byte_order(gbt_ctx *t)
{
    const uint16_t value = 0x0102u;
    unsigned char bytes[sizeof value];

    memcpy(bytes, &value, sizeof value);
    /* Big-endian stores the most significant byte first. */
    GBT_CHECK(t, (bytes[0] == 0x01u) == (GB_EXPECT_BIG_ENDIAN != 0));
}

int main(void)
{
    static const gbt_case cases[] = {
        { "runtime_byte_order", test_runtime_byte_order },
    };
    return gbt_run(cases, GBT_COUNT(cases));
}
