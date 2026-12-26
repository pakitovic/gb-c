/*
 * The AGB's APU (docs/research/phase-16.md, M3, "Step 4 as built"): what
 * SameBoy's Core/apu.c (ea667ad7) tells apart from the CGB-D's and E's,
 * and what it does not. The AGB takes neither CGB's set whole: it has the
 * CGB-D's and later's cases, but for the ones SameBoy names the CGB-D and
 * E for (the envelope's wait in double speed, a trigger's phantom duty
 * step) and for CH3's hold on wave RAM, which is its own.
 *
 * So each site of apu.c that asks the model for one of those has a case
 * here that turns red if it asks for the other family, with the CGB-E, or
 * the CGB-C, beside the AGB where the two part. Lines cited are SameBoy's.
 *
 * Each case powers the APU off and on, writes registers as the CPU's
 * write lands them (gb_apu_write()) and puts a count at the cycle it
 * needs itself, as test_cgb_apu.c and test_cgb_apu_ds.c do.
 */
#include "core.h"
#include "gbt.h"

#include <stdlib.h>

#define ROM_SIZE 0x8000u
#define NR10     0x10u
#define NR12     0x12u
#define NR13     0x13u
#define NR14     0x14u
#define NR22     0x17u
#define NR24     0x19u
#define NR30     0x1Au
#define NR32     0x1Cu
#define NR33     0x1Du
#define NR34     0x1Eu
#define NR42     0x21u
#define NR43     0x22u
#define NR44     0x23u
#define NR52     0x26u
#define WAVE     0x30u

typedef struct bench {
    void *memory;
    gb_core_t *gb;
    uint8_t rom[ROM_SIZE];
} bench;

static bench *bench_new(gb_model model, unsigned speed)
{
    bench *b = calloc(1, sizeof *b);

    if (b == NULL)
        abort();
    b->rom[0x0143u] = 0x80u;
    b->memory = malloc(gb_core_size());
    if (b->memory == NULL
        || gb_init(b->memory, gb_core_size(), model, &b->gb) != GB_OK
        || gb_load_rom(b->gb, b->rom, sizeof b->rom) != GB_OK)
        abort();
    gb_reset(b->gb);
    b->gb->cgb.double_speed = (uint8_t)speed;
    b->gb->timer.counter = 0u; /* the APU skips no event as it turns on */
    gb_apu_write(b->gb, NR52, 0x00u);
    gb_apu_write(b->gb, NR52, 0x80u);
    return b;
}

static void bench_free(bench *b)
{
    free(b->memory);
    free(b);
}

static void wr(bench *b, uint8_t reg, uint8_t value)
{
    gb_apu_write(b->gb, reg, value);
}

static void run(bench *b, uint16_t cycles)
{
    b->gb->apu.cycles = cycles;
    gb_apu_run(b->gb);
}

/* Wave RAM $00, $11, ... $FF and CH3 playing at period $700, at full
 * volume, 100 APU cycles after its second read, of sample 2 (byte 1). */
static bench *playing_wave(gb_model model)
{
    bench *b = bench_new(model, 0u);
    unsigned i;

    for (i = 0; i < 16u; i++)
        wr(b, (uint8_t)(WAVE + i), (uint8_t)(i * 0x11u));
    wr(b, NR30, 0x80u);
    wr(b, NR32, 0x20u);
    wr(b, NR33, 0x00u);
    wr(b, NR34, 0x87u);
    run(b, 258u + 256u + 100u);
    return b;
}

/* While CH3 plays, an AGB's CPU never reaches wave RAM: a read gives $FF
 * and a write is ignored (Pan Docs, "Wave pattern RAM"; SameSuite
 * channel_3_wave_ram_locked_write's source; 1214, 1792), on the cycle
 * CH3 reads it too, where a DMG's does reach it. A CGB's reaches the byte
 * CH3 is playing. Once CH3 stops, both reach what they address. */
