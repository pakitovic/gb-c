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
 * frame sequencer and the length counters (M1, M5). Fourth step: the APU
 * cycles, the pulse channels and their envelope (M3, M6), and the levels
 * and the mix reported through gb_callbacks.audio (D13). The sweep, CH3,
 * CH4 and the rest of the mix come with the later steps, and each brings
 * the state it needs.
 */
#include "core.h"

#include <string.h>

/* Register offsets from $FF10 (Pan Docs, "Audio Registers"). */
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
#define NR34      0x0Eu
#define NR41      0x10u
#define NR42      0x11u
#define NR44      0x13u
#define NR50      0x14u
#define NR51      0x15u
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

/* --- Reporting the mix (D13) ---------------------------------------------- */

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

/* NR50, NR51 and the DACs as the registers now hold them. */
static void report_mix(gb_core_t *gb)
{
    gb_apu *apu = &gb->apu;
    uint8_t dacs = 0u;
    unsigned ch;

    for (ch = 0; ch < 4u; ch++)
        if (dac_on(apu, ch))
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
        report(gb, (gb_audio_what)(GB_AUDIO_CH1 + ch), apu->samples[ch], 0u);
    report_mix(gb);
}

/* update_sample(), 194-275: the level a channel's DAC is fed. offset
 * counts the APU cycles of the current run before the one that makes the
 * change (SameBoy's cycles_offset less 1), so the change is reported at
 * that cycle's first clock: a write, between runs, at the clock it lands.
 * A DAC that is off keeps its last level; a 0 over a 0 is no change. */
static void update_sample(gb_core_t *gb, unsigned ch, uint8_t value,
                          unsigned offset)
{
    gb_apu *apu = &gb->apu;

    if (value == 0u && apu->samples[ch] == 0u)
        return;
    if (dac_on(apu, ch))
        apu->samples[ch] = value;
    report(gb, (gb_audio_what)(GB_AUDIO_CH1 + ch), apu->samples[ch], offset);
}

/* update_square_sample(), 462-482: on a DMG the duty bit is the one
 * latched at the last duty step (PR #790, "DUWO/DOME"), and the volume
 * applies at once. Before the first step after a trigger the channel
 * feeds nothing new. */
static void update_square_sample(gb_core_t *gb, unsigned ch, unsigned offset)
{
    const gb_apu_square *sq = &gb->apu.square[ch];

    if (sq->suppressed)
        return;
    update_sample(gb, ch, sq->duty_output ? sq->volume : 0u, offset);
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
    memset(apu->samples, 0, sizeof apu->samples);
    apu->enabled = 0u;
    apu->div_divider = 0u;
    apu->skip_div_event = SKIP_INACTIVE;
    apu->lf_div = 0u;
}

