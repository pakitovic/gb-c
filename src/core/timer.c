/*
 * timer.c - the system counter and the timer (docs/research/phase-3.md,
 * M4, D1, D2).
 *
 * One 16-bit counter that counts clocks; on DMG its two lowest bits are
 * never watched, so it steps by 4 once per M-cycle (Pan Docs, "Timer
 * obscure behaviour"; SameBoy timers_run, timing.c:297-322). DIV is its
 * upper byte. Every change of it goes through gb_timer_set_counter(),
 * which reports falling edges as SameBoy's GB_set_internal_div_counter()
 * does (timing.c:271-295): the serial clock is bit 7, or bit 2 with a
 * CGB's fast clock (SameBoy serial_mask, memory.c:1756), the APU's DIV-APU
 * event bit 12 (phase-8.md, M1), and the timer watches its own input below.
 *
 * The timer is one edge detector and an explicit reload state (D2):
 *
 * - Its input is TAC.enable AND counter[bit], bit 9, 3, 5 or 7 for TAC =
 *   0-3. One latch holds its last value, re-evaluated after every counter
 *   change and every TAC write; a 1 -> 0 change increments TIMA (Pan Docs,
 *   "Timer obscure behaviour", DMG schematic; docboy
 *   Timers::on_falling_edge_inc_tima). So a DIV write with the bit high
 *   and a TAC write that drops the input are the same tick, not two rules
 *   (SameBoy reaches the TAC case with GB_emulate_timer_glitch()).
 * - An overflow leaves TIMA at $00 for one M-cycle (cycle A); at its end
 *   TIMA takes TMA and IF bit 2 is set, and the next M-cycle (cycle B)
 *   still holds the load (Pan Docs, "Timer overflow behavior"). SameBoy
 *   steps the same states before the counter in each M-cycle
 *   (advance_tima_state_machine, timing.c:195-213), as docboy does
 *   (Timers::tick).
 *
 * STOP (phase-6.md, M5, M6, D4, D5, D11): while the CPU is stopped the
 * counter does not count, so neither the timer nor the serial clock moves
 * (SameBoy timers_run, timing.c:297-305). Entering STOP mode resets DIV as
 * a DIV write does, and with IME clear the CPU holds that reset 4 clocks
 * more: the counter and the reload state wait one M-cycle once the CPU
 * runs again (enter_stop_mode, div_cycles = -4, sm83_cpu.c:360-362).
 */
#include "core.h"

/* The bits the serial clock may watch: 7, or 2 for the fast clock, which
 * needs CGB mode (Pan Docs, "Serial Data Transfer"; serial.c picks one).
 * Bit 2 falls every other M-cycle, so out of CGB mode nothing is asked. */
#define SERIAL_CLOCK_BITS(gb) ((gb)->cgb.mode ? 0x0084u : 0x0080u)

#define TAC_ENABLE 0x04u
#define TAC_SELECT 0x03u
#define IF_TIMER   0x04u

/* gb_timer.reload */
#define TIMA_RUNNING    0u
#define TIMA_OVERFLOWED 1u /* cycle A: TIMA reads $00 */
#define TIMA_RELOADED   2u /* cycle B: TIMA holds TMA, IF bit 2 set */

/* The counter bit each TAC clock select watches: 4,096, 262,144, 65,536
 * and 16,384 Hz (Pan Docs, "FF07 - TAC"). */
static uint16_t selected_bit(uint8_t tac)
{
    static const uint16_t bits[4] = {0x0200u, 0x0008u, 0x0020u, 0x0080u};

    return bits[tac & TAC_SELECT];
}

/* In cycle B the load still holds TIMA, so a tick there is lost, as a TIMA
 * write is (gbc-hw-tests, timers/tac_set_disabled, a GBA's dump;
 * phase-16.md, "Step 7 as built"). Only an AGB's TAC write can bring one:
 * on the other models the overflow left the input at 0, and it would take
 * TAC or DIV written in two M-cycles running, which no instruction does. */
static void increment_tima(gb_timer *t)
{
    if (t->reload == TIMA_RELOADED)
        return;
    t->tima = (uint8_t)(t->tima + 1u);
    if (t->tima == 0u)
        t->reload = TIMA_OVERFLOWED;
}

/* Re-evaluates the timer's input; a falling edge increments TIMA. */
static void sample_input(gb_timer *t)
{
    uint8_t input =
        (t->tac & TAC_ENABLE) && (t->counter & selected_bit(t->tac));

    if (t->input && !input)
        increment_tima(t);
    t->input = input;
}

