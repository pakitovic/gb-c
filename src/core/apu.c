/*
 * apu.c - the DMG audio processing unit behind $FF10-$FF3F
 * (docs/research/phase-8.md).
 *
 * SameBoy is the model (Core/apu.c, pinned commit ea667ad7, DMG-B paths
 * only); line numbers below are that file's. The registers live as
 * SameBoy's io_registers[] do: one byte per address as last written, a
 * read ORing in the bits that read 1 (GB_apu_read(), 1197-1207), and wave
 * RAM in the same array.
 *
 * D22, second step: the register file and NR52's power. Third step: the
 * frame sequencer and the length counters (M1, M5). The channels and the
 * mix come with the later steps, and each brings the state it needs.
 */
#include "core.h"

#include <string.h>

/* Register offsets from $FF10 (Pan Docs, "Audio Registers"). */
#define NR11      0x01u
#define NR12      0x02u
#define NR14      0x04u
#define NR21      0x06u
#define NR22      0x07u
#define NR24      0x09u
#define NR30      0x0Au
#define NR31      0x0Bu
#define NR34      0x0Eu
#define NR41      0x10u
#define NR42      0x11u
#define NR44      0x13u
#define NR52      0x16u
#define WAVE      0x20u /* $FF30, wave RAM's first byte */
#define CH3       2u    /* the wave channel's index */
#define POWER_BIT 0x80u /* NR52 bit 7 */
#define TRIGGER   0x80u /* NRx4 bit 7 */
#define LENGTH_ON 0x40u /* NRx4 bit 6 */

/* GB_apu_t's skip_div_event (Core/apu.h:147-151). */
enum { SKIP_INACTIVE, SKIP_SKIPPED, SKIP_SKIP };

/* The bits of each register that read 1 whatever was written: unused bits
 * and write-only fields (Pan Docs, "Audio Registers"; SameBoy's read_mask,
 * GB_apu_read(), 1197-1207). NR52 is built apart; $FF27-$FF2F are not
 * connected and read $FF; wave RAM reads as written. */
/* clang-format off */
static const uint8_t read_mask[GB_APU_REGS] = {
    0x80, 0x3F, 0x00, 0xFF, 0xBF, /* NR10-NR14 */
    0xFF, 0x3F, 0x00, 0xFF, 0xBF, /* $FF15, NR21-NR24 */
    0x7F, 0xFF, 0x9F, 0xFF, 0xBF, /* NR30-NR34 */
    0xFF, 0xFF, 0x00, 0x00, 0xBF, /* $FF1F, NR41-NR44 */
    0x00, 0x00, 0x70, 0xFF, 0xFF, /* NR50-NR52, $FF27, $FF28 */
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, /* $FF29-$FF2F */
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 /* wave RAM */
};
/* clang-format on */

/* The registers as the DMG boot ROM leaves them at $0100, CH1 still
 * sounding its chime: SameBoy's io_registers at the handoff
 * (tests/sameboy-compare/post-boot-dmg-*.txt, "IO FF10" and "IO FF20",
 * with the read masks taken out; docs/research/phase-8.md, D15). NR52
 * holds the boot ROM's write; reads build it from the power and the
 * channels. Wave RAM is not listed: the boot ROM leaves it as power-on
 * drew it. */
/* clang-format off */
static const uint8_t post_boot[WAVE] = {
    0x00, 0x80, 0xF3, 0xC1, 0x87, /* NR10-NR14 */
    0x00, 0x00, 0x00, 0x00, 0x00, /* $FF15, NR21-NR24 */
    0x00, 0x00, 0x00, 0x00, 0x00, /* NR30-NR34 */
    0x00, 0x00, 0x00, 0x00, 0x00, /* $FF1F, NR41-NR44 */
    0x77, 0xF3, 0x80, 0x00, 0x00, /* NR50-NR52, $FF27, $FF28 */
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 /* $FF29-$FF2F */
};
/* clang-format on */

/* Every field but the registers to 0, the APU off: SameBoy's memset of
 * GB_apu_t (GB_reset(); NR52 off, 1835-1841). */
static void clear_state(gb_apu *apu)
{
    memset(apu->active, 0, sizeof apu->active);
    memset(apu->length, 0, sizeof apu->length);
    memset(apu->length_enabled, 0, sizeof apu->length_enabled);
    apu->enabled = 0u;
    apu->div_divider = 0u;
    apu->skip_div_event = SKIP_INACTIVE;
}

