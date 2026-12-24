/*
 * The output module (include/gb/gb_audio.h; docs/research/phase-8.md, D20,
 * D27, D28): the DMG mix, each DAC's fade, resampling by area, Pan Docs'
 * high-pass filter and the mixer disconnect, and output that does not
 * depend on how the calls are split; and the channel mutes (docs/research/
 * phase-9.md, D17, D28); and the AGB's digital mix (docs/research/
 * phase-16.md, M2).
 *
 * The reference values are computed here in floating point from the
 * sources' own formulas (Pan Docs, "Audio Details", "Mixer"; SameBoy
 * Core/apu.c, update_sample_internal() and render()), which the module
 * must match in integer arithmetic.
 */
#include "gb/gb_audio.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "gbt.h"

#define MAX_SAMPLES 8192u

/* SameBoy's per-channel step: MAX_CH_AMP / 0xF / 8 (Core/apu.h). */
#define CH_STEP 34

typedef struct capture {
    size_t n;
    int16_t last_left; /* past MAX_SAMPLES too */
    int16_t left[MAX_SAMPLES];
    int16_t right[MAX_SAMPLES];
} capture;

static void on_sample(void *user, int16_t left, int16_t right)
{
    capture *c = user;

    if (c->n < MAX_SAMPLES) {
        c->left[c->n] = left;
        c->right[c->n] = right;
    }
    c->last_left = left;
    c->n++;
}

static capture *capture_new(void)
{
    capture *c = calloc(1, sizeof *c);

    if (c == NULL)
        abort();
    return c;
}

static int near(long a, long b, long tolerance)
{
    return labs(a - b) <= tolerance;
}

/* SameBoy's DAC fade curve (render(), smooth()). */
static double smooth(double x)
{
    return 3 * x * x - 2 * x * x * x;
}

static void test_init_rejects_bad_arguments(gbt_ctx *t)
{
    gb_audio_t a;
    capture *c = capture_new();

    GBT_CHECK(t, gb_audio_init(&a, GB_AUDIO_MIN_RATE - 1u, on_sample, c) == -1);
    GBT_CHECK(t, gb_audio_init(&a, GB_AUDIO_MAX_RATE + 1u, on_sample, c) == -1);
    GBT_CHECK(t, gb_audio_init(&a, 48000u, NULL, c) == -1);
    GBT_CHECK(t, gb_audio_init(&a, 48000u, on_sample, c) == 0);
    free(c);
}

/* With every DAC off the DMG disconnects the mixer (SameBoy render(), PR
 * #790; Pan Docs' high_pass() returns 0 without DACs): silence, even with
 * NR50 and NR51 set and the filter off. */
static void test_silent_with_every_dac_off(gbt_ctx *t)
{
    gb_audio_t a;
    capture *c = capture_new();
    size_t i;
    int quiet = 1;

    gb_audio_init(&a, 48000u, on_sample, c);
    gb_audio_set_highpass(&a, 0);
    gb_audio_change(&a, 0, GB_AUDIO_NR50, 0x77u);
    gb_audio_change(&a, 0, GB_AUDIO_NR51, 0xFFu);
    gb_audio_change(&a, 0, GB_AUDIO_CH1, 3u);
    gb_audio_advance(&a, GB_AUDIO_CLOCK_RATE / 100u + 1u);
    GBT_CHECK(t, c->n == 480u);
    for (i = 0; i < c->n; i++)
        quiet &= c->left[i] == 0 && c->right[i] == 0;
    GBT_CHECK(t, quiet);
    free(c);
}

/* The mix (Pan Docs, "Mixer"; SameBoy update_sample_internal()): a DAC
 * maps level v to 15 - 2v, NR51 routes it to each side and that side's
 * NR50 volume + 1 scales it. At a quarter of the clock rate each sample is
 * four clocks long. */
static void test_mix(gbt_ctx *t)
{
    gb_audio_t a;
    capture *c = capture_new();
    uint64_t clock = 0;

    gb_audio_init(&a, GB_AUDIO_CLOCK_RATE / 4u, on_sample, c);
    gb_audio_set_highpass(&a, 0);
    gb_audio_change(&a, clock, GB_AUDIO_NR50, 0x77u);
    gb_audio_change(&a, clock, GB_AUDIO_NR51, 0x11u);
    gb_audio_change(&a, clock, GB_AUDIO_DACS, 0x01u);
    clock += 1000u; /* past the DAC's attack */
    gb_audio_advance(&a, clock);
    GBT_CHECK(t, c->left[c->n - 1u] == 15 * 8 * CH_STEP);
    GBT_CHECK(t, c->right[c->n - 1u] == 15 * 8 * CH_STEP);

    gb_audio_change(&a, clock, GB_AUDIO_CH1, 15u);
    clock += 4u;
    gb_audio_advance(&a, clock);
    GBT_CHECK(t, c->left[c->n - 1u] == -15 * 8 * CH_STEP);

    gb_audio_change(&a, clock, GB_AUDIO_NR51, 0x01u); /* right only */
    gb_audio_change(&a, clock, GB_AUDIO_NR50, 0x70u); /* left 8, right 1 */
    gb_audio_change(&a, clock, GB_AUDIO_CH1, 4u);
    clock += 4u;
    gb_audio_advance(&a, clock);
    GBT_CHECK(t, c->left[c->n - 1u] == 0);
    GBT_CHECK(t, c->right[c->n - 1u] == 7 * 1 * CH_STEP);

    /* Two channels add up. */
    gb_audio_change(&a, clock, GB_AUDIO_DACS, 0x03u);
    gb_audio_change(&a, clock, GB_AUDIO_NR51, 0x23u);
    gb_audio_change(&a, clock, GB_AUDIO_CH2, 10u);
    clock += 1000u;
    gb_audio_advance(&a, clock);
    GBT_CHECK(t, c->left[c->n - 1u] == -5 * 8 * CH_STEP);
    GBT_CHECK(t, c->right[c->n - 1u] == (7 - 5) * 1 * CH_STEP);
    free(c);
}

/* Each output sample is the mean of the mix over its clocks: a change one
 * clock into a four-clock sample weighs 3/4. */