/* What an AGB's timer input sees before a TAC write settles (inferred
 * from a GBA's RAM dumps, AntonioND's gbc-hw-tests, timers/tac_set_*;
 * phase-16.md, M8 and "Step 7 as built"). The new enable arrives while the
 * multiplexer still selects the old bit, so turning the timer on can tick
 * it. From select 1 to 2 both select bits change, and the multiplexer
 * passes through select 0: that pulse is too short to raise the input, but
 * it can drop it. */
static void agb_tac_transient(gb_timer *t, uint8_t value)
{
    uint8_t enable = value & TAC_ENABLE;
    uint8_t old = t->tac & TAC_SELECT;

    t->tac = (uint8_t)(enable | old);
    sample_input(t);
    if (t->input && old == 1u && (value & TAC_SELECT) == 2u) {
        t->tac = enable;
        sample_input(t);
    }
}

/* The DMG boot ROM writes none of the timer registers, so at the $0100
 * handoff they hold their power-on values and only the counter has moved:
 * $ABCC at the $0100 opcode fetch, the value SameBoy reaches after the
 * official boot ROM (tests/sameboy-compare/post-boot-dmg-checksum-*.txt,
 * DIV_COUNTER; phase-3.md, D4 and D6). Pan Docs, "Power Up Sequence",
 * gives its upper byte: DIV = $AB. The fetch reads it before its own
 * M-cycle steps it (D4), so gb_reset() leaves it there. */
#define POST_BOOT_COUNTER 0xABCCu

/* The DMG-0's boot ROM takes 1,404,004 clocks more: $1830 at the same
 * fetch, DIV = $18 in Pan Docs' table (tests/sameboy-compare/
 * post-boot-dmg0.txt, gb-c's own run of dmg0_boot.bin;
 * docs/research/phase-12.md, D20). */
#define POST_BOOT_COUNTER_DMG_0 0x1830u

/* The SGB's and the SGB2's boot ROM shows no scrolling logo and hands over
 * after 1,955,900 clocks at the earliest: $D844 at the same fetch
 * (tests/sameboy-compare/post-boot-sgb-*.txt, SameBoy's dumps; DIV = $D8,
 * Pan Docs, "Power Up Sequence", SGB column). The header it sends first
 * makes that up to 28 clocks later, which gb.c adds (sgb_boot_packets();
 * docs/research/phase-13.md, D5). */
#define POST_BOOT_COUNTER_SGB 0xD844u

/* The CGB-E's boot ROM hands over sooner, at $1EA0 in CGB mode and $267C
 * in compatibility mode (tests/sameboy-compare/post-boot-cgbe-*.txt,
 * SameBoy's dumps after cgbE_boot.bin; docs/research/phase-15.md, D9),
 * for a title it looks nothing up for: a lookup hands over later, which
 * the core, with no table of titles (D19), does not follow. */
#define POST_BOOT_COUNTER_CGB     0x1EA0u
#define POST_BOOT_COUNTER_CGB_DMG 0x267Cu

/* At power-on SameBoy starts the counter at 8 on every model
 * (GB_set_internal_div_counter(gb, 8), gb.c:1768); no hardware source
 * gives it, so it is SameBoy's value, kept because the official boot ROM
 * then reaches $0100 with POST_BOOT_COUNTER (phase-4.md, M11). */
#define POWER_ON_COUNTER 0x0008u

void gb_timer_reset(gb_core_t *gb, int power_on)
{
    gb_timer *t = &gb->timer;

    if (power_on)
        t->counter = POWER_ON_COUNTER;
    else if (gb_is_cgb(gb))
        t->counter = gb_cgb_boot_path(gb) ? POST_BOOT_COUNTER_CGB
                                          : POST_BOOT_COUNTER_CGB_DMG;
    else if (gb->model == GB_MODEL_DMG_0)
        t->counter = POST_BOOT_COUNTER_DMG_0;
    else if (gb->model == GB_MODEL_SGB_NTSC || gb->model == GB_MODEL_SGB_PAL
             || gb->model == GB_MODEL_SGB2)
        t->counter = POST_BOOT_COUNTER_SGB;
    else
        t->counter = POST_BOOT_COUNTER;
    t->tima = 0u;
    t->tma = 0u;
    t->tac = 0u;
    t->input = 0u;
    t->reload = TIMA_RUNNING;
    t->held = 0u;
}