void gb_apu_reset(gb_core_t *gb, int power_on)
{
    gb_apu *apu = &gb->apu;

    /* Wave RAM is power_on_ram()'s (gb.c), drawn after this. */
    memset(apu->regs, 0, WAVE);
    clear_state(apu);
    if (power_on)
        return;
    memcpy(apu->regs, post_boot, sizeof post_boot);
    apu->enabled = 1u;
    apu->active[0] = 1u;
    /* SameBoy's state at the handoff (post-boot dump, "APU div_divider",
     * "pulse_length"): eleven DIV-APU events since the boot ROM powered the
     * APU, and CH1's length from its NR11 = $80. */
    apu->div_divider = 0x11u;
    apu->length[0] = 0x40u;
}

/* The length counters of the four channels: 64 steps, 256 for CH3 (Pan
 * Docs, "Length timer"). */
static uint16_t length_max(unsigned ch)
{
    return ch == CH3 ? 0x100u : 0x40u;
}

/* One length clock of a non-empty counter; returns 1 if it emptied. */
static int clock_length(gb_apu *apu, unsigned ch)
{
    if (apu->length[ch] == 0u)
        return 0;
    apu->length[ch]--;
    return apu->length[ch] == 0u;
}

/* GB_apu_div_event(), 704-797: the frame sequencer steps; odd steps clock
 * the lengths (750-792), and a length that reaches 0 stops its channel.
 * The envelope (step 4) and the sweep (step 5) come with their channels. */
void gb_apu_div_event(gb_core_t *gb)
{
    gb_apu *apu = &gb->apu;
    unsigned ch;

    if (!apu->enabled)
        return;
    if (apu->skip_div_event == SKIP_SKIP) {
        apu->skip_div_event = SKIP_SKIPPED;
        return;
    }
    if (apu->skip_div_event == SKIP_SKIPPED)
        apu->skip_div_event = SKIP_INACTIVE;
    else
        apu->div_divider++;
    if (!(apu->div_divider & 1u))
        return;
    for (ch = 0; ch < 4u; ch++)
        if (apu->length_enabled[ch] && clock_length(apu, ch))
            apu->active[ch] = 0u;
}

/* Turning the APU on (GB_apu_init(), 1163-1177): every channel state
 * cleared, and while counter bit 12 is set the first DIV-APU event is
 * skipped with the divider at 1. A DMG keeps its four lengths through it
 * (GB_apu_write(), NR52 case, old_pulse_lengths, 1825-1848). */
static void power_on(gb_core_t *gb)
{
    gb_apu *apu = &gb->apu;
    uint16_t length[4];

    memcpy(length, apu->length, sizeof length);
    clear_state(apu);
    memcpy(apu->length, length, sizeof length);
    if (gb->timer.counter & 0x1000u) {
        apu->skip_div_event = SKIP_SKIP;
        apu->div_divider = 1u;
    }
    apu->enabled = 1u;
}

/* An NRx4 write's length part (Pan Docs, "Length timer", "Obscure
 * Behavior"; SameBoy GB_apu_write(), NR14/NR24 1987-2040, NR34
 * 2128-2153, NR44 2254-2277). A trigger finding length 0 loads the
 * maximum and disables length; then enabling length while the divider is
 * odd clocks it once, and if that empties it a trigger loads the maximum
 * minus one, anything else stops the channel. */
static void write_length_enable(gb_apu *apu, unsigned ch, uint8_t value)
{
    if ((value & TRIGGER) && apu->length[ch] == 0u) {
        apu->length[ch] = length_max(ch);
        apu->length_enabled[ch] = 0u;
    }
    if ((value & LENGTH_ON) && !apu->length_enabled[ch]
        && (apu->div_divider & 1u) && clock_length(apu, ch)) {
        if (value & TRIGGER)
            apu->length[ch] = (uint16_t)(length_max(ch) - 1u);
        else
            apu->active[ch] = 0u;
    }
    apu->length_enabled[ch] = (uint8_t)((value & LENGTH_ON) != 0u);
}

/* A channel's DAC is on while the top five bits of NRx2 are not all 0, or
 * NR30 bit 7 for CH3 (Pan Docs, "Audio Details", "DACs";
 * GB_apu_is_DAC_enabled(), 148-174). ch is 0-3, CH1-CH4. */