static void test_resampling_by_area(gbt_ctx *t)
{
    gb_audio_t a;
    capture *c = capture_new();

    gb_audio_init(&a, GB_AUDIO_CLOCK_RATE / 4u, on_sample, c);
    gb_audio_set_highpass(&a, 0);
    gb_audio_change(&a, 0, GB_AUDIO_NR50, 0x77u);
    gb_audio_change(&a, 0, GB_AUDIO_NR51, 0x11u);
    gb_audio_change(&a, 0, GB_AUDIO_DACS, 0x01u);
    gb_audio_change(&a, 0, GB_AUDIO_CH1, 15u);
    gb_audio_change(&a, 1001u, GB_AUDIO_CH1, 0u); /* 1000 is a boundary */
    gb_audio_advance(&a, 1004u);
    GBT_CHECK(t, c->n == 251u);
    GBT_CHECK(t, c->left[249] == -15 * 8 * CH_STEP);
    GBT_CHECK(t, c->left[250] == (-15 + 3 * 15) * 8 * CH_STEP / 4);
    free(c);
}

/* A DAC turned on while another is on charges along SameBoy's curve,
 * CH_STEP x smooth(x), x rising by DAC_ATTACK_SPEED (20,000) per second;
 * turned off it falls by DAC_DECAY_SPEED, holding its last level
 * (render()). CH2's DAC, on and unrouted, keeps the mixer connected. */
static void test_dac_fade(gbt_ctx *t)
{
    gb_audio_t a;
    capture *c = capture_new();
    unsigned k;
    int on_curve = 1, off_curve = 1;

    gb_audio_init(&a, GB_AUDIO_CLOCK_RATE / 4u, on_sample, c);
    gb_audio_set_highpass(&a, 0);
    gb_audio_change(&a, 0, GB_AUDIO_NR50, 0x77u);
    gb_audio_change(&a, 0, GB_AUDIO_NR51, 0x11u);
    gb_audio_change(&a, 0, GB_AUDIO_DACS, 0x02u);
    gb_audio_change(&a, 0, GB_AUDIO_DACS, 0x03u);
    gb_audio_advance(&a, 400u);
    for (k = 0; k < 100u; k++) {
        double x = (k + 1u) * 4.0 * 20000.0 / GB_AUDIO_CLOCK_RATE;
        double gain = CH_STEP * smooth(x > 1 ? 1 : x);
        on_curve &= near(c->left[k], lround(15 * 8 * gain), 1);
    }
    GBT_CHECK(t, on_curve);
    GBT_CHECK(t, c->left[99] == 15 * 8 * CH_STEP);

    /* Off at 400 with CH2's DAC on, so the mixer stays connected. */
    gb_audio_change(&a, 400u, GB_AUDIO_DACS, 0x02u);
    gb_audio_advance(&a, 800u);
    for (k = 0; k < 100u; k++) {
        double x = 1 - (k + 1u) * 4.0 * 20000.0 / GB_AUDIO_CLOCK_RATE;
        double gain = CH_STEP * smooth(x < 0 ? 0 : x);
        off_curve &= near(c->left[100u + k], lround(15 * 8 * gain), 1);
    }
    GBT_CHECK(t, off_curve);
    GBT_CHECK(t, c->left[199] == 0);
    free(c);
}

/* Reconnecting the DMG mixer (SameBoy GB_apu_write(), reconnect_dac, PR
 * #790): a DAC turned on while every DAC is off starts at full charge, so
 * with the filter off its first sample is the full level, and with the
 * filter on, against the capacitor held since the disconnect, there is no
 * pulse. */
static void test_reconnect(gbt_ctx *t)
{
    gb_audio_t a;
    capture *c = capture_new();
    size_t k;
    int small = 1;

    gb_audio_init(&a, GB_AUDIO_CLOCK_RATE / 4u, on_sample, c);
    gb_audio_set_highpass(&a, 0);
    gb_audio_change(&a, 0, GB_AUDIO_NR50, 0x77u);
    gb_audio_change(&a, 0, GB_AUDIO_NR51, 0x11u);
    gb_audio_change(&a, 0, GB_AUDIO_DACS, 0x01u);
    gb_audio_advance(&a, 4u);
    GBT_CHECK(t, c->n == 1u && c->left[0] == 15 * 8 * CH_STEP);

    /* Filter on at 48 kHz: charge the capacitor for a second, disconnect
     * for 10 ms, reconnect. */
    gb_audio_init(&a, 48000u, on_sample, c);
    gb_audio_change(&a, 0, GB_AUDIO_NR50, 0x77u);
    gb_audio_change(&a, 0, GB_AUDIO_NR51, 0x11u);
    gb_audio_change(&a, 0, GB_AUDIO_DACS, 0x01u);
    gb_audio_change(&a, GB_AUDIO_CLOCK_RATE, GB_AUDIO_DACS, 0x00u);
    gb_audio_change(&a, GB_AUDIO_CLOCK_RATE + 41943u, GB_AUDIO_DACS, 0x01u);
    c->n = 0;
    gb_audio_advance(&a, GB_AUDIO_CLOCK_RATE + 2u * 41943u);
    GBT_CHECK(t, c->n > 400u);
    for (k = 0; k < c->n && k < MAX_SAMPLES; k++)
        small &= c->left[k] >= -8 && c->left[k] <= 8;
    GBT_CHECK(t, small);
    free(c);
}

/* D27: a DAC turned on with a level change in the same clock comes out in
 * the same sample as its waveform, whatever order the core reports them. */
