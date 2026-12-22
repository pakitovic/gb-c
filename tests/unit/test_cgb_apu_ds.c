/*
 * The CGB-E's APU in double speed (docs/research/phase-15.md, M11, "Step
 * 14 as built"): the cases of SameBoy's Core/apu.c (ea667ad7) that only
 * double speed reaches. There an M-cycle is one APU cycle, so a write
 * lands on either half of the 1 MiHz period (lf_div) and on any of CH4's
 * four alignments, and the frame sequencer's envelope step waits for the
 * counter's next step.
 *
 * Each case powers the APU off and on and writes registers as the CPU's
 * write lands them (gb_apu_write()); where a case needs the APU on a
 * given cycle it puts the count there itself, as test_cgb_apu.c does.
 * The ROMs of the gate reach those cycles: SameSuite's channel_4_align
 * and channel_1_freq_change_timing-cgbDE, docboy's double_speed/apu and
 * the "-ds" audio comparisons (tests/sameboy-compare/cgb.cmake).
 */
#include "core.h"
#include "gbt.h"

#include <stdlib.h>
#include <string.h>

#define ROM_SIZE 0x8000u
#define NR10     0x10u
#define NR12     0x12u
#define NR13     0x13u
#define NR14     0x14u
#define NR22     0x17u
#define NR24     0x19u
#define NR42     0x21u
#define NR43     0x22u
#define NR44     0x23u
#define NR52     0x26u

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
    /* With counter bit 12 clear the APU skips no event as it turns on
     * (GB_apu_init(), 1171-1175). */
    b->gb->timer.counter = 0u;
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

/* CH2 playing at volume 15 with its envelope's step armed, pace 1 down,
 * as the secondary event leaves it (GB_apu_div_secondary_event()). */
static bench *armed(gb_model model, unsigned speed)
{
    bench *b = bench_new(model, speed);

    wr(b, NR22, 0xF1u);
    wr(b, NR24, 0x80u);
    b->gb->apu.square[1].env.clock = 1u;
    return b;
}

/* In double speed a CGB-D's and E's frame sequencer leaves the armed
 * envelopes' step for the counter's next step, an M-cycle later
 * (GB_apu_div_event(), 736-738; timers_run(), timing.c:318-321); in
 * single speed, and on a DMG, the event steps them itself. */
static void test_envelope_step_waits(gbt_ctx *t)
{
    bench *b = armed(GB_MODEL_CGB_E, 1u);
    gb_apu *a = &b->gb->apu;

    gb_apu_div_event(b->gb);
    GBT_CHECK(t, a->env_pending == 1u && a->square[1].env.volume == 15u);
    GBT_CHECK(t, a->square[1].env.clock == 1u);
    gb_timer_m_cycle(b->gb);
    GBT_CHECK(t, a->env_pending == 0u && a->square[1].env.volume == 14u);
    GBT_CHECK(t, a->square[1].env.clock == 0u);
    gb_timer_m_cycle(b->gb);
    GBT_CHECK(t, a->square[1].env.volume == 14u);
    bench_free(b);

    /* The counter's own step that makes the event leaves it pending
     * too: the step after it runs it, not that one. */
    b = armed(GB_MODEL_CGB_E, 1u);
    a = &b->gb->apu;
    b->gb->timer.counter = 0x3FFCu; /* bit 13 falls on the next step */
    gb_timer_m_cycle(b->gb);
    GBT_CHECK(t, a->env_pending == 1u && a->square[1].env.volume == 15u);
    gb_timer_m_cycle(b->gb);
    GBT_CHECK(t, a->env_pending == 0u && a->square[1].env.volume == 14u);
    bench_free(b);

    /* With the APU off, as only a loaded state can hold it, the step
     * is dropped (GB_apu_delayed_envelope_tick(), 689). */
    b = armed(GB_MODEL_CGB_E, 1u);
    a = &b->gb->apu;
    a->env_pending = 1u;
    a->enabled = 0u;
    gb_timer_m_cycle(b->gb);
    GBT_CHECK(t, a->env_pending == 0u && a->square[1].env.volume == 15u);
    bench_free(b);

    b = armed(GB_MODEL_CGB_E, 0u);
    gb_apu_div_event(b->gb);
    GBT_CHECK(t, b->gb->apu.env_pending == 0u);
    GBT_CHECK(t, b->gb->apu.square[1].env.volume == 14u);
    bench_free(b);

    b = armed(GB_MODEL_DMG_B, 0u);
    gb_apu_div_event(b->gb);
    GBT_CHECK(t, b->gb->apu.env_pending == 0u);
    GBT_CHECK(t, b->gb->apu.square[1].env.volume == 14u);
    bench_free(b);
}

