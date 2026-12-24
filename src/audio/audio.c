/*
 * The output module (include/gb/gb_audio.h; docs/research/phase-8.md, D20,
 * D27, D28): from the mixer's inputs, as the core reports them, to host
 * PCM. Outside the core: it reads no emulated state, only the changes it
 * is given.
 *
 * Time is counted in units of 1 / (clock rate x sample rate) of a second:
 * a clock lasts `rate` units and an output sample as many units as the
 * core counts clocks in a second (GB_AUDIO_CLOCK_RATE, or the model's), so both
 * are whole and nothing is rounded between calls. That is what makes the output
 * independent of how the calls are split.
 */
#include "gb/gb_audio.h"

#include <string.h>

#define CLOCK ((uint64_t)a->clocks)

/* SameBoy's per-channel step, MAX_CH_AMP / 0xF / 8 (Core/apu.h): a full
 * mix of four channels at volume 8 stays inside 16 bits. */
#define CH_STEP 34

/* SameBoy's DAC_ATTACK_SPEED and DAC_DECAY_SPEED (Core/apu.h): a DAC
 * charges or discharges fully in 1 / 20,000 s. */
#define DAC_SPEED 20000u

/* Pan Docs' charge factor per clock, 0.999958, as -ln(0.999958) x 4194304
 * x 2^32: the charge per sample is exp(-CHARGE_LN / 2^32 / rate), that is
 * 0.999958 ^ (4194304 / rate). */
#define CHARGE_LN UINT64_C(756620626542)

/* exp(-CHARGE_LN / rate / 2^32) as 2.30, by its series in 0.32, for the
 * DMG's clock; another clock's sample holds clocks / 4194304 as many
 * clocks (SameBoy GB_set_sample_rate(), Core/apu.c:2302). With rate at
 * least GB_AUDIO_MIN_RATE and clocks at most GB_AUDIO_MAX_CLOCK_RATE, the
 * product fits 64 bits, y < 0.71 and every term fits. */
static uint32_t charge_per_sample(uint32_t rate, uint32_t clocks)
{
    const uint64_t one = UINT64_C(1) << 32;
    uint64_t y = CHARGE_LN * clocks / GB_AUDIO_CLOCK_RATE / rate, term = one;
    int64_t sum = (int64_t)one;
    unsigned k;

    for (k = 1; term != 0; k++) {
        term = (term * y >> 32) / k;
        sum += (k & 1u) ? -(int64_t)term : (int64_t)term;
    }
    return (uint32_t)(((uint64_t)sum + 2u) >> 2);
}

/* x x factor / 2^30, rounded toward zero, without shifting a negative
 * value (C17 6.5.7). |x| stays below 2^33. */
static int64_t mul_q30(int64_t x, uint32_t factor)
{
    uint64_t m = x < 0 ? (uint64_t)0 - (uint64_t)x : (uint64_t)x;

    m = (m * factor) >> 30;
    return x < 0 ? -(int64_t)m : (int64_t)m;
}

/* The same on an AGB, which sums numbers (SameBoy update_sample_internal(),
 * Core/apu.c:196-237): a side NR51 does not connect takes the channel's
 * silence, and CH3 is inverted, its silence 7. The bias is SameBoy's,
 * which cites no source for it: it centres the wave (docs/research/
 * phase-16.md, M2). */
static int32_t digital_out(const gb_audio_t *a, unsigned ch, int routed)
{
    int wave = ch == GB_AUDIO_CH3 - GB_AUDIO_CH1;
    int32_t level = wave ? a->level[ch] ^ 0xF : a->level[ch];

    if (!routed)
        return wave ? 15 - 2 * 7 : 15;
    return 15 - (2 * level + a->bias[ch]);
}

/* What channel ch puts on one side (0 left, 1 right) before its DAC's
 * gain: 15 - 2 x level, routed by NR51 and scaled by NR50 (Pan Docs,
 * "Mixer"; SameBoy update_sample_internal()). A muted channel is taken
 * off both sides of the routing, a mask and no branch of its own: SameBoy
 * zeroes a muted channel's stereo sample in update_sample() (Core/apu.c),
 * which is the same as NR51 routing it nowhere (D17). SameBoy applies its
 * flag only at that channel's next update_sample(), its next level change
 * or NR50/NR51 write (update_sample_internal(), Core/apu.c), so a channel
 * held at one level keeps sounding until then; a debug switch here takes
 * effect at once. */