static void test_dac_and_level_in_one_sample(gbt_ctx *t)
{
    static const gb_audio_what order[2][2] = {{GB_AUDIO_DACS, GB_AUDIO_CH1},
                                              {GB_AUDIO_CH1, GB_AUDIO_DACS}};
    capture *c[2] = {capture_new(), capture_new()};
    gb_audio_t a;
    unsigned run, i;
    size_t first = 0;

    for (run = 0; run < 2u; run++) {
        gb_audio_init(&a, 48000u, on_sample, c[run]);
        gb_audio_set_highpass(&a, 0);
        gb_audio_change(&a, 0, GB_AUDIO_NR50, 0x77u);
        gb_audio_change(&a, 0, GB_AUDIO_NR51, 0x11u);
        for (i = 0; i < 2u; i++)
            gb_audio_change(&a, 10000u, order[run][i],
                            order[run][i] == GB_AUDIO_DACS ? 0x01u : 2u);
        gb_audio_advance(&a, 20000u);
    }
    GBT_CHECK(t, c[0]->n == c[1]->n);
    GBT_CHECK(t, memcmp(c[0]->left, c[1]->left, sizeof c[0]->left) == 0);
    while (first < c[0]->n && c[0]->left[first] == 0)
        first++;
    /* Sample n covers clocks [n x 4194304 / 48000, (n + 1) x ...). */
    GBT_CHECK(t, first == 10000u * 48000u / GB_AUDIO_CLOCK_RATE);
    free(c[0]);
    free(c[1]);
}

/* A deterministic change stream: a 32-bit LCG (Numerical Recipes). */
typedef struct change {
    uint64_t clock;
    gb_audio_what what;
    uint8_t value;
} change;

static size_t make_changes(change *out, size_t max)
{
    uint32_t seed = 12345u;
    uint64_t clock = 0;
    size_t i;

    for (i = 0; i < max; i++) {
        seed = seed * 1664525u + 1013904223u;
        clock += (seed >> 8) % 400u;
        out[i].clock = clock;
        out[i].what = (gb_audio_what)((seed >> 4) % GB_AUDIO_WHAT_COUNT);
        out[i].value = (uint8_t)(seed >> 24);
        if (out[i].what <= GB_AUDIO_CH4 || out[i].what == GB_AUDIO_DACS)
            out[i].value = (uint8_t)(out[i].value & 0x0Fu);
    }
    return max;
}

/* The output does not depend on how the calls are split: advancing only
 * at the end, at every change, or at every change and halfway between,
 * gives the same samples. */
static void test_split_independence(gbt_ctx *t)
{
    static change changes[2000];
    size_t n = make_changes(changes, GBT_COUNT(changes)), i;
    capture *c[3] = {capture_new(), capture_new(), capture_new()};
    uint64_t end = changes[n - 1u].clock + 1000u, prev = 0;
    gb_audio_t a;
    unsigned run;

    for (run = 0; run < 3u; run++) {
        gb_audio_init(&a, 44100u, on_sample, c[run]);
        prev = 0;
        for (i = 0; i < n; i++) {
            if (run == 2u)
                gb_audio_advance(&a, (prev + changes[i].clock) / 2u);
            if (run >= 1u)
                gb_audio_advance(&a, changes[i].clock);
            gb_audio_change(&a, changes[i].clock, changes[i].what,
                            changes[i].value);
            prev = changes[i].clock;
        }
        gb_audio_advance(&a, end);
    }
    GBT_CHECK(t, c[0]->n > 3000u && c[0]->n <= MAX_SAMPLES);
    for (run = 1; run < 3u; run++) {
        GBT_CHECK(t, c[run]->n == c[0]->n);
        GBT_CHECK(t, memcmp(c[run]->left, c[0]->left, sizeof c[0]->left) == 0);
        GBT_CHECK(t,
                  memcmp(c[run]->right, c[0]->right, sizeof c[0]->right) == 0);
    }
    free(c[0]);
    free(c[1]);
    free(c[2]);
}

/* The filter against Pan Docs' high_pass() ("Audio Details", "Mixer"):
 * out = in - capacitor; capacitor = in - out x charge, with charge =
 * 0.999958 ^ (4194304 / rate), skipped while every DAC is off. The input is
 * the module's own unfiltered output for the same changes. */
static void test_highpass_against_pan_docs(gbt_ctx *t)
{
    static change changes[2000];
    size_t n = make_changes(changes, GBT_COUNT(changes)), i, k;
    capture *raw = capture_new(), *filtered = capture_new();
    uint8_t *dacs = calloc(MAX_SAMPLES, 1);
    uint64_t end = changes[n - 1u].clock + 200000u;
    const uint32_t rate = 32768u;
    const double charge = pow(0.999958, (double)GB_AUDIO_CLOCK_RATE / rate);
    double cap[2] = {0, 0};
    long worst = 0;
    gb_audio_t a;
    uint8_t mask = 0;
    int run;

    if (dacs == NULL)
        abort();
    for (run = 0; run < 2; run++) {
        gb_audio_init(&a, rate, on_sample, run ? filtered : raw);
        gb_audio_set_highpass(&a, run);
        for (i = 0; i < n; i++)
            gb_audio_change(&a, changes[i].clock, changes[i].what,
                            changes[i].value);
        gb_audio_advance(&a, end);
    }
    /* The DAC mask at the end of each sample decides the disconnect. */
    for (i = 0, k = 0; k < raw->n && k < MAX_SAMPLES; k++) {
        uint64_t sample_end = (k + 1u) * (uint64_t)GB_AUDIO_CLOCK_RATE;

        while (i < n && changes[i].clock * rate < sample_end) {
            if (changes[i].what == GB_AUDIO_DACS)
                mask = changes[i].value;
            i++;
        }
        dacs[k] = mask;
    }
    GBT_CHECK(t, raw->n == filtered->n && raw->n > 4000u);
    for (k = 0; k < raw->n && k < MAX_SAMPLES; k++) {
        double in[2] = {raw->left[k], raw->right[k]};
        int16_t got[2] = {filtered->left[k], filtered->right[k]};
        int side;

        for (side = 0; side < 2; side++) {
            double out = 0;

            if (dacs[k]) {
                out = in[side] - cap[side];
                cap[side] = in[side] - out * charge;
            }
            if (labs(got[side] - lround(out)) > worst)
                worst = labs(got[side] - lround(out));
        }
    }
    GBT_CHECK(t, worst <= 1);
    free(dacs);
    free(raw);
    free(filtered);
}

/* gb_audio_reset() forgets everything, even mid-sample: the routing, the
 * levels, the DACs, their charge, the samples' phase, the area and the
 * capacitor. */
