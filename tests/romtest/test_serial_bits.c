/*
 * Unit tests for the benches' gathering of the bytes a console sends over
 * its link port (tools/common/serial_bits.c; docs/research/phase-14.md,
 * M4, D5).
 */
#include "gbt.h"
#include "serial_bits.h"

/* Feeds the first bits of byte, MSB first, as the core reports a
 * transfer: a start at the SC write and one from inside each end but the
 * eighth. Returns how many bytes came out, the last one in *out. */
static unsigned feed(rt_serial_bits *s, uint8_t byte, unsigned bits,
                     uint8_t *out)
{
    unsigned done = 0, i;

    rt_serial_bits_start(s, byte >> 7);
    for (i = 0; i < bits; i++) {
        done += (unsigned)rt_serial_bits_end(s, out);
        if (i < 7u)
            rt_serial_bits_start(s, ((byte >> (6u - i)) & 1u) != 0u);
    }
    return done;
}

/* Eight starts and eight ends make a byte, at the eighth end and not
 * before, MSB first. */
static void test_a_byte(gbt_ctx *t)
{
    rt_serial_bits s;
    uint8_t out = 0;

    rt_serial_bits_init(&s);
    GBT_CHECK(t, feed(&s, 0xA5u, 7u, &out) == 0u);
    GBT_CHECK(t, rt_serial_bits_end(&s, &out) == 1 && out == 0xA5u);
    GBT_CHECK(t, feed(&s, 0x3Cu, 8u, &out) == 1u && out == 0x3Cu);
    GBT_CHECK(t, feed(&s, 0x00u, 8u, &out) == 1u && out == 0x00u);
    GBT_CHECK(t, feed(&s, 0xFFu, 8u, &out) == 1u && out == 0xFFu);
}

/* An SC write in the middle of a byte starts the transfer anew: its start
 * follows the start the last end made, and the bits before it are
 * dropped (SameBoy memory.c:1748 clears the count). */
static void test_a_restart(gbt_ctx *t)
{
    rt_serial_bits s;
    uint8_t out = 0;

    rt_serial_bits_init(&s);
    GBT_CHECK(t, feed(&s, 0xFFu, 3u, &out) == 0u);
    GBT_CHECK(t, feed(&s, 0x42u, 8u, &out) == 1u && out == 0x42u);
    /* Rewritten before the first edge, and twice. */
    rt_serial_bits_start(&s, 1);
    rt_serial_bits_start(&s, 1);
    GBT_CHECK(t, feed(&s, 0x18u, 8u, &out) == 1u && out == 0x18u);
}

/* An end with no start before it is not this console's bit: nothing is
 * taken. */
static void test_an_end_alone(gbt_ctx *t)
{
    rt_serial_bits s;
    uint8_t out = 0;
    unsigned i;

    rt_serial_bits_init(&s);
    for (i = 0; i < 16u; i++)
        GBT_CHECK(t, rt_serial_bits_end(&s, &out) == 0);
    GBT_CHECK(t, feed(&s, 0x81u, 8u, &out) == 1u && out == 0x81u);
}

int main(void)
{
    static const gbt_case cases[] = {
        {"a byte", test_a_byte},
        {"a restart", test_a_restart},
        {"an end alone", test_an_end_alone},
    };

    return gbt_run(cases, GBT_COUNT(cases));
}