static void test_wave_ram_locked(gbt_ctx *t)
{
    bench *a = playing_wave(GB_MODEL_AGB_A), *c = playing_wave(GB_MODEL_CGB_E);
    unsigned i;

    for (i = 0; i < 2u; i++) {
        GBT_CHECK(t, a->gb->apu.wave.just_read == i);
        GBT_CHECK(t, gb_apu_read(a->gb, WAVE + 5u) == 0xFFu);
        wr(a, WAVE + 5u, 0xABu);
        GBT_CHECK(t, a->gb->apu.regs[0x25] == 0x55u);
        GBT_CHECK(t, a->gb->apu.regs[0x21] == 0x11u);
        if (i == 0u) /* to the cycle of the third read, sample 3 */
            run(a, (uint16_t)(a->gb->apu.wave.countdown + 1u));
    }
    GBT_CHECK(t, a->gb->apu.wave.index == 3u);
    GBT_CHECK(t, gb_apu_read(c->gb, WAVE + 5u) == 0x11u);
    wr(c, WAVE + 5u, 0xABu);
    GBT_CHECK(t, c->gb->apu.regs[0x21] == 0xABu);
    wr(a, NR30, 0x00u);
    GBT_CHECK(t, gb_apu_read(a->gb, WAVE + 5u) == 0x55u);
    wr(a, WAVE + 5u, 0xABu);
    GBT_CHECK(t, gb_apu_read(a->gb, WAVE + 5u) == 0xABu);
    bench_free(a);
    bench_free(c);
}

/* NR30 turning CH3 off leaves the sample buffer as it is on an AGB, both
 * on the cycle before a read, where every CGB takes the byte the PC
 * selects (2051), and just after one, where the CGB-C and older take the
 * one NR30's address selects (2054). The next trigger plays that byte's
 * high nibble until its first read, so PCM34 shows it. */
static void test_nr30_off_keeps_the_sample(gbt_ctx *t)
{
    static const struct {
        gb_model model;
        uint8_t before_read, after_read;
    } cases[] = {
        {GB_MODEL_AGB_A, 0x7u, 0x7u},
        {GB_MODEL_CGB_E, 0x3u, 0x7u},
        {GB_MODEL_CGB_C, 0x3u, 0xAu},
    };
    unsigned i, k;

    for (i = 0; i < GBT_COUNT(cases); i++) {
        for (k = 0; k < 2u; k++) {
            bench *b = playing_wave(cases[i].model);
            gb_apu_wave *w = &b->gb->apu.wave;
            uint8_t want = k ? cases[i].after_read : cases[i].before_read;

            w->buffer = 0x77u;
            w->just_read = (uint8_t)k;
            w->countdown = k ? 0xFFu : 0u;
            b->gb->cpu.pc = 0x0153u;
            wr(b, NR30, 0x00u);
            wr(b, NR30, 0x80u);
            wr(b, NR34, 0x87u);
            GBT_CHECK(t, (gb_apu_pcm(b->gb, 0x77u) & 0xFu) == want);
            bench_free(b);
        }
    }
}

/* Once its length has stopped CH3 an AGB reads no more: the count stands
 * and the buffer keeps its byte (1081), where a CGB goes on reading the
 * byte the CPU's address bus selects. */
static void test_length_stop_ends_the_reads(gbt_ctx *t)
{
    static const gb_model models[2] = {GB_MODEL_AGB_A, GB_MODEL_CGB_E};
    unsigned i;

    for (i = 0; i < 2u; i++) {
        bench *b = playing_wave(models[i]);
        gb_apu *a = &b->gb->apu;
        uint16_t left;

        a->length[2] = 1u;
        a->length_enabled[2] = 1u;
        a->div_divider = 0u;
        gb_apu_div_event(b->gb);
        GBT_CHECK(t, a->active[2] == 0u && a->wave.buffer == 0x11u);
        left = a->wave.countdown;
        gb_apu_address(b->gb, 0xC00Cu);
        run(b, 100u);
        GBT_CHECK(t, a->wave.countdown == (i == 0u ? left : left - 100u));
        run(b, 400u); /* past the read that was due */
        GBT_CHECK(t, a->wave.buffer == (i == 0u ? 0x11u : 0xCCu));
        GBT_CHECK(t, a->wave.bugged_read == 0u);
        bench_free(b);
    }
}