void gb_apu_reset(gb_core_t *gb, int power_on)
{
    gb_apu *apu = &gb->apu;

    /* Wave RAM is power_on_ram()'s (gb.c), drawn after this. */
    memset(apu->regs, 0, WAVE);
    clear_state(apu);
    apu->cycles = 0u;
    apu->clock = gb->clocks;
    if (!power_on) {
        gb_apu_square *ch1 = &apu->square[0];

        memcpy(apu->regs, post_boot, sizeof post_boot);
        apu->enabled = 1u;
        apu->active[0] = 1u;
        /* SameBoy's state at the handoff (post-boot dump, "APU" lines):
         * eleven DIV-APU events since the boot ROM powered the APU, CH1's
         * length from its NR11 = $80, and CH1 sounding the chime's second
         * note, its envelope run down to 0 and locked there. */
        apu->div_divider = 0x11u;
        apu->length[0] = 0x40u;
        apu->lf_div = 1u;
        ch1->period = 0x7C1u;
        ch1->countdown = 0x0Bu;
        ch1->index = 2u;
        ch1->env_countdown = 1u;
        ch1->env_locked = 1u;
        ch1->env_lock_next = 1u;
        ch1->clock_active = 1u;
        apu->square[1].env_countdown = 6u;
        apu->square[1].countdown = 0xFFFFu;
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
        apu->clock = gb->clocks - 4u;
    apu->cycles = (uint16_t)(apu->cycles + 2u);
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
    if (apu->active[ch])
        update_square_sample(gb, ch, offset);
}

/* The pulse channels through `cycles` APU cycles (GB_apu_run(),
 * 1016-1056). A channel's duty clock runs while it plays, and on a DMG
 * past length expiry until its DAC or the APU is turned off (PR #790,
 * "GEXU/BUTA"); a step comes when its countdown has run out. SameBoy runs
 * one channel after the other; both are stepped here in time order, from
 * one step to the next, so the audio callback is called in clock order
 * (gb.h). */
static void run_squares(gb_core_t *gb, uint16_t cycles)
{
    /* No local arrays: under ASan every addressable local takes a fake
     * stack frame, which qemu-arm makes slow, and this runs at the end of
     * every gb_step(). Bit ch of running and stepped is channel ch. */
    gb_apu *apu = &gb->apu;
    uint32_t done = 0u;
    unsigned ch, running = 0u, stepped = 0u;

    for (ch = 0; ch < 2u; ch++)
        if (apu->active[ch] || apu->square[ch].clock_active)
            running |= 1u << ch;
    for (;;) {
        uint32_t next = UINT32_MAX;

        for (ch = 0; ch < 2u; ch++)
            if ((running >> ch & 1u)
                && (uint32_t)apu->square[ch].countdown + 1u < next)
                next = (uint32_t)apu->square[ch].countdown + 1u;
        if (next > cycles - done)
            break;
        done += next;
        for (ch = 0; ch < 2u; ch++) {
            if (!(running >> ch & 1u))
                continue;
            if ((uint32_t)apu->square[ch].countdown + 1u == next) {
                step_square(gb, ch, (unsigned)done - 1u);
                stepped |= 1u << ch;
            } else {
                apu->square[ch].countdown =
                    (uint16_t)(apu->square[ch].countdown - next);
                stepped &= ~(1u << ch);
            }
        }
    }
    for (ch = 0; ch < 2u; ch++) {
        gb_apu_square *sq = &apu->square[ch];

        if (!(running >> ch & 1u))
            continue;
        /* A step on the run's last cycle leaves the countdown reloaded. */
        sq->just_reloaded = (uint8_t)(done == cycles && (stepped >> ch & 1u));
        sq->countdown = (uint16_t)(sq->countdown - (cycles - done));
    }
}

/* GB_apu_run(gb, true), 885-1160: the owed cycles at once. lf_div only
 * changes on an odd count, which a single-speed DMG never owes. */
void gb_apu_run(gb_core_t *gb)
{
    gb_apu *apu = &gb->apu;
    uint16_t cycles = apu->cycles;

    if (cycles == 0u)
        return;
    apu->cycles = 0u;
    apu->lf_div = (uint8_t)(apu->lf_div ^ (cycles & 1u));
    run_squares(gb, cycles);
    apu->clock += 2u * (uint64_t)cycles;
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

/* set_envelope_clock(), 498-509: arming a step notes whether it will lock
 * the envelope (the volume already at the end it moves to); disarming
 * locks it then. */
static void set_envelope_clock(gb_apu_square *sq, unsigned value, unsigned up)
{
    if (sq->env_clock == (value != 0u))
        return;
    if (value) {
        sq->env_clock = 1u;
        sq->env_lock_next =
            (uint8_t)((sq->volume == 0xFu && up) || (sq->volume == 0u && !up));
    } else {
        sq->env_clock = 0u;
        sq->env_locked = (uint8_t)(sq->env_locked | sq->env_lock_next);
    }
}

/* tick_square_envelope(), 571-613: an armed step moves the volume one
 * unit in NRx2's direction unless it locked or NRx2's pace is 0. */
static void tick_envelope(gb_core_t *gb, unsigned ch)
{
    gb_apu *apu = &gb->apu;
    gb_apu_square *sq = &apu->square[ch];
    uint8_t nrx2 = apu->regs[ch == 0u ? NR12 : NR22];

    set_envelope_clock(sq, 0u, 0u);
    if (sq->env_locked || !(nrx2 & 7u))
        return;
    sq->volume = (uint8_t)(nrx2 & 8u ? sq->volume + 1u : sq->volume - 1u);
    if (apu->active[ch])
        update_square_sample(gb, ch, 0u);
}

/* GB_apu_div_event(), 704-797: the frame sequencer steps. Every eighth
 * step counts each unarmed envelope down (722-734); an armed envelope
 * steps (739-748); odd steps clock the lengths (750-792), and a length
 * that reaches 0 stops its channel. CH4's envelope (step 7) and the sweep
 * (step 5) come with their channels. */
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
        for (ch = 0; ch < 2u; ch++)
            if (!apu->square[ch].env_clock)
                apu->square[ch].env_countdown =
                    (uint8_t)((apu->square[ch].env_countdown - 1u) & 7u);
    for (ch = 0; ch < 2u; ch++)
        if (apu->square[ch].env_clock)
            tick_envelope(gb, ch);
    if (!(apu->div_divider & 1u))
        return;
    for (ch = 0; ch < 4u; ch++)
        if (apu->length_enabled[ch] && clock_length(apu, ch))
            stop_channel(gb, ch);
}

/* GB_apu_div_secondary_event(), 799-822: on the rising edge of counter
 * bit 12, a playing channel whose envelope countdown ran out reloads it
 * from NRx2's pace and arms the envelope's step if the pace is not 0.
 * CH4's comes with CH4 (step 7). */
void gb_apu_div_secondary_event(gb_core_t *gb)
{
    gb_apu *apu = &gb->apu;
    unsigned ch;

    gb_apu_run(gb);
    if (!apu->enabled)
        return;
    for (ch = 0; ch < 2u; ch++) {
        gb_apu_square *sq = &apu->square[ch];
        uint8_t nrx2 = apu->regs[ch == 0u ? NR12 : NR22];

        if (apu->active[ch] && sq->env_countdown == 0u) {
            sq->env_countdown = (uint8_t)(nrx2 & 7u);
            set_envelope_clock(sq, sq->env_countdown, nrx2 & 8u);
        }
    }
}

/* Turning the APU on (GB_apu_init(), 1163-1177): every channel state
 * cleared, lf_div at 1, the pulse countdowns at -1, and while counter bit
 * 12 is set the first DIV-APU event is skipped with the divider at 1. A
 * DMG keeps its four lengths through it (GB_apu_write(), NR52 case,
 * old_pulse_lengths, 1825-1848). */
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
    if (gb->timer.counter & 0x1000u) {
        apu->skip_div_event = SKIP_SKIP;
        apu->div_divider = 1u;
    }
    apu->enabled = 1u;
}

