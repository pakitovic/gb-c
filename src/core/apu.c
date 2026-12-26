/*
 * apu.c - the audio processing unit behind $FF10-$FF3F: the DMG's
 * (docs/research/phase-8.md) and, in single speed, the CGB-E's
 * (docs/research/phase-15.md, M11, "Step 11 as built").
 *
 * SameBoy is the model (Core/apu.c, pinned commit ea667ad7); line numbers
 * below are that file's. Where it tells the CGB-D and later from the
 * CGB-C and older, gb_is_cgb_d_up() asks, and gb_is_cgb_de() where it
 * names the CGB-D and E alone (model_family.h), which leaves out the AGB
 * (docs/research/phase-16.md, M3); its branches for an odd 2 MiHz
 * alignment and for lf_div at 0 are double speed's, where an M-cycle is
 * one APU cycle ("Step 14 as built"). The registers live as SameBoy's
 * io_registers[] do: one byte per address as last written, a read ORing
 * in the bits that read 1 (GB_apu_read(), 1197-1207), and wave RAM in the
 * same array.
 *
 * D22, second step: the register file and NR52's power. Third step: the
 * frame sequencer and the length counters (M1, M5). Fourth step: the APU
 * cycles, the pulse channels and their envelope (M3, M6), and the levels
 * and the mix reported through gb_callbacks.audio (D13). Fifth step: CH1's
 * sweep (M4). Sixth step: CH3, the wave channel (M7). Seventh step: CH4,
 * the noise channel (M8). The rest of the mix comes with the later steps.
 */
#include "core.h"

#include <string.h>

/* Register offsets from $FF10 (Pan Docs, "Audio Registers"). */
#define NR10      0x00u
#define NR11      0x01u
#define NR12      0x02u
#define NR13      0x03u
#define NR14      0x04u
#define NR21      0x06u
#define NR22      0x07u
#define NR23      0x08u
#define NR24      0x09u
#define NR30      0x0Au
#define NR31      0x0Bu
#define NR32      0x0Cu
#define NR33      0x0Du
#define NR34      0x0Eu
#define NR41      0x10u
#define NR42      0x11u
#define NR43      0x12u
#define NR44      0x13u
#define NR50      0x14u
#define NR51      0x15u
#define NR52      0x16u
#define WAVE      0x20u /* $FF30, wave RAM's first byte */
#define CH3       2u    /* the wave channel's index */
#define CH4       3u    /* the noise channel's index */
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

/* The duty waveforms, 8 steps each, by NRx1 bits 7-6 (Pan Docs, "Sound
 * Channel 1"; SameBoy's duties[], 141-146). */
/* clang-format off */
static const uint8_t duties[4][8] = {
    {0, 0, 0, 0, 0, 0, 0, 1},
    {1, 0, 0, 0, 0, 0, 0, 1},
    {1, 0, 0, 0, 0, 1, 1, 1},
    {0, 1, 1, 1, 1, 1, 1, 0}
};
/* clang-format on */

/* NR32 bits 6-5: the right shift of CH3's sample, mute, 100%, 50%, 25%
 * (Pan Docs, "NR32"; SameBoy's NR32 case, 2066). */
static const uint8_t wave_shifts[4] = {4, 0, 1, 2};

/* The CGB-B, A and 0 (SameBoy `model <= GB_MODEL_CGB_B` among the CGBs). */
static int cgb_ba0(const gb_core_t *gb)
{
    return gb_is_cgb_early(gb) && gb->model != GB_MODEL_CGB_C;
}

/* --- Reporting the mix (D13) ---------------------------------------------- */

/* Channel ch's NRx2, NR30 for CH3. ch is 0-3, CH1-CH4. */
static uint8_t nrx2_of(unsigned ch)
{
    static const uint8_t reg[4] = {NR12, NR22, NR30, NR42};

    return reg[ch];
}

/* A channel's DAC is on while the top five bits of NRx2 are not all 0, or
 * NR30 bit 7 for CH3 (Pan Docs, "Audio Details", "DACs";
 * GB_apu_is_DAC_enabled(), 148-174). */
static int dac_on(const gb_apu *apu, unsigned ch)
{
    if (ch == CH3)
        return (apu->regs[NR30] & 0x80u) != 0u;
    return (apu->regs[nrx2_of(ch)] & 0xF8u) != 0u;
}

/* The envelope of CH1, CH2 or CH4. */
static gb_apu_envelope *envelope_of(gb_apu *apu, unsigned ch)
{
    return ch == CH4 ? &apu->noise.env : &apu->square[ch].env;
}

static void report(gb_core_t *gb, gb_audio_what what, uint8_t value,
                   unsigned offset)
{
    gb_apu *apu = &gb->apu;

    if (apu->reported[what] == value)
        return;
    apu->reported[what] = value;
    if (gb->callbacks.audio != NULL)
        gb->callbacks.audio(gb->callbacks.user, apu->clock + 2u * offset, what,
                            value);
}

/* What the mixer sees of channel ch: its level and, on an AGB, which mixes
 * without DACs, the bias in the high nibble, the volume of an active CH1,
 * CH2 or CH4 (agb_bias_for_channel(), 176-192; docs/research/phase-16.md,
 * M2). Both are 4 bits wide (Pan Docs: NRx2 bits 4-7, PCM12), though a
 * step past either end leaves the counter outside them, as SameBoy's
 * (599-609), whose mixer then takes 16 or 255. */
static void report_channel(gb_core_t *gb, unsigned ch, unsigned offset)
{
    gb_apu *apu = &gb->apu;
    unsigned value = apu->samples[ch];

    if (gb_is_agb(gb)) {
        value &= 0xFu;
        if (ch != CH3 && apu->active[ch])
            value |= (envelope_of(apu, ch)->volume & 0xFu) << 4;
    }
    report(gb, (gb_audio_what)(GB_AUDIO_CH1 + ch), (uint8_t)value, offset);
}

/* NR50, NR51 and the DACs as the registers now hold them; an AGB, with no
 * DAC to turn off, has all four on (GB_apu_is_DAC_enabled(), 150-155). */
static void report_mix(gb_core_t *gb)
{
    gb_apu *apu = &gb->apu;
    uint8_t dacs = 0u;
    unsigned ch;

    for (ch = 0; ch < 4u; ch++)
        if (gb_is_agb(gb) || dac_on(apu, ch))
            dacs = (uint8_t)(dacs | (1u << ch));
    report(gb, GB_AUDIO_NR50, apu->regs[NR50], 0u);
    report(gb, GB_AUDIO_NR51, apu->regs[NR51], 0u);
    report(gb, GB_AUDIO_DACS, dacs, 0u);
}

void gb_apu_report_all(gb_core_t *gb)
{
    gb_apu *apu = &gb->apu;
    unsigned ch;

    memset(apu->reported, 0, sizeof apu->reported);
    for (ch = 0; ch < 4u; ch++)
        report_channel(gb, ch, 0u);
    report_mix(gb);
}

/* update_sample(), 194-275: the level a channel's DAC is fed. offset
 * counts the APU cycles of the current run before the one that makes the
 * change (SameBoy's cycles_offset less 1), so the change is reported at
 * that cycle's first clock: a write, between runs, at the clock it lands.
 * A DAC that is off keeps its last level; a 0 over a 0 is no change. An
 * AGB has neither case (196-203): no DAC, and a bias beside the level. */
static void update_sample(gb_core_t *gb, unsigned ch, uint8_t value,
                          unsigned offset)
{
    gb_apu *apu = &gb->apu;

    if (value == 0u && apu->samples[ch] == 0u && !gb_is_agb(gb))
        return;
    if (gb_is_agb(gb) || dac_on(apu, ch))
        apu->samples[ch] = value;
    report_channel(gb, ch, offset);
}

/* update_square_sample(), 462-482: on a DMG the duty bit is the one
 * latched at the last duty step (PR #790, "DUWO/DOME"), on a CGB the one
 * NRx1's duty has now at the duty position (476-477), and the volume
 * applies at once. Before the first step after a trigger the channel
 * feeds nothing new, though an AGB's bias follows its volume (463-469). */
static void update_square_sample(gb_core_t *gb, unsigned ch, unsigned offset)
{
    const gb_apu_square *sq = &gb->apu.square[ch];
    unsigned duty = (unsigned)gb->apu.regs[ch == 0u ? NR11 : NR21] >> 6;
    unsigned bit = gb_is_cgb(gb) ? duties[duty][sq->index] : sq->duty_output;

    if (sq->suppressed) {
        report_channel(gb, ch, offset);
        return;
    }
    update_sample(gb, ch, bit ? sq->env.volume : 0u, offset);
}

/* update_wave_sample(), 484-496: the sample buffer's high nibble for an
 * even index, its low nibble for an odd one, shifted right by NR32's
 * shift. */
static void update_wave_sample(gb_core_t *gb, unsigned offset)
{
    const gb_apu_wave *w = &gb->apu.wave;
    unsigned nibble = w->index & 1u ? w->buffer & 0xFu : w->buffer >> 4;

    update_sample(gb, CH3, (uint8_t)(nibble >> w->shift), offset);
}

/* CH4 feeds its volume while the LFSR's bit 0 is 1 (Pan Docs, "Noise
 * channel"; update_lfsr(), 824-833). */
static void update_noise_sample(gb_core_t *gb, unsigned bit, unsigned offset)
{
    update_sample(gb, CH4, bit ? gb->apu.noise.env.volume : 0u, offset);
}

/* An envelope step's new volume reaches its channel's DAC: a pulse
 * channel through its latched duty bit, CH4 through the LFSR's bit 0 as
 * it is now, not as its last step latched it (tick_noise_envelope(),
 * 615-639). No DMG path leaves the two different while CH4 plays, so
 * this follows SameBoy without a test that tells them apart. */
static void update_channel_sample(gb_core_t *gb, unsigned ch, unsigned offset)
{
    if (ch == CH4)
        update_noise_sample(gb, gb->apu.noise.lfsr & 1u, offset);
    else
        update_square_sample(gb, ch, offset);
}

/* A channel stops: length, a DAC turned off. */
static void stop_channel(gb_core_t *gb, unsigned ch)
{
    gb->apu.active[ch] = 0u;
    update_sample(gb, ch, 0u, 0u);
}

/* --- State ---------------------------------------------------------------- */

/* Every field but the registers to 0, the APU off: SameBoy's memset of
 * GB_apu_t (GB_reset(); NR52 off, 1835-1841). The levels fed to the DACs
 * are part of it. */
static void clear_state(gb_apu *apu)
{
    memset(apu->active, 0, sizeof apu->active);
    memset(apu->length, 0, sizeof apu->length);
    memset(apu->length_enabled, 0, sizeof apu->length_enabled);
    memset(apu->square, 0, sizeof apu->square);
    memset(&apu->wave, 0, sizeof apu->wave);
    memset(&apu->noise, 0, sizeof apu->noise);
    memset(apu->samples, 0, sizeof apu->samples);
    apu->pcm_mask[0] = apu->pcm_mask[1] = 0xFFu;
    apu->sweep_countdown = 0u;
    apu->sweep_calc = 0u;
    apu->sweep_reload = 0u;
    apu->sweep_unshifted = 0u;
    apu->sweep_instant = 0u;
    apu->restart_hold = 0u;
    apu->sweep_addend = 0u;
    apu->sweep_shadow = 0u;
    apu->completed_addend = 0u;
    apu->enabled = 0u;
    apu->div_divider = 0u;
    apu->skip_div_event = SKIP_INACTIVE;
    apu->lf_div = 0u;
    apu->env_pending = 0u;
}