/* In double speed the frame sequencer's event steps an armed envelope
 * itself, as on the CGB-C; the CGB-D and E leave it for the counter's
 * next step (736-738). */
static void test_envelope_steps_at_once(gbt_ctx *t)
{
    static const struct {
        gb_model model;
        uint8_t pending, volume;
    } cases[] = {
        {GB_MODEL_AGB_A, 0u, 14u},
        {GB_MODEL_CGB_C, 0u, 14u},
        {GB_MODEL_CGB_E, 1u, 15u},
        {GB_MODEL_CGB_D, 1u, 15u},
    };
    unsigned i;

    for (i = 0; i < GBT_COUNT(cases); i++) {
        bench *b = bench_new(cases[i].model, 1u);
        gb_apu *a = &b->gb->apu;

        wr(b, NR22, 0xF1u);
        wr(b, NR24, 0x80u);
        a->square[1].env.clock = 1u;
        gb_apu_div_event(b->gb);
        GBT_CHECK(t, a->env_pending == cases[i].pending);
        GBT_CHECK(t, a->square[1].env.volume == cases[i].volume);
        bench_free(b);
    }
}

/* A trigger steps no duty position on an AGB, from on or from off, and
 * waits no 2 cycles more on the way to period $7FF, where the CGB-D and
 * E do (1945-1964). From off it waits 6 - lf_div cycles, as theirs, in
 * double speed too, where the CGB-C waits 6 + lf_div (1954). */
static void test_trigger_has_no_phantom_step(gbt_ctx *t)
{
    static const struct {
        gb_model model;
        uint8_t phantom, off_wait;
    } cases[] = {
        {GB_MODEL_AGB_A, 0u, 5u},
        {GB_MODEL_CGB_E, 1u, 5u},
        {GB_MODEL_CGB_C, 0u, 7u},
    };
    unsigned i;

    for (i = 0; i < GBT_COUNT(cases); i++) {
        bench *b = bench_new(cases[i].model, 1u);
        gb_apu_square *sq = &b->gb->apu.square[0];
        unsigned phantom = cases[i].phantom;

        GBT_CHECK(t, b->gb->apu.lf_div == 1u);
        wr(b, NR12, 0xF0u);
        wr(b, NR13, 0x00u);
        wr(b, NR14, 0x87u); /* from off, past bit 10: no step on any */
        GBT_CHECK(t, sq->index == 0u && sq->suppressed == 1u);
        GBT_CHECK(t, sq->countdown == 0xFFu * 2u + cases[i].off_wait);
        wr(b, NR14, 0x83u); /* from on, bit 10 cleared */
        GBT_CHECK(t, sq->index == phantom);
        GBT_CHECK(t, sq->suppressed == !phantom);
        GBT_CHECK(t, sq->countdown == 0x4FFu * 2u + 3u);

        wr(b, NR12, 0x00u); /* from off, bit 10 cleared */
        wr(b, NR12, 0xF0u);
        sq->index = 0u;
        sq->countdown = 0x100u;
        wr(b, NR14, 0x83u);
        GBT_CHECK(t, sq->index == phantom);
        GBT_CHECK(t, sq->suppressed == !phantom);

        wr(b, NR12, 0x00u); /* to period $7FF, nothing stepped yet */
        wr(b, NR12, 0xF0u);
        wr(b, NR13, 0xFFu);
        wr(b, NR14, 0x86u);
        sq->suppressed = 1u;
        wr(b, NR14, 0x87u);
        GBT_CHECK(t, sq->countdown == 3u + 2u * phantom);
        bench_free(b);
    }
}

/* H6 (docs/HACKS.md): the NRx4 write that puts the duty position back
 * does so on an AGB with an odd countdown alone, as on the CGB-C; on the
 * CGB-D and E with an even one too (1919-1922). */
