/*
 * CH1's frequency sweep (docs/research/phase-8.md, M4, D22 fifth step),
 * through the public API.
 *
 * Each case runs LD A,n / LDH (r),A pairs from $0100 with no boot ROM, so
 * the APU starts as the boot ROM leaves it (D15): powered, CH1 playing its
 * chime with lf_div at 1. CH1 is first turned off through its DAC, so each
 * trigger finds it off. Then the case loops on JR -2. The sweep is
 * observed through NR52's CH1 flag (Pan Docs, "NR52": bit 0 reads 0 once
 * the sweep's overflow has turned CH1 off) and through the duty waveform
 * the audio callback reports.
 */
#include "gb/gb.h"

#include <stdlib.h>
#include <string.h>

#include "gbt.h"

#define ROM_SIZE   0x8000u
#define MAX_EVENTS 32768u
#define NR10       0x10u
#define NR11       0x11u
#define NR12       0x12u
#define NR13       0x13u
#define NR14       0x14u
#define NR52_ADDR  0xFF26u
/* The sweep's 128 Hz tick: every fourth DIV-APU event (Pan Docs,
 * "DIV-APU"), 32,768 clocks. */
#define SWEEP_TICK 32768u

typedef struct event {
    uint64_t clock;
    gb_audio_what what;
    uint8_t value;
} event;

typedef struct bench {
    void *memory;
    gb_core_t *gb;
    uint8_t rom[ROM_SIZE];
    event events[MAX_EVENTS];
    size_t count;
} bench;

typedef struct write {
    uint8_t reg; /* low byte of $FF10-$FF3F */
    uint8_t value;
} write;

static void on_audio(void *user, uint64_t clock, gb_audio_what what,
                     uint8_t value)
{
    bench *b = user;

    if (b->count < MAX_EVENTS) {
        b->events[b->count].clock = clock;
        b->events[b->count].what = what;
        b->events[b->count].value = value;
        b->count++;
    }
}

static bench *bench_new(void)
{
    bench *b = calloc(1, sizeof *b);
    gb_callbacks cb;

    if (b == NULL)
        abort();
    b->memory = malloc(gb_core_size());
    if (b->memory == NULL
        || gb_init(b->memory, gb_core_size(), GB_MODEL_DMG_B, &b->gb) != GB_OK
        || gb_load_rom(b->gb, b->rom, sizeof b->rom) != GB_OK)
        abort();
    memset(&cb, 0, sizeof cb);
    cb.user = b;
    cb.audio = on_audio;
    gb_set_callbacks(b->gb, &cb);
    return b;
}

static void bench_free(bench *b)
{
    free(b->memory);
    free(b);
}

/* Turns CH1 off through its DAC (NR12 $00), sets duty 50% and volume 15,
 * then runs the writes and JR -2 until `clocks` have run. */
static void run(bench *b, const write *w, size_t n, uint64_t clocks)
{
    static const write setup[] = {{NR12, 0x00u}, {NR11, 0x80u}, {NR12, 0xF0u}};
    size_t i, pc = 0x0100u;

    memset(b->rom, 0, sizeof b->rom);
    for (i = 0; i < 3u + n; i++) {
        const write *x = i < 3u ? &setup[i] : &w[i - 3u];

        b->rom[pc++] = 0x3Eu; /* LD A,n */
        b->rom[pc++] = x->value;
        b->rom[pc++] = 0xE0u; /* LDH (n),A */
        b->rom[pc++] = x->reg;
    }
    b->rom[pc++] = 0x18u; /* JR -2 */
    b->rom[pc] = 0xFEu;
    b->count = 0;
    gb_reset(b->gb);
    while (gb_clock_count(b->gb) < clocks)
        gb_step(b->gb);
}

static int ch1_on(const bench *b)
{
    return (gb_peek(b->gb, NR52_ADDR) & 1u) != 0u;
}

/* Pan Docs ("Frequency Sweep"): a trigger with a non-zero shift runs one
 * calculation and its overflow check at once, so period $600 with shift
 * 1 ($600 + $300 > $7FF) turns CH1 off before its first duty step, while
 * $400 ($600) keeps it on, and shift 0 skips the check (SameBoy
 * GB_apu_write(), NR14, 1996-2018; sweep_calculation_done(), 642-656). */
static void test_overflow_on_trigger(gbt_ctx *t)
{
    bench *b = bench_new();
    static const write over[] = {{NR10, 0x11u}, {NR13, 0x00u}, {NR14, 0x86u}};
    static const write under[] = {{NR10, 0x11u}, {NR13, 0x00u}, {NR14, 0x84u}};
    static const write unshifted[] = {
        {NR10, 0x10u}, {NR13, 0x00u}, {NR14, 0x86u}};

    run(b, over, 3, 600u);
    GBT_CHECK(t, !ch1_on(b));
    run(b, under, 3, 600u);
    GBT_CHECK(t, ch1_on(b));
    run(b, unshifted, 3, 600u);
    GBT_CHECK(t, ch1_on(b));
    bench_free(b);
}