/* The CGB-E's boot ROM plays the chime too and hands over sooner
 * (tests/sameboy-compare/post-boot-cgbe-*.txt, SameBoy's dumps after
 * cgbE_boot.bin; docs/research/phase-15.md, D9): the counts that run with
 * time stand elsewhere, a few APU cycles apart in its two modes. It
 * leaves wave RAM $00, $FF, ... (CH3 never plays), which its power-on
 * does not draw (gb.c, power_on_ram()).
 *
 * On the CGB-B, A and 0 each of the chime's two NR14 writes clocks CH1's
 * length, left disabled (write_length_enable()). The CGB-0's
 * boot ROM writes no wave RAM ("Initialized by CGB-A and newer, 0s in
 * CGB-0", Core/gb.c:1583-1593) and hands over later: on its CGB path one
 * DIV-APU event more has come (post-boot-cgb0-*.txt; step 18). */
static void post_boot_cgb(gb_core_t *gb)
{
    gb_apu *apu = &gb->apu;
    gb_apu_square *ch1 = &apu->square[0];
    int mode = gb_cgb_boot_path(gb);
    unsigned i;

    apu->div_divider = mode && gb->model != GB_MODEL_CGB_0 ? 0x38u : 0x39u;
    if (cgb_ba0(gb))
        apu->length[0] = 0x3Eu;
    apu->sweep_countdown = 0u;
    ch1->countdown = mode ? 0x49u : 0x4Fu;
    ch1->index = 6u;
    ch1->duty_output = 1u;
    ch1->env.countdown = 2u;
    apu->square[1].env.countdown = 1u;
    apu->noise.env.countdown = 1u;
    apu->noise.alignment = mode ? 0x16u : 0x04u;
    for (i = 0; i < 16u; i++)
        apu->regs[WAVE + i] =
            (i & 1u) && gb->model != GB_MODEL_CGB_0 ? 0xFFu : 0x00u;
}

void gb_apu_reset(gb_core_t *gb, int power_on)
{
    gb_apu *apu = &gb->apu;

    /* Wave RAM is power_on_ram()'s (gb.c), drawn after this, but on a
     * CGB, where nothing draws it (post_boot_cgb()). */
    memset(apu->regs, 0, gb_is_cgb(gb) ? sizeof apu->regs : WAVE);
    clear_state(apu);
    apu->cycles = 0u;
    apu->clock = gb_clock_count(gb);
    if (!power_on) {
        gb_apu_square *ch1 = &apu->square[0];

        memcpy(apu->regs, post_boot, sizeof post_boot);
        apu->enabled = 1u;
        apu->active[0] = 1u;
        /* SameBoy's state at the handoff (post-boot dump, "APU" lines):
         * eleven DIV-APU events since the boot ROM powered the APU, CH1's
         * length from its NR11 = $80, and CH1 sounding the chime's second
         * note, its envelope run down to 0 and locked there; with NR10
         * $00 its trigger set the sweep's pace count to 7, and the ticks
         * since have taken it round to 2. */
        apu->div_divider = 0x11u;
        apu->length[0] = 0x40u;
        apu->lf_div = 1u;
        apu->sweep_countdown = 2u;
        ch1->period = 0x7C1u;
        ch1->countdown = 0x0Bu;
        ch1->index = 2u;
        ch1->env.countdown = 1u;
        ch1->env.locked = 1u;
        ch1->env.lock_next = 1u;
        ch1->clock_active = 1u;
        apu->square[1].env.countdown = 6u;
        /* CH4 never played: its envelope countdown run down as CH2's,
         * and its alignment counting APU cycles since the boot ROM
         * powered the APU. */
        apu->noise.env.countdown = 6u;
        apu->noise.alignment = 0xC6u;
        apu->square[1].countdown = 0xFFFFu;
        apu->wave.shift = 4u;
        /* The DMG-0's boot ROM plays the same chime and hands over
         * 1,404,004 clocks later in it: the counts that run with time
         * stand elsewhere (tests/sameboy-compare/post-boot-dmg0.txt,
         * gb-c's own run of dmg0_boot.bin; docs/research/phase-12.md,
         * D20). */
        if (gb->model == GB_MODEL_DMG_0) {
            apu->div_divider = 0xBCu;
            apu->sweep_countdown = 5u;
            ch1->countdown = 0x1Fu;
            ch1->index = 4u;
            ch1->env.countdown = 2u;
            apu->square[1].env.countdown = 1u;
            apu->noise.env.countdown = 1u;
            apu->noise.alignment = 0xF8u;
        }
        /* The SGB's and the SGB2's boot ROM writes NR14 = $07, with no
         * trigger, so CH1 never plays: its envelope's countdown has run
         * down as CH2's and nothing of it is locked or clocked. It hands
         * over 1,955,900 clocks after power-on at the earliest
         * (tests/sameboy-compare/post-boot-sgb-*.txt, SameBoy's dumps),
         * and the header it sends makes CH4's alignment up to 14 APU
         * cycles more, which gb.c adds (sgb_boot_packets();
         * docs/research/phase-13.md, D5). */
        if (gb->model == GB_MODEL_SGB_NTSC || gb->model == GB_MODEL_SGB_PAL
            || gb->model == GB_MODEL_SGB2) {
            apu->regs[NR14] = 0x07u;
            apu->active[0] = 0u;
            apu->div_divider = 0xD2u;
            apu->sweep_countdown = 4u;
            ch1->countdown = 0xFFFFu;
            ch1->index = 0u;
            ch1->env.countdown = 6u;
            ch1->env.locked = 0u;
            ch1->env.lock_next = 0u;
            ch1->clock_active = 0u;
            apu->noise.alignment = 0xF8u;
        }
        if (gb_is_cgb(gb))
            post_boot_cgb(gb);
    }
    gb_apu_report_all(gb);
}

/* --- Running -------------------------------------------------------------- */

void gb_apu_count(gb_core_t *gb)
{
    gb_apu *apu = &gb->apu;

    /* After STOP mode the owed cycles start again where the counter does
     * (gb_apu_run() ran them all on entry, timer.c). */
    if (apu->cycles == 0u)
        apu->clock = gb_clock_count(gb) - 2u * GB_TICKS_PER_T(gb);
    apu->cycles = (uint16_t)(apu->cycles + GB_TICKS_PER_T(gb));
}

/* A pulse channel's duty step (GB_apu_run(), 1027-1045): the period
 * reloads, the duty position advances and its bit is latched (PR #790,
 * "DUWO/DOME"), and a playing channel feeds it to its DAC. */
static void step_square(gb_core_t *gb, unsigned ch, unsigned offset)
{
    gb_apu *apu = &gb->apu;
    gb_apu_square *sq = &apu->square[ch];
    unsigned duty = (unsigned)apu->regs[ch == 0u ? NR11 : NR21] >> 6;

    sq->countdown = (uint16_t)((sq->period ^ 0x7FFu) * 2u + 1u);
    sq->index = (uint8_t)((sq->index + 1u) & 7u);
    sq->duty_output = duties[duty][sq->index];
    sq->suppressed = 0u;
    sq->did_tick = 1u;
    if (apu->active[ch])
        update_square_sample(gb, ch, offset);
}

/* CH3's read of wave RAM (GB_apu_run(), 1060-1080): the period reloads,
 * the index steps to the next of the 32 samples and the byte holding it
 * is read into the sample buffer, which feeds the DAC. */
static void step_wave(gb_core_t *gb, unsigned offset)
{
    gb_apu *apu = &gb->apu;
    gb_apu_wave *w = &apu->wave;

    w->countdown = (uint16_t)(w->period ^ 0x7FFu);
    w->index = (uint8_t)((w->index + 1u) & 0x1Fu);
    w->buffer = apu->regs[WAVE + (w->index >> 1)];
    update_wave_sample(gb, offset);
}

/* --- CH4's LFSR and counter (M8) ----------------------------------------- */

/* The LFSR's feedback: bit 0 XNOR bit 1 (Pan Docs, "Noise channel";
 * lfsr_feedback(), 835-838). */
static unsigned lfsr_feedback(const gb_apu_noise *n)
{
    return (n->lfsr ^ (n->lfsr >> 1) ^ 1u) & 1u;
}

/* shift_lfsr_with_feedback(), 840-856: the LFSR shifts right and takes
 * `high` into bit 14, and into bit 6 too in the 7-bit mode; bit 0 is
 * latched as the channel's sample and fed while it plays. */
static void shift_lfsr(gb_core_t *gb, unsigned high, unsigned offset)
{
    gb_apu_noise *n = &gb->apu.noise;
    uint16_t mask = n->narrow ? 0x4040u : 0x4000u;

    if (gb_is_cgb(gb)) { /* read by the CGB-E's NR43 writes alone (H3) */
        n->bit7_before = (uint8_t)(n->lfsr >> 7 & 1u);
        n->stepped_narrow = n->narrow;
    }
    n->lfsr = (uint16_t)(n->lfsr >> 1);
    n->lfsr = (uint16_t)(high ? n->lfsr | mask : n->lfsr & ~mask);
    n->sample = (uint8_t)(n->lfsr & 1u);
    if (gb->apu.active[CH4])
        update_noise_sample(gb, n->sample, offset);
}

/* step_lfsr(), 858-863: a shift with the feedback of this instant, which
 * SameBoy keeps for the NR43 write glitches that act within a cycle. */
static void step_lfsr(gb_core_t *gb, unsigned offset)
{
    shift_lfsr(gb, lfsr_feedback(&gb->apu.noise), offset);
}

/* clock_lfsr(), 865-871: a DMG shifts in its feedback latch, "JOTO",
 * which took the feedback on the selected counter bit's last falling edge
 * (PR #790, commit 3b0d5d4, measured on one DMG); a CGB shifts in the
 * feedback of this instant. */
static void clock_lfsr(gb_core_t *gb, unsigned offset)
{
    if (gb_is_cgb(gb))
        step_lfsr(gb, offset);
    else
        shift_lfsr(gb, gb->apu.noise.feedback, offset);
}

/* NR43's divisor in APU cycles between counter steps: 4 per divisor
 * unit, 2 for divisor 0 (Pan Docs, "NR43"; GB_apu_run(), 1104-1105). */
static unsigned noise_divisor(const gb_apu *apu)
{
    unsigned divisor = (apu->regs[NR43] & 7u) << 2;

    return divisor ? divisor : 2u;
}

/* A step of CH4's 14-bit counter (GB_apu_run(), 1110-1131): the countdown
 * reloads from the divisor; the counter bit NR43's shift selects latches
 * the feedback on its falling edge and clocks the LFSR on its rising edge,
 * while CH4 plays. Shifts 14 and 15 select a bit the counter never sets,
 * which stops the LFSR (Pan Docs, "NR43"). */
static void step_noise(gb_core_t *gb, unsigned offset)
{
    gb_apu *apu = &gb->apu;
    gb_apu_noise *n = &apu->noise;
    unsigned mask = 1u << (apu->regs[NR43] >> 4);
    unsigned old_bit = n->counter & mask;
    unsigned new_bit;

    n->countdown = (uint8_t)noise_divisor(apu);
    n->counter = (uint16_t)((n->counter + 1u) & 0x3FFFu);
    n->did_step = 1u;
    new_bit = n->counter & mask;
    /* The active[CH4] guards mirror SameBoy; on a DMG no test sees them,
     * since the LFSR and the latch change only while CH4 is off and the
     * next trigger clears both before CH4 plays. */
    if (old_bit && !new_bit && apu->active[CH4])
        n->feedback = (uint8_t)lfsr_feedback(n);
    if (new_bit && !old_bit && apu->active[CH4])
        clock_lfsr(gb, offset);
}

/* --- Running the channels ------------------------------------------------- */

/* The APU cycles to channel ch's next event: a pulse channel's duty step
 * or CH3's read come a cycle after their countdown runs out, CH4's
 * counter step when its countdown does. */
static uint32_t next_event(const gb_apu *apu, unsigned ch)
{
    if (ch == CH4)
        return apu->noise.countdown;
    if (ch == CH3)
        return (uint32_t)apu->wave.countdown + 1u;
    return (uint32_t)apu->square[ch].countdown + 1u;
}