static void test_reset(gbt_ctx *t)
{
    gb_audio_t a;
    capture *c = capture_new();

    gb_audio_init(&a, GB_AUDIO_CLOCK_RATE / 4u, on_sample, c);
    gb_audio_change(&a, 0, GB_AUDIO_NR50, 0x77u);
    gb_audio_change(&a, 0, GB_AUDIO_NR51, 0x11u);
    gb_audio_change(&a, 0, GB_AUDIO_DACS, 0x01u);
    gb_audio_change(&a, 0, GB_AUDIO_CH1, 15u);
    gb_audio_advance(&a, 100001u); /* a clock into a sample */

    /* A reconnect at level 0, the filter on and the capacitor empty: the
     * next whole sample is the full level, with nothing of the old one. */
    gb_audio_reset(&a, 0);
    c->n = 0;
    gb_audio_change(&a, 0, GB_AUDIO_NR50, 0x77u);
    gb_audio_change(&a, 0, GB_AUDIO_NR51, 0x11u);
    gb_audio_change(&a, 0, GB_AUDIO_DACS, 0x01u);
    gb_audio_advance(&a, 4u);
    GBT_CHECK(t, c->n == 1u && c->left[0] == 15 * 8 * CH_STEP);

    /* CH1's charge is gone: turned on after CH2, it attacks from 0. */
    gb_audio_reset(&a, 0);
    c->n = 0;
    gb_audio_change(&a, 0, GB_AUDIO_NR50, 0x77u);
    gb_audio_change(&a, 0, GB_AUDIO_NR51, 0x11u);
    gb_audio_change(&a, 0, GB_AUDIO_DACS, 0x02u);
    gb_audio_change(&a, 0, GB_AUDIO_DACS, 0x03u);
    gb_audio_advance(&a, 4u);
    GBT_CHECK(t, c->n == 1u && c->left[0] < 15 * 8 * CH_STEP / 2);

    /* NR50 is back to 0: volume 1. */
    gb_audio_reset(&a, 0);
    c->n = 0;
    gb_audio_change(&a, 0, GB_AUDIO_NR51, 0x11u);
    gb_audio_change(&a, 0, GB_AUDIO_DACS, 0x01u);
    gb_audio_advance(&a, 4u);
    GBT_CHECK(t, c->n == 1u && c->left[0] == 15 * 1 * CH_STEP);

    /* No DAC: disconnected, routed and loud but silent. */
    gb_audio_reset(&a, 0);
    c->n = 0;
    gb_audio_change(&a, 0, GB_AUDIO_NR50, 0x77u);
    gb_audio_change(&a, 0, GB_AUDIO_NR51, 0x11u);
    gb_audio_advance(&a, 4u);
    GBT_CHECK(t, c->n == 1u && c->left[0] == 0);

    /* Nothing routed. */
    gb_audio_reset(&a, 0);
    c->n = 0;
    gb_audio_change(&a, 0, GB_AUDIO_DACS, 0x01u);
    gb_audio_advance(&a, 4u);
    GBT_CHECK(t, c->n == 1u && c->left[0] == 0 && c->right[0] == 0);
    free(c);
}

/* Turning the filter off and on again empties the capacitor: the next
 * sample is the mix itself. */
static void test_highpass_toggle(gbt_ctx *t)
{
    gb_audio_t a;
    capture *c = capture_new();

    gb_audio_init(&a, GB_AUDIO_CLOCK_RATE / 4u, on_sample, c);
    gb_audio_change(&a, 0, GB_AUDIO_NR50, 0x77u);
    gb_audio_change(&a, 0, GB_AUDIO_NR51, 0x11u);
    gb_audio_change(&a, 0, GB_AUDIO_DACS, 0x01u);
    gb_audio_advance(&a, 99996u);
    c->n = 0;
    gb_audio_advance(&a, 100000u);
    GBT_CHECK(t, c->n == 1u && c->left[0] < 15 * 8 * CH_STEP / 2);
    gb_audio_set_highpass(&a, 0);
    gb_audio_set_highpass(&a, 1);
    c->n = 0;
    gb_audio_advance(&a, 100004u);
    GBT_CHECK(t, c->n == 1u && c->left[0] == 15 * 8 * CH_STEP);
    free(c);
}

/* Fed by the core through gb_callbacks.audio, a tone on CH2 gives the same
 * samples whether the module advances after every instruction or after
 * every frame. */
typedef struct feed {
    gb_audio_t audio;
} feed;

static void on_audio(void *user, uint64_t clock, gb_audio_what what,
                     uint8_t value)
{
    feed *f = user;

    gb_audio_change(&f->audio, clock, what, value);
}

static void test_fed_by_the_core(gbt_ctx *t)
{
    /* CH2 at 50% duty, volume 15, period $700, then JR -2 (Pan Docs,
     * "Sound Channel 2"). */
    static const uint8_t program[] = {0x3E, 0x80, 0xE0, 0x16, 0x3E, 0xF0,
                                      0xE0, 0x17, 0x3E, 0x00, 0xE0, 0x18,
                                      0x3E, 0x87, 0xE0, 0x19, 0x18, 0xFE};
    static uint8_t rom[0x8000];
    capture *c[2] = {capture_new(), capture_new()};
    void *memory = malloc(gb_core_size());
    feed *f = malloc(sizeof *f);
    const uint64_t target = 10u * 70224u;
    gb_callbacks cb;
    gb_core_t *gb;
    int run, quiet = 1;
    size_t k, n;

    if (memory == NULL || f == NULL)
        abort();
    memcpy(rom + 0x0100, program, sizeof program);
    for (run = 0; run < 2; run++) {
        memset(&cb, 0, sizeof cb);
        cb.user = f;
        cb.audio = on_audio;
        gb_audio_init(&f->audio, 48000u, on_sample, c[run]);
        if (gb_init(memory, gb_core_size(), GB_MODEL_DMG_B, &gb) != GB_OK)
            abort();
        gb_set_callbacks(gb, &cb);
        if (gb_load_rom(gb, rom, sizeof rom) != GB_OK)
            abort();
        gb_reset(gb);
        while (gb_clock_count(gb) < target) {
            if (run == 0) {
                gb_step(gb);
            } else {
                gb_run_frame(gb);
            }
            gb_audio_advance(&f->audio, gb_clock_count(gb));
        }
    }
    n = c[0]->n < c[1]->n ? c[0]->n : c[1]->n;
    if (n > MAX_SAMPLES)
        n = MAX_SAMPLES;
    GBT_CHECK(t, n >= (size_t)(target * 48000u / GB_AUDIO_CLOCK_RATE));
    GBT_CHECK(t, memcmp(c[0]->left, c[1]->left, n * sizeof(int16_t)) == 0);
    GBT_CHECK(t, memcmp(c[0]->right, c[1]->right, n * sizeof(int16_t)) == 0);
    for (k = 0; k < n; k++)
        quiet &= c[0]->left[k] == 0;
    GBT_CHECK(t, !quiet); /* the tone is heard */

    /* A reset mid-session, the module first (gb_audio.h): the post-boot
     * values come again and the tone is heard again. */
    gb_audio_reset(&f->audio, 0);
    gb_reset(gb);
    c[1]->n = 0;
    while (gb_clock_count(gb) < 2u * 70224u) {
        gb_run_frame(gb);
        gb_audio_advance(&f->audio, gb_clock_count(gb));
    }
    quiet = 1;
    for (k = 0; k < c[1]->n && k < MAX_SAMPLES; k++)
        quiet &= c[1]->left[k] == 0;
    GBT_CHECK(t, c[1]->n > 1500u && !quiet);
    free(memory);
    free(f);
    free(c[0]);
    free(c[1]);
}

