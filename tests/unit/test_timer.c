/*
 * The timer (docs/research/phase-3.md, M4, D1, D2), driven M-cycle by
 * M-cycle through the CPU's owner functions (src/core/cpu.h), as the CPU
 * drives it: an access acts at the start of its M-cycle and the system
 * then advances by that M-cycle's 4 clocks (D4).
 *
 * The tests never assume where the counter starts (its post-boot value is
 * D8's third change): each one first writes DIV, which zeroes it, so the
 * counter is 4 * n after n M-cycles that follow that write's access.
 */
#include "core.h"
#include "gbt.h"

#include <stdlib.h>
#include <string.h>

#define ROM_SIZE 0x8000u

#define DIV  0x04u
#define TIMA 0x05u
#define TMA  0x06u
#define TAC  0x07u
#define IF   0x0Fu

#define IF_TIMER 0x04u

typedef struct bench {
    void *memory;
    gb_core_t *gb;
    uint8_t rom[ROM_SIZE];
} bench;

static bench *bench_new(void)
{
    bench *b = calloc(1, sizeof *b);

    if (b == NULL)
        abort();
    b->memory = malloc(gb_core_size());
    if (b->memory == NULL
        || gb_init(b->memory, gb_core_size(), GB_MODEL_DMG_B, &b->gb) != GB_OK
        || gb_load_rom(b->gb, b->rom, sizeof b->rom) != GB_OK)
        abort();
    gb_reset(b->gb);
    return b;
}

static void bench_free(bench *b)
{
    free(b->memory);
    free(b);
}

/* One M-cycle writing an I/O register, as LDH (n),A's last M-cycle. */
static void wr(bench *b, uint8_t reg, uint8_t value)
{
    gb_cpu_cycle_write(&b->gb->cpu, (uint16_t)(0xFF00u | reg), value);
}

/* One M-cycle reading an I/O register, as LDH A,(n)'s last M-cycle. */
static uint8_t rd(bench *b, uint8_t reg)
{
    return gb_cpu_cycle_read(&b->gb->cpu, (uint16_t)(0xFF00u | reg));
}

/* What a read would see now, without spending an M-cycle. */
static uint8_t peek(const bench *b, uint8_t reg)
{
    return gb_bus_read(b->gb, (uint16_t)(0xFF00u | reg));
}

static void idle(bench *b, unsigned m_cycles)
{
    while (m_cycles-- > 0u)
        gb_cpu_cycle_no_access(&b->gb->cpu);
}

static int timer_requested(const bench *b)
{
    return (peek(b, IF) & IF_TIMER) != 0u;
}

/* --- DIV ------------------------------------------------------------------ */

/* DIV is the upper byte of the system counter, which steps by 4 once per
 * M-cycle; writing DIV, whatever the value, zeroes the whole counter (Pan
 * Docs, "Timer and Divider Registers"; SameBoy memory.c, GB_IO_DIV). */
static void test_div_is_the_counter_upper_byte(gbt_ctx *t)
{
    bench *b = bench_new();

    wr(b, DIV, 0x5A);
    GBT_CHECK(t, peek(b, DIV) == 0x00u);
    idle(b, 62); /* counter 252 */
    GBT_CHECK(t, peek(b, DIV) == 0x00u);
    idle(b, 1); /* 256 */
    GBT_CHECK(t, peek(b, DIV) == 0x01u);
    idle(b, 64 * 3); /* 1,024 */
    GBT_CHECK(t, rd(b, DIV) == 0x04u);
    wr(b, DIV, 0xFF);
    GBT_CHECK(t, peek(b, DIV) == 0x00u);
    bench_free(b);
}

/* --- Register reads ------------------------------------------------------- */

/* TIMA and TMA are 8 bits of storage; TAC keeps bits 2-0 and reads 1 in
 * the rest (Pan Docs, "Timer and Divider Registers"; SameBoy reads TAC
 * as value | $F8). */
static void test_register_reads(gbt_ctx *t)
{
    bench *b = bench_new();

    GBT_CHECK(t, peek(b, TAC) == 0xF8u);
    wr(b, TIMA, 0x12);
    wr(b, TMA, 0x34);
    wr(b, TAC, 0xFB); /* disabled; bit 3 is not stored, reads 1 anyway */
    GBT_CHECK(t, rd(b, TIMA) == 0x12u);
    GBT_CHECK(t, rd(b, TMA) == 0x34u);
    GBT_CHECK(t, rd(b, TAC) == 0xFBu);
    wr(b, TAC, 0x00);
    GBT_CHECK(t, rd(b, TAC) == 0xF8u);
    GBT_CHECK(t, rd(b, TIMA) == 0x12u); /* disabled: it never moved */
    bench_free(b);
}

/* --- The edge detector (D2) ---------------------------------------------- */