/* Counts channel ch's countdown down by `cycles` without an event. */
static void count_down(gb_apu *apu, unsigned ch, uint32_t cycles)
{
    if (ch == CH4)
        apu->noise.countdown = (uint8_t)(apu->noise.countdown - cycles);
    else if (ch == CH3)
        apu->wave.countdown = (uint16_t)(apu->wave.countdown - cycles);
    else
        apu->square[ch].countdown =
            (uint16_t)(apu->square[ch].countdown - cycles);
}

/* A step on the last cycle before a read of PCM12 or PCM34, from a
 * level of 0: the read takes the channel's old level, 0, on a pulse
 * channel's step, and on a step of CH4's counter that clocks its LFSR in
 * single speed (GB_apu_run(), 1040-1042, 1128-1130; read by a CGB-C and
 * older alone, memory.c:637-646). */
static void mask_pcm(gb_core_t *gb, unsigned ch)
{
    gb_apu *apu = &gb->apu;

    /* SameBoy masks CH4 on a step that clocks the LFSR while it plays;
     * any other step leaves its level at 0, which the read shows anyway,
     * as it does a channel that does not play. */
    if (apu->samples[ch] != 0u)
        return;
    if (ch < 2u)
        apu->pcm_mask[0] &= ch == 0u ? 0xF0u : 0x0Fu;
    else if (ch == CH4 && !gb->cgb.double_speed)
        apu->pcm_mask[1] &= 0x0Fu;
}

/* The four channels through `cycles` APU cycles (GB_apu_run(),
 * 1016-1146). A pulse channel's duty clock runs while it plays, and on a
 * DMG past length expiry until its DAC or the APU is turned off (PR #790,
 * "GEXU/BUTA"); CH3 reads wave RAM while it plays; CH4's counter runs
 * from a trigger until its DAC or the APU is turned off, and on a DMG
 * past length expiry too (noise_counter_active and
 * noise_background_counter_active, PR #790). A countdown of 0 at the
 * start of a run is CH4's first, which loads the divisor (1103-1106).
 * SameBoy runs one channel after the other; here they are stepped in time
 * order, from one step to the next, so the audio callback is called in
 * clock order (gb.h). */
static void run_channels(gb_core_t *gb, uint16_t cycles, int read_end)
{
    /* No local arrays: under ASan every addressable local takes a fake
     * stack frame, which qemu-arm makes slow, and this runs at the end of
     * every gb_step(). Bit ch of running and stepped is channel ch. */
    gb_apu *apu = &gb->apu;
    uint32_t done = 0u;
    unsigned ch, running = 0u, stepped = 0u;

    for (ch = 0; ch < 2u; ch++) {
        gb_apu_square *sq = &apu->square[ch];

        if (apu->active[ch] || (sq->clock_active && !gb_is_cgb(gb))) {
            running |= 1u << ch;
            sq->delay = sq->delay > cycles ? (uint8_t)(sq->delay - cycles) : 0u;
        }
    }
    if (apu->active[CH3])
        running |= 1u << CH3;
    if (apu->noise.counting || apu->noise.background) {
        running |= 1u << CH4;
        /* Mirrors SameBoy; never taken on a DMG, whose trigger loads a
         * countdown of 2 or more before counting starts. */
        if (apu->noise.countdown == 0u)
            apu->noise.countdown = (uint8_t)noise_divisor(apu);
    }
    for (;;) {
        uint32_t next = UINT32_MAX;

        for (ch = 0; ch < 4u; ch++)
            if ((running >> ch & 1u) && next_event(apu, ch) < next)
                next = next_event(apu, ch);
        if (next > cycles - done)
            break;
        done += next;
        for (ch = 0; ch < 4u; ch++) {
            if (!(running >> ch & 1u))
                continue;
            if (next_event(apu, ch) == next) {
                if (read_end && done == cycles)
                    mask_pcm(gb, ch);
                if (ch == CH4)
                    step_noise(gb, (unsigned)done - 1u);
                else if (ch == CH3)
                    step_wave(gb, (unsigned)done - 1u);
                else
                    step_square(gb, ch, (unsigned)done - 1u);
                stepped |= 1u << ch;
            } else {
                count_down(apu, ch, next);
                stepped &= ~(1u << ch);
            }
        }
    }
    /* A step on the run's last cycle leaves the countdown reloaded; for
     * CH3 it opens the CPU's window on wave RAM until the next run. */
    apu->wave.just_read = 0u;
    for (ch = 0; ch < 4u; ch++) {
        uint8_t last = (uint8_t)(done == cycles && (stepped >> ch & 1u));

        if (!(running >> ch & 1u))
            continue;
        if (ch == CH4)
            apu->noise.just_reloaded = last;
        else if (ch == CH3)
            apu->wave.just_read = last;
        else
            apu->square[ch].just_reloaded = last;
        count_down(apu, ch, cycles - done);
    }
}

/* CH3 stopped by its length with its DAC on, a DMG (GB_apu_run(),
 * 1081-1099; PR #790): until NR30 turns it off its reads go on, against
 * the wave bus pulled high (read_wave_sample_bus(), 873-883), and feed
 * nothing. A read on the run's last cycle, or due on the next, is left to
 * the next run (bugged_read_countdown). On the AGB the reads stop with
 * the channel, and the sample buffer keeps its byte (1081; docs/research/
 * phase-16.md, M3). */
static void run_wave_bus(gb_core_t *gb, uint16_t cycles)
{
    gb_apu *apu = &gb->apu;
    gb_apu_wave *w = &apu->wave;
    uint32_t left = cycles;

    if (apu->active[CH3] || !w->pulsed || !dac_on(apu, CH3) || gb_is_agb(gb))
        return;
    while (left > w->countdown) {
        left -= (uint32_t)w->countdown + 1u;
        w->countdown = (uint16_t)(w->period ^ 0x7FFu);
        if (left)
            w->buffer = gb_is_cgb(gb) ? apu->regs[WAVE + w->bus] : 0xFFu;
        else
            w->bugged_read = 1u;
    }
    w->countdown = (uint16_t)(w->countdown - left);
    if (w->countdown == 0u)
        w->bugged_read = 2u;
}

/* The late read left by run_wave_bus() lands on its APU cycle, `offset`
 * into the run (GB_apu_run(), 944-956): the bus still pulled high reads
 * $FF; once a write has changed what holds it, the byte of wave RAM the
 * last APU write's address selects, which a playing CH3 feeds at once. */
static void land_bugged_read(gb_core_t *gb, unsigned offset)
{
    gb_apu *apu = &gb->apu;
    gb_apu_wave *w = &apu->wave;

    w->bugged_read = 0u;
    if (!apu->active[CH3] && w->pulsed && dac_on(apu, CH3) && !gb_is_cgb(gb))
        w->buffer = 0xFFu;
    else
        w->buffer = apu->regs[WAVE + w->bus];
    if (apu->active[CH3])
        update_wave_sample(gb, offset);
}

/* The CPU puts an address on its bus (SameBoy's address_bus, set at each
 * access, sm83_cpu.c:90, :318, :331). While CH3 is not playing, wave RAM
 * is addressed by the bus's low four bits, and a CGB's CH3 stopped by its
 * length goes on reading it there (read_wave_sample_bus(), 873-883, where
 * a DMG's reads meet the bus pulled high): the reads owed run before the
 * address changes. An AGB's stopped CH3 owes none (run_wave_bus()). A
 * DMG's late read sees only the address of an APU write (gb_apu_write()). */
void gb_apu_address(gb_core_t *gb, uint16_t addr)
{
    gb_apu *apu = &gb->apu;

    if (!gb_is_cgb(gb))
        return;
    if (apu->wave.bugged_read
        || (!apu->active[CH3] && apu->wave.pulsed && dac_on(apu, CH3)
            && !gb_is_agb(gb)))
        gb_apu_run(gb);
    apu->wave.bus = (uint8_t)(addr & 0xFu);
}

/* --- CH1's sweep (M4) ----------------------------------------------------- */

/* sweep_calculation_done(), 642-656: the delayed calculation lands.
 * Unless the trigger's hold is still on, the shadow period takes CH1's
 * period; in negate mode the addend is complemented, so the next tick
 * subtracts; in increase mode a sum past $7FF turns CH1 off (Pan Docs,
 * "Frequency Sweep", the overflow check). The addend is kept for NR10's
 * negate lock. */
static void sweep_done(gb_core_t *gb)
{
    gb_apu *apu = &gb->apu;
    uint8_t nr10 = apu->regs[NR10];

    if (apu->restart_hold == 0u)
        apu->sweep_shadow = apu->square[0].period;
    if (nr10 & 8u)
        apu->sweep_addend ^= 0x7FFu;
    if (apu->sweep_shadow + apu->sweep_addend > 0x7FFu && !(nr10 & 8u))
        stop_channel(gb, 0u);
    apu->completed_addend = apu->sweep_addend;
}

/* trigger_sweep_calculation(), 658-684: a tick that finds the pace count
 * at 7 with a pace set gives CH1, with a shift, the period the last
 * calculation made (Pan Docs, "Frequency Sweep"); the addend becomes the
 * new period shifted (unless the trigger's hold is on), and the next
 * calculation is armed: a timer of 1 + lf_div 1 MiHz steps, then the
 * shift's. With shift 0 the period stays and the check lands as soon as
 * the timer ends. SameBoy sets the timer to 1 during a DIV write, a line
 * it calls a hack (673-677); no gate test needs it, so it stays out
 * (D17). */
static void start_sweep(gb_core_t *gb)
{
    gb_apu *apu = &gb->apu;
    gb_apu_square *ch1 = &apu->square[0];
    uint8_t nr10 = apu->regs[NR10];
    unsigned shift = nr10 & 7u;

    if (!(nr10 & 0x70u) || apu->sweep_countdown != 7u)
        return;
    if (shift)
        ch1->period = (uint16_t)((apu->sweep_addend + apu->sweep_shadow
                                  + ((nr10 & 8u) != 0u))
                                 & 0x7FFu);
    if (apu->restart_hold == 0u)
        apu->sweep_addend = (uint16_t)(ch1->period >> shift);
    apu->sweep_calc = (uint8_t)shift;
    apu->sweep_reload = (uint8_t)(1u + apu->lf_div);
    apu->sweep_unshifted = (uint8_t)(shift == 0u);
    apu->sweep_countdown = (uint8_t)(((nr10 >> 4) & 7u) ^ 7u);
    if (shift == 0u)
        apu->sweep_instant = 1u;
}

/* The sweep through `cycles` APU cycles (GB_apu_run(), 979-1014): the
 * timer counts 1 MiHz steps, then the calculation's countdown, paused
 * while NR10's shift is 0 unless the tick found it 0; whichever ends
 * lands the calculation. The trigger's hold counts APU cycles. On a
 * single-speed DMG two parts never act and are kept for the CGB (phase
 * 18): an odd count (gb_apu_count() owes 2 a step), and sweep_unshifted
 * with a countdown running (only double speed loads one with shift 0). */
static void run_sweep(gb_core_t *gb, uint16_t cycles)
{
    gb_apu *apu = &gb->apu;
    unsigned steps = cycles / 2u + ((cycles & 1u) && !apu->lf_div);

    if (apu->sweep_reload > steps) {
        apu->sweep_reload = (uint8_t)(apu->sweep_reload - steps);
        steps = 0u;
    } else {
        if (apu->sweep_reload && !apu->sweep_calc && apu->sweep_instant)
            sweep_done(gb);
        apu->sweep_instant = 0u;
        steps -= apu->sweep_reload;
        apu->sweep_reload = 0u;
    }
    if (apu->sweep_calc && ((apu->regs[NR10] & 7u) || apu->sweep_unshifted)) {
        if (apu->sweep_calc > steps) {
            apu->sweep_calc = (uint8_t)(apu->sweep_calc - steps);
        } else {
            apu->sweep_calc = 0u;
            sweep_done(gb);
        }
    }
    apu->restart_hold =
        apu->restart_hold > cycles ? (uint8_t)(apu->restart_hold - cycles) : 0u;
}