/* Feeds the changes to a module with the channels in muted muted, and
 * with the channels in unrouted cleared from every NR51 value: the run
 * that mutes and the run that only reroutes share this one function. */
static void run_changes(capture *c, const change *changes, size_t n,
                        uint8_t muted, uint8_t unrouted, int highpass)
{
    gb_audio_t a;
    size_t i;

    gb_audio_init(&a, 44100u, on_sample, c);
    gb_audio_set_highpass(&a, highpass);
    gb_audio_set_muted(&a, muted);
    for (i = 0; i < n; i++) {
        uint8_t value = changes[i].value;

        if (changes[i].what == GB_AUDIO_NR51)
            value = (uint8_t)(value & ~(unrouted * 0x11u));
        gb_audio_change(&a, changes[i].clock, changes[i].what, value);
    }
    gb_audio_advance(&a, changes[n - 1u].clock + 1000u);
}

/* A muted channel adds nothing to either side, as SameBoy's
 * update_sample() zeroes its stereo sample (Core/apu.c,
 * apu_output.channel_muted), and everything else runs as before: its DAC
 * still counts for the mixer's disconnect and reconnect, the other
 * channels and the filter are untouched. So muting a set of channels
 * gives, sample for sample, what NR51 routing them to neither side gives,
 * for every one of the 16 masks, with and without the filter. */
static void test_mute_is_unrouting(gbt_ctx *t)
{
    static change changes[2000];
    size_t n = make_changes(changes, GBT_COUNT(changes));
    capture *muted = capture_new(), *unrouted = capture_new();
    unsigned mask, highpass;
    int same = 1, differs = 0;

    for (highpass = 0; highpass < 2u; highpass++) {
        for (mask = 0; mask < 16u; mask++) {
            muted->n = 0;
            unrouted->n = 0;
            run_changes(muted, changes, n, (uint8_t)mask, 0, (int)highpass);
            run_changes(unrouted, changes, n, 0, (uint8_t)mask, (int)highpass);
            same &= muted->n == unrouted->n && muted->n <= MAX_SAMPLES;
            same &=
                memcmp(muted->left, unrouted->left, sizeof muted->left) == 0;
            same &=
                memcmp(muted->right, unrouted->right, sizeof muted->right) == 0;
            if (mask != 0u) {
                capture *plain = capture_new();

                run_changes(plain, changes, n, 0, 0, (int)highpass);
                differs |=
                    memcmp(plain->left, muted->left, sizeof plain->left) != 0;
                free(plain);
            }
        }
    }
    GBT_CHECK(t, same);
    GBT_CHECK(t, differs); /* the stream does use the channels */
    free(muted);
    free(unrouted);
}

/* Each bit mutes its own channel (bit 0 CH1 to bit 3 CH4, D17); the high
 * bits mean nothing. CHn alone at level 0, full volume: muted, the sample
 * is 0; with every other bit set it is heard. */
static void test_mute_bits(gbt_ctx *t)
{
    capture *c = capture_new();
    gb_audio_t a;
    unsigned ch;

    for (ch = 0; ch < 4u; ch++) {
        uint8_t bit = (uint8_t)(1u << ch);

        gb_audio_init(&a, GB_AUDIO_CLOCK_RATE / 4u, on_sample, c);
        gb_audio_set_highpass(&a, 0);
        gb_audio_change(&a, 0, GB_AUDIO_NR50, 0x77u);
        gb_audio_change(&a, 0, GB_AUDIO_NR51, (uint8_t)(bit * 0x11u));
        gb_audio_change(&a, 0, GB_AUDIO_DACS, bit);
        gb_audio_set_muted(&a, (uint8_t)(0xF0u | (0x0Fu & ~bit)));
        c->n = 0;
        gb_audio_advance(&a, 4u);
        GBT_CHECK(t, c->n == 1u && c->left[0] == 15 * 8 * CH_STEP
                         && c->right[0] == 15 * 8 * CH_STEP);
        gb_audio_set_muted(&a, bit);
        c->n = 0;
        gb_audio_advance(&a, 8u);
        GBT_CHECK(t, c->n == 1u && c->left[0] == 0 && c->right[0] == 0);
    }
    free(c);
}

/* The mask takes effect from the last clock reached, mid-sample too (the
 * sample is the mean of its two halves), and unmuting brings the channel
 * back. gb_audio_reset() keeps the mask: it is the listener's switch, not
 * part of the mix's state. */