static void test_step_back_on_an_odd_count(gbt_ctx *t)
{
    static const struct {
        gb_model model;
        uint8_t countdown, back;
    } cases[] = {
        {GB_MODEL_AGB_A, 7u, 1u},
        {GB_MODEL_AGB_A, 6u, 0u},
        {GB_MODEL_CGB_E, 6u, 1u},
    };
    unsigned i;

    for (i = 0; i < GBT_COUNT(cases); i++) {
        bench *b = bench_new(cases[i].model, 1u);
        gb_apu_square *sq = &b->gb->apu.square[0];

        wr(b, NR12, 0xF0u);
        wr(b, NR13, 0xFCu);
        wr(b, NR14, 0x87u);
        sq->did_tick = 1u;
        sq->countdown = cases[i].countdown;
        sq->index = 3u;
        wr(b, NR14, 0x00u);
#ifdef GB_HACKS
        GBT_CHECK(t, sq->index == 3u - cases[i].back);
#else
        GBT_CHECK(t, sq->index == 3u);
#endif
        bench_free(b);
    }
}

/* What the AGB has with the CGB-D and later, on the pulse channels: NRx2
 * reaches the envelope once, not through $FF first (562); leaving
 * negate mode counts the negate bit NR10 held, not a set one (1859); a
 * trigger's calculation waits the same whatever lf_div is (2003) and its
 * hold is the CGB-E's, 2 cycles longer than the CGB-D's (2019); and an
 * NR10 write with the calculation's timer at 2 gives the countdown the
 * new shift in single speed too (1271-1281). */
static void test_pulse_as_the_cgb_e(gbt_ctx *t)
{
    static const struct {
        gb_model model;
        uint8_t volume, active, reload, hold, calc;
    } cases[] = {
        {GB_MODEL_AGB_A, 15u, 1u, 3u, 4u, 5u},
        {GB_MODEL_CGB_E, 15u, 1u, 3u, 4u, 5u},
        {GB_MODEL_CGB_C, 14u, 0u, 4u, 4u, 1u},
    };
    unsigned i;

    for (i = 0; i < GBT_COUNT(cases); i++) {
        bench *b = bench_new(cases[i].model, 0u);
        gb_apu *a = &b->gb->apu;

        wr(b, NR22, 0x18u);
        wr(b, NR24, 0x87u);
        wr(b, NR22, 0x10u);
        GBT_CHECK(t, a->square[1].env.volume == cases[i].volume);

        wr(b, NR12, 0xF0u);
        wr(b, NR14, 0x80u);
        a->sweep_shadow = 0x400u;
        a->completed_addend = 0x3FFu; /* $800 with the negate bit */
        wr(b, NR10, 0x00u);
        GBT_CHECK(t, a->active[0] == cases[i].active);

        a->active[0] = 0u;
        wr(b, NR10, 0x11u);
        a->lf_div = 0u;
        wr(b, NR14, 0x80u);
        GBT_CHECK(t, a->sweep_reload == cases[i].reload);
        GBT_CHECK(t, a->restart_hold == cases[i].hold);

        a->sweep_reload = 2u;
        a->sweep_calc = 1u;
        wr(b, NR10, 0x15u);
        GBT_CHECK(t, a->sweep_calc == cases[i].calc);
        bench_free(b);
    }
}

/* CH4 playing with its counter at `counter` and its LFSR at `lfsr`, NR43
 * holding `old`, just after a step of the counter if `reloaded`. */
static bench *noise_at(gb_model model, uint8_t old, uint16_t counter,
                       uint16_t lfsr, uint8_t reloaded)
{
    bench *b = bench_new(model, 0u);
    gb_apu_noise *n = &b->gb->apu.noise;

    wr(b, NR42, 0xF0u);
    n->alignment = 0u;
    wr(b, NR44, 0x80u);
    n->delayed_start = 0u;
    b->gb->apu.regs[NR43 - 0x10u] = old;
    n->counter = counter;
    n->lfsr = lfsr;
    n->just_reloaded = reloaded;
    return b;
}