/* Whether the sweep can change in the next cycles: a timer or the hold
 * running, or a countdown that is not paused. SameBoy forces a run for
 * any pending countdown (898), paused too; a paused one (NR10's shift
 * cleared mid-calculation, until the next trigger with a shift or
 * power-off) changes nothing, so the 2-cycle steps are skipped for it. */
static int sweep_busy(const gb_apu *apu)
{
    return apu->sweep_reload || apu->restart_hold
           || (apu->sweep_calc
               && ((apu->regs[NR10] & 7u) || apu->sweep_unshifted));
}

static void write_nr44(gb_core_t *gb, uint8_t value);

/* GB_apu_run(gb, true), 885-1160: the owed cycles, the sweep before the
 * channels. A DMG CH4 trigger held back (dmg_delayed_start, 960-973)
 * cuts the run where it lands, and starts CH4 after that part through
 * NR44 as last written with its trigger bit, as SameBoy's write at the
 * end of its run does (1157-1159). While a sweep calculation or the trigger's
 * hold is pending SameBoy runs the APU at every advance (898, forced), so a
 * calculation that turns CH1 off silences the duty steps after it, not those
 * before; the run is cut into steps of an M-cycle to do the same, 2 APU
 * cycles, one counter step, or 1 in double speed. A late read of the
 * wave bus due on the run's second cycle cuts the run there, an even count
 * that leaves lf_div alone, so a level it feeds is reported after the steps
 * before it; one due on the first cycle lands first. lf_div only changes on an
 * odd count, which a single-speed DMG never owes. */
void gb_apu_run(gb_core_t *gb)
{
    gb_apu *apu = &gb->apu;
    uint16_t cycles = apu->cycles;
    uint16_t step = gb->cgb.double_speed ? 1u : 2u;

    apu->cycles = 0u;
    if (cycles > 0u)
        apu->pcm_mask[0] = apu->pcm_mask[1] = 0xFFu;
    while (cycles > 0u) {
        uint16_t n = cycles;
        int late = 0, start = 0;

        if (sweep_busy(apu) && n > step)
            n = step;
        if (apu->noise.delayed_start && n > apu->noise.delayed_start)
            n = apu->noise.delayed_start;
        if (apu->wave.bugged_read == 1u) {
            /* Due on the run's first cycle: nothing reported before it. */
            land_bugged_read(gb, 0u);
        } else if (apu->wave.bugged_read && n >= apu->wave.bugged_read) {
            n = apu->wave.bugged_read;
            late = 1;
        } else if (apu->wave.bugged_read) {
            /* Only an odd count reaches here: the CGB's double speed
             * (phase 15). A single-speed DMG owes 2 cycles a step and the
             * late read is due within 2. */
            apu->wave.bugged_read = (uint8_t)(apu->wave.bugged_read - n);
        }
        if (apu->noise.delayed_start) {
            apu->noise.delayed_start = (uint8_t)(apu->noise.delayed_start - n);
            start = apu->noise.delayed_start == 0u;
        }
        apu->lf_div = (uint8_t)(apu->lf_div ^ (n & 1u));
        apu->noise.alignment = (uint8_t)(apu->noise.alignment + n);
        run_sweep(gb, n);
        run_channels(gb, n, n == cycles);
        if (late)
            land_bugged_read(gb, 1u);
        run_wave_bus(gb, n);
        apu->clock += 2u * (uint64_t)n;
        cycles = (uint16_t)(cycles - n);
        if (start) {
            apu->regs[NR44] = (uint8_t)(apu->regs[NR44] | TRIGGER);
            write_nr44(gb, apu->regs[NR44]);
        }
    }
}

/* --- The frame sequencer -------------------------------------------------- */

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

/* 1 if the channel plays with its counter already at 0, where its next
 * length clock stops it: only CH3 of a CGB-B, by H9. */
static int length_spent(const gb_core_t *gb, unsigned ch)
{
#ifdef GB_HACKS
    /* HACK: (docs/HACKS.md, H9) on a CGB-B, CH3 stops one clock late when
     * an NR34 write that leaves the length disabled empties its counter.
     * SameSuite's channel_3_extra_length_clocking-cgbB, whose source gives
     * the count of writes and no reason ("CH3 requires TWO writes"), needs
     * it; vibeEmu models it (apu.rs, delayed_expiry), and stops such a
     * channel at a step of the frame sequencer too (clock_length). */
    return gb->model == GB_MODEL_CGB_B && ch == CH3 && gb->apu.active[CH3]
           && gb->apu.length[CH3] == 0u;
#else
    (void)gb;
    (void)ch;
    return 0;
#endif
}

/* set_envelope_clock(), 498-509: arming a step notes whether it will lock
 * the envelope (the volume already at the end it moves to); disarming
 * locks it then. */
static void set_envelope_clock(gb_apu_envelope *e, unsigned value, unsigned up)
{
    if (e->clock == (value != 0u))
        return;
    if (value) {
        e->clock = 1u;
        e->lock_next =
            (uint8_t)((e->volume == 0xFu && up) || (e->volume == 0u && !up));
    } else {
        e->clock = 0u;
        e->locked = (uint8_t)(e->locked | e->lock_next);
    }
}

/* tick_square_envelope(), 571-613, and tick_noise_envelope(), 615-639:
 * an armed step moves the volume one unit in NRx2's direction unless it
 * locked or NRx2's pace is 0. */
static void tick_envelope(gb_core_t *gb, unsigned ch)
{
    gb_apu *apu = &gb->apu;
    gb_apu_envelope *e = envelope_of(apu, ch);
    uint8_t nrx2 = apu->regs[nrx2_of(ch)];

    set_envelope_clock(e, 0u, 0u);
    if (e->locked || !(nrx2 & 7u))
        return;
    e->volume = (uint8_t)(nrx2 & 8u ? e->volume + 1u : e->volume - 1u);
    if (apu->active[ch])
        update_channel_sample(gb, ch, 0u);
}

static void tick_envelopes(gb_core_t *gb)
{
    unsigned ch;

    for (ch = 0; ch < 4u; ch++)
        if (ch != CH3 && envelope_of(&gb->apu, ch)->clock)
            tick_envelope(gb, ch);
}

/* GB_apu_delayed_envelope_tick(), 686-702, which the counter runs after
 * the step that follows the event's (timers_run(), timing.c:318-321).
 * A DIV write starts the counter's steps over (memory.c:1588), so a
 * step put off then waits one more: reset is 1 from gb_timer_write().
 * Turning the APU off drops it (clear_state()); one a loaded state
 * holds with the APU off steps nothing (689). */
void gb_apu_env_pending(gb_core_t *gb, int reset)
{
    gb_apu *apu = &gb->apu;

    if (apu->env_pending == 0u)
        return;
    if (reset) {
        apu->env_pending = 2u;
        return;
    }
    if (--apu->env_pending != 0u || !apu->enabled)
        return;
    gb_apu_run(gb);
    tick_envelopes(gb);
}

/* GB_apu_div_event(), 704-797: the frame sequencer steps. Every eighth
 * step counts each unarmed envelope down (722-734); an armed envelope
 * steps (739-748); odd steps clock the lengths (750-792), and a length
 * that reaches 0 stops its channel; every fourth step counts the sweep's
 * pace and may start a calculation (792-796). */
void gb_apu_div_event(gb_core_t *gb)
{
    gb_apu *apu = &gb->apu;
    unsigned ch;

    gb_apu_run(gb);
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
    if ((apu->div_divider & 7u) == 7u)
        for (ch = 0; ch < 4u; ch++)
            if (ch != CH3 && !envelope_of(apu, ch)->clock)
                envelope_of(apu, ch)->countdown =
                    (uint8_t)((envelope_of(apu, ch)->countdown - 1u) & 7u);
    /* In double speed a CGB-D's and E's armed envelopes step one counter
     * step later (apu.c:736-738, pending_envelope_tick). */
    if (gb->cgb.double_speed && gb_is_cgb_de(gb))
        apu->env_pending = 1u;
    else
        tick_envelopes(gb);
    if (apu->div_divider & 1u)
        for (ch = 0; ch < 4u; ch++)
            if (apu->length_enabled[ch]
                && (length_spent(gb, ch) || clock_length(apu, ch)))
                stop_channel(gb, ch);
    if ((apu->div_divider & 3u) == 3u) {
        apu->sweep_countdown = (uint8_t)((apu->sweep_countdown + 1u) & 7u);
        start_sweep(gb);
    }
}

/* GB_apu_div_secondary_event(), 799-822: on the rising edge of counter
 * bit 12, a playing channel whose envelope countdown ran out reloads it
 * from NRx2's pace and arms the envelope's step if the pace is not 0. */
void gb_apu_div_secondary_event(gb_core_t *gb)
{
    gb_apu *apu = &gb->apu;
    unsigned ch;

    gb_apu_run(gb);
    if (!apu->enabled)
        return;
    for (ch = 0; ch < 4u; ch++) {
        gb_apu_envelope *e;
        uint8_t nrx2 = apu->regs[nrx2_of(ch)];

        if (ch == CH3)
            continue;
        e = envelope_of(apu, ch);
        if (apu->active[ch] && e->countdown == 0u) {
            e->countdown = (uint8_t)(nrx2 & 7u);
            set_envelope_clock(e, e->countdown, nrx2 & 8u);
        }
    }
}

/* Turning the APU on (GB_apu_init(), 1163-1177): every channel state
 * cleared, lf_div at 1, the pulse countdowns at -1, and while counter bit
 * 12 is set the first DIV-APU event is skipped with the divider at 1. A
 * DMG keeps its four lengths through it (GB_apu_write(), NR52 case,
 * old_pulse_lengths, 1825-1848); a CGB's are 0 here, since it takes no
 * length write while off (1779-1788). */
static void power_on(gb_core_t *gb)
{
    gb_apu *apu = &gb->apu;
    uint16_t length[4];

    memcpy(length, apu->length, sizeof length);
    clear_state(apu);
    memcpy(apu->length, length, sizeof length);
    apu->lf_div = 1u;
    apu->square[0].countdown = 0xFFFFu;
    apu->square[1].countdown = 0xFFFFu;
    apu->wave.shift = 4u;
    if (gb->timer.counter & DIV_APU_BIT(gb)) {
        apu->skip_div_event = SKIP_SKIP;
        apu->div_divider = 1u;
    }
    apu->enabled = 1u;
}

/* --- Writes --------------------------------------------------------------- */

/* The clock of an NRx4 write: 1 if it ends the channel's length. */
static int length_ends(gb_core_t *gb, unsigned ch, uint8_t value)
{
    if (length_spent(gb, ch))
        return 1;
    if (!clock_length(&gb->apu, ch))
        return 0;
#ifdef GB_HACKS
    /* HACK: (docs/HACKS.md, H9) the write that leaves the length disabled
     * and empties the counter does not stop CH3; length_spent() does. */
    if (gb->model == GB_MODEL_CGB_B && ch == CH3)
        return (value & (LENGTH_ON | TRIGGER)) != 0u;
#endif
    (void)value;
    return 1;
}