/* The first event is skipped when the APU turns on with the bit that
 * makes the events set: counter bit 12, and 13 in double speed
 * (GB_apu_init(), 1171-1175; Pan Docs, "DIV-APU"). Gambatte's
 * sound/ch2_late_reset_nr52_ds_1a. */
static void test_power_on_reads_the_event_bit(gbt_ctx *t)
{
    unsigned speed, bit;

    for (speed = 0; speed < 2u; speed++) {
        for (bit = 12u; bit < 14u; bit++) {
            bench *b = bench_new(GB_MODEL_CGB_E, speed);

            wr(b, NR52, 0x00u);
            b->gb->timer.counter = (uint16_t)(1u << bit);
            wr(b, NR52, 0x80u);
            GBT_CHECK(t,
                      b->gb->apu.div_divider == (bit == 12u + speed ? 1u : 0u));
            bench_free(b);
        }
    }
}

/* A DIV write starts the counter's steps over (memory.c:1583-1589), so
 * a step left pending comes after the second step that follows it, not
 * the first. */
static void test_envelope_step_after_div_write(gbt_ctx *t)
{
    bench *b = armed(GB_MODEL_CGB_E, 1u);
    gb_apu *a = &b->gb->apu;

    gb_apu_div_event(b->gb);
    gb_timer_write(b->gb, 0x04u, 0x00u);
    GBT_CHECK(t, a->env_pending == 2u);
    gb_timer_m_cycle(b->gb);
    GBT_CHECK(t, a->env_pending == 1u && a->square[1].env.volume == 15u);
    gb_timer_m_cycle(b->gb);
    GBT_CHECK(t, a->env_pending == 0u && a->square[1].env.volume == 14u);
    /* With none pending the write leaves none. */
    gb_timer_write(b->gb, 0x04u, 0x00u);
    GBT_CHECK(t, a->env_pending == 0u);
    bench_free(b);
}

/* Turning the APU off drops the pending step with the rest of its state
 * (NR52, 1835-1841), and the state keeps it: a save between the event
 * and the counter's step brings it back. */
static void test_envelope_step_pending_state(gbt_ctx *t)
{
    bench *b = armed(GB_MODEL_CGB_E, 1u), *c = bench_new(GB_MODEL_CGB_E, 0u);
    size_t size = gb_state_size(b->gb);
    uint8_t *s = malloc(size);

    if (s == NULL)
        abort();
    gb_apu_div_event(b->gb);
    b->gb->apu.square[0].did_tick = 1u;
    GBT_CHECK(t, gb_save_state(b->gb, s, size) == GB_OK);
    GBT_CHECK(t, gb_load_state(c->gb, s, size) == GB_OK);
    GBT_CHECK(t, c->gb->apu.env_pending == 1u);
    GBT_CHECK(t, c->gb->apu.square[0].did_tick == 1u);
    GBT_CHECK(t, c->gb->apu.square[1].did_tick == 0u);
    gb_timer_m_cycle(c->gb);
    GBT_CHECK(t, c->gb->apu.square[1].env.volume == 14u);

    wr(b, NR52, 0x00u);
    GBT_CHECK(t, b->gb->apu.env_pending == 0u);
    wr(b, NR52, 0x80u);
    gb_timer_m_cycle(b->gb);
    GBT_CHECK(t, b->gb->apu.env_pending == 0u);
    free(s);
    bench_free(b);
    bench_free(c);
}

