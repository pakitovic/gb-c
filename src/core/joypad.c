/*
 * joypad.c - the joypad behind JOYP, $FF00 (docs/research/phase-6.md, M1,
 * M2, M4, D1, D2).
 *
 * A 2x4 matrix: JOYP bits 5-4 select the rows, the d-pad with bit 4 and
 * the buttons with bit 5, 0 = selected; bits 3-0 are four shared lines,
 * low where a button of a selected row is pressed (Pan Docs, "Joypad
 * Input"; GBCTR, "Port P1"). The interrupt comes when a line goes low (Pan
 * Docs, "INT $60"), whatever moved it, a button or a write of bits 5-4,
 * through a filter SameBoy does not have (phase-6.md, D16; below).
 *
 * The shape is SameBoy's (Core/joypad.c, Core/memory.c): the lines are a
 * stored value, computed again by GB_update_joyp() when a JOYP write
 * changes the selection, and when the clocks advance after the frontend
 * changed the buttons (GB_joypad_run, called first in GB_advance_cycles,
 * timing.c:553). A read returns the stored value after catching the
 * clocks up (GB_timing_sync, memory.c:647-653), which the bus does for
 * gb-c. Switch bounce and the opposing-direction mask stay out (D3).
 *
 * A write that stops selecting a row switches late (M3; SameBoy
 * memory.c:1597-1625, joypad.c:223-231, DMG and MGB only): bits 5-4 read the
 * new selection at once, but for a while the rows wired are those the old or
 * the new selection picks, and only then the new ones. A row the CPU
 * selects is pulled low at once; one it stops selecting is let go, and
 * its select line takes time to rise back, which is how gb-c reads
 * SameBoy's timings (no hardware source found): 24 clocks for the d-pad's
 * P14, 12 for the buttons' P15, and fewer on the MGB (below).
 */
#include "core.h"

#define IF_JOYPAD 0x10u
#define SELECT    0x30u
#define LINES     0x0Fu
#define P14       0x10u /* bit 4: 0 selects the d-pad */
#define P15       0x20u /* bit 5: 0 selects the buttons */

/* An SGB has no matrix: its four lines are the host's (phase-13.md, D7). */
static int has_host(const gb_core_t *gb)
{
    return gb->model == GB_MODEL_SGB_NTSC || gb->model == GB_MODEL_SGB_PAL
           || gb->model == GB_MODEL_SGB2;
}

/* The ticks a select line let go of takes to rise (memory.c:1605-1613:
 * any change setting bit 4 waits 48, one setting only bit 5 waits 24, in
 * SameBoy's 8 MiHz units, the bus's ticks, which GB_advance_cycles
 * doubles from clocks in single speed before GB_joypad_run counts them,
 * timing.c:518-520, 553). */
#define P14_RISE 48u
#define P15_RISE 24u

/* The MGB's rise sooner (memory.c:1607, 1614-1616; docs/research/
 * phase-12.md, M3, f): SameBoy takes 16 of its units, 8 clocks, off every
 * delay, after giving 56 instead of 48 to its case $6, the write that
 * lets go of P14 while it pulls P15 low (40 -> 20). */
#define MGB_P14_RISE 32u
#define MGB_P14_SWAP 40u
#define MGB_P15_RISE 8u

/* The lines as the matrix drives them now (SameBoy GB_update_joyp,
 * joypad.c:85-134, with no SGB): each selected row pulls low the lines of
 * its pressed buttons; with both rows a line is low if either pulls it. */
static uint8_t matrix_lines(const gb_joypad *j)
{
    unsigned low = 0u;

    if (!(j->wired & P14)) /* the d-pad: Right, Left, Up, Down */
        low |= j->buttons & 0x0Fu;
    if (!(j->wired & P15)) /* A, B, Select, Start */
        low |= (unsigned)j->buttons >> 4;
    return (uint8_t)(~low & LINES);
}