static void test_mute_timing_and_reset(gbt_ctx *t)
{
    capture *c = capture_new();
    gb_audio_t a;

    gb_audio_init(&a, GB_AUDIO_CLOCK_RATE / 4u, on_sample, c);
    gb_audio_set_highpass(&a, 0);
    gb_audio_change(&a, 0, GB_AUDIO_NR50, 0x77u);
    gb_audio_change(&a, 0, GB_AUDIO_NR51, 0x11u);
    gb_audio_change(&a, 0, GB_AUDIO_DACS, 0x01u);
    gb_audio_advance(&a, 2u);
    gb_audio_set_muted(&a, 0x01u);
    gb_audio_advance(&a, 8u);
    GBT_CHECK(t, c->n == 2u && c->left[0] == 15 * 8 * CH_STEP / 2
                     && c->left[1] == 0);
    gb_audio_set_muted(&a, 0);
    gb_audio_advance(&a, 12u);
    GBT_CHECK(t, c->n == 3u && c->left[2] == 15 * 8 * CH_STEP);

    gb_audio_set_muted(&a, 0x01u);
    gb_audio_reset(&a, 0);
    c->n = 0;
    gb_audio_change(&a, 0, GB_AUDIO_NR50, 0x77u);
    gb_audio_change(&a, 0, GB_AUDIO_NR51, 0x11u);
    gb_audio_change(&a, 0, GB_AUDIO_DACS, 0x01u);
    gb_audio_advance(&a, 4u);
    GBT_CHECK(t, c->n == 1u && c->left[0] == 0);
    free(c);
}

/* Muting reaches nothing in the core (D17): the core has no mute state and
 * the module only listens. Run with every channel muted and with none, the
 * core's change stream (FNV-1a over every change) and its whole state at
 * the end are identical, while the tone is heard only unmuted. (Every
 * channel, since CH1's DAC is on after the boot ROM, NR12 = $F3, and
 * would be heard alone.) */
typedef struct listener {
    gb_audio_t audio;
    uint64_t hash;
} listener;

static void on_audio_hashed(void *user, uint64_t clock, gb_audio_what what,
                            uint8_t value)
{
    listener *l = user;
    uint8_t bytes[10];
    unsigned k;

    for (k = 0; k < 8u; k++)
        bytes[k] = (uint8_t)(clock >> (8u * k));
    bytes[8] = (uint8_t)what;
    bytes[9] = value;
    for (k = 0; k < sizeof bytes; k++)
        l->hash = (l->hash ^ bytes[k]) * UINT64_C(0x100000001B3);
    gb_audio_change(&l->audio, clock, what, value);
}

static void test_mute_leaves_the_core_alone(gbt_ctx *t)
{
    /* The tone of test_fed_by_the_core, on CH2. */
    static const uint8_t program[] = {0x3E, 0x80, 0xE0, 0x16, 0x3E, 0xF0,
                                      0xE0, 0x17, 0x3E, 0x00, 0xE0, 0x18,
                                      0x3E, 0x87, 0xE0, 0x19, 0x18, 0xFE};
    static uint8_t rom[0x8000];
    size_t size = gb_core_size();
    uint8_t *memory = malloc(size), *first = malloc(size);
    listener *l = malloc(sizeof *l);
    capture *c[2] = {capture_new(), capture_new()};
    uint64_t hash[2];
    gb_callbacks cb;
    gb_core_t *gb;
    int run, quiet = 1;
    size_t k;

    if (memory == NULL || first == NULL || l == NULL)
        abort();
    memcpy(rom + 0x0100, program, sizeof program);
    for (run = 0; run < 2; run++) {
        memset(&cb, 0, sizeof cb);
        cb.user = l;
        cb.audio = on_audio_hashed;
        l->hash = UINT64_C(0xCBF29CE484222325);
        gb_audio_init(&l->audio, 48000u, on_sample, c[run]);
        gb_audio_set_muted(&l->audio, run == 1 ? 0x0Fu : 0x00u);
        memset(memory, 0, size);
        if (gb_init(memory, size, GB_MODEL_DMG_B, &gb) != GB_OK)
            abort();
        gb_set_callbacks(gb, &cb);
        if (gb_load_rom(gb, rom, sizeof rom) != GB_OK)
            abort();
        gb_reset(gb);
        while (gb_clock_count(gb) < 5u * 70224u) {
            gb_run_frame(gb);
            gb_audio_advance(&l->audio, gb_clock_count(gb));
        }
        hash[run] = l->hash;
        if (run == 0)
            memcpy(first, memory, size);
    }
    GBT_CHECK(t, hash[0] == hash[1]);
    GBT_CHECK(t, memcmp(first, memory, size) == 0);
    for (k = 0; k < c[0]->n && k < MAX_SAMPLES; k++)
        quiet &= c[0]->left[k] == 0;
    GBT_CHECK(t, !quiet); /* heard unmuted */
    quiet = 1;
    for (k = 0; k < c[1]->n && k < MAX_SAMPLES; k++)
        quiet &= c[1]->left[k] == 0;
    GBT_CHECK(t, quiet); /* silent muted */
    free(memory);
    free(first);
    free(l);
    free(c[0]);
    free(c[1]);
}

/* The clock's rate is the model's (docs/research/phase-13.md, D23): an
 * SGB counts 21,477,272 / 5 clocks in a second, so that many clocks are
 * one second of samples, and the filter's charge per sample follows the
 * clocks in a sample, as SameBoy's (GB_set_sample_rate(), Core/apu.c:
 * 2302: pow(0.999958, GB_get_clock_rate(gb) / sample_rate)). A rate
 * below two clocks a sample is refused and changes nothing. */