/* An NRx4 write's length part (Pan Docs, "Length timer", "Obscure
 * Behavior"; SameBoy GB_apu_write(), NR14/NR24 1987-2040, NR34
 * 2128-2153, NR44 2254-2277). A trigger finding length 0 loads the
 * maximum and disables length, unless it is a DMG CH4 trigger held back,
 * whose reload comes when it starts (`reload` 0); then enabling length
 * while the divider is odd clocks it once, and if that empties it a
 * trigger loads the maximum minus one, anything else stops the channel.
 *
 * The CGB-B, A and 0 do not look at the bit being written: any write that
 * finds length disabled clocks it (2025, 2138). SameBoy leaves NR44 out;
 * SameSuite's channel_4_extra_length_clocking-cgb0B, whose source gives
 * the rule for every NRx4 ("the current length enable state doesn't
 * matter ... fixed on CPU CGB C"), shows it on CH4 too (docs/research/
 * phase-15.md, "Step 18 as built"). */
static void write_length_enable(gb_core_t *gb, unsigned ch, uint8_t value,
                                int reload)
{
    gb_apu *apu = &gb->apu;

    if (reload && apu->length[ch] == 0u) {
        apu->length[ch] = length_max(ch);
        apu->length_enabled[ch] = 0u;
    }
    if (((value & LENGTH_ON) || cgb_ba0(gb)) && !apu->length_enabled[ch]
        && (apu->div_divider & 1u) && length_ends(gb, ch, value)) {
        if (value & TRIGGER)
            apu->length[ch] = (uint16_t)(length_max(ch) - 1u);
        else
            stop_channel(gb, ch);
    }
    apu->length_enabled[ch] = (uint8_t)((value & LENGTH_ON) != 0u);
}

/* One pass of _nrx2_glitch(), 511-553: what writing NRx2 does to a
 * playing channel's envelope, from the old and the new value. */
static void nrx2_glitch_pass(gb_apu_envelope *e, uint8_t value, uint8_t old)
{
    int tick = (value & 7u) && !(old & 7u) && !e->locked;

    if (e->clock)
        e->countdown = (uint8_t)(value & 7u);
    if ((value & 0xFu) == 8u && (old & 0xFu) == 8u && !e->locked)
        tick = 1;
    if ((value ^ old) & 8u) {
        if (value & 8u) {
            if (!(old & 7u) && !e->locked)
                e->volume ^= 0xFu;
            else
                e->volume = (uint8_t)((0xEu - e->volume) & 0xFu);
            tick = 0;
        } else {
            e->volume = (uint8_t)((0x10u - e->volume) & 0xFu);
        }
    }
    if (tick)
        e->volume =
            (uint8_t)((value & 8u ? e->volume + 1u : e->volume - 1u) & 0xFu);
    else if (!(value & 7u) && e->clock)
        set_envelope_clock(e, 0u, 0u);
}

/* nrx2_glitch(), 555-569: on a DMG a write to a playing channel's NRx2
 * reaches the envelope through $FF first, old -> $FF -> new. */
static void nrx2_glitch(const gb_core_t *gb, gb_apu_envelope *e, uint8_t value,
                        uint8_t old)
{
    if (gb_is_cgb_d_up(gb)) {
        nrx2_glitch_pass(e, value, old);
        return;
    }
    nrx2_glitch_pass(e, 0xFFu, old);
    nrx2_glitch_pass(e, value, 0xFFu);
}

/* NR12/NR22 (1880-1897; Pan Docs, "Obscure Behavior", "zombie mode"): a
 * write that turns the DAC off stops the channel and its duty clock;
 * otherwise, while the channel plays, the envelope takes the write as
 * nrx2_glitch() does on a DMG: through $FF first, old -> $FF -> new
 * (555-569). SameBoy calls some of these non-deterministic on pre-CGB
 * models and emulates one fixed variant (decision 9, D16). */
static void write_nrx2(gb_core_t *gb, unsigned ch, uint8_t off, uint8_t value)
{
    gb_apu *apu = &gb->apu;
    gb_apu_square *sq = &apu->square[ch];

    if (!(value & 0xF8u)) {
        apu->regs[off] = value;
        sq->clock_active = 0u;
        stop_channel(gb, ch);
    } else if (apu->active[ch]) {
        nrx2_glitch(gb, &sq->env, value, apu->regs[off]);
        update_square_sample(gb, ch, 0u);
    }
}

/* NR13/NR23 and NR14/NR24's period bits (1899-1938): the period changes
 * the next reload, unless the last run ended on one, which already took
 * the old period and is redone with the new. */
static void write_period(gb_apu_square *sq, uint16_t period)
{
    sq->period = period;
    if (sq->just_reloaded)
        sq->countdown = (uint16_t)((period ^ 0x7FFu) * 2u + 1u);
}

#ifdef GB_HACKS
/* HACK: (docs/HACKS.md, H6) SameBoy's CGB-D and E, and the CGB-C, the older
 * and the AGB with an odd countdown (1919-1922), an NRx4 write with no trigger
 * that takes a playing channel's period from $7xx to below $700 within an APU
 * cycle of a duty step: the step's reload stands and the duty position goes
 * back one, as if the step had not come (1913-1929, which calls itself a hack
 * for a write its timing cannot place). Motivated by SameSuite
 * apu/channel_1/channel_1_freq_change_timing-cgbDE, whose double-speed row
 * fails without it. */
static void nrx4_step_back(const gb_core_t *gb, gb_apu_square *sq,
                           uint8_t value)
{
    if (!gb_is_cgb_de(gb) && !(gb_is_cgb(gb) && (sq->countdown & 1u)))
        return;
    if ((value & TRIGGER) || !sq->did_tick)
        return;
    if ((sq->period >> 8) != 7u || (value & 7u) == 7u)
        return;
    if ((unsigned)sq->countdown >> 1 != (sq->period ^ 0x7FFu))
        return;
    sq->index = (uint8_t)((sq->index - 1u) & 7u);
    sq->suppressed = 0u;
}
#endif

/* A pulse channel's trigger (1939-1985): the duty position is kept (Pan
 * Docs, "Obscure Behavior"), the first step comes 6 - lf_div APU cycles
 * after a period, 2 fewer if the channel was already playing; the volume
 * and the envelope countdown reload from NRx2, the envelope unlocks, and
 * a channel off with its DAC on turns on, feeding nothing new until its
 * first step. On a DMG the duty clock runs while the DAC is on (PR #790).
 * CH1's sweep has its own part (trigger_sweep()). */
static void trigger_square(gb_core_t *gb, unsigned ch, uint8_t value,
                           uint16_t old_period)
{
    gb_apu *apu = &gb->apu;
    gb_apu_square *sq = &apu->square[ch];
    uint8_t nrx2 = apu->regs[ch == 0u ? NR12 : NR22];
    /* A start from silence waits 6 cycles less lf_div, more lf_div on the
     * CGB-C's family in double speed (1954). */
    unsigned delay = apu->active[ch] ? 4u - apu->lf_div
                     : gb_is_cgb_early(gb) && gb->cgb.double_speed
                         ? 6u + apu->lf_div
                         : 6u - apu->lf_div;
    int phantom = 0;

    if (gb_is_cgb_de(gb)) {
        /* How far the countdown is into the period it last loaded, less
         * the trigger's delay, halved: SameBoy's int arithmetic, which
         * can go below 0. */
        int32_t left = (int32_t)sq->countdown - (int32_t)sq->delay
                       - (apu->active[ch] ? 1 : 0);

        phantom = !(value & 4u) && !((uint32_t)(left / 2) & 0x400u)
                  && !(apu->active[ch] && sq->just_reloaded);
        if (phantom)
            sq->index = (uint8_t)((sq->index + 1u) & 7u);
        else if (apu->active[ch] && sq->period == 0x7FFu && old_period != 0x7FFu
                 && sq->suppressed)
            delay += 2u;
        if (phantom && apu->active[ch])
            sq->suppressed = 0u;
        sq->delay = (uint8_t)delay;
    }
    sq->clock_active = (uint8_t)((nrx2 & 0xF8u) != 0u);
    sq->env.locked = 0u;
    sq->env.clock = 0u;
    sq->did_tick = 0u;
    sq->countdown = (uint16_t)((sq->period ^ 0x7FFu) * 2u + delay);
    sq->env.volume = (uint8_t)(nrx2 >> 4);
    if (apu->active[ch])
        update_square_sample(gb, ch, 0u);
    sq->env.countdown = (uint8_t)(nrx2 & 7u);
    if ((nrx2 & 0xF8u) && !apu->active[ch]) {
        apu->active[ch] = 1u;
        update_sample(gb, ch, 0u, 0u);
        sq->suppressed = (uint8_t)!phantom;
    }
}

/* CH1's trigger, the sweep's part (1995-2020): the shadow period and the
 * last addend clear; with a shift the trigger runs a calculation and its
 * overflow check (Pan Docs, "Frequency Sweep"), 2 1 MiHz steps away (3
 * with lf_div 0, never on the CGB-D and E) and one more from off; the
 * trigger's hold keeps the next tick's addend for 2 - lf_div APU cycles,
 * and 2 more on every CGB but the CGB-D (2019), whose hold is the DMG's
 * (docs/research/phase-15.md, step 16; SameSuite channel_1_sweep_restart_2
 * fails on it, as on SameBoy's CGB-D). */
static void trigger_sweep(gb_core_t *gb, int was_active)
{
    gb_apu *apu = &gb->apu;
    uint8_t nr10 = apu->regs[NR10];
    unsigned shift = nr10 & 7u;

    apu->sweep_instant = 0u;
    apu->sweep_shadow = 0u;
    apu->completed_addend = 0u;
    apu->sweep_addend = 0u;
    if (shift) {
        apu->sweep_calc = (uint8_t)shift;
        /* A cycle more on the DMG and the CGB-C's family when lf_div is
         * clear in single speed, set in double (2003-2008). */
        apu->sweep_reload =
            (uint8_t)(!gb_is_cgb_d_up(gb)
                              && (apu->lf_div ^ !gb->cgb.double_speed)
                          ? 3u
                          : 2u);
        apu->sweep_unshifted = 0u;
        if (!was_active)
            apu->sweep_reload++;
        apu->sweep_addend = (uint16_t)(apu->square[0].period >> shift);
    }
    apu->restart_hold =
        (uint8_t)(2u - apu->lf_div
                  + (gb_is_cgb(gb) && gb->model != GB_MODEL_CGB_D ? 2u : 0u));
    apu->sweep_countdown = (uint8_t)(((nr10 >> 4) & 7u) ^ 7u);
}

/* nr10_write_glitch(), 1223-1291, a DMG in single speed: an NR10 write
 * while a calculation is pending, past its timer, with the shift at 0
 * (the countdown paused) and lf_div 1, steps the countdown once, and
 * lands the calculation if that leaves 1 or less. On the CGB-D and E
 * (1271-1289) a write while the calculation's timer is at 2 gives the
 * countdown the new shift, and with a shift of 0 drops the timer. The
 * CGB-C and older take the DMG's branch, which in double speed also
 * gives a countdown whose timer is above 1 the new shift and steps a
 * countdown of 1 whatever the shift (1250-1270; step 17). */
static void nr10_glitch(gb_core_t *gb, uint8_t value)
{
    gb_apu *apu = &gb->apu;
    unsigned ds = gb->cgb.double_speed;

    if (gb_is_cgb_d_up(gb)) {
        if (apu->sweep_reload == 2u) {
            apu->sweep_calc = (uint8_t)(value & 7u);
            if (!apu->sweep_calc)
                apu->sweep_reload = 0u;
        }
        /* A shift written over a shift of 0 on the odd 2 MiHz cycle,
         * which only double speed reaches, steps a countdown above 1
         * (1282-1288). */
        if ((value & 7u) && !(apu->regs[NR10] & 7u) && !apu->lf_div
            && apu->sweep_calc > 1u)
            apu->sweep_calc--;
        return;
    }
    /* With the timer at 1 and lf_div clear, double speed corrupts the
     * countdown by a table of one console's results, "instance-specific"
     * (1229-1248): left out (D18). */
    if (apu->sweep_reload == 1u && !apu->lf_div)
        return;
    if (apu->sweep_reload > 1u) {
        if (ds) /* the new shift (1253-1257) */
            apu->sweep_calc = (uint8_t)(value & 7u);
        return;
    }
    if (apu->sweep_calc
        && ((apu->regs[NR10] & 7u) ? ds && apu->sweep_calc == 1u
                                   : (unsigned)apu->lf_div ^ ds)) {
        apu->sweep_calc--;
        if (apu->sweep_calc <= 1u) {
            apu->sweep_calc = 0u;
            sweep_done(gb);
        }
    }
}