/* An NR10 write that gives a shift where there was none, on the odd half
 * of the 1 MiHz period (lf_div 0), takes a cycle off a calculation's
 * countdown above 1 (nr10_write_glitch(), 1282-1288). */
static void test_nr10_on_the_odd_cycle(gbt_ctx *t)
{
    static const struct {
        uint8_t lf_div, calc, old, value, left;
    } cases[] = {
        {0u, 3u, 0x00u, 0x01u, 2u}, /* the case */
        {1u, 3u, 0x00u, 0x01u, 3u}, /* the even half */
        {0u, 1u, 0x00u, 0x01u, 1u}, /* nothing above 1 to take */
        {0u, 3u, 0x02u, 0x01u, 3u}, /* a shift already */
        {0u, 3u, 0x00u, 0x10u, 3u}, /* no shift written */
    };
    unsigned i;

    for (i = 0; i < GBT_COUNT(cases); i++) {
        bench *b = bench_new(GB_MODEL_CGB_E, 1u);
        gb_apu *a = &b->gb->apu;

        wr(b, NR10, cases[i].old);
        a->lf_div = cases[i].lf_div;
        a->sweep_calc = cases[i].calc;
        wr(b, NR10, cases[i].value);
        GBT_CHECK(t, a->sweep_calc == cases[i].left);
        bench_free(b);
    }
}

/* CH4's start on each alignment of its 2 MiHz clock
 * (prepare_noise_start(), 1348-1371): the countdown to the first step
 * is 6 with divisor 0 and 4 a divisor more, and on an odd alignment it
 * loses or gains what the table says. With divisor 0, a start on
 * alignment 3 of a playing channel leaves the LFSR $0055 (1428-1432):
 * H7 (docs/HACKS.md), and 0 without GB_HACKS. */
static void test_noise_start_alignment(gbt_ctx *t)
{
    static const struct {
        uint8_t nr43, alignment, active, background, countdown;
        uint16_t lfsr;
    } cases[] = {
        /* Divisor 0: a cycle less once the counter has run in the
         * background, a cycle more before. */
        {0x00u, 1u, 0u, 0u, 7u, 0x0000u},
        {0x00u, 3u, 0u, 0u, 7u, 0x0000u},
        {0x00u, 1u, 1u, 1u, 5u, 0x0000u},
        {0x00u, 3u, 1u, 1u, 5u, 0x0055u},
        {0x00u, 3u, 0u, 1u, 5u, 0x0000u},
        /* Divisor 2, 14: 1 less on alignment 1, 3 less on alignment 3. */
        {0x02u, 1u, 0u, 0u, 13u, 0x0000u},
        {0x02u, 3u, 0u, 0u, 11u, 0x0000u},
        {0x02u, 3u, 1u, 1u, 11u, 0x0000u},
        /* Divisor 1, 10: playing, 5 less on alignment 1; stopped, 1
         * more on alignment 3. */
        {0x01u, 1u, 0u, 0u, 9u, 0x0000u},
        {0x01u, 1u, 1u, 1u, 5u, 0x0000u},
        {0x01u, 3u, 0u, 0u, 11u, 0x0000u},
        {0x01u, 3u, 1u, 1u, 7u, 0x0000u},
        /* The even alignments, as single speed has them. */
        {0x02u, 0u, 0u, 0u, 10u, 0x0000u},
        {0x02u, 2u, 0u, 0u, 12u, 0x0000u},
        {0x00u, 0u, 1u, 1u, 6u, 0x0000u},
    };
    unsigned i;

    for (i = 0; i < GBT_COUNT(cases); i++) {
        bench *b = bench_new(GB_MODEL_CGB_E, 1u);
        gb_apu *a = &b->gb->apu;

        wr(b, NR42, 0xF0u);
        wr(b, NR43, cases[i].nr43);
        a->active[3] = cases[i].active;
        a->noise.background = cases[i].background;
        a->noise.alignment = cases[i].alignment;
        a->noise.countdown = 9u;
        wr(b, NR44, 0x80u);
        GBT_CHECK(t, a->noise.countdown == cases[i].countdown);
#ifdef GB_HACKS
        GBT_CHECK(t, a->noise.lfsr == cases[i].lfsr);
#else
        GBT_CHECK(t, a->noise.lfsr == 0x0000u);
#endif
        bench_free(b);
    }
}