static int dac_on(const gb_apu *apu, unsigned ch)
{
    static const uint8_t reg[4] = {NR12, NR22, NR30, NR42};

    if (ch == CH3)
        return (apu->regs[NR30] & 0x80u) != 0u;
    return (apu->regs[reg[ch]] & 0xF8u) != 0u;
}

/* The channel an NRx2, NR30 or NRx4 address belongs to: the five
 * registers of each channel start at $FF10, $FF15, $FF1A, $FF1F. */
static unsigned channel_of(uint8_t off)
{
    return off / 5u;
}

uint8_t gb_apu_read(const gb_core_t *gb, uint8_t reg)
{
    const gb_apu *apu = &gb->apu;
    uint8_t off = (uint8_t)(reg - 0x10u);

    if (off == NR52) { /* GB_apu_read(), 1182-1195 */
        uint8_t value = 0x70u;
        unsigned i;

        for (i = 0; i < 4u; i++)
            value = (uint8_t)(value | (apu->active[i] << i));
        return apu->enabled ? (uint8_t)(value | POWER_BIT) : value;
    }
    /* While CH3 plays, a DMG reaches wave RAM only on the clock CH3 reads
     * it (1209-1216); that window comes with CH3's reads (D22, sixth
     * step), so until then every read while it plays meets the bus pulled
     * high. */
    if (off >= WAVE && apu->active[CH3])
        return 0xFFu;
    return (uint8_t)(apu->regs[off] | read_mask[off]);
}

void gb_apu_write(gb_core_t *gb, uint8_t reg, uint8_t value)
{
    gb_apu *apu = &gb->apu;
    uint8_t off = (uint8_t)(reg - 0x10u);

    /* Powered off, NR10-NR51 are read-only, except that a DMG still takes
     * the four length registers (Pan Docs, "NR52"; 1779-1788). */
    if (!apu->enabled && off < WAVE && off != NR52 && off != NR11 && off != NR21
        && off != NR31 && off != NR41)
        return;
    if (off >= WAVE) { /* as reads (1790-1796) */
        if (!apu->active[CH3])
            apu->regs[off] = value;
        return;
    }
    switch (off) {
    case NR52:
        /* Off clears NR10-NR51 and the whole APU state, lengths included;
         * wave RAM is kept (1821-1850). On from off is GB_apu_init(). */
        if ((value & POWER_BIT) && !apu->enabled) {
            power_on(gb);
        } else if (!(value & POWER_BIT) && apu->enabled) {
            memset(apu->regs, 0, WAVE);
            clear_state(apu);
        }
        return;
    case NR11:
    case NR21:
    case NR41:
        /* Length 64 - n (1871-1878, 2159-2161), taken while off too;
         * written while off, NR11's and NR21's duty bits are lost
         * (1876-1878). */
        apu->length[channel_of(off)] = (uint16_t)(0x40u - (value & 0x3Fu));
        if (!apu->enabled && off != NR41)
            value = (uint8_t)(value & 0x3Fu);
        break;
    case NR31: /* length 256 - n (2062-2064) */
        apu->length[CH3] = (uint16_t)(0x100u - value);
        break;
    default:
        break;
    }
    apu->regs[off] = value;
    switch (off) {
    case NR12:
    case NR22:
    case NR30:
    case NR42:
        /* A DAC turned off turns its channel off (NRx2 cases, 1883-1891,
         * 2164-2183; NR30, 2045-2061). */
        if (!dac_on(apu, channel_of(off)))
            apu->active[channel_of(off)] = 0u;
        break;
    case NR14:
    case NR24:
    case NR34:
    case NR44:
        /* A trigger turns its channel on if its DAC is on (Pan Docs,
         * "NRx4", "Audio Details"; 1985-1990, 2123-2128, 2249-2252). The
         * rest of each trigger comes with its channel's step (D22), and
         * with it what can hold the channel off: CH1's sweep overflow
         * (2035), CH4's DMG delayed start (2236-2238). */
        if ((value & TRIGGER) && dac_on(apu, channel_of(off)))
            apu->active[channel_of(off)] = 1u;
        /* CH4's DMG delayed start (2236-2238) will move its trigger's
         * length reload with it (step 7). */
        write_length_enable(apu, channel_of(off), value);
        break;
    default:
        break;
    }
}