/* NR10 (1852-1869): the glitch first, then the new value; leaving negate
 * mode after a calculation subtracted turns CH1 off (Pan Docs, "Obscure
 * Behavior"), the old negate counting as set on a DMG; and a pace written
 * when the count is at 7 starts a calculation now. */
static void write_nr10(gb_core_t *gb, uint8_t value)
{
    gb_apu *apu = &gb->apu;

    unsigned negate = gb_is_cgb_d_up(gb) ? (apu->regs[NR10] >> 3) & 1u : 1u;

    if (apu->sweep_calc || apu->sweep_reload)
        nr10_glitch(gb, value);
    apu->regs[NR10] = value;
    if (apu->sweep_shadow + apu->completed_addend + negate > 0x7FFu
        && !(value & 8u))
        stop_channel(gb, 0u);
    start_sweep(gb);
}

/* NR30 turning CH3's DAC off (2045-2061): CH3 stops and its trigger is
 * forgotten. If it was playing, a pre-CGB DMG whose read is due on the
 * next APU cycle reads the byte of wave RAM the CPU's PC selects, and one
 * that has just read reads the byte NR30's own address selects, $FF1A.
 * The CGB-D and E keep the first of the two and the AGB neither (2051-2056).
 * The stopped DAC keeps its level (stop_channel(), after the write). */
static void write_nr30_off(gb_core_t *gb)
{
    gb_apu *apu = &gb->apu;
    gb_apu_wave *w = &apu->wave;

    w->pulsed = 0u;
    if (!apu->active[CH3])
        return;
    if (w->countdown == 0u && !gb_is_agb(gb))
        w->buffer = apu->regs[WAVE + (gb->cpu.pc & 0xFu)];
    else if (w->just_read && !gb_is_cgb_d_up(gb))
        w->buffer = apu->regs[WAVE + 0xAu]; /* $FF1A & $F */
}

/* A DMG-B retriggering CH3 on the APU cycle before it reads wave RAM
 * corrupts wave RAM's first bytes (Pan Docs, "Obscure Behavior";
 * 2084-2117, PR #790): with the byte about to be read in bytes 0-3, byte
 * 0 takes it; further on, the first byte of its block of 4 takes the
 * bitwise majority of byte 0, itself and the byte about to be read, and
 * that block is copied over bytes 0-3. SameBoy says DMG-B units differ and
 * emulates the majority variant it measured (decision 9, D16). The MGB,
 * its author's Game Boy Light, never plain-copies (apu.c:2101; docs/
 * research/phase-12.md, M3, h): in the first block too it takes the
 * majority, which there leaves wave RAM as it was. */
static void corrupt_wave_ram(gb_core_t *gb)
{
    gb_apu *apu = &gb->apu;
    uint8_t *ram = apu->regs + WAVE;
    unsigned offset = ((apu->wave.index + 1u) >> 1) & 0xFu;
    unsigned block = offset & ~3u;

    if (offset < 4u && gb->model != GB_MODEL_MGB) {
        ram[0] = ram[offset];
    } else {
        uint8_t a = ram[0], b = ram[block], c = ram[offset];

        ram[block] = (uint8_t)((a & b) | (a & c) | (b & c));
        memmove(ram, ram + block, 4u);
    }
}

/* CH3's trigger (2082-2133): a DMG playing CH3 with a read due on the
 * next APU cycle corrupts wave RAM and reads byte 0 at once; the index
 * restarts at 0 and, with the DAC on, CH3 plays and feeds the sample
 * buffer's high nibble, which only the next read changes (Pan Docs,
 * "Obscure Behavior"); the first read comes 3 APU cycles after a
 * period. */
static void trigger_wave(gb_core_t *gb)
{
    gb_apu *apu = &gb->apu;
    gb_apu_wave *w = &apu->wave;
    int due = apu->active[CH3] && w->countdown == 0u;

    w->pulsed = 1u;
    if (due && !gb_is_cgb(gb))
        corrupt_wave_ram(gb);
    w->index = 0u;
    if (due)
        w->buffer = apu->regs[WAVE];
    if (dac_on(apu, CH3)) {
        apu->active[CH3] = 1u;
        update_sample(gb, CH3, (uint8_t)((w->buffer >> 4) >> w->shift), 0u);
    }
    w->countdown = (uint16_t)((w->period ^ 0x7FFu) + 3u);
}

/* --- CH4's writes (M8) ---------------------------------------------------- */

/* prepare_noise_start(), 1293-1437: the feedback latch clears; the
 * counter runs from now on, counting while the DAC is on and on in the
 * background past length expiry; a trigger that finds the counter a
 * cycle or two from its step steps it now, or with divisor 1 may clock
 * the LFSR at once; and the first step comes after a countdown set by
 * the divisor, the counter's last state and the 2 MiHz alignment. In
 * single speed the APU counts its cycles in pairs, so the alignment and
 * every countdown loaded are even, and a DMG starts CH4 only on an
 * alignment that is a multiple of 4 (write_nr44()); a CGB starts it at
 * once, and in double speed on an odd cycle too (1348-1371; H7 below).
 * The CGB-C and older (`early`, the cases SameBoy keys on `model <=
 * GB_MODEL_CGB_C`, all but one in double speed: 1321-1324, 1350-1352,
 * 1380-1382, 1387, 1395-1397, 1421-1423) step a counter two cycles from
 * its step, and load other countdowns (docs/research/phase-15.md, step
 * 17). */
static void prepare_noise(gb_core_t *gb)
{
    gb_apu *apu = &gb->apu;
    gb_apu_noise *n = &apu->noise;
    unsigned divisor = apu->regs[NR43] & 7u;
    unsigned was_no_dac = n->started_no_dac;
    unsigned was_background = n->background;
    int instant = 0, div1 = 0;
    unsigned countdown, phase = n->alignment & 3u;
    int early = gb_is_cgb_early(gb);
    int early_ds = early && gb->cgb.double_speed;

    n->feedback = 0u;
    n->counting = (uint8_t)((apu->regs[NR42] & 0xF8u) != 0u);
    n->started_no_dac = (uint8_t)!n->counting;
    n->background = 1u;
    if (divisor > 1u
        && (n->countdown == 1u
            || (n->countdown == 2u && apu->active[CH4] && early_ds))) {
        n->counter = (uint16_t)((n->counter + 1u) & 0x3FFFu);
    } else if (n->countdown == 2u && phase == 0u && apu->active[CH4]) {
        if (divisor == 0u) {
            divisor = 8u;
        } else if (divisor == 1u) {
            unsigned mask = 1u << (apu->regs[NR43] >> 4);
            unsigned old_bit = n->counter & mask;

            div1 = !n->did_step;
            n->counter = (uint16_t)((n->counter + 1u) & 0x3FFFu);
            instant = (n->counter & mask) && !old_bit;
        }
    }
    countdown = divisor == 0u ? 6u : divisor * 4u + 6u;
    if ((phase & 1u) && divisor == 0u)
        countdown = was_background && !early ? countdown - 1u : countdown + 1u;
    else if (phase == 3u)
        countdown = divisor == 1u && !apu->active[CH4] ? countdown + 1u
                                                       : countdown - 3u;
    else if (phase == 1u)
        countdown -= divisor == 1u && apu->active[CH4] ? 5u : 1u;
    else if (divisor && phase)
        countdown = early_ds && divisor == 1u ? countdown + 2u : countdown - 2u;
    else if ((divisor > 1u && !early_ds)
             || (divisor == 1u && apu->active[CH4]
                 && !(apu->regs[NR43] & 0xF0u)))
        countdown -= 4u;
    else if (divisor == 0u && early_ds)
        countdown += 2u;
    /* Background counting (1400-1415). */
    if (phase) {
        /* None of it off the 512 KiHz phase. */
    } else if (divisor > 1u) {
        if (!n->counting)
            countdown += 4u;
    } else if (was_background && !apu->active[CH4]) {
        if (divisor == 1u)
            countdown -= 4u;
        else if (was_no_dac)
            countdown += 28u;
    }
    if (divisor == 0u && early_ds && was_background && !apu->active[CH4])
        countdown--; /* "is the clock going out of sync?" (1420-1423) */
    if (div1)
        countdown -= 4u;
    n->countdown = (uint8_t)countdown;
    n->lfsr = 0u;
#ifdef GB_HACKS
    /* HACK: (docs/HACKS.md, H7) SameBoy, every CGB: with divisor 0, a
     * start of a playing CH4 on alignment 3 of its 2 MiHz clock, which
     * only double speed reaches, leaves the LFSR $0055, a value SameBoy
     * measured and does not explain (1428-1432). Motivated by the audio
     * comparison of the synthetic noise ROM in double speed. */
    if (divisor == 0u && apu->active[CH4] && phase == 3u)
        n->lfsr = 0x0055u;
#endif
    if (instant)
        step_lfsr(gb, 0u);
}

/* CH4's trigger after any DMG delay (NR44, 2233-2258): the volume and
 * envelope countdown reload from NR42, the sample clears, and CH4 plays
 * if its DAC is on, feeding 0 until the LFSR's first step; length 0
 * loads the maximum. */
static void start_noise(gb_core_t *gb)
{
    gb_apu *apu = &gb->apu;
    gb_apu_noise *n = &apu->noise;
    uint8_t nr42 = apu->regs[NR42];

    n->lfsr = 0u;
    prepare_noise(gb);
    n->env.volume = (uint8_t)(nr42 >> 4);
    n->sample = 0u;
    n->env.countdown = (uint8_t)(nr42 & 7u);
    /* Always 0 on a DMG, which starts CH4 only at alignment 0 mod 4. */
    n->did_step = (uint8_t)((n->alignment & 3u) == 2u);
    if (nr42 & 0xF8u) {
        apu->active[CH4] = 1u;
        update_sample(gb, CH4, 0u, 0u);
    }
    if (apu->length[CH4] == 0u) {
        apu->length[CH4] = length_max(CH4);
        apu->length_enabled[CH4] = 0u;
    }
}

/* NR44 (2233-2277): a trigger unlocks the envelope; on a DMG whose CH4
 * alignment is not a multiple of 4 APU cycles the trigger is held back 6
 * APU cycles (dmg_delayed_start; gb_apu_run() starts it), and starts now
 * otherwise. */
static void write_nr44(gb_core_t *gb, uint8_t value)
{
    gb_apu *apu = &gb->apu;
    gb_apu_noise *n = &apu->noise;

    if (value & TRIGGER) {
        n->env.locked = 0u;
        n->env.clock = 0u;
        if ((n->alignment & 3u) && !gb_is_cgb(gb))
            n->delayed_start = 6u;
        else
            start_noise(gb);
    }
    write_length_enable(gb, CH4, value, 0);
}

/* NR42 (2164-2194): a write that turns the DAC off stops CH4 and its
 * counter, in the background too on a DMG, which keeps its phase but
 * stops counting until a trigger; if CH4 was playing with a divisor, a
 * step a cycle or two away is taken now (SameBoy does not mask that
 * step's counter to 14 bits). Otherwise a playing CH4's envelope takes
 * the write as the pulse channels' does (nrx2_glitch()), and the new
 * volume reaches the DAC through the LFSR's sample. */