static int32_t channel_out(const gb_audio_t *a, unsigned ch, unsigned side)
{
    unsigned routed = side == 0 ? 0x10u << ch : 1u << ch;
    unsigned volume = (side == 0 ? a->nr50 >> 4 : a->nr50) & 7u;
    unsigned live = a->nr51 & ~(a->muted * 0x11u);

    if (a->digital)
        return a->muted & (1u << ch) ? 0
                                     : digital_out(a, ch, (live & routed) != 0)
                                           * (int32_t)(volume + 1u);
    if ((live & routed) == 0)
        return 0;
    return (15 - 2 * (int32_t)a->level[ch]) * (int32_t)(volume + 1u);
}

/* A DAC's gain as 0.16: SameBoy's smooth(x) = 3x^2 - 2x^3 of its charge
 * (render()); 1 on an AGB, which has none. */
static uint64_t dac_gain(const gb_audio_t *a, unsigned ch)
{
    uint64_t full = (uint64_t)a->rate * CLOCK;
    uint64_t x = (a->dac[ch] << 16) / full;
    uint64_t x2 = (x * x) >> 16, x3 = (x2 * x) >> 16;

    return a->digital ? UINT64_C(1) << 16 : 3u * x2 - 2u * x3;
}

/* units within one output sample: the mix and the DACs' charge move on. */
static void accumulate(gb_audio_t *a, uint64_t units)
{
    uint64_t full = (uint64_t)a->rate * CLOCK, delta = units * DAC_SPEED;
    unsigned ch, side;

    for (ch = 0; ch < 4u; ch++) {
        for (side = 0; side < 2u; side++)
            a->area[ch][side] +=
                (int64_t)channel_out(a, ch, side) * (int64_t)units;
        if (a->dacs & (1u << ch))
            a->dac[ch] = full - a->dac[ch] > delta ? a->dac[ch] + delta : full;
        else
            a->dac[ch] = a->dac[ch] > delta ? a->dac[ch] - delta : 0;
    }
}

/* With DACs a guard only: the mix stays within +-16,320 and the filter's
 * output within twice that, so no sample reaches it. An
 * AGB's mix goes from -28,560 to 16,320, so a jump from near one end to
 * near the other can reach it. */
static int16_t clamp16(int64_t v)
{
    if (v > INT16_MAX)
        return INT16_MAX;
    if (v < INT16_MIN)
        return INT16_MIN;
    return (int16_t)v;
}

/* One output sample: each channel's mean over the sample times its DAC's
 * gain at the sample's end (SameBoy reads the gain once per sample too,
 * render()), mixed, then filtered. While every DAC is off the DMG mixer is
 * disconnected: silence, with the capacitor held (SameBoy render(), PR
 * #790; Pan Docs' high_pass() with dacs_enabled false); an AGB's never is. */
static void emit(gb_audio_t *a)
{
    int16_t out[2] = {0, 0};
    unsigned ch, side;

    for (side = 0; side < 2u; side++) {
        int64_t sum = 0, in;

        for (ch = 0; ch < 4u; ch++) {
            sum += a->area[ch][side] * (int64_t)dac_gain(a, ch);
            a->area[ch][side] = 0;
        }
        if (a->dacs == 0 && !a->digital)
            continue;
        in = sum * CH_STEP / (int64_t)(CLOCK << 16);
        if (a->highpass) {
            /* Pan Docs: out = in - capacitor; capacitor = in - out x
             * charge. 16.16. */
            int64_t filtered = in * 65536 - a->capacitor[side];

            a->capacitor[side] = in * 65536 - mul_q30(filtered, a->charge);
            in = filtered / 65536;
        }
        out[side] = clamp16(in);
    }
    a->sample(a->user, out[0], out[1]);
}

static void run_units(gb_audio_t *a, uint64_t units)
{
    while (units != 0) {
        uint64_t step = CLOCK - a->pos;

        if (step > units)
            step = units;
        accumulate(a, step);
        a->pos += (uint32_t)step;
        units -= step;
        if (a->pos == CLOCK) {
            a->pos = 0;
            emit(a);
        }
    }
}