/* TIMA increments on the falling edge of TAC.enable AND counter[bit],
 * bit 9, 3, 5 or 7 for TAC = 0-3: once every 1,024, 16, 64 or 256 clocks
 * (Pan Docs, "Timer obscure behaviour"). From DIV = 0, 4,096 clocks give
 * 4, 256, 64 and 16 increments; 256 wrap TIMA to $00 on the last step,
 * which leaves it reading $00 (cycle A). */
static void test_tima_frequencies(gbt_ctx *t)
{
    static const uint8_t expected[4] = {4, 0, 64, 16};
    unsigned select;

    for (select = 0; select < 4u; select++) {
        bench *b = bench_new();

        wr(b, DIV, 0);
        wr(b, TAC, (uint8_t)(0x04u | select));
        idle(b, 1022); /* counter 4,096 */
        GBT_CHECK(t, peek(b, TIMA) == expected[select]);
        bench_free(b);
    }
}

/* The first increment at TAC = 5 lands on the M-cycle whose step takes
 * the counter from 12 to 16, the first falling edge of bit 3. */
static void test_tima_ticks_on_the_falling_edge(gbt_ctx *t)
{
    bench *b = bench_new();

    wr(b, DIV, 0);    /* counter 4 */
    wr(b, TAC, 0x05); /* 8 */
    idle(b, 1);       /* 12 */
    GBT_CHECK(t, peek(b, TIMA) == 0x00u);
    idle(b, 1); /* 16 */
    GBT_CHECK(t, peek(b, TIMA) == 0x01u);
    idle(b, 3); /* 28 */
    GBT_CHECK(t, peek(b, TIMA) == 0x01u);
    idle(b, 1); /* 32 */
    GBT_CHECK(t, peek(b, TIMA) == 0x02u);
    bench_free(b);
}

/* Writing DIV while the selected bit is 1 is a falling edge and ticks
 * TIMA; while it is 0 it is not (Pan Docs, "Timer obscure behaviour";
 * Mooneye tim*_div_trigger). */
static void test_div_write_ticks_when_the_bit_is_high(gbt_ctx *t)
{
    bench *b = bench_new();

    wr(b, DIV, 0);    /* counter 4 */
    wr(b, TAC, 0x05); /* 8: bit 3 high */
    wr(b, DIV, 0);    /* falls */
    GBT_CHECK(t, peek(b, TIMA) == 0x01u);
    wr(b, DIV, 0); /* at 4: bit 3 low */
    GBT_CHECK(t, peek(b, TIMA) == 0x01u);
    bench_free(b);
}

/* Writing TAC so that enable AND counter[bit] goes from 1 to 0, by
 * disabling the timer or selecting a bit that is 0, is the same falling
 * edge and ticks TIMA; going from 0 to 1 does not (Pan Docs, "Timer
 * obscure behaviour", DMG; Mooneye rapid_toggle). */
static void test_tac_write_ticks_on_the_same_edge(gbt_ctx *t)
{
    bench *b = bench_new();

    wr(b, DIV, 0);    /* counter 4 */
    wr(b, TAC, 0x05); /* 8: bit 3 high */
    wr(b, TAC, 0x01); /* at 8: disabled, falls */
    GBT_CHECK(t, peek(b, TIMA) == 0x01u);
    wr(b, DIV, 0);    /* counter 4 */
    idle(b, 1);       /* 8: bit 3 high */
    wr(b, TAC, 0x05); /* at 8: rising, no tick; 12 */
    GBT_CHECK(t, peek(b, TIMA) == 0x01u);
    wr(b, TAC, 0x04); /* at 12: bit 9, low: falls */
    GBT_CHECK(t, peek(b, TIMA) == 0x02u);
    wr(b, TAC, 0x07); /* at 16: bit 7, low: no edge */
    GBT_CHECK(t, peek(b, TIMA) == 0x02u);
    bench_free(b);
}

/* --- Overflow and reload (D2; Pan Docs, "Timer overflow behavior") -------- */

/* Sets TIMA to $FF and TMA to tma, then enables TAC = 5 so that TIMA
 * overflows on the step of the M-cycle that writes TAC: the next M-cycle
 * is cycle A, the one after it cycle B. */
static bench *overflowing(uint8_t tma)
{
    bench *b = bench_new();

    wr(b, DIV, 0);     /* counter 4 */
    wr(b, TMA, tma);   /* 8 */
    wr(b, TIMA, 0xFF); /* 12: bit 3 high */
    wr(b, TAC, 0x05);  /* 16: falls, TIMA overflows */
    return b;
}

/* In cycle A TIMA reads $00 and IF is not set yet; at its end TIMA takes
 * TMA and IF bit 2 is set, so cycle B reads TMA. */
