/*
 * timer.c - the system counter (docs/research/phase-3.md, D1).
 *
 * One 16-bit counter that counts clocks; on DMG its two lowest bits are
 * never watched, so it steps by 4 once per M-cycle (Pan Docs, "Timer
 * obscure behaviour"; SameBoy timers_run, timing.c:297-322). Consumers see
 * it only through the falling edges reported here, the way SameBoy's
 * GB_set_internal_div_counter() reports them (timing.c:271-295): the
 * serial clock is bit 7 (SameBoy serial_mask = $80, gb.c:1742). DIV, TIMA,
 * TMA and TAC come with the timer, D8's second change.
 */
#include "core.h"

/* The serial port's internal clock on DMG (Pan Docs, "Serial Data
 * Transfer"; docboy Serial::tick). */
#define SERIAL_CLOCK_BIT 0x0080u

void gb_timer_set_counter(gb_core_t *gb, uint16_t value)
{
    unsigned falling = (unsigned)gb->timer.counter & ~(unsigned)value;

    gb->timer.counter = value;
    if (falling & SERIAL_CLOCK_BIT)
        gb_serial_counter_edge(gb);
}

void gb_timer_m_cycle(gb_core_t *gb)
{
    gb_timer_set_counter(gb, (uint16_t)(gb->timer.counter + 4u));
}