/* --- Writes --------------------------------------------------------------- */

/* An NRx4 write's length part (Pan Docs, "Length timer", "Obscure
 * Behavior"; SameBoy GB_apu_write(), NR14/NR24 1987-2040, NR34
 * 2128-2153, NR44 2254-2277). A trigger finding length 0 loads the
 * maximum and disables length; then enabling length while the divider is
 * odd clocks it once, and if that empties it a trigger loads the maximum
 * minus one, anything else stops the channel. */
static void write_length_enable(gb_core_t *gb, unsigned ch, uint8_t value)
{
    gb_apu *apu = &gb->apu;

    if ((value & TRIGGER) && apu->length[ch] == 0u) {
        apu->length[ch] = length_max(ch);
        apu->length_enabled[ch] = 0u;
    }
    if ((value & LENGTH_ON) && !apu->length_enabled[ch]
        && (apu->div_divider & 1u) && clock_length(apu, ch)) {
        if (value & TRIGGER)
            apu->length[ch] = (uint16_t)(length_max(ch) - 1u);
        else
            stop_channel(gb, ch);
    }
    apu->length_enabled[ch] = (uint8_t)((value & LENGTH_ON) != 0u);
}

/* One pass of _nrx2_glitch(), 511-553: what writing NRx2 does to a
 * playing channel's envelope, from the old and the new value. */
