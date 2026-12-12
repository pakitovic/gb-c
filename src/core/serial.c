/*
 * serial.c - the serial port, internal clock only (docs/research/
 * phase-3.md, M6, D3).
 *
 * The internal clock is counter bit 7 halved: a divide-by-two stage
 * toggles on each falling edge of that bit, and its falling edge shifts
 * one bit, so a bit takes 512 clocks and a byte 4,096 (Pan Docs, "Serial
 * Data Transfer"; SameBoy GB_serial_master_edge, timing.c:238-268; docboy
 * Serial::tick). The counter runs freely, so a transfer's bits fall on
 * fixed counter values; writing SC never restarts it (Mooneye
 * boot_sclk_align).
 *
 * Inside, SB shifts one bit at a time, MSB out and, with nothing
 * connected, a 1 in. Outside, the frontend sees one callback per byte
 * (gb.h serial_byte) at the eighth bit, given the 8 bits that went out;
 * its answer becomes SB (D3). The external clock is never driven, so a
 * transfer that selects it never ends.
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

/* One bit (SameBoy timing.c:243-262). At the eighth, SC bit 7 clears and
 * IF bit 3 is set. */
static void shift(gb_core_t *gb)
{
    gb_serial *s = &gb->serial;

    s->sent = (uint8_t)(s->sent << 1 | s->sb >> 7);
    s->sb = (uint8_t)(s->sb << 1 | 1u);
    s->count = (uint8_t)(s->count + 1u);
    if (s->count < 8u)
        return;
    s->count = 0u;
    s->sc = (uint8_t)(s->sc & ~SC_START);
    gb->iflag = (uint8_t)(gb->iflag | IF_SERIAL);
    if (gb->callbacks.serial_byte != NULL)
        s->sb = gb->callbacks.serial_byte(gb->callbacks.user, s->sent);
}

/* The divide-by-two stage; its falling edge shifts a bit while a
 * transfer on the internal clock is running. */
static void clock_falls_or_rises(gb_core_t *gb)
{
    gb_serial *s = &gb->serial;

    s->clock = (uint8_t)(s->clock ^ 1u);
    if (!s->clock
        && (s->sc & (SC_START | SC_INTERNAL)) == (SC_START | SC_INTERNAL))
        shift(gb);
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
 * a running transfer shifts one more bit (SameBoy memory.c:1747-1757). */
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
}