/* The interrupt's filter (phase-6.md, D16): on the DMG-CPU B, KERY is high
 * while any line is low, and BATU, ACEF, AGEM and APUG shift it along on
 * the CPU's own clock, one step an M-cycle; ASOK, BATU AND APUG, clocks
 * IF bit 4 as it rises (msinger/dmg-schematics 28f66ae, netlist/
 * right-col/, top-center-row/b.nl). So a line has to stay low for four
 * samples, but for one that falls within two samples of the last low one,
 * which APUG still holds and which needs only one; and one more line going
 * low while another is asks for nothing. The
 * other models are taken to have the same cells: gbc-hw-tests'
 * joy_interrupt_manual_delay reads the same on a GB, GBP, GBC and SP. */
#define BATU 0x01u
#define APUG 0x08u

static int asok(uint8_t filter)
{
    return (filter & (BATU | APUG)) == (BATU | APUG);
}

static void sample(gb_core_t *gb)
{
    gb_joypad *j = &gb->joypad;
    int before = asok(j->filter);
    unsigned kery = j->lines != LINES ? 1u : 0u;

    j->filter = (uint8_t)(((unsigned)j->filter << 1 | kery) & 0x0Fu);
    if (asok(j->filter) && !before)
        gb->iflag = (uint8_t)(gb->iflag | IF_JOYPAD);
}

/* The matrix drives them again, on a model that has one: SameBoy's
 * GB_update_joyp() does nothing on its _NO_SFC models (joypad.c:87). */
static void update_lines(gb_core_t *gb)
{
    if (!has_host(gb))
        gb->joypad.lines = matrix_lines(&gb->joypad);
}

/* gb_icd_set_joyp(): the host drives P10-P13, at once (SameBoy
 * GB_icd_set_joyp, joypad.c:146-159). */
void gb_joypad_host_lines(gb_core_t *gb, uint8_t lines)
{
    if (has_host(gb))
        gb->joypad.lines = lines & LINES;
}

/* SameBoy's reset writes $CF, both rows selected and nothing low
 * (gb.c:1725), and the DMG boot ROM never writes JOYP, so the power-on
 * and the post-boot values are one (M1). The buttons are the frontend's
 * and stay, as SameBoy's keys sit outside the state its reset clears
 * (gb.h:684, gb.c:1715): a button held across the reset reaches the lines
 * when the frontend next sets the buttons or the selection changes. */
void gb_joypad_reset(gb_core_t *gb, int power_on)
{
    gb->joypad.select = 0x00u;
    gb->joypad.wired = 0x00u;
    gb->joypad.delay = 0u;
    gb->joypad.lines = LINES;
    gb->joypad.filter = 0u;
    /* The SGB's and the SGB2's boot ROM sends the header over P14 and P15
     * and leaves both high, the end of its last packet's stop bit (its
     * $00AD: LD A,$30; LD ($FF00+C),A; docs/research/phase-13.md, M4), as
     * the CGB's does in compatibility mode (phase-15.md, D9). */
    if (!power_on
        && (has_host(gb) || (gb_is_cgb(gb) && !gb_cgb_boot_path(gb)))) {
        gb->joypad.select = P14 | P15;
        gb->joypad.wired = P14 | P15;
    }
}

/* gb_set_joypad(): stored now, driven onto the lines at the next clock
 * (M4, D2; SameBoy GB_set_key_state sets inputs_changed, joypad.c:
 * 144-152). */
void gb_joypad_set_buttons(gb_core_t *gb, uint8_t pressed)
{
    gb->joypad.buttons = pressed;
    gb->joypad.changed = 1u;
}

/* What reaches the lines within `ticks` ticks: a selection switch that
 * runs out in them wires the new rows, and so do buttons the frontend
 * changed (SameBoy GB_joypad_run, joypad.c:212-251). */
static void land(gb_core_t *gb, unsigned ticks)
{
    gb_joypad *j = &gb->joypad;
    int update = j->changed;

    if (j->delay && j->delay <= ticks) {
        j->delay = 0u;
        j->wired = j->select;
        update = 1;
    }
    if (update) {
        j->changed = 0u;
        update_lines(gb);
    }
}

