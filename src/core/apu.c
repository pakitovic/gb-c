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
 * D22, second step: the register file and NR52's power. The channels, the
 * frame sequencer and the mix come with the later steps, and each brings
 * the state it needs.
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

void gb_apu_reset(gb_core_t *gb, int power_on)
{
    gb_apu *apu = &gb->apu;

    /* Wave RAM is power_on_ram()'s (gb.c), drawn after this. */
    memset(apu->regs, 0, WAVE);
    memset(apu->active, 0, sizeof apu->active);
    apu->enabled = 0u;
    if (power_on)
        return;
    memcpy(apu->regs, post_boot, sizeof post_boot);
    apu->enabled = 1u;
    apu->active[0] = 1u;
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
        /* Off clears NR10-NR51 and stops every channel; wave RAM is kept
         * (1821-1850). On from off starts from GB_apu_init(), 1163-1177,
         * whose state comes with the steps that use it. */
        if (!(value & POWER_BIT) && apu->enabled) {
            memset(apu->regs, 0, WAVE);
            memset(apu->active, 0, sizeof apu->active);
        }
        apu->enabled = (uint8_t)((value & POWER_BIT) != 0u);
        return;
    case NR11:
    case NR21:
        /* Written while off, the duty bits are lost (1876-1878). */
        if (!apu->enabled)
            value = (uint8_t)(value & 0x3Fu);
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
        if ((value & 0x80u) && dac_on(apu, channel_of(off)))
            apu->active[channel_of(off)] = 1u;
        break;
    default:
        break;
    }
}