static void write_nr42(gb_core_t *gb, uint8_t value)
{
    gb_apu *apu = &gb->apu;
    gb_apu_noise *n = &apu->noise;

    if (!(value & 0xF8u)) {
        if (apu->active[CH4] && (apu->regs[NR43] & 7u)) {
            if (n->countdown <= 2u)
                n->counter++;
            n->background = 0u;
        }
        if (!gb_is_cgb(gb))
            n->background = 0u;
        n->counting = 0u;
        apu->regs[NR42] = value;
        stop_channel(gb, CH4);
    } else if (apu->active[CH4]) {
        nrx2_glitch(gb, &n->env, value, apu->regs[NR42]);
        update_noise_sample(gb, n->sample, 0u);
    }
}

#ifdef GB_HACKS
/* The level CH4's DAC is fed follows the LFSR's bit 0 after a write that
 * changed it without a shift (update_lfsr(), 824-833). */
static void update_lfsr(gb_core_t *gb)
{
    gb_apu_noise *n = &gb->apu.noise;

    n->sample = (uint8_t)(n->lfsr & 1u);
    if (gb->apu.active[CH4])
        update_noise_sample(gb, n->sample, 0u);
}

/* HACK: SameBoy's CGB-E, a write of NR43 with bit 7 set whose selection
 * pulses high, low, high between two shifts (nr43_write(), 1536-1575,
 * "Category 1"): what the LFSR holds afterwards, as SameBoy's author
 * measured it on one CGB-E. No mechanism is known (docs/HACKS.md, H3;
 * needed by sameboy_audio_apu-noise@cgb-e). */
static void nr43_high_pulse(gb_core_t *gb, uint8_t old, uint8_t value,
                            uint8_t old_narrow)
{
    gb_apu_noise *n = &gb->apu.noise;
    unsigned t1 = (old >> 4) & 7u, t2 = (value >> 4) & 7u;
    unsigned lfsr = n->lfsr;

    if ((t1 ^ 7u) + t2 <= 7u && !((t1 ^ 7u) & t2))
        return;
    lfsr = (lfsr & ~0x80u) | (lfsr >> 1 & 0x80u);
    if (t2 == 3u && (t1 == 0u || t1 == 2u || t1 == 4u)) {
        unsigned mask = t1 == 2u ? 0x555u : 0x545u;

        if (t1 == 2u && (lfsr & 0xCu) == 0xCu)
            mask |= 8u;
        if (t1 == 2u && (lfsr & 0xC00u) == 0xC00u)
            mask |= 0x800u;
        lfsr &= (lfsr >> 1) | mask;
        n->lfsr = (uint16_t)lfsr;
        update_lfsr(gb);
    }
    if (!n->narrow && old_narrow && n->stepped_narrow)
        lfsr = (lfsr & ~0x40u) | (n->bit7_before ? 0x40u : 0u);
    n->lfsr = (uint16_t)(lfsr | (n->narrow ? 0x4040u : 0x4000u));
    n->stepped_narrow = n->narrow;
}

/* HACK: SameBoy's CGB-E, a write of NR43 with bit 7 set whose selection
 * pulses low, high, low (nr43_write(), 1668-1750, "Category 2"): the
 * LFSR steps, and for some pairs of old and new shift some of its bits
 * are also cleared, by SameBoy's map of that console (docs/HACKS.md, H3;
 * needed by sameboy_audio_apu-noise@cgb-e). */
static void nr43_low_pulse(gb_core_t *gb, uint8_t old, uint8_t value)
{
    /* clang-format off */
    static const uint8_t map[6][6] = {
        /* to 8  9  A  B  C  D     from */
        {0, 0, 4, 2, 2, 2}, /* 0 */
        {0, 0, 2, 4, 2, 2}, /* 1 */
        {1, 2, 0, 1, 5, 3}, /* 2 */
        {0, 0, 0, 0, 2, 2}, /* 3 */
        {0, 2, 2, 2, 0, 0}, /* 4 */
        {6, 0, 2, 2, 0, 0}  /* 5 */
    };
    /* clang-format on */
    gb_apu_noise *n = &gb->apu.noise;
    unsigned from = (old >> 4) & 7u, to = (value >> 4) & 7u;
    unsigned kind = from < 6u && to < 6u ? map[from][to] : 0u;
    unsigned prev = n->lfsr, lfsr;

    if (kind == 5u) {
        if ((n->lfsr & 3u) == 2u)
            n->lfsr = (uint16_t)(n->lfsr & (n->narrow ? ~0x4040u : ~0x4000u));
        if ((n->lfsr & 0x19u) == 8u)
            n->lfsr = (uint16_t)(n->lfsr & ~8u);
    }
    if (kind == 3u || kind == 5u) {
        n->lfsr = (uint16_t)((n->lfsr & ~1u) | (n->lfsr >> 1 & 1u));
        update_lfsr(gb);
        n->stepped_narrow = n->narrow;
        return;
    }
    step_lfsr(gb, 0u);
    lfsr = n->lfsr;
    if (kind == 6u) {
        if ((n->narrow && (lfsr & 0x71u) == 0x20u) || (lfsr & 0x71u) == 0x61u)
            lfsr &= ~0x20u;
        if ((lfsr & 0x7001u) == 0x2000u || (lfsr & 0x7001u) == 0x6001u)
            lfsr &= ~0x2000u;
    }
    if ((kind == 1u || kind == 6u) && (lfsr & 3u) == 2u)
        lfsr &= ~2u;
    if (kind == 2u)
        lfsr &= prev | 1u;
    if (kind == 4u)
        lfsr &= prev | (n->narrow ? ~0x2022u : ~0x2002u);
    n->lfsr = (uint16_t)lfsr;
}
#endif

#ifdef GB_HACKS
/* HACK: SameBoy's CGB-D, a write of NR43 whose selection pulses high, low,
 * high, or stays high through a change of the shift's bits 6-4, which the
 * CGB-D also takes as a glitch (nr43_write(), 1487-1493, "force_glitch";
 * 1578-1666, "Category 1"): what the LFSR does by SameBoy's maps of its
 * author's CGB-D, from the old and new shift and bit 7. No mechanism is
 * known, and SameBoy says its CGB-D "samples a second intermediate value"
 * it does not emulate (1454-1455; docs/HACKS.md, H8; needed by
 * sameboy_audio_apu-noise@cgb-d). force: the selection stayed high. */
static void nr43_d_glitch(gb_core_t *gb, uint8_t old, uint8_t value, int force)
{
    /* clang-format off */
    static const uint8_t l2h[8][8] = {
        {0x00, 0x01, 0x01, 0x21, 0x02, 0x21, 0x00, 0x00},
        {0x03, 0x00, 0x21, 0x01, 0x04, 0x04, 0x00, 0x00},
        {0x05, 0x01, 0x00, 0x01, 0x04, 0x21, 0x00, 0x00},
        {0x03, 0x05, 0x05, 0x00, 0x01, 0x01, 0x00, 0x00},
        {0x05, 0x01, 0x01, 0x21, 0x00, 0x01, 0x00, 0x00},
        {0x05, 0x05, 0x21, 0x01, 0x05, 0x00, 0x00, 0x00},
        {0x05, 0x01, 0x05, 0x01, 0x05, 0x01, 0x00, 0x00},
        {0x03, 0x05, 0x05, 0x05, 0x05, 0x05, 0x00, 0x00}
    };
    static const uint8_t h2l[6][8] = {
        {0x00, 0x27, 0x26, 0x37, 0x21, 0x38, 0x01, 0x01},
        {0x01, 0x00, 0x38, 0x21, 0x21, 0x21, 0x01, 0x01},
        {0x01, 0x27, 0x00, 0x28, 0x21, 0x38, 0x01, 0x01},
        {0x01, 0x02, 0x01, 0x00, 0x31, 0x21, 0x01, 0x01},
        {0x06, 0x28, 0x28, 0x38, 0x00, 0x27, 0x01, 0x01},
        {0x01, 0x03, 0x38, 0x21, 0x01, 0x00, 0x01, 0x01}
    };
    /* clang-format on */
    gb_apu_noise *n = &gb->apu.noise;
    unsigned from = (old >> 4) & 7u, to = (value >> 4) & 7u;
    unsigned glitch, old_lfsr = n->lfsr;
    unsigned mask = n->narrow ? 0x4040u : 0x4000u;

    if (old & 0x80u)
        glitch = from < 6u ? h2l[from][to] : 0u;
    else
        glitch = l2h[from][to];
    if (!force)
        glitch &= 0xFu;
    else if (!((value ^ old) & 0x80u))
        glitch = glitch & 0x20u ? 5u : 0u;
    else if (!(value & 0x80u))
        glitch = glitch & 0x10u ? 5u : 0u;
    else
        glitch = (glitch & 0xFu) == 1u || (glitch & 0xFu) == 4u ? 5u : 0u;
    if (glitch == 4u || glitch == 6u || glitch == 2u) {
        if ((glitch == 2u
             || (n->lfsr & (glitch == 4u ? 0x60u : 0x40u)) != 0x40u)
            && !(n->lfsr & 1u))
            n->lfsr = (uint16_t)(n->lfsr & ~2u);
        glitch = 1u;
    }
    if (glitch == 3u || glitch == 7u || glitch == 1u || glitch == 8u)
        step_lfsr(gb, 0u);
    if (glitch == 3u) {
        n->lfsr = (uint16_t)((n->lfsr & old_lfsr) | (old_lfsr & 1u) | mask);
        update_lfsr(gb);
    } else if (glitch == 7u || (glitch == 8u && (old_lfsr & 3u) == 2u)) {
        n->lfsr = (uint16_t)(n->lfsr | (old_lfsr & mask));
    } else if (glitch == 1u || glitch == 5u || glitch == 8u) {
        n->lfsr = (uint16_t)(n->lfsr | mask);
    }
}
#endif

/* nr43_write(), 1441-1775, for a DMG-B: NR43 takes the new value, and if
 * the shift changed, the counter bit selected moves from the old shift's
 * to the new one's through an intermediate selection, the old value with
 * the new bit 7. Each edge that selection sees acts as the counter's own
 * edges do: a falling edge latches the feedback, a rising edge clocks
 * the LFSR. Just after a counter step the selected bit is ORed with the
 * previous count's. SameBoy calls these glitches revision and instance
 * specific, and emulates a fixed variant of units it owns (1443-1460;
 * decision 9, D16). */