/* An NR43 write on the AGB is the CGB-D's and E's by mechanism: not
 * through $FF first (2209-2231), the count before not ORed in (1470),
 * nor a selection that rose across it clocking the LFSR (2209), and the
 * countdown reloaded with nothing added 2 cycles off a multiple of 4
 * (2202-2204). The maps of one CGB-E's results (H3) and of one CGB-D's
 * (H8) are not its own, and SameBoy's borrowed ones stay out (phase-16.md,
 * Q4): a low pulse with the new bit 7 set steps the LFSR and no more. The
 * selections it passes on the way are its own (test_nr43_passes). */
static void test_nr43(gbt_ctx *t)
{
    static const struct {
        gb_model model;
        uint16_t steady, risen, before, low;
        uint8_t countdown;
    } cases[] = {
        {GB_MODEL_AGB_A, 0x0000u, 0x4000u, 0x4000u, 0x2000u, 8u},
#ifdef GB_HACKS
        {GB_MODEL_CGB_E, 0x0000u, 0x4000u, 0x4000u, 0x0000u, 8u},
#endif
    };
    unsigned i;

    for (i = 0; i < GBT_COUNT(cases); i++) {
        gb_model m = cases[i].model;
        bench *b = noise_at(m, 0x00u, 0x0100u, 0u, 0u);

        wr(b, NR43, 0x10u); /* a steady low: through $FF, bit 8 shows */
        GBT_CHECK(t, b->gb->apu.noise.lfsr == cases[i].steady);
        bench_free(b);
        b = noise_at(m, 0x00u, 0x0082u, 0u, 1u);
        wr(b, NR43, 0x10u); /* one step, the rising edge's */
        GBT_CHECK(t, b->gb->apu.noise.lfsr == cases[i].risen);
        bench_free(b);
        b = noise_at(m, 0x00u, 0x0002u, 0u, 1u);
        wr(b, NR43, 0x11u); /* bit 0 was 1 the count before */
        GBT_CHECK(t, b->gb->apu.noise.lfsr == cases[i].before);
        b->gb->apu.noise.alignment = 6u;
        wr(b, NR43, 0x12u);
        GBT_CHECK(t, b->gb->apu.noise.countdown == cases[i].countdown);
        bench_free(b);
        b = noise_at(m, 0x50u, 0x2000u, 0x4001u, 0u);
        wr(b, NR43, 0x80u);
        GBT_CHECK(t, b->gb->apu.noise.lfsr == cases[i].low);
        bench_free(b);
    }
}

/* With bit 7 of the new value clear, an AGB's select reaches it bit by
 * bit: bit 5 of NR43 first, then bit 4, then the rest (SameBoy,
 * 1495-1527). A counter bit that rises anywhere on the way steps the LFSR,
 * once however often it does. A CGB-E sees one selection on the way, the
 * old one with the new bit 7. With the new bit 7 set the AGB keeps the
 * CGB's (phase-16.md, Q4). */
static void test_nr43_passes(gbt_ctx *t)
{
    static const struct {
        uint8_t old, value;
        uint16_t counter, agb, cgb;
    } cases[] = {
        {0x00u, 0x30u, 0x0004u, 0x4000u, 0u},      /* 0, 2, 3, 3 */
        {0x00u, 0x50u, 0x0002u, 0x4000u, 0u},      /* 0, 0, 1, 5 */
        {0x55u, 0x33u, 0x0080u, 0x4000u, 0u},      /* 5, 7, 7, 3 */
        {0x00u, 0x70u, 0x0009u, 0x4000u, 0u},      /* high, low, high, low */
        {0x00u, 0x70u, 0x0081u, 0x4000u, 0u},      /* high, low, low, high */
        {0x00u, 0x70u, 0x0084u, 0x4000u, 0x4000u}, /* rises twice */
        {0x00u, 0x70u, 0x0005u, 0u, 0u},           /* only falls */
        {0x00u, 0x30u, 0x0002u, 0u, 0u},           /* 1 is not passed */
        {0x00u, 0x70u, 0x0072u, 0u, 0u},           /* nor 1, 4, 5 and 6 */
        {0x10u, 0x20u, 0x0008u, 0x4000u, 0u},      /* 1, 3, 2, 2 */
        {0x80u, 0x30u, 0x0400u, 0x4000u, 0u},      /* 8, 10, 11, 3 */
        {0x80u, 0x30u, 0x0800u, 0x4000u, 0u},
        {0x00u, 0xB0u, 0x0004u, 0u, 0u}, /* bit 7 set: 0, 8, 11 */
    };
    unsigned i;

    for (i = 0; i < GBT_COUNT(cases); i++) {
        bench *a =
            noise_at(GB_MODEL_AGB_A, cases[i].old, cases[i].counter, 0u, 0u);
        bench *c =
            noise_at(GB_MODEL_CGB_E, cases[i].old, cases[i].counter, 0u, 0u);

        wr(a, NR43, cases[i].value);
        wr(c, NR43, cases[i].value);
        GBT_CHECK(t, a->gb->apu.noise.lfsr == cases[i].agb);
        GBT_CHECK(t, c->gb->apu.noise.lfsr == cases[i].cgb);
        bench_free(a);
        bench_free(c);
    }
}