/* A start that finds the counter a cycle from its step, which only an
 * odd count leaves, steps it now with a divisor above 1 (1317-1320);
 * and with the DAC off the 4 cycles of the background's wait are added
 * on alignment 0 alone (1400-1404). */
static void test_noise_start_counter(gbt_ctx *t)
{
    bench *b = bench_new(GB_MODEL_CGB_E, 1u);
    gb_apu_noise *n = &b->gb->apu.noise;

    wr(b, NR42, 0xF0u);
    wr(b, NR43, 0x02u);
    n->counter = 0x0005u;
    n->countdown = 1u;
    n->alignment = 1u;
    wr(b, NR44, 0x80u);
    GBT_CHECK(t, n->counter == 0x0006u && n->countdown == 13u);
    wr(b, NR43, 0x01u);
    n->countdown = 1u;
    n->alignment = 1u;
    wr(b, NR44, 0x80u);
    GBT_CHECK(t, n->counter == 0x0006u);

    wr(b, NR42, 0x00u); /* the DAC off: CH4 stops */
    wr(b, NR43, 0x02u);
    n->countdown = 9u;
    n->alignment = 0u;
    wr(b, NR44, 0x80u);
    GBT_CHECK(t, n->countdown == 14u);
    n->countdown = 9u;
    n->alignment = 1u;
    wr(b, NR44, 0x80u);
    GBT_CHECK(t, n->countdown == 13u);
    bench_free(b);
}

/* While the sweep is busy SameBoy runs the APU at every advance (898),
 * an M-cycle: 1 APU cycle in double speed. So a run of 2 lets the
 * trigger's hold end on its first cycle and the calculation, which lands
 * on the second, take CH1's period (642-656); in single speed both come
 * in one step, and the hold still covers the calculation. */
static void test_sweep_steps(gbt_ctx *t)
{
    unsigned ds;

    for (ds = 0; ds < 2u; ds++) {
        bench *b = bench_new(GB_MODEL_CGB_E, 1u);
        gb_apu *apu = &b->gb->apu;

        b->gb->cgb.double_speed = (uint8_t)ds;
        wr(b, NR10, 0x11u);
        wr(b, NR12, 0xF0u);
        wr(b, NR13, 0x23u);
        wr(b, NR14, 0x81u);
        apu->lf_div = 0u;
        apu->sweep_reload = 0u;
        apu->sweep_calc = 1u;
        apu->restart_hold = 1u;
        apu->sweep_shadow = 0u;
        apu->cycles = 2u;
        gb_apu_run(b->gb);
        GBT_CHECK(t, apu->sweep_calc == 0u && apu->restart_hold == 0u);
        GBT_CHECK(t, apu->sweep_shadow == (ds ? 0x123u : 0u));
        bench_free(b);
    }
}

/* H6 (docs/HACKS.md): on the CGB-D and E, and on the CGB-C with an odd
 * countdown (1922), an NR14 or NR24 write with no trigger that takes a playing
 * channel's period from $7xx to below $700 within an APU cycle of a duty step,
 * with a step since the trigger, puts the duty position back one (SameBoy,
 * 1913-1929). Without GB_HACKS no write moves the position. */