/* The ticks advance; both land at their start, as SameBoy's. */
void gb_joypad_advance(gb_core_t *gb, unsigned ticks)
{
    land(gb, ticks);
    if (gb->joypad.delay)
        gb->joypad.delay = (uint8_t)(gb->joypad.delay - ticks);
}

/* An M-cycle ends: one sample, of the lines as the ticks still owed leave
 * them but for a switch that ends just then, which lands after it as a
 * write at the start of the next M-cycle does. The filter's clock runs in HALT
 * and stops in STOP mode, with the oscillator. Leaving STOP mode, it runs while
 * the CPU waits for the oscillator to settle (TABA, once DIV's bit 15 is up),
 * so the request of the line that ended it is there when the CPU goes on; the
 * core's wait is SameBoy's 8 clocks (phase-6.md, M7), so each M-cycle of it
 * samples enough to fill the filter. */
void gb_joypad_m_cycle(gb_core_t *gb)
{
    unsigned samples = gb->cpu.waking ? 4u : 1u;

    if (gb->cpu.stopped)
        return;
    land(gb, gb->ppu_owed > 0u ? gb->ppu_owed - 1u : 0u);
    while (samples-- > 0u)
        sample(gb);
}

/* Bits 7-6 unused and read 1 (Pan Docs). */
uint8_t gb_joypad_read(const gb_core_t *gb)
{
    return (uint8_t)(0xC0u | gb->joypad.select | gb->joypad.lines);
}

/* Only bits 5-4 are written; a write that changes the rows wired drives
 * the lines again at once (SameBoy memory.c:1595-1626). As SameBoy's, it
 * compares with the rows wired, not with what bits 5-4 read: during a
 * switch, writing the rows wired meanwhile does nothing, and writing the
 * pending selection again wires it at once. A switch under way first
 * lands; the new one waits for the select lines it lets go of, or for
 * what is left of the old one if longer, and meanwhile wires the rows
 * either selection picks (memory.c:1599-1621). */
void gb_joypad_write(gb_core_t *gb, uint8_t value)
{
    gb_joypad *j = &gb->joypad;
    uint8_t select = (uint8_t)(value & SELECT);
    unsigned rising;
    uint8_t p14_rise = P14_RISE, p15_rise = P15_RISE;

    /* The SGB's host hears every write and the bits switch with no delay
     * (memory.c:1593-1598). With a callback set SameBoy leaves bits 5-4
     * as they were; they are stored here as it stores them without one,
     * and as an output latch reads (Pan Docs, "Joypad Input"). The host
     * may call gb_icd_set_joyp() from inside. */
    if (has_host(gb)) {
        j->select = j->wired = select;
        if (gb->callbacks.joyp_write != NULL)
            gb->callbacks.joyp_write(gb->callbacks.user, value);
        return;
    }
    if (select == j->wired)
        return;
    if (j->delay)
        j->wired = j->select;
    rising = select & ~j->wired & SELECT;
    if (gb->model == GB_MODEL_MGB) {
        if (rising & P14)
            p14_rise =
                select == P14 && j->wired == P15 ? MGB_P14_SWAP : MGB_P14_RISE;
        p15_rise = MGB_P15_RISE;
    }
    /* The longer of what is left and the new rise (memory.c:1617, MAX). */
    if ((rising & P14) && j->delay < p14_rise)
        j->delay = p14_rise;
    else if (rising && j->delay < p15_rise)
        j->delay = p15_rise;
    j->select = select;
    j->wired = j->delay ? (uint8_t)(select & j->wired) : select;
    update_lines(gb);
}

/* STOP's view of the lines (cpu.h): the clocks run so far first, as
 * SameBoy flushes them before reading JOYP (sm83_cpu.c:387, 1609-1614),
 * so a button set by gb_set_joypad() or a switch running out is seen. The
 * CPU is the core's first member (core.h). */
uint8_t gb_cpu_joypad_lines(gb_cpu *cpu)
{
    gb_core_t *gb = (gb_core_t *)(void *)cpu;

    gb_bus_sync(gb);
    return gb->joypad.lines;
}