/* A DIV-APU event with every envelope's step armed. */
static void envelope_step(bench *b)
{
    b->gb->apu.square[0].env.clock = 1u;
    b->gb->apu.square[1].env.clock = 1u;
    b->gb->apu.noise.env.clock = 1u;
    gb_apu_div_event(b->gb);
}

static uint8_t mixer(const bench *b, gb_audio_what what)
{
    return gb_mixer_value(b->gb, what);
}

/* What the mixer sees (docs/research/phase-16.md, M2): on an AGB the value
 * of CH1, CH2 and CH4 carries in its high nibble the channel's volume while
 * it is active, SameBoy's bias (agb_bias_for_channel(), 176-192), from the
 * trigger on, before the first duty step feeds a level (463-469), through
 * each envelope step and until the channel stops. CH3 has none, and no
 * CGB's value has. */
static void test_mixer_bias(gbt_ctx *t)
{
    static const struct {
        uint8_t nrx2, nrx4;
        gb_audio_what what;
    } ch[] = {{NR12, NR14, GB_AUDIO_CH1},
              {NR22, NR24, GB_AUDIO_CH2},
              {NR42, NR44, GB_AUDIO_CH4}};
    bench *b;
    unsigned i;

    for (i = 0; i < GBT_COUNT(ch); i++) {
        b = bench_new(GB_MODEL_AGB_A, 0u);
        wr(b, ch[i].nrx2, 0x91u); /* volume 9, down, pace 1 */
        GBT_CHECK(t, mixer(b, ch[i].what) == 0x00u);
        wr(b, ch[i].nrx4, 0x80u);
        GBT_CHECK(t, mixer(b, ch[i].what) == 0x90u);
        /* The step comes with the level still 0, unfed or low. */
        envelope_step(b);
        GBT_CHECK(t, mixer(b, ch[i].what) == 0x80u);
        wr(b, ch[i].nrx2, 0x00u);
        GBT_CHECK(t, mixer(b, ch[i].what) == 0x00u);
        bench_free(b);

        b = bench_new(GB_MODEL_CGB_E, 0u);
        wr(b, ch[i].nrx2, 0x91u);
        wr(b, ch[i].nrx4, 0x80u);
        GBT_CHECK(t, mixer(b, ch[i].what) == 0x00u);
        bench_free(b);
    }
    b = playing_wave(GB_MODEL_AGB_A);
    b->gb->apu.square[0].env.volume = 7u; /* no other channel's */
    GBT_CHECK(t, mixer(b, GB_AUDIO_CH3) == 0x01u);
    wr(b, NR52, 0x00u);
    GBT_CHECK(t, mixer(b, GB_AUDIO_CH3) == 0x00u);
    bench_free(b);
}

/* CH1 just after duty 0's one high step, its volume counter at `volume`. */
static bench *high_pulse(gb_model model, uint8_t volume)
{
    bench *b = bench_new(model, 0u);

    wr(b, NR12, 0xA0u);
    wr(b, NR14, 0x87u);
    b->gb->apu.square[0].env.volume = volume;
    b->gb->apu.square[0].index = 6u;
    b->gb->apu.square[0].countdown = 0u;
    run(b, 1u);
    return b;
}