/* The width of each high half of CH1's 50% duty waveform, in order. */
static size_t high_widths(const bench *b, uint64_t *out, size_t max)
{
    size_t i, n = 0;
    uint64_t rise = 0u;
    int high = 0;

    for (i = 0; i < b->count && n < max; i++) {
        if (b->events[i].what != GB_AUDIO_CH1)
            continue;
        if (b->events[i].value != 0u && !high) {
            rise = b->events[i].clock;
            high = 1;
        } else if (b->events[i].value == 0u && high) {
            out[n++] = b->events[i].clock - rise;
            high = 0;
        }
    }
    return n;
}

/* Pan Docs ("Frequency Sweep"): every `pace` sweep ticks the period
 * becomes period + period >> shift. From $100 with pace 3 and shift 1 the
 * period goes to $180 at the third tick, at least two 128 Hz periods
 * after the trigger, so a high half (4 duty steps of (2048 - period) * 2
 * APU cycles, 2 clocks each) narrows from 16 * $700 to 16 * $680 clocks
 * (SameBoy trigger_sweep_calculation(), 658-684). */
static void test_sweep_raises_period(gbt_ctx *t)
{
    bench *b = bench_new();
    static const write w[] = {{NR10, 0x31u}, {NR13, 0x00u}, {NR14, 0x81u}};
    uint64_t widths[64];
    size_t n, i, before = 0, after = 0;

    run(b, w, 3, 5u * SWEEP_TICK);
    n = high_widths(b, widths, 64u);
    for (i = 0; i < n; i++) {
        if (widths[i] == 16u * 0x700u && !after)
            before++;
        else if (widths[i] == 16u * 0x680u)
            after++;
    }
    GBT_CHECK(t, before > 0u);
    GBT_CHECK(t, after > 0u);
    bench_free(b);
}

/* Pan Docs ("Frequency Sweep"): the overflow check also runs at a tick.
 * $700 with shift 3 passes the trigger's check ($700 + $E0 = $7E0), so
 * CH1 plays; the first tick sets $7E0, whose check ($7E0 + $FC) turns
 * it off within one 128 Hz period. */
static void test_overflow_at_tick(gbt_ctx *t)
{
    bench *b = bench_new();
    static const write w[] = {{NR10, 0x13u}, {NR13, 0x00u}, {NR14, 0x87u}};

    run(b, w, 3, 600u);
    GBT_CHECK(t, ch1_on(b));
    run(b, w, 3, 2u * SWEEP_TICK);
    GBT_CHECK(t, !ch1_on(b));
    bench_free(b);
}

/* With shift 0 a tick changes no period but still checks the period
 * added to itself (SameBoy: trigger_sweep_calculation() leaves the
 * period, takes the whole period as the addend and lands the check at
 * once, square_sweep_instant_calculation_done): $400 overflows ($800),
 * $3FF does not. */
static void test_unshifted_tick_checks(gbt_ctx *t)
{
    bench *b = bench_new();
    static const write over[] = {{NR10, 0x10u}, {NR13, 0x00u}, {NR14, 0x84u}};
    static const write under[] = {{NR10, 0x10u}, {NR13, 0xFFu}, {NR14, 0x83u}};

    run(b, over, 3, 2u * SWEEP_TICK);
    GBT_CHECK(t, !ch1_on(b));
    run(b, under, 3, 2u * SWEEP_TICK);
    GBT_CHECK(t, ch1_on(b));
    bench_free(b);
}

/* Pan Docs ("Obscure Behavior"): clearing the negate bit after a
 * calculation in negate mode has run turns CH1 off. With shift 1 and
 * $400, the trigger's calculation subtracts; NR10 $11 then turns CH1
 * off at the write. After an addition the same write leaves it on
 * (SameBoy GB_apu_write(), NR10, 1853-1868: on a DMG the old negate
 * always counts). */
static void test_negate_lock(gbt_ctx *t)
{
    bench *b = bench_new();
    static const write negated[] = {
        {NR10, 0x19u}, {NR13, 0x00u}, {NR14, 0x84u}, {NR10, 0x11u}};
    static const write added[] = {
        {NR10, 0x11u}, {NR13, 0x00u}, {NR14, 0x84u}, {NR10, 0x11u}};

    run(b, negated, 4, 600u);
    GBT_CHECK(t, !ch1_on(b));
    run(b, added, 4, 600u);
    GBT_CHECK(t, ch1_on(b));
    bench_free(b);
}

int main(void)
{
    static const gbt_case cases[] = {
        {"a trigger checks for overflow", test_overflow_on_trigger},
        {"a tick raises the period", test_sweep_raises_period},
        {"a tick checks for overflow", test_overflow_at_tick},
        {"shift 0 still checks at a tick", test_unshifted_tick_checks},
        {"clearing negate after a subtraction", test_negate_lock},
    };

    return gbt_run(cases, GBT_COUNT(cases));
}