int gb_audio_init(gb_audio_t *a, uint32_t rate, gb_audio_sample_fn sample,
                  void *user)
{
    if (rate < GB_AUDIO_MIN_RATE || rate > GB_AUDIO_MAX_RATE || sample == NULL)
        return -1;
    memset(a, 0, sizeof *a);
    a->sample = sample;
    a->user = user;
    a->rate = rate;
    a->highpass = 1;
    return gb_audio_set_clock_rate(a, GB_AUDIO_CLOCK_RATE);
}

int gb_audio_set_clock_rate(gb_audio_t *a, uint32_t clocks_per_second)
{
    if (clocks_per_second / 2u < a->rate
        || clocks_per_second > GB_AUDIO_MAX_CLOCK_RATE)
        return -1;
    if (clocks_per_second == a->clocks)
        return 0;
    /* The sample under way and the DACs' charge are counted in the old
     * rate's units: they start again. */
    a->pos = 0;
    memset(a->area, 0, sizeof a->area);
    memset(a->dac, 0, sizeof a->dac);
    a->clocks = clocks_per_second;
    a->charge = charge_per_sample(a->rate, clocks_per_second);
    return 0;
}

void gb_audio_set_model(gb_audio_t *a, gb_model model)
{
    a->digital = (uint8_t)(model == GB_MODEL_AGB_A);
}

void gb_audio_reset(gb_audio_t *a, uint64_t clock)
{
    a->clock = clock;
    a->pos = 0;
    memset(a->area, 0, sizeof a->area);
    memset(a->dac, 0, sizeof a->dac);
    memset(a->capacitor, 0, sizeof a->capacitor);
    memset(a->level, 0, sizeof a->level);
    memset(a->bias, 0, sizeof a->bias);
    a->nr50 = 0;
    a->nr51 = 0;
    a->dacs = 0;
}

void gb_audio_set_highpass(gb_audio_t *a, int on)
{
    a->highpass = on != 0;
    memset(a->capacitor, 0, sizeof a->capacitor);
}

void gb_audio_set_muted(gb_audio_t *a, uint8_t channels)
{
    a->muted = (uint8_t)(channels & 0x0Fu);
}

void gb_audio_advance(gb_audio_t *a, uint64_t clock)
{
    /* Whole clocks at a time, at most 2^40 per run, so that clocks x rate
     * fits. */
    while (clock > a->clock) {
        uint64_t clocks = clock - a->clock;

        if (clocks > (UINT64_C(1) << 40))
            clocks = UINT64_C(1) << 40;
        run_units(a, clocks * a->rate);
        a->clock += clocks;
    }
}

void gb_audio_change(gb_audio_t *a, uint64_t clock, gb_audio_what what,
                     uint8_t value)
{
    gb_audio_advance(a, clock);
    switch (what) {
    case GB_AUDIO_CH1:
    case GB_AUDIO_CH2:
    case GB_AUDIO_CH3:
    case GB_AUDIO_CH4:
        /* The core sends 0-15, an AGB's bias above it (gb.h); the mask keeps
         * the mix in range whatever a caller sends. */
        a->level[what - GB_AUDIO_CH1] = (uint8_t)(value & 0x0Fu);
        a->bias[what - GB_AUDIO_CH1] = (uint8_t)(value >> 4);
        break;
    case GB_AUDIO_NR50:
        a->nr50 = value;
        break;
    case GB_AUDIO_NR51:
        a->nr51 = value;
        break;
    case GB_AUDIO_DACS:
        /* Reconnecting the DMG mixer: a DAC turned on while every DAC was
         * off starts at full charge, not at 0, since an attack against the
         * held capacitor would be a false pulse (SameBoy GB_apu_write(),
         * reconnect_dac, PR #790). The mask leaves 0 only through an NRx2
         * or NR30 write, the case SameBoy handles; NR52's power-on turns
         * no DAC on. */
        if (a->dacs == 0) {
            unsigned ch;

            for (ch = 0; ch < 4u; ch++)
                if (value & (1u << ch))
                    a->dac[ch] = (uint64_t)a->rate * CLOCK;
        }
        a->dacs = (uint8_t)(value & 0x0Fu);
        break;
    }
}