/* The bias is the AGB's alone, beside a high level too, and it is a nibble
 * as the level is: a step up from 15 leaves the core's counter at 16, as
 * SameBoy's (tick_square_envelope(), 599-609), which is 0 in 4 bits. */
static void test_mixer_values_are_nibbles(gbt_ctx *t)
{
    static const struct {
        gb_model model;
        uint8_t volume, value;
    } cases[] = {{GB_MODEL_AGB_A, 10u, 0xAAu},
                 {GB_MODEL_CGB_E, 10u, 0x0Au},
                 {GB_MODEL_AGB_A, 16u, 0x00u},
                 {GB_MODEL_AGB_A, 0xFFu, 0xFFu}};
    unsigned i;

    for (i = 0; i < GBT_COUNT(cases); i++) {
        bench *b = high_pulse(cases[i].model, cases[i].volume);

        GBT_CHECK(t, mixer(b, GB_AUDIO_CH1) == cases[i].value);
        bench_free(b);
    }
}

/* A level beside its bias, and the values a reset reports: the post-boot
 * state has CH1 active at volume 0. */
static void test_mixer_level_and_bias(gbt_ctx *t)
{
    bench *b = high_pulse(GB_MODEL_AGB_A, 10u);

    GBT_CHECK(t, mixer(b, GB_AUDIO_CH1) == 0xAAu);
    /* A load reports from the state it finds (gb.h). */
    b->gb->apu.reported[GB_AUDIO_CH1] = 0u;
    gb_apu_report_all(b->gb);
    GBT_CHECK(t, mixer(b, GB_AUDIO_CH1) == 0xAAu);
    wr(b, NR52, 0x00u);
    GBT_CHECK(t, mixer(b, GB_AUDIO_CH1) == 0x00u);
    bench_free(b);
}

/* An AGB has no DAC to turn off (GB_apu_is_DAC_enabled(), 148-155): the
 * mask is always full, and a channel stopped by its DAC bits plays 0,
 * where a CGB's holds its last level. */
static void test_mixer_has_no_dacs(gbt_ctx *t)
{
    static const struct {
        gb_model model;
        uint8_t mask, level;
    } cases[] = {{GB_MODEL_AGB_A, 0x0Fu, 0x0u}, {GB_MODEL_CGB_E, 0x00u, 0x1u}};
    unsigned i;

    for (i = 0; i < GBT_COUNT(cases); i++) {
        bench *b = playing_wave(cases[i].model);

        GBT_CHECK(t, mixer(b, GB_AUDIO_CH3) == 0x01u);
        wr(b, NR30, 0x00u);
        GBT_CHECK(t, mixer(b, GB_AUDIO_DACS) == cases[i].mask);
        GBT_CHECK(t, mixer(b, GB_AUDIO_CH3) == cases[i].level);
        wr(b, NR52, 0x00u);
        GBT_CHECK(t, mixer(b, GB_AUDIO_DACS) == cases[i].mask);
        bench_free(b);
    }
}

int main(void)
{
    static const gbt_case cases[] = {
        {"wave_ram_locked", test_wave_ram_locked},
        {"nr30_off_keeps_the_sample", test_nr30_off_keeps_the_sample},
        {"length_stop_ends_the_reads", test_length_stop_ends_the_reads},
        {"envelope_steps_at_once", test_envelope_steps_at_once},
        {"trigger_has_no_phantom_step", test_trigger_has_no_phantom_step},
        {"step_back_on_an_odd_count", test_step_back_on_an_odd_count},
        {"pulse_as_the_cgb_e", test_pulse_as_the_cgb_e},
        {"nr43", test_nr43},
        {"nr43_passes", test_nr43_passes},
        {"mixer_bias", test_mixer_bias},
        {"mixer_values_are_nibbles", test_mixer_values_are_nibbles},
        {"mixer_level_and_bias", test_mixer_level_and_bias},
        {"mixer_has_no_dacs", test_mixer_has_no_dacs},
    };

    return gbt_run(cases, GBT_COUNT(cases));
}