static void test_clock_rate(gbt_ctx *t)
{
    const uint32_t sgb = 21477272u / 5u, rate = 48000u;
    const double charge = pow(0.999958, (double)sgb / rate);
    capture *c = capture_new();
    gb_audio_t a;
    double cap = 0;
    long worst = 0;
    size_t k;

    gb_audio_init(&a, rate, on_sample, c);
    gb_audio_advance(&a, sgb);
    GBT_CHECK(t, c->n == (size_t)((uint64_t)sgb * rate / GB_AUDIO_CLOCK_RATE));
    GBT_CHECK(t, c->n > rate);

    GBT_CHECK(t, gb_audio_set_clock_rate(&a, 2u * rate - 1u) == -1);
    GBT_CHECK(t, gb_audio_set_clock_rate(&a, sgb) == 0);
    gb_audio_reset(&a, 0);
    c->n = 0;
    /* A constant input: the filter's output decays by the charge. */
    gb_audio_change(&a, 0, GB_AUDIO_NR50, 0x77u);
    gb_audio_change(&a, 0, GB_AUDIO_NR51, 0x11u);
    gb_audio_change(&a, 0, GB_AUDIO_DACS, 0x01u);
    gb_audio_change(&a, 0, GB_AUDIO_CH1, 15u);
    gb_audio_advance(&a, sgb / 8u);
    GBT_CHECK(t, c->n == rate / 8u - 1u || c->n == rate / 8u);
    gb_audio_advance(&a, sgb);
    GBT_CHECK(t, c->n == rate);
    for (k = 0; k < 4000u; k++) {
        double in = -15.0 * 8 * CH_STEP, out = in - cap;

        cap = in - out * charge;
        if (labs(c->left[k] - lround(out)) > worst)
            worst = labs(c->left[k] - lround(out));
    }
    GBT_CHECK(t, worst <= 1);
    /* The DMG's rate again: the same module as a new one. */
    GBT_CHECK(t, gb_audio_set_clock_rate(&a, GB_AUDIO_CLOCK_RATE) == 0);
    gb_audio_reset(&a, 0);
    c->n = 0;
    gb_audio_advance(&a, GB_AUDIO_CLOCK_RATE);
    GBT_CHECK(t, c->n == rate);

    /* A rate whose charge would not fit the arithmetic is refused
     * (review of PR #214, S4), and the highest one accepted is exact. */
    GBT_CHECK(t,
              gb_audio_set_clock_rate(&a, GB_AUDIO_MAX_CLOCK_RATE + 1u) == -1);
    GBT_CHECK(t, gb_audio_set_clock_rate(&a, 0xFFFFFFFFu) == -1);
    GBT_CHECK(t, a.clocks == GB_AUDIO_CLOCK_RATE);
    GBT_CHECK(t, gb_audio_set_clock_rate(&a, GB_AUDIO_MAX_CLOCK_RATE) == 0);
    GBT_CHECK(t, labs((long)a.charge
                      - lround(pow(0.999958, 4.0 * GB_AUDIO_CLOCK_RATE / rate)
                               * 1073741824.0))
                     <= 2);
    /* A change in the middle of a sample starts the sample again: a
     * slower clock still hands over its samples. */
    GBT_CHECK(t, gb_audio_set_clock_rate(&a, sgb) == 0);
    gb_audio_reset(&a, 0);
    gb_audio_advance(&a, 89u);
    GBT_CHECK(t, gb_audio_set_clock_rate(&a, GB_AUDIO_CLOCK_RATE) == 0);
    c->n = 0;
    gb_audio_advance(&a, 89u + GB_AUDIO_CLOCK_RATE);
    GBT_CHECK(t, c->n == rate);
    free(c);
}

/* The AGB's module, its filter off, with NR50 left 8, right 3, four clocks
 * a sample. No DAC is reported on: an AGB has none. */
static void digital(gb_audio_t *a, capture *c, uint8_t nr51)
{
    gb_audio_init(a, GB_AUDIO_CLOCK_RATE / 4u, on_sample, c);
    gb_audio_set_model(a, GB_MODEL_AGB_A);
    gb_audio_set_highpass(a, 0);
    gb_audio_change(a, 0, GB_AUDIO_NR50, 0x72u);
    gb_audio_change(a, 0, GB_AUDIO_NR51, nr51);
}

/* The next sample is left x 8 and right x 3 steps. */
static int plays(gb_audio_t *a, const capture *c, int left, int right)
{
    gb_audio_advance(a, a->clock + 4u);
    return c->left[c->n - 1u] == left * 8 * CH_STEP
           && c->right[c->n - 1u] == right * 3 * CH_STEP;
}

/* The AGB sums the channels as numbers (docs/research/phase-16.md, M2;
 * Pan Docs, "Game Boy Advance audio"; SameBoy update_sample_internal(),
 * Core/apu.c:196-237). Rules 1 and 2: a channel is never absent. One that
 * is silent, and one NR51 connects to no side, both play 0, which is 15,
 * at once and on that side alone; CH3's own silence is 1. */
static void test_agb_no_channel_is_absent(gbt_ctx *t)
{
    capture *c = capture_new();
    gb_audio_t a;

    digital(&a, c, 0x00u);
    GBT_CHECK(t, plays(&a, c, 3 * 15 + 1, 3 * 15 + 1));
    gb_audio_change(&a, 4u, GB_AUDIO_CH1, 0x05u);
    gb_audio_change(&a, 4u, GB_AUDIO_CH3, 0x05u);
    GBT_CHECK(t, plays(&a, c, 3 * 15 + 1, 3 * 15 + 1));
    gb_audio_change(&a, 8u, GB_AUDIO_NR51, 0x10u); /* CH1 left */
    GBT_CHECK(t, plays(&a, c, 3 * 15 + 1 - 10, 3 * 15 + 1));
    gb_audio_change(&a, 12u, GB_AUDIO_NR51, 0x01u); /* CH1 right */
    GBT_CHECK(t, plays(&a, c, 3 * 15 + 1, 3 * 15 + 1 - 10));
    /* The mask of DACs changes nothing: no fade, no disconnected mixer. */
    gb_audio_change(&a, 16u, GB_AUDIO_DACS, 0x0Fu);
    GBT_CHECK(t, plays(&a, c, 3 * 15 + 1, 3 * 15 + 1 - 10));
    gb_audio_change(&a, 20u, GB_AUDIO_DACS, 0x00u);
    GBT_CHECK(t, plays(&a, c, 3 * 15 + 1, 3 * 15 + 1 - 10));
    free(c);
}

