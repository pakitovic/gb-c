/*
 * Unit tests for the benches' gathering of the bytes a console sends over
 * its link port (tools/common/serial_bits.c; docs/research/phase-14.md,
 * M4, D5).
 */
#include "gbt.h"
#include "serial_bits.h"

/* One edge as the core reports it: the end, the transfer's last or not,
 * and from inside it the start of the next bit, if one follows. Returns
 * whether a byte came out, in *out. */
static int edge(rt_serial_bits *s, int ended, int next, uint8_t *out)
{
    int done = rt_serial_bits_end(s, ended, out);

    if (!ended)
        rt_serial_bits_start(s, next);
    return done;
}

/* A whole transfer of byte: a start at the SC write and eight edges.
 * Returns how many bytes came out, the last one in *out. */
static unsigned transfer(rt_serial_bits *s, uint8_t byte, uint8_t *out)
{
    unsigned done = 0, i;

    rt_serial_bits_start(s, byte >> 7);
    for (i = 0; i < 8u; i++)
        done += (unsigned)edge(s, i == 7u,
                               i < 7u && ((byte >> (6u - i)) & 1u) != 0u, out);
    return done;
}

/* Eight starts and eight ends make a byte, at the end the transfer ends
 * in and not before, MSB first. */
static void test_a_byte(gbt_ctx *t)
{
    rt_serial_bits s;
    uint8_t out = 0;
    unsigned i;

    rt_serial_bits_init(&s);
    rt_serial_bits_start(&s, 1); /* $A5 */
    for (i = 0; i < 7u; i++)
        GBT_CHECK(t, !edge(&s, 0, ((0xA5u >> (6u - i)) & 1u) != 0u, &out));
    GBT_CHECK(t, edge(&s, 1, 0, &out) && out == 0xA5u);
    GBT_CHECK(t, transfer(&s, 0x3Cu, &out) == 1u && out == 0x3Cu);
    GBT_CHECK(t, transfer(&s, 0x00u, &out) == 1u && out == 0x00u);
    GBT_CHECK(t, transfer(&s, 0xFFu, &out) == 1u && out == 0xFFu);
}

/* SC written again in the middle of a byte with the port's stage high,
 * after SB took a new value, $3C over $99: the write's own edge is
 * counted and takes the bit on the line, the one given at the last start
 * ($99's bit 6, a 0 as $3C's bit 7 is), a start follows it and another
 * for the new transfer, and the byte ends seven edges later (SameBoy
 * Core/memory.c:1748-1761; tests/unit/test_serial.c, "SC rewrite is an
 * edge then a start"). The byte gathered is the last eight bits that
 * were on the line, and the bytes after it stay in step. */
static void test_sc_rewritten_on_an_edge(gbt_ctx *t)
{
    rt_serial_bits s;
    uint8_t out = 0;
    unsigned done = 0, i;

    rt_serial_bits_init(&s);
    GBT_CHECK(t, transfer(&s, 0xA5u, &out) == 1u && out == 0xA5u);
    rt_serial_bits_start(&s, 1);            /* $99 starts */
    done += (unsigned)edge(&s, 0, 0, &out); /* its first bit; then bit 6 */
    done += (unsigned)edge(&s, 0, 0, &out); /* the write's edge; bit 6 */
    rt_serial_bits_start(&s, 0);            /* the new transfer's start */
    for (i = 0; i < 7u; i++)
        done += (unsigned)edge(
            &s, i == 6u, i < 6u && ((0x3Cu >> (5u - i)) & 1u) != 0u, &out);
    GBT_CHECK(t, done == 1u && out == 0x3Cu);
    GBT_CHECK(t, transfer(&s, 0x42u, &out) == 1u && out == 0x42u);
    GBT_CHECK(t, transfer(&s, 0x43u, &out) == 1u && out == 0x43u);
}

/* SC written again before the first edge, or with the stage low: a start
 * follows a start and the bit on the line is the last one given. */
static void test_a_start_twice(gbt_ctx *t)
{
    rt_serial_bits s;
    uint8_t out = 0;

    rt_serial_bits_init(&s);
    rt_serial_bits_start(&s, 1);
    rt_serial_bits_start(&s, 1);
    GBT_CHECK(t, transfer(&s, 0x18u, &out) == 1u && out == 0x18u);
}

int main(void)
{
    static const gbt_case cases[] = {
        {"a byte", test_a_byte},
        {"SC rewritten on an edge", test_sc_rewritten_on_an_edge},
        {"a start twice", test_a_start_twice},
    };

    return gbt_run(cases, GBT_COUNT(cases));
}