static void test_nrx4_step_back(gbt_ctx *t)
{
    static const struct {
        gb_model model;
        uint8_t did_tick, nr14, value, steps;
        uint16_t countdown;
        uint8_t back;
    } cases[] = {
        {GB_MODEL_CGB_E, 1u, 0x87u, 0x00u, 0u, 7u, 1u},     /* the case */
        {GB_MODEL_CGB_E, 1u, 0x87u, 0x06u, 0u, 6u, 1u},     /* a cycle later */
        {GB_MODEL_CGB_E, 1u, 0x87u, 0x00u, 0u, 5u, 0u},     /* two later */
        {GB_MODEL_CGB_E, 0u, 0x87u, 0x00u, 0u, 7u, 0u},     /* no step yet */
        {GB_MODEL_CGB_E, 1u, 0x87u, 0x07u, 0u, 7u, 0u},     /* still $7xx */
        {GB_MODEL_CGB_E, 1u, 0x86u, 0x00u, 0u, 0x207u, 0u}, /* from $6xx */
        {GB_MODEL_CGB_C, 1u, 0x87u, 0x00u, 0u, 7u, 1u},     /* the C, odd */
        {GB_MODEL_CGB_C, 1u, 0x87u, 0x00u, 0u, 6u, 0u},     /* and even */
        {GB_MODEL_DMG_B, 1u, 0x87u, 0x00u, 0u, 7u, 0u},     /* a DMG */
    };
    unsigned i;

    for (i = 0; i < GBT_COUNT(cases); i++) {
        bench *b = bench_new(cases[i].model, 1u);
        gb_apu_square *sq = &b->gb->apu.square[0];

        b->gb->cgb.double_speed = (uint8_t)gb_is_cgb(b->gb);
        wr(b, NR12, 0xF0u);
        wr(b, NR13, 0xFCu);
        wr(b, NR14, cases[i].nr14);
        GBT_CHECK(t, sq->did_tick == 0u);
        sq->did_tick = cases[i].did_tick;
        sq->countdown = cases[i].countdown;
        sq->just_reloaded = 0u;
        sq->index = 3u;
        wr(b, NR14, cases[i].value);
#ifdef GB_HACKS
        GBT_CHECK(t, sq->index == 3u - cases[i].back);
#else
        GBT_CHECK(t, sq->index == 3u);
#endif
        bench_free(b);
    }
}

/* The flag H6 reads: set by a duty step, cleared by a trigger, with the
 * hacks or without (the state holds it either way). A stopped channel's
 * NR14 write moves nothing. */
static void test_did_tick(gbt_ctx *t)
{
    bench *b = bench_new(GB_MODEL_CGB_E, 1u);
    gb_apu_square *sq = &b->gb->apu.square[0];
    unsigned i;

    wr(b, NR12, 0xF0u);
    wr(b, NR13, 0xFCu);
    wr(b, NR14, 0x87u);
    GBT_CHECK(t, sq->did_tick == 0u);
    for (i = 0; i < 16u; i++)
        gb_apu_count(b->gb);
    gb_apu_run(b->gb);
    GBT_CHECK(t, sq->did_tick == 1u && sq->index != 0u);
    wr(b, NR14, 0x87u);
    GBT_CHECK(t, sq->did_tick == 0u);

    wr(b, NR12, 0x00u); /* the DAC off: CH1 stops */
    sq->did_tick = 1u;
    sq->countdown = 7u;
    sq->index = 3u;
    wr(b, NR14, 0x00u);
    GBT_CHECK(t, sq->index == 3u);
    bench_free(b);
}

int main(void)
{
    static const gbt_case cases[] = {
        {"envelope_step_waits", test_envelope_step_waits},
        {"power_on_reads_the_event_bit", test_power_on_reads_the_event_bit},
        {"envelope_step_after_div_write", test_envelope_step_after_div_write},
        {"envelope_step_pending_state", test_envelope_step_pending_state},
        {"nr10_on_the_odd_cycle", test_nr10_on_the_odd_cycle},
        {"noise_start_alignment", test_noise_start_alignment},
        {"noise_start_counter", test_noise_start_counter},
        {"sweep_steps", test_sweep_steps},
        {"nrx4_step_back", test_nrx4_step_back},
        {"did_tick", test_did_tick},
    };

    return gbt_run(cases, sizeof cases / sizeof cases[0]);
}