/* Rule 3: CH3 comes out inverted, its 0 at -15 and its 15 at 15. */
static void test_agb_ch3_is_inverted(gbt_ctx *t)
{
    capture *c = capture_new();
    gb_audio_t a;

    digital(&a, c, 0x44u);
    GBT_CHECK(t, plays(&a, c, 3 * 15 - 15, 3 * 15 - 15));
    gb_audio_change(&a, 4u, GB_AUDIO_CH3, 0x0Fu);
    GBT_CHECK(t, plays(&a, c, 3 * 15 + 15, 3 * 15 + 15));
    gb_audio_change(&a, 8u, GB_AUDIO_CH3, 0x04u);
    GBT_CHECK(t, plays(&a, c, 3 * 15 - 7, 3 * 15 - 7));
    free(c);
}

/* Rule 4: the volume in a value's high nibble is added as a bias, so a
 * pulse at volume 6 swings by 6 around 15 - 2 x 6; on the connected side
 * alone. A model with DACs ignores the nibble. */
static void test_agb_bias(gbt_ctx *t)
{
    static const gb_audio_what biased[] = {GB_AUDIO_CH1, GB_AUDIO_CH2,
                                           GB_AUDIO_CH4};
    capture *c = capture_new();
    gb_audio_t a;
    unsigned i;

    for (i = 0; i < GBT_COUNT(biased); i++) {
        digital(&a, c, (uint8_t)(0x10u << (biased[i] - GB_AUDIO_CH1)));
        gb_audio_change(&a, 0, biased[i], 0x60u);
        GBT_CHECK(t, plays(&a, c, 2 * 15 + 1 + 9, 3 * 15 + 1));
        gb_audio_change(&a, 4u, biased[i], 0x66u);
        GBT_CHECK(t, plays(&a, c, 2 * 15 + 1 - 3, 3 * 15 + 1));
        gb_audio_change(&a, 8u, biased[i], 0x00u);
        GBT_CHECK(t, plays(&a, c, 3 * 15 + 1, 3 * 15 + 1));
    }
    gb_audio_init(&a, GB_AUDIO_CLOCK_RATE / 4u, on_sample, c);
    gb_audio_set_highpass(&a, 0);
    gb_audio_change(&a, 0, GB_AUDIO_NR50, 0x72u);
    gb_audio_change(&a, 0, GB_AUDIO_NR51, 0x11u);
    gb_audio_change(&a, 0, GB_AUDIO_DACS, 0x01u);
    gb_audio_change(&a, 0, GB_AUDIO_CH1, 0x66u);
    gb_audio_advance(&a, 1000u);
    GBT_CHECK(t, plays(&a, c, 3, 3));
    free(c);
}

/* A muted channel adds nothing, not even its silence (222-224 of the
 * same function), the model outlives a reset, and only the AGB mixes so:
 * every other model has DACs, off here. The loudest mix, which leaves 16
 * bits once the filter follows it, is cut and does not wrap. */
static void test_agb_mute_reset_and_model(gbt_ctx *t)
{
    capture *c = capture_new();
    gb_audio_t a;
    unsigned m;

    digital(&a, c, 0xFFu);
    gb_audio_set_muted(&a, 0x05u);
    GBT_CHECK(t, plays(&a, c, 2 * 15, 2 * 15));
    gb_audio_set_muted(&a, 0x00u);
    gb_audio_change(&a, a.clock, GB_AUDIO_CH1, 0x66u);
    gb_audio_reset(&a, 0); /* its level and its bias go */
    gb_audio_change(&a, 0, GB_AUDIO_NR50, 0x72u);
    gb_audio_change(&a, 0, GB_AUDIO_NR51, 0x11u);
    GBT_CHECK(t, plays(&a, c, 3 * 15 + 1, 3 * 15 + 1));
    for (m = GB_MODEL_DMG_B; m < GB_MODEL_AGB_A; m++) {
        gb_audio_set_model(&a, (gb_model)m);
        GBT_CHECK(t, plays(&a, c, 0, 0));
    }
    gb_audio_set_model(&a, GB_MODEL_AGB_A);
    GBT_CHECK(t, plays(&a, c, 3 * 15 + 1, 3 * 15 + 1));

    digital(&a, c, 0xFFu);
    gb_audio_set_highpass(&a, 1);
    gb_audio_change(&a, 0, GB_AUDIO_NR50, 0x77u);
    gb_audio_change(&a, 0, GB_AUDIO_CH3, 0x0Fu);
    gb_audio_advance(&a, GB_AUDIO_CLOCK_RATE / 8u); /* 60 steps charged */
    for (m = GB_AUDIO_CH1; m <= GB_AUDIO_CH4; m++)
        gb_audio_change(&a, a.clock, (gb_audio_what)m,
                        m == GB_AUDIO_CH3 ? 0x00u : 0xFFu);
    gb_audio_advance(&a, a.clock + 4u);
    GBT_CHECK(t, c->last_left == INT16_MIN);
    free(c);
}

int main(void)
{
    static const gbt_case cases[] = {
        {"init rejects bad arguments", test_init_rejects_bad_arguments},
        {"silent with every DAC off", test_silent_with_every_dac_off},
        {"mix", test_mix},
        {"resampling by area", test_resampling_by_area},
        {"DAC fade", test_dac_fade},
        {"reconnect", test_reconnect},
        {"DAC and level in one sample (D27)", test_dac_and_level_in_one_sample},
        {"split independence", test_split_independence},
        {"high-pass against Pan Docs", test_highpass_against_pan_docs},
        {"reset", test_reset},
        {"high-pass toggle", test_highpass_toggle},
        {"fed by the core", test_fed_by_the_core},
        {"mute is unrouting (D17)", test_mute_is_unrouting},
        {"mute bits (D17)", test_mute_bits},
        {"mute timing and reset (D17)", test_mute_timing_and_reset},
        {"mute leaves the core alone (D17)", test_mute_leaves_the_core_alone},
        {"clock rate (phase 13, D23)", test_clock_rate},
        {"AGB: no channel is absent", test_agb_no_channel_is_absent},
        {"AGB: CH3 is inverted", test_agb_ch3_is_inverted},
        {"AGB: the bias", test_agb_bias},
        {"AGB: mute, reset and model", test_agb_mute_reset_and_model},
    };

    return gbt_run(cases, GBT_COUNT(cases));
}