static void test_reload_is_one_m_cycle_late(gbt_ctx *t)
{
    bench *b = overflowing(0x42);

    GBT_CHECK(t, !timer_requested(b));
    GBT_CHECK(t, rd(b, TIMA) == 0x00u); /* cycle A */
    GBT_CHECK(t, timer_requested(b));
    GBT_CHECK(t, rd(b, TIMA) == 0x42u); /* cycle B */
    idle(b, 1);
    GBT_CHECK(t, peek(b, TIMA) == 0x42u);
    bench_free(b);
}

/* A TIMA write in cycle B is lost: the reload wins (Mooneye
 * tima_write_reloading). */
static void test_tima_write_in_cycle_b_is_lost(gbt_ctx *t)
{
    bench *b = overflowing(0x42);

    idle(b, 1);        /* cycle A */
    wr(b, TIMA, 0x10); /* cycle B */
    GBT_CHECK(t, peek(b, TIMA) == 0x42u);
    GBT_CHECK(t, timer_requested(b));
    wr(b, TIMA, 0x10); /* running again */
    GBT_CHECK(t, peek(b, TIMA) == 0x10u);
    bench_free(b);
}

/* A TMA write in cycle A is the value reloaded; in cycle B it lands in
 * TIMA as well (Mooneye tma_write_reloading). */
static void test_tma_write_during_the_reload(gbt_ctx *t)
{
    bench *a = overflowing(0x42);
    bench *b = overflowing(0x42);

    wr(a, TMA, 0x77); /* cycle A */
    GBT_CHECK(t, peek(a, TIMA) == 0x77u);
    GBT_CHECK(t, peek(a, TMA) == 0x77u);

    idle(b, 1);       /* cycle A */
    wr(b, TMA, 0x99); /* cycle B */
    GBT_CHECK(t, peek(b, TIMA) == 0x99u);
    wr(b, TMA, 0x55); /* running again: TIMA keeps its value */
    GBT_CHECK(t, peek(b, TIMA) == 0x99u);
    bench_free(a);
    bench_free(b);
}

/* A TIMA write in cycle A cancels the reload and the interrupt: the
 * written value stays (Pan Docs, "Timer overflow behavior"; docboy
 * Timers::write_tima). SameBoy keeps the value but still sets IF
 * (memory.c, GB_IO_TIMA); D2 records the difference. */
static void test_tima_write_in_cycle_a_cancels_the_reload(gbt_ctx *t)
{
    bench *b = overflowing(0x42);

    wr(b, TIMA, 0x10); /* cycle A */
    GBT_CHECK(t, peek(b, TIMA) == 0x10u);
    idle(b, 2); /* counter 28, before the next edge */
    GBT_CHECK(t, peek(b, TIMA) == 0x10u);
    GBT_CHECK(t, !timer_requested(b));
    bench_free(b);
}

/* An overflow made by a write (here a TAC write that drops the input)
 * happens at the start of its M-cycle, so that M-cycle is cycle A: TIMA
 * holds TMA from the next access on and IF is set (SameBoy increase_tima
 * from GB_emulate_timer_glitch, then advance_tima_state_machine in the
 * same M-cycle's advance; docboy Timers::write_tac, then Timers::tick). */
static void test_overflow_by_a_write(gbt_ctx *t)
{
    bench *b = bench_new();

    wr(b, TMA, 0x42);
    wr(b, TIMA, 0xFF);
    wr(b, DIV, 0);    /* counter 4 */
    idle(b, 1);       /* 8: bit 3 high */
    wr(b, TAC, 0x05); /* at 8: rising; 12 */
    GBT_CHECK(t, !timer_requested(b));
    wr(b, TAC, 0x04); /* at 12: falls, overflow; reload at its end */
    GBT_CHECK(t, timer_requested(b));
    GBT_CHECK(t, rd(b, TIMA) == 0x42u);
    bench_free(b);
}

int main(void)
{
    static const gbt_case cases[] = {
        {"DIV is the counter's upper byte", test_div_is_the_counter_upper_byte},
        {"register reads", test_register_reads},
        {"TIMA frequencies", test_tima_frequencies},
        {"TIMA ticks on the falling edge", test_tima_ticks_on_the_falling_edge},
        {"DIV write ticks when the bit is high",
         test_div_write_ticks_when_the_bit_is_high},
        {"TAC write ticks on the same edge",
         test_tac_write_ticks_on_the_same_edge},
        {"reload is one M-cycle late", test_reload_is_one_m_cycle_late},
        {"TIMA write in cycle B is lost", test_tima_write_in_cycle_b_is_lost},
        {"TMA write during the reload", test_tma_write_during_the_reload},
        {"TIMA write in cycle A cancels the reload",
         test_tima_write_in_cycle_a_cancels_the_reload},
        {"overflow by a write", test_overflow_by_a_write},
    };
    return gbt_run(cases, GBT_COUNT(cases));
}
