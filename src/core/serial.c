/*
 * serial.c - the serial port (docs/research/phase-3.md, M6;
 * docs/research/phase-14.md, M2-M4, D4).
 *
 * The internal clock is counter bit 7 halved: a divide-by-two stage
 * toggles on each falling edge of that bit, and its falling edge shifts
 * one bit, so a bit takes 512 clocks and a byte 4,096 (Pan Docs, "Serial
 * Data Transfer"; SameBoy GB_serial_master_edge, timing.c:238-268; docboy
 * Serial::tick). The counter runs freely, so a transfer's bits fall on
 * fixed counter values; writing SC never restarts it (Mooneye
 * boot_sclk_align).
 *
 * SB shifts one bit at a time, MSB out. On the internal clock the far
 * side is met at SameBoy's two moments for each bit (gb.h
 * serial_bit_start, serial_bit_end): the bit put on SOUT, and the edge,
 * where the bit on SIN comes in, a 1 with nothing connected. On the
 * external clock (SC bit 0 clear) the port does nothing by itself: each
 * pulse the far side gives it shifts a bit (gb_serial_pulse), so with
 * nothing connected such a transfer never ends.
 */
#include "core.h"

#define SC_START    0x80u
#define SC_INTERNAL 0x01u
#define IF_SERIAL   0x08u

/* The boot ROM writes neither SB nor SC (Pan Docs, "Power Up Sequence":
 * SB = $00, SC = $7E on DMG). The divide-by-two stage is low at power-on
 * and, after the official boot ROM, high: counter bit 7 falls an odd
 * number of times from the power-on counter (8) to the $0100 handoff
 * ($ABCC). Its value cannot be observed, because a transfer only starts
 * with an SC write, which drives the stage low first (below), but the
 * reset without a boot ROM keeps it as the boot ROM leaves it, so that
 * both paths reach $0100 in the same state (phase-4.md, D9;
 * test_boot_handoff). The DMG-0's boot ROM reaches $0100 at counter $1830,
 * after an even number of falls: low (docs/research/phase-12.md, D20).
 * So do the SGB's and the SGB2's, at $D844 to $D860 (phase-13.md, D5). */
void gb_serial_reset(gb_core_t *gb, int power_on)
{
    gb->serial.sb = 0u;
    gb->serial.sc = 0u;
    gb->serial.clock =
        !power_on
        && (gb->model == GB_MODEL_DMG_B || gb->model == GB_MODEL_DMG_C
            || gb->model == GB_MODEL_MGB);
    gb->serial.count = 0u;
    gb->serial.sent = 0u;
}

/* Counts one bit. At the eighth, SC bit 7 clears and IF bit 3 is set, on
 * either clock (SameBoy timing.c:244-249, gb.c:1380-1385). Returns whether
 * the byte has more bits to go. */
static int count_bit(gb_core_t *gb)
{
    gb_serial *s = &gb->serial;

    s->count = (uint8_t)(s->count + 1u);
    if (s->count < 8u)
        return 1;
    s->count = 0u;
    s->sc = (uint8_t)(s->sc & ~SC_START);
    gb->iflag = (uint8_t)(gb->iflag | IF_SERIAL);
    return 0;
}

/* SOUT at the start of a bit on the internal clock: SB bit 7. */
static void bit_start(gb_core_t *gb)
{
    if (gb->callbacks.serial_bit_start != NULL)
        gb->callbacks.serial_bit_start(gb->callbacks.user, gb->serial.sb >> 7);
}

/* The internal clock's edge, in SameBoy's order (timing.c:243-266): the
 * bit is counted, SB moves left, the far side is asked for the bit on SIN
 * (1 with nothing connected), and, unless it was the eighth, the next bit
 * starts. */
static void master_edge(gb_core_t *gb)
{
    gb_serial *s = &gb->serial;
    int more = count_bit(gb);
    unsigned in = 1u;

    s->sent = (uint8_t)(s->sent << 1 | s->sb >> 7);
    s->sb = (uint8_t)(s->sb << 1);
    if (gb->callbacks.serial_bit_end != NULL)
        in = gb->callbacks.serial_bit_end(gb->callbacks.user) != 0;
    s->sb = (uint8_t)(s->sb | in);
    if (more)
        bit_start(gb);
}

/* The divide-by-two stage; its falling edge shifts a bit while a
 * transfer on the internal clock is running. */
static void clock_falls_or_rises(gb_core_t *gb)
{
    gb_serial *s = &gb->serial;

    s->clock = (uint8_t)(s->clock ^ 1u);
    if (!s->clock
        && (s->sc & (SC_START | SC_INTERNAL)) == (SC_START | SC_INTERNAL))
        master_edge(gb);
}

void gb_serial_counter_edge(gb_core_t *gb)
{
    clock_falls_or_rises(gb);
}

/* SC reads 1 in its unused bits, $7E on DMG, where bit 1 (clock speed) is
 * CGB only (Pan Docs; SameBoy stores value | ~$83 with bit 1 set). */
uint8_t gb_serial_read(const gb_core_t *gb, uint8_t reg)
{
    return reg == 0x01u ? gb->serial.sb : (uint8_t)(gb->serial.sc | 0x7Eu);
}

/* Writing SC restarts the bit count and drives the divide-by-two stage
 * low; if it was high, that is its falling edge, taken with the old SC, so
 * a running transfer shifts one more bit. A write that starts a transfer
 * on the internal clock puts its first bit on SOUT (SameBoy
 * memory.c:1747-1763). An SB write is no moment of the far side's. */
void gb_serial_write(gb_core_t *gb, uint8_t reg, uint8_t value)
{
    if (reg == 0x01u) {
        gb->serial.sb = value;
        return;
    }
    gb->serial.count = 0u;
    if (gb->serial.clock)
        clock_falls_or_rises(gb);
    gb->serial.sc = (uint8_t)(value & (SC_START | SC_INTERNAL));
    if (gb->serial.sc == (SC_START | SC_INTERNAL))
        bit_start(gb);
}

/* What the port gives to a clock from the other side (SameBoy
 * GB_serial_get_data_bit, gb.c:1350-1363): 0 with no transfer armed, 1
 * while it clocks itself, else SB bit 7. */
int gb_serial_data_out(const gb_core_t *gb)
{
    const gb_serial *s = &gb->serial;

    if (!(s->sc & SC_START))
        return 0;
    if (s->sc & SC_INTERNAL)
        return 1;
    return s->sb >> 7;
}

/* One pulse of the external clock with bit on SIN (SameBoy
 * GB_serial_set_data_bit, gb.c:1365-1386). It is dropped with no transfer
 * armed (maintainer's decision against docboy's reading, phase-14.md, M3)
 * and while the port clocks itself (two masters, M6). The CPU is not
 * looked at: a console in STOP takes it (M8). */
void gb_serial_pulse(gb_core_t *gb, unsigned bit)
{
    gb_serial *s = &gb->serial;

    if ((s->sc & (SC_START | SC_INTERNAL)) != SC_START)
        return;
    s->sent = (uint8_t)(s->sent << 1 | s->sb >> 7);
    s->sb = (uint8_t)(s->sb << 1 | (bit & 1u));
    (void)count_bit(gb);
}