static void nr43_glitch(gb_core_t *gb, uint8_t value)
{
    gb_apu *apu = &gb->apu;
    gb_apu_noise *n = &apu->noise;
    uint8_t old = apu->regs[NR43];
    unsigned eff = n->counter, glitch, old_bit, glitch_bit, new_bit;
    uint16_t high;
#ifdef GB_HACKS
    uint8_t old_narrow = n->narrow;
#endif

    n->narrow = (uint8_t)((value & 8u) != 0u);
    apu->regs[NR43] = value;
    if ((old & 0xF0u) == (value & 0xF0u))
        return;
    if (n->just_reloaded && !gb_is_cgb_d_up(gb))
        eff |= (eff - 1u) & 0x3FFFu;
    glitch = (old & 0x7Fu) | (value & 0x80u);
    old_bit = eff >> (old >> 4) & 1u;
    glitch_bit = eff >> (glitch >> 4) & 1u;
    new_bit = eff >> (value >> 4) & 1u;
    if (gb_is_cgb_d_up(gb)) {
        /* The CGB-E (1528-1535, 1668-1764): a pulse of the selection or
         * its rising edge steps the LFSR with the feedback of the instant.
         * SameBoy's maps of what some pairs of shifts do to the LFSR
         * beside that, and its high pulse with the new bit 7 set, are
         * tables of one console's results: H3, behind GB_HACKS (D18). */
        int pulse = old_bit == new_bit && new_bit != glitch_bit;
#ifdef GB_HACKS
        int force = old_bit && glitch_bit && new_bit && ((old ^ value) & 0x70u);

        if (gb->model == GB_MODEL_CGB_D && new_bit && (pulse || force)) {
            nr43_d_glitch(gb, old, value, force);
            return;
        }
        if (pulse && (value & 0x80u) && gb_is_cgb_e(gb)) {
            if (new_bit)
                nr43_high_pulse(gb, old, value, old_narrow);
            else
                nr43_low_pulse(gb, old, value);
            return;
        }
#endif
        if (gb_is_agb(gb) && !(value & 0x80u)) {
            /* An AGB's select changes bit by bit: bit 5 of NR43, then
             * bit 4, then the rest, so the counter shows through two
             * selections on the way, and a rising edge at any of the
             * three moves steps the LFSR, once (1495-1527, which calls
             * itself a rough approximation). With the new bit 7 set,
             * SameBoy passes two as well, by another path if the old
             * one is set too, and a pulse there takes H3's tables: it
             * stays the CGB's here (phase-16.md, Q4). */
            unsigned first = ((old & 0xDFu) | (value & 0x20u)) >> 4;
            unsigned second = ((old & 0xCFu) | (value & 0x30u)) >> 4;

            first = eff >> first & 1u;
            second = eff >> second & 1u;
            if ((!old_bit && first) || (!first && second)
                || (!second && new_bit))
                step_lfsr(gb, 0u);
            return;
        }
        if (pulse ? !(new_bit && (value & 0x80u)) : new_bit && !old_bit)
            step_lfsr(gb, 0u);
        return;
    }
    /* From here the DMG's and the CGB-C's (1483-1485, 1743-1776); a CGB
     * never reads the feedback latch, clocking with the feedback of the
     * instant (clock_lfsr()). */
    if (old_bit && !glitch_bit)
        n->feedback = (uint8_t)lfsr_feedback(n);
    if (old_bit == new_bit && new_bit != glitch_bit) {
        /* Low, high, low: a pulse that clocks the LFSR. High, low, high
         * does nothing on a DMG (SameBoy's category 1 is the CGB's). */
        if (!new_bit)
            clock_lfsr(gb, 0u);
    } else if (!old_bit && new_bit) {
        /* A rising edge clocks the LFSR as if it were 7 bits wide. With a
         * low shift, a selection that went high through the intermediate
         * one with counter bit 3 clear steps it again (SameBoy:
         * "non-deterministic"). */
        unsigned narrow = n->narrow;

        n->narrow = 1u;
        clock_lfsr(gb, 0u);
        n->narrow = (uint8_t)narrow;
        if ((value & 0xF0u) <= 0x20u && glitch_bit && !(eff & 8u)) {
            step_lfsr(gb, 0u);
            high = n->narrow ? 0x4040u : 0x4000u;
            n->lfsr = (uint16_t)(n->lfsr & ~high);
            n->lfsr =
                (uint16_t)(n->lfsr
                           | (n->lfsr & (n->narrow ? 0x2020u : 0x2000u)) << 1);
        }
    } else if ((value & 0xF0u) <= 0x20u && !glitch_bit && !new_bit && !old_bit
               && (eff & 8u)) {
        step_lfsr(gb, 0u);
    }
    if (glitch_bit && !new_bit)
        n->feedback = (uint8_t)lfsr_feedback(n);
}

/* NR43 (2196-2231): written just as the counter stepped, the countdown
 * reloads from the new divisor, offset by the alignment ({2, 1, 4, 3};
 * {2, 1, 0, 3} from the CGB-D on, 2202-2204); and before the CGB-D a
 * selection rising from the old shift to the new that fell between the
 * previous count and this one clocks the LFSR first, and the write then
 * goes through $FF (old -> $FF -> new). */
static void write_nr43(gb_core_t *gb, uint8_t value)
{
    static const uint8_t offset[4] = {2u, 1u, 4u, 3u};
    gb_apu *apu = &gb->apu;
    gb_apu_noise *n = &apu->noise;
    uint8_t old = apu->regs[NR43];

    if (n->just_reloaded) {
        unsigned divisor = (value & 7u) << 2;
        unsigned c = n->counter, p = (n->counter - 1u) & 0x3FFFu;
        unsigned phase = n->alignment & 3u;

        n->countdown = (uint8_t)(divisor ? divisor + offset[phase] : 2u);
        if (gb_is_cgb_d_up(gb) && divisor && phase == 2u)
            n->countdown = (uint8_t)divisor;
        if (!gb_is_cgb_d_up(gb) && !(c >> (old >> 4) & 1u)
            && (c >> (value >> 4) & 1u) && (c >> 7 & 1u)
            && (p >> (old >> 4) & 1u) && !(p >> (value >> 4) & 1u)
            && (p >> 7 & 1u))
            step_lfsr(gb, 0u);
    }
    if (!gb_is_cgb_d_up(gb))
        nr43_glitch(gb, 0xFFu);
    nr43_glitch(gb, value);
}

/* The channel an NRx2, NR30 or NRx4 address belongs to: the five
 * registers of each channel start at $FF10, $FF15, $FF1A, $FF1F. */
static unsigned channel_of(uint8_t off)
{
    return off / 5u;
}

/* PCM12 and PCM34, $FF76 and $FF77, on any CGB: each channel's digital
 * output, the level its DAC was last fed, 0 while the channel is off; the
 * lower-numbered channel in bits 3-0 (Pan Docs, "Undocumented registers";
 * SameBoy read_high_memory, memory.c:637-646). A CGB-C and older read
 * through pcm_mask (mask_pcm(); docs/research/phase-15.md, M11, step
 * 17). */
uint8_t gb_apu_pcm(const gb_core_t *gb, uint8_t reg)
{
    const gb_apu *apu = &gb->apu;
    unsigned low = reg == 0x76u ? 0u : 2u;
    unsigned high = reg == 0x76u ? 1u : 3u;

    if (!gb_is_cgb(gb))
        return 0xFFu;
    return (
        uint8_t)(((apu->active[high] ? (unsigned)apu->samples[high] << 4 : 0u)
                  | (apu->active[low] ? (unsigned)apu->samples[low] : 0u))
                 & (gb_is_cgb_early(gb) ? apu->pcm_mask[low >> 1] : 0xFFu));
}

/* While CH3 plays, a DMG's CPU reaches wave RAM only on the APU cycle CH3
 * reads it, and then reaches the byte CH3 reads (Pan Docs, "Wave pattern
 * RAM"; 1209-1218, 1790-1796); a CGB's reaches that byte at any time and
 * an AGB's never (Pan Docs: "On AGB, reads return $FF, and writes are
 * ignored"; SameSuite channel_3_wave_ram_locked_write's source). Locked
 * out, a read gives $FF and a write is lost. */
static int wave_ram_locked(const gb_core_t *gb)
{
    if (!gb->apu.active[CH3])
        return 0;
    return gb_is_cgb(gb) ? gb_is_agb(gb) : !gb->apu.wave.just_read;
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
    /* The bus has run the APU up to the read (bus.c). */
    if (off >= WAVE && apu->active[CH3]) {
        if (wave_ram_locked(gb))
            return 0xFFu;
        off = (uint8_t)(WAVE + (apu->wave.index >> 1));
    }
    return (uint8_t)(apu->regs[off] | read_mask[off]);
}

void gb_apu_write(gb_core_t *gb, uint8_t reg, uint8_t value)
{
    gb_apu *apu = &gb->apu;
    uint8_t off = (uint8_t)(reg - 0x10u);
    unsigned ch = channel_of(off);

    gb_apu_run(gb);
    /* Powered off, NR10-NR51 are read-only, except that a DMG still takes
     * the four length registers (Pan Docs, "NR52"; 1779-1788). */
    if (!apu->enabled && off < WAVE && off != NR52
        && (gb_is_cgb(gb)
            || (off != NR11 && off != NR21 && off != NR31 && off != NR41)))
        return;
    apu->wave.bus = (uint8_t)(reg & 0xFu);
    if (off >= WAVE) { /* as reads */
        if (wave_ram_locked(gb))
            return;
        if (apu->active[CH3])
            off = (uint8_t)(WAVE + (apu->wave.index >> 1));
        apu->regs[off] = value;
        return;
    }
    switch (off) {
    case NR10:
        write_nr10(gb, value);
        break;
    case NR52:
        /* Off feeds every DAC 0, then clears NR10-NR51 and the whole APU
         * state, lengths included; wave RAM is kept (1821-1850). On from
         * off is GB_apu_init(). */
        if ((value & POWER_BIT) && !apu->enabled) {
            power_on(gb);
        } else if (!(value & POWER_BIT) && apu->enabled) {
            for (ch = 4u; ch-- > 0u;)
                update_sample(gb, ch, 0u, 0u);
            memset(apu->regs, 0, WAVE);
            clear_state(apu);
            /* A DAC already off held its level through update_sample();
             * the memset clears samples[] too, so every level is 0. */
            for (ch = 4u; ch-- > 0u;)
                report(gb, (gb_audio_what)(GB_AUDIO_CH1 + ch), 0u, 0u);
        }
        break;
    case NR11:
    case NR21:
    case NR41:
        /* Length 64 - n (1871-1878, 2159-2161), taken while off too;
         * written while off, NR11's and NR21's duty bits are lost
         * (1876-1878). The duty bits reach the output at the next duty
         * step (update_square_sample()). */
        apu->length[ch] = (uint16_t)(0x40u - (value & 0x3Fu));
        if (!apu->enabled && off != NR41)
            value = (uint8_t)(value & 0x3Fu);
        break;
    case NR31: /* length 256 - n (2062-2064) */
        apu->length[CH3] = (uint16_t)(0x100u - value);
        break;
    case NR12:
    case NR22:
        write_nrx2(gb, ch, off, value);
        break;
    case NR13:
    case NR23:
        write_period(&apu->square[ch],
                     (uint16_t)((apu->square[ch].period & 0x700u) | value));
        break;
    case NR14:
    case NR24: {
        int was_active = apu->active[ch];
        uint16_t old_period = apu->square[ch].period;

#ifdef GB_HACKS
        if (was_active)
            nrx4_step_back(gb, &apu->square[ch], value);
#endif
        write_period(
            &apu->square[ch],
            (uint16_t)((apu->square[ch].period & 0xFFu) | ((value & 7u) << 8)));
        if (value & TRIGGER) {
            trigger_square(gb, ch, value, old_period);
            if (ch == 0u)
                trigger_sweep(gb, was_active);
        }
        write_length_enable(gb, ch, value, (value & TRIGGER) != 0u);
        break;
    }
    case NR30:
        if (!(value & 0x80u))
            write_nr30_off(gb);
        break;
    case NR32: /* 2065-2069 */
        apu->wave.shift = wave_shifts[(value >> 5) & 3u];
        if (apu->active[CH3])
            update_wave_sample(gb, 0u);
        break;
    case NR33: /* 2071-2078 */
        apu->wave.period = (uint16_t)((apu->wave.period & 0x700u) | value);
        if (apu->wave.bugged_read == 1u) /* a read just reloaded it */
            apu->wave.countdown = (uint16_t)(apu->wave.period ^ 0x7FFu);
        break;
    case NR34:
        apu->wave.period =
            (uint16_t)((apu->wave.period & 0xFFu) | ((value & 7u) << 8));
        if (value & TRIGGER)
            trigger_wave(gb);
        write_length_enable(gb, ch, value, (value & TRIGGER) != 0u);
        break;
    case NR42:
        write_nr42(gb, value);
        break;
    case NR43:
        write_nr43(gb, value);
        break;
    case NR44:
        write_nr44(gb, value);
        break;
    default:
        break;
    }
    apu->regs[off] = value;
    /* A DAC turned off turns its channel off (NR30, 2045-2061; NR42,
     * 2164-2183). */
    if ((off == NR30 || off == NR42) && !dac_on(apu, ch))
        stop_channel(gb, ch);
    report_mix(gb);
}
