/*
 * CH4, the noise channel (docs/research/phase-8.md, M8, D22 seventh step),
 * through the public API.
 *
 * Each case runs a short program from $0100 with no boot ROM, so the APU
 * starts as the boot ROM leaves it (D15): powered, CH4 off, its 2 MiHz
 * alignment at $C6. Then it loops on JR -2. CH4 is observed through the
 * level the audio callback reports for it and NR52's CH4 flag.
 */
#include "gb/gb.h"

#include <stdlib.h>
#include <string.h>

#include "gbt.h"

#define ROM_SIZE   0x8000u
#define MAX_EVENTS 8192u
#define NR41       0x20u
#define NR42       0x21u
#define NR43       0x22u
#define NR44       0x23u
#define NR52       0x26u

typedef struct bench {
    void *memory;
    gb_core_t *gb;
    uint8_t rom[ROM_SIZE];
    size_t pc; /* where the program being written goes on */
    uint64_t clock[MAX_EVENTS];
    uint8_t level[MAX_EVENTS];
    size_t count;
} bench;

static void on_audio(void *user, uint64_t clock, gb_audio_what what,
                     uint8_t value)
{
    bench *b = user;

    if (what == GB_AUDIO_CH4 && b->count < MAX_EVENTS) {
        b->clock[b->count] = clock;
        b->level[b->count] = value;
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

static void program(bench *b)
{
    memset(b->rom, 0, sizeof b->rom);
    b->pc = 0x0100u;
}

static void emit(bench *b, uint8_t byte)
{
    b->rom[b->pc++] = byte;
}

/* LD A,value; LDH (reg),A. */
static void put_write(bench *b, uint8_t reg, uint8_t value)
{
    emit(b, 0x3Eu);
    emit(b, value);
    emit(b, 0xE0u);
    emit(b, reg);
}

/* JR -2 to end the program, then a reset and `clocks` clocks. */
static void run(bench *b, uint64_t clocks)
{
    emit(b, 0x18u);
    emit(b, 0xFEu);
    b->count = 0;
    gb_reset(b->gb);
    while (gb_clock_count(b->gb) < clocks)
        gb_step(b->gb);
}

static int ch4_on(const bench *b)
{
    return (gb_peek(b->gb, 0xFF26u) & 8u) != 0u;
}

/* The bits CH4 played, from its level changes: each change starts a run
 * of equal bits as long as the time to the next change, in LFSR shifts of
 * `period` clocks. Returns the number of bits written, from the first
 * change (a 1) to the last. */
static size_t played_bits(const bench *b, uint64_t period, uint8_t *bits,
                          size_t max)
{
    size_t i, n = 0;

    for (i = 0; i + 1u < b->count; i++) {
        uint64_t run = (b->clock[i + 1u] - b->clock[i]) / period;

        while (run-- > 0u && n < max)
            bits[n++] = b->level[i] != 0u;
    }
    return n;
}

/* Pan Docs ("Noise channel", "NR43"): the LFSR shifts right, and the
 * XNOR of bits 0 and 1 enters bit 14, and bit 6 too in the 7-bit mode;
 * CH4 plays bit 0. Its sequence from the first 1 bit is compared with a
 * model LFSR's from its first 1 bit; the DMG's feedback latch ("JOTO",
 * SameBoy clock_lfsr(), PR #790) only moves the start of the sequence.
 * NR43 $00/$08: divisor 0 steps the counter every 2 APU cycles, and
 * shift 0 clocks the LFSR at every second step, every 8 clocks. */
static void check_sequence(gbt_ctx *t, uint8_t nr43, unsigned length)
{
    bench *b = bench_new();
    uint8_t bits[600], want[600];
    uint16_t lfsr = 0u;
    size_t n, i, first = 0;
    int same = 1;

    program(b);
    put_write(b, NR42, 0xF0); /* volume 15, no envelope */
    put_write(b, NR43, nr43);
    put_write(b, NR44, 0x80);
    run(b, 8u * 700u);
    GBT_CHECK(t, ch4_on(b));
    n = played_bits(b, 8u, bits, sizeof bits);
    GBT_CHECK(t, n >= 500u);
    for (i = 0; i < sizeof want; i++) {
        unsigned high = (lfsr ^ (lfsr >> 1) ^ 1u) & 1u;

        lfsr = (uint16_t)(lfsr >> 1);
        if (high)
            lfsr |= length == 7u ? 0x4040u : 0x4000u;
        else
            lfsr &= length == 7u ? (uint16_t)~0x4040u : (uint16_t)~0x4000u;
        want[i] = lfsr & 1u;
    }
    while (!want[first])
        first++;
    for (i = 0; i < 500u && first + i < sizeof want; i++)
        if (bits[i] != want[first + i])
            same = 0;
    GBT_CHECK(t, same);
    /* The 7-bit LFSR repeats every 127 shifts (Pan Docs, "NR43"). */
    if (length == 7u) {
        int periodic = 1;

        for (i = 0; i + 127u < n; i++)
            if (bits[i] != bits[i + 127u])
                periodic = 0;
        GBT_CHECK(t, periodic);
    }
    bench_free(b);
}

static void test_lfsr_15(gbt_ctx *t)
{
    check_sequence(t, 0x00, 15u);
}

static void test_lfsr_7(gbt_ctx *t)
{
    check_sequence(t, 0x08, 7u);
}

/* Pan Docs ("NR43"): with a clock shift of 14 or 15 the LFSR receives no
 * clocks (SameBoy GB_apu_run(), 1110-1131: the counter is 14 bits, so the
 * bit those shifts select never changes). CH4 plays but stays at 0. */
static void test_shift_14_15_stop(gbt_ctx *t)
{
    static const uint8_t nr43[] = {0xE0, 0xF0};
    unsigned i;

    for (i = 0; i < 2u; i++) {
        bench *b = bench_new();

        program(b);
        put_write(b, NR42, 0xF0);
        put_write(b, NR43, nr43[i]);
        put_write(b, NR44, 0x80);
        run(b, 200000u);
        GBT_CHECK(t, ch4_on(b));
        GBT_CHECK(t, b->count == 0u);
        bench_free(b);
    }
}

/* Pan Docs ("Audio Details", "DACs"; "NR42"): NR42's top five bits clear
 * turn CH4's DAC off, which turns CH4 off, and a trigger then leaves it
 * off (SameBoy NR42, 2164-2183; NR44, 2249-2252). */
static void test_dac_off(gbt_ctx *t)
{
    bench *b = bench_new();

    program(b);
    put_write(b, NR42, 0xF0);
    put_write(b, NR44, 0x80);
    put_write(b, NR42, 0x07);
    put_write(b, NR44, 0x80);
    run(b, 20000u);
    GBT_CHECK(t, !ch4_on(b));
    bench_free(b);
}

/* SameBoy NR44 (2236-2238, dmg_delayed_start): a DMG holds a CH4 trigger
 * back 6 APU cycles (3 M-cycles) when CH4's 2 MiHz alignment is not a
 * multiple of 4, which a NOP before the trigger flips. NR52 read through
 * (HL) 2 M-cycles after the write shows CH4 off after the held trigger
 * and on after the other; both are on later. */
static void test_delayed_start(gbt_ctx *t)
{
    unsigned nop, seen = 0;

    for (nop = 0; nop < 2u; nop++) {
        bench *b = bench_new();

        program(b);
        put_write(b, NR42, 0xF0);
        emit(b, 0x21u); /* LD HL,$FF26 */
        emit(b, 0x26u);
        emit(b, 0xFFu);
        if (nop)
            emit(b, 0x00u);
        put_write(b, NR44, 0x80);
        emit(b, 0x7Eu); /* LD A,(HL) */
        emit(b, 0xE0u); /* LDH ($80),A */
        emit(b, 0x80u);
        run(b, 4000u);
        GBT_CHECK(t, ch4_on(b));
        if (gb_peek(b->gb, 0xFF80u) & 8u)
            seen |= 1u << nop;
        bench_free(b);
    }
    /* One of the two triggers was held back, the other was not. */
    GBT_CHECK(t, seen == 1u || seen == 2u);
}

/* Pan Docs ("NR42", "Envelope"): volume 15, decreasing, pace 1 steps
 * down once every 64 Hz tick, 65,536 clocks; CH4's levels are the
 * volume while bit 0 is 1, so their maximum falls tick by tick. */
static void test_envelope(gbt_ctx *t)
{
    bench *b = bench_new();
    uint8_t peak[4] = {0, 0, 0, 0};
    uint64_t start;
    size_t i;

    program(b);
    put_write(b, NR42, 0xF1);
    put_write(b, NR43, 0x00);
    put_write(b, NR44, 0x80);
    run(b, 300000u);
    GBT_CHECK(t, b->count > 100u);
    start = b->clock[0];
    for (i = 0; i < b->count; i++) {
        uint64_t tick = (b->clock[i] - start) / 65536u;

        if (tick < 4u && b->level[i] > peak[tick])
            peak[tick] = b->level[i];
    }
    GBT_CHECK(t, peak[0] > peak[1] && peak[1] > peak[2] && peak[2] > peak[3]);
    bench_free(b);
}

/* Pan Docs ("Length timer", "Obscure Behavior"): NR41 sets 64 - n length
 * steps at 256 Hz, 16,384 clocks each; with length on, CH4 turns off when
 * it runs out (SameBoy GB_apu_div_event(), 784-791). Length 1 lasts one
 * step, or 63 if the trigger lands on an odd frame sequencer step, whose
 * extra length clock empties it and reloads 63 (NR44, 2261-2275). */
static void test_length(gbt_ctx *t)
{
    bench *b = bench_new();

    program(b);
    put_write(b, NR41, 0x3F);
    put_write(b, NR42, 0xF0);
    put_write(b, NR44, 0xC0);
    run(b, 64u * 16384u + 40000u);
    GBT_CHECK(t, !ch4_on(b));
    bench_free(b);
}

int main(void)
{
    static const gbt_case cases[] = {
        {"the 15-bit LFSR plays Pan Docs' sequence", test_lfsr_15},
        {"the 7-bit LFSR plays its sequence, period 127", test_lfsr_7},
        {"shifts 14 and 15 stop the LFSR", test_shift_14_15_stop},
        {"NR42 turning the DAC off stops CH4", test_dac_off},
        {"a DMG holds back a trigger off the 4-cycle alignment",
         test_delayed_start},
        {"the envelope steps CH4's volume", test_envelope},
        {"length 1 stops CH4", test_length},
    };

    return gbt_run(cases, GBT_COUNT(cases));
}