static void nrx2_glitch_pass(gb_apu_square *sq, uint8_t value, uint8_t old)
{
    int tick = (value & 7u) && !(old & 7u) && !sq->env_locked;

    if (sq->env_clock)
        sq->env_countdown = (uint8_t)(value & 7u);
    if ((value & 0xFu) == 8u && (old & 0xFu) == 8u && !sq->env_locked)
        tick = 1;
    if ((value ^ old) & 8u) {
        if (value & 8u) {
            if (!(old & 7u) && !sq->env_locked)
                sq->volume ^= 0xFu;
            else
                sq->volume = (uint8_t)((0xEu - sq->volume) & 0xFu);
            tick = 0;
        } else {
            sq->volume = (uint8_t)((0x10u - sq->volume) & 0xFu);
        }
    }
    if (tick)
        sq->volume =
            (uint8_t)((value & 8u ? sq->volume + 1u : sq->volume - 1u) & 0xFu);
    else if (!(value & 7u) && sq->env_clock)
        set_envelope_clock(sq, 0u, 0u);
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
        nrx2_glitch_pass(sq, 0xFFu, apu->regs[off]);
        nrx2_glitch_pass(sq, value, 0xFFu);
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

/* A pulse channel's trigger (1939-1985): the duty position is kept (Pan
 * Docs, "Obscure Behavior"), the first step comes 6 - lf_div APU cycles
 * after a period, 2 fewer if the channel was already playing; the volume
 * and the envelope countdown reload from NRx2, the envelope unlocks, and
 * a channel off with its DAC on turns on, feeding nothing new until its
 * first step. On a DMG the duty clock runs while the DAC is on (PR #790).
 * CH1's sweep comes with the fifth step. */
static void trigger_square(gb_core_t *gb, unsigned ch)
{
    gb_apu *apu = &gb->apu;
    gb_apu_square *sq = &apu->square[ch];
    uint8_t nrx2 = apu->regs[ch == 0u ? NR12 : NR22];
    unsigned delay = apu->active[ch] ? 4u - apu->lf_div : 6u - apu->lf_div;

    sq->clock_active = (uint8_t)((nrx2 & 0xF8u) != 0u);
    sq->env_locked = 0u;
    sq->env_clock = 0u;
    sq->countdown = (uint16_t)((sq->period ^ 0x7FFu) * 2u + delay);
    sq->volume = (uint8_t)(nrx2 >> 4);
    if (apu->active[ch])
        update_square_sample(gb, ch, 0u);
    sq->env_countdown = (uint8_t)(nrx2 & 7u);
    if ((nrx2 & 0xF8u) && !apu->active[ch]) {
        apu->active[ch] = 1u;
        update_sample(gb, ch, 0u, 0u);
        sq->suppressed = 1u;
    }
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
    unsigned ch = channel_of(off);

    gb_apu_run(gb);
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
    case NR24:
        write_period(
            &apu->square[ch],
            (uint16_t)((apu->square[ch].period & 0xFFu) | ((value & 7u) << 8)));
        if (value & TRIGGER)
            trigger_square(gb, ch);
        write_length_enable(gb, ch, value);
        break;
    case NR34:
    case NR44:
        /* A trigger turns its channel on if its DAC is on (Pan Docs,
         * "NRx4", "Audio Details"; 2123-2128, 2249-2252). The rest of
         * each trigger comes with its channel's step (D22), and with it
         * what can hold the channel off: CH4's DMG delayed start
         * (2236-2238), which will move its trigger's length reload with it
         * (step 7). */
        if ((value & TRIGGER) && dac_on(apu, ch))
            apu->active[ch] = 1u;
        write_length_enable(gb, ch, value);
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