void gb_timer_set_counter(gb_core_t *gb, uint16_t value)
{
    gb_timer *t = &gb->timer;
    unsigned falling = (unsigned)t->counter & ~(unsigned)value;
    unsigned changed = (unsigned)t->counter ^ (unsigned)value;

    t->counter = value;
    sample_input(t);
    if (falling & SERIAL_CLOCK_BITS(gb))
        gb_serial_counter_edge(gb, falling);
    /* DIV bit 4 falling is the APU's DIV-APU event (Pan Docs, "DIV-APU");
     * rising, its secondary event, which arms the envelopes (SameBoy
     * GB_set_internal_div_counter(), Core/timing.c:283-292). */
    if (changed & DIV_APU_BIT(gb)) {
        if (falling & DIV_APU_BIT(gb))
            gb_apu_div_event(gb);
        else
            gb_apu_div_secondary_event(gb);
    }
}

/* The end of cycle A loads TMA and requests the interrupt; the end of
 * cycle B frees TIMA. Then the counter steps. Nothing moves while the CPU
 * is stopped or holds the DIV reset. */
void gb_timer_m_cycle(gb_core_t *gb)
{
    gb_timer *t = &gb->timer;

    if (gb->cpu.stopped) {
        /* A CGB's APU runs on in STOP mode, with no DIV-APU events
         * (SameBoy timers_run(), Core/timing.c:299-304). */
        if (gb_is_cgb(gb))
            gb_apu_count(gb);
        return;
    }
    if (t->held > 0u) {
        t->held = (uint8_t)(t->held - 4u);
        return;
    }

    if (gb->apu.env_pending != 0u)
        gb_apu_env_pending(gb, 0);
    if (t->reload == TIMA_RELOADED) {
        t->reload = TIMA_RUNNING;
    } else if (t->reload == TIMA_OVERFLOWED) {
        t->tima = t->tma;
        gb->iflag = (uint8_t)(gb->iflag | IF_TIMER);
        t->reload = TIMA_RELOADED;
    }
    gb_timer_set_counter(gb, (uint16_t)(t->counter + 4u));
    /* Two APU cycles per counter step, after its events (SameBoy
     * timers_run(), Core/timing.c:315-316; phase-8.md, D12). */
    gb_apu_count(gb);
}

/* $FF04-$FF07. TAC's unused bits read 1 (Pan Docs; SameBoy reads
 * value | $F8). */
uint8_t gb_timer_read(const gb_core_t *gb, uint8_t reg)
{
    const gb_timer *t = &gb->timer;

    switch (reg) {
    case 0x04:
        return (uint8_t)(t->counter >> 8);
    case 0x05:
        return t->tima;
    case 0x06:
        return t->tma;
    default:
        return (uint8_t)(t->tac | 0xF8u);
    }
}

void gb_timer_write(gb_core_t *gb, uint8_t reg, uint8_t value)
{
    gb_timer *t = &gb->timer;

    switch (reg) {
    case 0x04: /* any value zeroes the whole counter */
        gb_timer_set_counter(gb, 0u);
        gb_apu_env_pending(gb, 1);
        break;
    case 0x05:
        /* In cycle B the load wins; in cycle A the write cancels the
         * reload and the interrupt (Pan Docs, "Timer overflow behavior";
         * docboy Timers::write_tima). */
        if (t->reload == TIMA_RELOADED)
            break;
        t->tima = value;
        t->reload = TIMA_RUNNING;
        break;
    case 0x06:
        /* In cycle B the load still holds, so TMA reaches TIMA too (Pan
         * Docs; SameBoy memory.c, GB_IO_TMA). */
        t->tma = value;
        if (t->reload == TIMA_RELOADED)
            t->tima = value;
        break;
    default:
        value &= TAC_ENABLE | TAC_SELECT;
        if (gb_is_agb(gb))
            agb_tac_transient(t, value);
        t->tac = value;
        sample_input(t);
        break;
    }
}

/* STOP mode is entered (cpu.h): the DIV write's reset, held `held` clocks
 * more, a multiple of 4. */
void gb_cpu_div_reset(gb_cpu *cpu, unsigned held)
{
    gb_core_t *gb = (gb_core_t *)(void *)cpu;

    gb_ppu_stop(gb); /* the PPU's reads STOP mode blocks (ppu.c) */
    gb_hdma_halted(gb);
    /* The APU counts nothing while stopped (timing.c:299-305): what it is
     * owed runs now, so its clock starts again with the counter. */
    gb_apu_run(gb);
    gb_timer_write(gb, 0x04u, 0x00u);
    gb->timer.held = (uint8_t)held;
}
