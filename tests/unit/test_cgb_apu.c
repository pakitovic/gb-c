/*
 * The CGB-E's APU in single speed (docs/research/phase-15.md, M11, "Step
 * 11 as built"): each case of SameBoy's Core/apu.c (ea667ad7) that tells
 * a CGB, or the CGB-D and E, from the DMG phase 8 built, run on the CGB-E
 * and, where the DMG's side is as short, on the DMG-B beside it.
 *
 * Each case powers the APU off and on, so the channels start clear with
 * lf_div at 1 (GB_apu_init(), 1163-1177), writes registers as the CPU's
 * write lands them (gb_apu_write()) and runs NOPs from $0100 with no boot
 * ROM, one M-cycle, 2 APU cycles, a step. Where a case needs the APU a
 * cycle before an event, it puts the count there itself: the ROMs of the
 * gate reach those cycles (Blargg's cgb_sound, SameSuite's apu/, and the
 * comparisons of tests/sameboy-compare/cgb.cmake).
 */
#include "core.h"
#include "gbt.h"

#include <stdlib.h>
#include <string.h>

#define ROM_SIZE 0x8000u
#define NR10     0x10u
#define NR11     0x11u
#define NR12     0x12u
#define NR13     0x13u
#define NR14     0x14u
#define NR21     0x16u
#define NR22     0x17u
#define NR23     0x18u
#define NR24     0x19u
#define NR30     0x1Au
#define NR31     0x1Bu
#define NR33     0x1Du
#define NR34     0x1Eu
#define NR41     0x20u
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

static bench *bench_new(gb_model model)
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

static void steps(bench *b, unsigned n)
{
    while (n-- > 0u)
        gb_step(b->gb);
}

/* Wave RAM $00, $11, ... $FF and CH3 playing at period $700, a read
 * every 256 APU cycles, the first 258 after the trigger. */
static void play_wave(bench *b)
{
    unsigned i;

    for (i = 0; i < 16u; i++)
        wr(b, (uint8_t)(WAVE + i), (uint8_t)(i * 0x11u));
    wr(b, NR30, 0x80u);
    wr(b, NR33, 0x00u);
    wr(b, NR34, 0x87u);
}

/* While CH3 plays, a CGB's CPU reaches wave RAM at any time, at the byte
 * CH3 is playing (GB_apu_read(), 1209-1218; GB_apu_write(), 1790-1796),
 * where a DMG's reaches it only on the cycle CH3 reads it (Pan Docs,
 * "Wave pattern RAM"; Blargg cgb_sound 09 and 12). */
static void test_wave_ram_while_playing(gbt_ctx *t)
{
    bench *c = bench_new(GB_MODEL_CGB_E), *d = bench_new(GB_MODEL_DMG_B);

    play_wave(c);
    play_wave(d);
    steps(c, 10u);
    steps(d, 10u);
    GBT_CHECK(t, c->gb->apu.wave.just_read == 0u);
    GBT_CHECK(t, gb_apu_read(c->gb, WAVE + 5u) == 0x00u); /* byte 0 */
    GBT_CHECK(t, gb_apu_read(d->gb, WAVE + 5u) == 0xFFu);
    steps(c, 250u); /* the second read: sample 2, byte 1 */
    GBT_CHECK(t, c->gb->apu.wave.index == 2u);
    GBT_CHECK(t, gb_apu_read(c->gb, WAVE + 5u) == 0x11u);
    wr(c, WAVE + 0xFu, 0xABu);
    wr(d, WAVE + 0xFu, 0xABu);
    GBT_CHECK(t, c->gb->apu.regs[0x21] == 0xABu);
    GBT_CHECK(t, c->gb->apu.regs[0x2F] == 0xFFu);
    GBT_CHECK(t, d->gb->apu.regs[0x2F] == 0xFFu);
    GBT_CHECK(t, d->gb->apu.regs[0x20] == 0x00u);
    bench_free(c);
    bench_free(d);
}

/* A retrigger on the cycle before CH3's read corrupts a DMG's wave RAM
 * and leaves a CGB's as it is (2084-2117; Blargg cgb_sound 10); both
 * read byte 0 into the sample buffer at once (2119-2121). */
static void test_wave_retrigger(gbt_ctx *t)
{
    bench *c = bench_new(GB_MODEL_CGB_E), *d = bench_new(GB_MODEL_DMG_B);
    bench *b[2];
    unsigned i;

    b[0] = c;
    b[1] = d;
    for (i = 0; i < 2u; i++) {
        play_wave(b[i]);
        steps(b[i], 10u);
        b[i]->gb->apu.wave.index = 9u; /* the read due: sample 10, byte 5 */
        b[i]->gb->apu.wave.countdown = 0u;
        b[i]->gb->apu.wave.buffer = 0x77u;
        b[i]->gb->apu.regs[0x20] = 0x12u;
        wr(b[i], NR34, 0x87u);
        GBT_CHECK(t, b[i]->gb->apu.wave.index == 0u);
    }
    GBT_CHECK(t, c->gb->apu.regs[0x20] == 0x12u);
    GBT_CHECK(t, c->gb->apu.regs[0x24] == 0x44u);
    GBT_CHECK(t, c->gb->apu.wave.buffer == 0x12u);
    GBT_CHECK(t, d->gb->apu.regs[0x20] != 0x12u);
    bench_free(c);
    bench_free(d);
}

/* NR30 turning the DAC off under a playing CH3 (2045-2061): with the
 * read due on the next cycle every model up to the CGB-E reads the byte
 * the PC selects; just after a read, the CGB-C and older read the byte
 * NR30's address selects, and the CGB-D and E read nothing. */
static void test_nr30_off(gbt_ctx *t)
{
    bench *c = bench_new(GB_MODEL_CGB_E), *d = bench_new(GB_MODEL_DMG_B);
    bench *b[2];
    unsigned i;

    b[0] = c;
    b[1] = d;
    for (i = 0; i < 2u; i++) {
        play_wave(b[i]);
        steps(b[i], 10u);
        b[i]->gb->apu.wave.buffer = 0x77u;
        b[i]->gb->apu.wave.just_read = 1u;
        wr(b[i], NR30, 0x00u);
    }
    GBT_CHECK(t, c->gb->apu.wave.buffer == 0x77u);
    GBT_CHECK(t, d->gb->apu.wave.buffer == 0xAAu);
    for (i = 0; i < 2u; i++) {
        wr(b[i], NR30, 0x80u);
        wr(b[i], NR34, 0x87u);
        steps(b[i], 10u);
        b[i]->gb->apu.wave.buffer = 0x77u;
        b[i]->gb->apu.wave.countdown = 0u;
        wr(b[i], NR30, 0x00u);
        /* 20 NOPs from $0100: the PC is $0114 */
        GBT_CHECK(t, b[i]->gb->cpu.pc == 0x0114u);
        GBT_CHECK(t, b[i]->gb->apu.wave.buffer == 0x44u);
    }
    bench_free(c);
    bench_free(d);
}

/* Once its length has stopped CH3 with the DAC on, CH3 goes on reading
 * wave RAM on every model up to the CGB-E (1081-1099). Wave RAM is then
 * addressed by the CPU's address bus (read_wave_sample_bus(), 873-883;
 * sm83_cpu.c:90): a CGB's read takes the byte the bus's low four bits
 * select, a DMG's meets the bus pulled high. At period $7FF there is a
 * read every APU cycle, the last of each M-cycle landing in the next. */
static void test_wave_follows_address_bus(gbt_ctx *t)
{
    static const uint8_t code[] = {
        0x21, 0x05, 0xC0, /* LD HL,$C005: its last read is at $0202 */
        0x77,             /* LD (HL),A */
        0x01, 0x09, 0x00, /* LD BC,$0009: ... at $0206 */
        0x03,             /* INC BC */
    };
    bench *c = bench_new(GB_MODEL_CGB_E), *d = bench_new(GB_MODEL_DMG_B);
    unsigned i;

    play_wave(c);
    play_wave(d);
    wr(c, NR33, 0xFFu);
    wr(d, NR33, 0xFFu);
    steps(c, 200u);
    steps(d, 200u);
    c->gb->apu.active[2] = 0u; /* as the length's last clock leaves it */
    d->gb->apu.active[2] = 0u;
    steps(d, 3u);
    GBT_CHECK(t, d->gb->apu.wave.buffer == 0xFFu);
    for (i = 0; i < 20u; i++) {
        uint16_t pc = c->gb->cpu.pc;

        gb_step(c->gb); /* a NOP: the bus holds its own address */
        GBT_CHECK(t, c->gb->apu.wave.buffer == (pc & 0xFu) * 0x11u);
    }
    /* A read every 2 cycles lands on an M-cycle's last cycle and is left
     * for the next run, where it too takes the bus's byte. */
    wr(c, NR33, 0xFEu);
    steps(c, 4u);
    gb_apu_run(c->gb);
    c->gb->apu.wave.countdown ^= 1u; /* the other cycle of the pair */
    for (i = 0; i < 20u; i++) {
        uint16_t pc = c->gb->cpu.pc;

        gb_step(c->gb);
        gb_apu_run(c->gb);
        GBT_CHECK(t, c->gb->apu.wave.buffer == (pc & 0xFu) * 0x11u);
    }
    /* A write's address and the address an increment puts on the bus
     * count as a fetch's does (sm83_cpu.c:318, :331). */
    memcpy(c->rom + 0x0200, code, sizeof code);
    wr(c, NR33, 0xFFu);
    while (c->gb->cpu.pc != 0x0200u)
        gb_step(c->gb);
    for (i = 0; i < 4u; i++) {
        static const uint8_t byte[4] = {0x22u, 0x55u, 0x66u, 0x99u};

        gb_step(c->gb);
        gb_apu_run(c->gb);
        GBT_CHECK(t, c->gb->apu.wave.buffer == byte[i]);
    }
    /* An interrupt's dispatch ends on the push of PCL at SP - 2, here
     * $FFFC (sm83_cpu.c:1665-1681). */
    c->gb->cpu.ime = 1u;
    c->gb->ie = 0x01u;
    c->gb->iflag = 0x01u;
    gb_step(c->gb);
    gb_apu_run(c->gb);
    GBT_CHECK(t, c->gb->cpu.pc == 0x0040u);
    GBT_CHECK(t, c->gb->apu.wave.buffer == 0xCCu);
    /* the DAC off ends it */
    wr(c, NR30, 0x00u);
    steps(c, 1u); /* a read left for the next run still lands */
    gb_apu_run(c->gb);
    c->gb->apu.wave.buffer = 0x77u;
    steps(c, 3u);
    gb_apu_run(c->gb);
    GBT_CHECK(t, c->gb->apu.wave.buffer == 0x77u);
    bench_free(c);
    bench_free(d);
}

/* With the APU off a CGB takes no write but NR52's, the four length
 * registers included, and turning it on leaves the lengths cleared; a
 * DMG takes the lengths while off and keeps them (1779-1788, 1843-1848;
 * Blargg cgb_sound 08 and 11). */
static void test_lengths_while_off(gbt_ctx *t)
{
    static const uint8_t reg[4] = {NR11, NR21, NR31, NR41};
    bench *c = bench_new(GB_MODEL_CGB_E), *d = bench_new(GB_MODEL_DMG_B);
    bench *b[2];
    unsigned i, k;

    b[0] = c;
    b[1] = d;
    for (i = 0; i < 2u; i++) {
        for (k = 0; k < 4u; k++)
            wr(b[i], reg[k], 0x30u);
        GBT_CHECK(t, b[i]->gb->apu.length[0] == 0x10u);
        wr(b[i], NR52, 0x00u);
        GBT_CHECK(t, b[i]->gb->apu.length[0] == 0u);
        for (k = 0; k < 4u; k++)
            wr(b[i], reg[k], 0x3Eu);
        wr(b[i], NR52, 0x80u);
    }
    for (k = 0; k < 4u; k++) {
        GBT_CHECK(t, c->gb->apu.length[k] == 0u);
        GBT_CHECK(t, d->gb->apu.length[k] == (k == 2u ? 0xC2u : 2u));
        GBT_CHECK(t, c->gb->apu.regs[reg[k] - 0x10u] == 0x00u);
    }
    bench_free(c);
    bench_free(d);
}

/* A pulse channel's output is the duty NRx1 holds now at the duty
 * position on a CGB, and the bit latched at the last duty step on a DMG
 * (update_square_sample(), 462-482): a duty written between two steps
 * shows at the next thing that feeds the DAC, here an NRx2 write. */
static void test_duty_read_live(gbt_ctx *t)
{
    bench *c = bench_new(GB_MODEL_CGB_E), *d = bench_new(GB_MODEL_DMG_B);
    bench *b[2];
    unsigned i;

    b[0] = c;
    b[1] = d;
    for (i = 0; i < 2u; i++) {
        wr(b[i], NR11, 0x00u); /* 12.5%: position 1 is low */
        wr(b[i], NR12, 0xF0u);
        wr(b[i], NR13, 0xFFu);
        wr(b[i], NR14, 0x87u); /* a step every 2 APU cycles */
        steps(b[i], 4u);
        b[i]->gb->apu.square[0].period = 0u; /* and no more for a while */
        steps(b[i], 4u);
        b[i]->gb->apu.square[0].index = 1u;
        b[i]->gb->apu.square[0].duty_output = 0u;
        wr(b[i], NR11, 0xC0u); /* 75%: position 1 is high */
        GBT_CHECK(t, b[i]->gb->apu.samples[0] == 0u);
        wr(b[i], NR12, 0xF0u);
    }
    GBT_CHECK(t, c->gb->apu.samples[0] == 0xFu);
    GBT_CHECK(t, (gb_apu_pcm(c->gb, 0x76u) & 0x0Fu) == 0xFu);
    GBT_CHECK(t, d->gb->apu.samples[0] == 0u);
    bench_free(c);
    bench_free(d);
}

/* A DMG's duty clock runs on after the channel's length or sweep turned
 * it off, until its DAC is turned off (PR #790, "GEXU/BUTA"); a CGB's
 * stops with the channel (1022). */
static void test_duty_clock_stops(gbt_ctx *t)
{
    bench *c = bench_new(GB_MODEL_CGB_E), *d = bench_new(GB_MODEL_DMG_B);
    bench *b[2];
    uint8_t index[2];
    unsigned i;

    b[0] = c;
    b[1] = d;
    for (i = 0; i < 2u; i++) {
        wr(b[i], NR22, 0xF0u);
        wr(b[i], NR23, 0xFDu);
        wr(b[i], NR24, 0x87u); /* a step every 6 APU cycles */
        steps(b[i], 10u);
        gb_apu_run(b[i]->gb);
        b[i]->gb->apu.active[1] = 0u; /* as the length leaves it */
        index[i] = b[i]->gb->apu.square[1].index;
        steps(b[i], 3u);
        gb_apu_run(b[i]->gb);
    }
    GBT_CHECK(t, c->gb->apu.square[1].index == index[0]);
    GBT_CHECK(t, d->gb->apu.square[1].index == ((index[1] + 1u) & 7u));
    bench_free(c);
    bench_free(d);
}

/* The CGB-D's and E's trigger of a pulse channel (1939-1985). The first
 * step comes 6 - lf_div APU cycles after a period from off and 4 - lf_div
 * from on, as a DMG's, and that wait is kept (`delay`). A trigger whose
 * NRx4 clears period bit 10 while the count left, less the wait, halved,
 * has bit 10 clear steps the duty position at once, and the channel then
 * feeds its DAC before its first step; from on, not if the last run
 * ended on a step. A trigger from on that brings the period to $7FF,
 * with no step since the last trigger, waits 2 cycles more. */
static void test_trigger_phantom_step(gbt_ctx *t)
{
    bench *c = bench_new(GB_MODEL_CGB_E), *d = bench_new(GB_MODEL_DMG_B);
    gb_apu_square *sq = &c->gb->apu.square[0];

    /* From power-on the count is -1: no step. */
    wr(c, NR12, 0xF0u);
    wr(c, NR13, 0x00u);
    wr(c, NR14, 0x87u);
    GBT_CHECK(t, sq->index == 0u && sq->suppressed == 1u);
    GBT_CHECK(t, sq->delay == 5u && sq->countdown == 0xFFu * 2u + 5u);
    steps(c, 1u);
    GBT_CHECK(t, sq->delay == 3u);
    /* From on, period $700 to $300: the count is under $800. */
    wr(c, NR14, 0x83u);
    GBT_CHECK(t, sq->index == 1u && sq->suppressed == 0u);
    GBT_CHECK(t, sq->delay == 3u && sq->countdown == 0x4FFu * 2u + 3u);
    /* The same again: now the count left is past bit 10. */
    wr(c, NR14, 0x83u);
    GBT_CHECK(t, sq->index == 1u);
    /* Bit 10 written 1: none. */
    wr(c, NR14, 0x87u);
    wr(c, NR14, 0x87u);
    GBT_CHECK(t, sq->index == 1u);
    /* Not when the last run ended on a step (1960): the period write
     * then reloads the count, 2 * ($7FF - $3FF) + 1, which less 1 and
     * the 3 cycles of wait left, halved, is under $400. */
    wr(c, NR13, 0xFFu);
    sq->just_reloaded = 1u;
    wr(c, NR14, 0x83u);
    GBT_CHECK(t, sq->index == 1u && sq->countdown == 0x400u * 2u + 3u);
    sq->just_reloaded = 0u;
    wr(c, NR13, 0x00u);
    /* From on the count is taken 1 less (1960): at $800 past the wait
     * it steps, and from off, as it is, it would not. */
    sq->countdown = (uint16_t)(0x800u + sq->delay);
    wr(c, NR14, 0x83u);
    GBT_CHECK(t, sq->index == 2u);
    sq->index = 1u;
    /* From off: the DAC off and on, then a trigger. */
    wr(c, NR14, 0x87u);
    wr(c, NR12, 0x00u);
    wr(c, NR12, 0xF0u);
    wr(c, NR14, 0x83u);
    GBT_CHECK(t, sq->index == 2u && sq->suppressed == 0u);
    GBT_CHECK(t, c->gb->apu.active[0] == 1u && sq->delay == 5u);
    wr(c, NR12, 0x00u);
    wr(c, NR12, 0xF0u);
    wr(c, NR14, 0x87u);
    GBT_CHECK(t, sq->index == 2u && sq->suppressed == 1u);
    /* To period $7FF from on, nothing stepped yet: 2 cycles more. */
    wr(c, NR13, 0xFFu);
    wr(c, NR14, 0x06u); /* $6FF */
    wr(c, NR14, 0x87u);
    GBT_CHECK(t, sq->delay == 5u && sq->countdown == 5u);
    wr(c, NR14, 0x87u); /* the period was $7FF already */
    GBT_CHECK(t, sq->delay == 3u && sq->countdown == 3u);
    /* A DMG has none of it. */
    sq = &d->gb->apu.square[0];
    wr(d, NR12, 0xF0u);
    wr(d, NR13, 0x00u);
    wr(d, NR14, 0x87u);
    wr(d, NR14, 0x83u);
    GBT_CHECK(t, sq->index == 0u && sq->suppressed == 1u);
    wr(d, NR13, 0xFFu);
    wr(d, NR14, 0x87u);
    GBT_CHECK(t, sq->countdown == 3u && sq->delay == 0u);
    bench_free(c);
    bench_free(d);
}

/* An NRx2 write reaches a playing channel's envelope once on the CGB-D
 * and E, and through $FF first on the models before (nrx2_glitch(),
 * 555-569): from "up, pace 0" to "down, pace 0" at volume 1 the first
 * gives 16 - 1, the second 16 - 2 (SameSuite channel_1_nrx2_glitch). */
static void test_nrx2_written_once(gbt_ctx *t)
{
    bench *c = bench_new(GB_MODEL_CGB_E), *d = bench_new(GB_MODEL_DMG_B);
    bench *b[2];
    unsigned i;

    b[0] = c;
    b[1] = d;
    for (i = 0; i < 2u; i++) {
        wr(b[i], NR22, 0x18u);
        wr(b[i], NR24, 0x87u);
        wr(b[i], NR22, 0x10u);
        wr(b[i], NR42, 0x18u);
        wr(b[i], NR44, 0x80u);
        steps(b[i], 4u); /* past a DMG's held start */
        wr(b[i], NR42, 0x10u);
    }
    GBT_CHECK(t, c->gb->apu.square[1].env.volume == 15u);
    GBT_CHECK(t, d->gb->apu.square[1].env.volume == 14u);
    GBT_CHECK(t, c->gb->apu.noise.env.volume == 15u);
    GBT_CHECK(t, d->gb->apu.noise.env.volume == 14u);
    bench_free(c);
    bench_free(d);
}

/* CH1's sweep on the CGB-D and E. Leaving negate mode turns CH1 off
 * when the last calculation's sum, with the negate bit NR10 held, is
 * past $7FF, where the models before count the bit as set (1859-1866).
 * A trigger's calculation waits 2 steps whatever lf_div is (2003-2008)
 * and its hold lasts 2 APU cycles more on a CGB (2019). An NR10 write
 * two steps before the calculation's countdown starts reloads it from
 * the new shift, and ends it with shift 0 (nr10_write_glitch(),
 * 1272-1281). */
static void test_sweep(gbt_ctx *t)
{
    bench *c = bench_new(GB_MODEL_CGB_E), *d = bench_new(GB_MODEL_DMG_B);
    bench *b[2];
    unsigned i;

    b[0] = c;
    b[1] = d;
    for (i = 0; i < 2u; i++) {
        gb_apu *a = &b[i]->gb->apu;

        wr(b[i], NR12, 0xF0u);
        wr(b[i], NR14, 0x80u);
        a->sweep_shadow = 0x400u;
        a->completed_addend = 0x3FFu;
        wr(b[i], NR10, 0x00u);
    }
    GBT_CHECK(t, c->gb->apu.active[0] == 1u);
    GBT_CHECK(t, d->gb->apu.active[0] == 0u);
    c->gb->apu.regs[0] = 0x08u; /* negate held: the sum is $800 */
    wr(c, NR10, 0x00u);
    GBT_CHECK(t, c->gb->apu.active[0] == 0u);
    for (i = 0; i < 2u; i++) {
        gb_apu *a = &b[i]->gb->apu;

        wr(b[i], NR10, 0x11u);
        a->lf_div = 0u;
        wr(b[i], NR14, 0x80u);
    }
    GBT_CHECK(t, c->gb->apu.sweep_reload == 3u); /* 2, and 1 from off */
    GBT_CHECK(t, d->gb->apu.sweep_reload == 4u);
    GBT_CHECK(t, c->gb->apu.restart_hold == 4u);
    GBT_CHECK(t, d->gb->apu.restart_hold == 2u);
    { /* the CGB-D's hold is the DMG's (2019; phase-15.md, step 16) */
        bench *e = bench_new(GB_MODEL_CGB_D);

        wr(e, NR12, 0xF0u);
        wr(e, NR10, 0x11u);
        e->gb->apu.lf_div = 0u;
        wr(e, NR14, 0x80u);
        GBT_CHECK(t, e->gb->apu.restart_hold == 2u);
        bench_free(e);
    }
    for (i = 0; i < 2u; i++) {
        gb_apu *a = &b[i]->gb->apu;

        a->lf_div = 1u;
        a->sweep_reload = 2u;
        a->sweep_calc = 1u;
        wr(b[i], NR10, 0x15u);
    }
    GBT_CHECK(t, c->gb->apu.sweep_calc == 5u && c->gb->apu.sweep_reload == 2u);
    GBT_CHECK(t, d->gb->apu.sweep_calc == 1u);
    wr(c, NR10, 0x10u);
    GBT_CHECK(t, c->gb->apu.sweep_calc == 0u && c->gb->apu.sweep_reload == 0u);
    c->gb->apu.sweep_reload = 1u;
    c->gb->apu.sweep_calc = 3u;
    wr(c, NR10, 0x15u); /* past that step: left alone */
    GBT_CHECK(t, c->gb->apu.sweep_calc == 3u);
    bench_free(c);
    bench_free(d);
}

/* CH4's trigger on a CGB starts at once whatever the alignment, where a
 * DMG holds one back that is not on a multiple of 4 APU cycles (2237);
 * 2 cycles off it, the first counter step comes 2 cycles sooner with a
 * divisor, not the 4 a divisor above 1 takes off on the multiple, and
 * the counter counts as stepped (prepare_noise_start(), 1376-1392;
 * 2247). */
static void test_noise_trigger(gbt_ctx *t)
{
    bench *c = bench_new(GB_MODEL_CGB_E), *d = bench_new(GB_MODEL_DMG_B);
    gb_apu_noise *n = &c->gb->apu.noise;

    wr(c, NR42, 0xF0u);
    wr(d, NR42, 0xF0u);
    wr(c, NR43, 0x02u);
    wr(d, NR43, 0x02u);
    n->alignment = 4u;
    wr(c, NR44, 0x80u);
    GBT_CHECK(t, n->countdown == 10u && n->did_step == 0u);
    wr(c, NR42, 0x00u);
    wr(c, NR42, 0xF0u);
    n->alignment = 6u;
    d->gb->apu.noise.alignment = 6u;
    wr(c, NR44, 0x80u);
    wr(d, NR44, 0x80u);
    GBT_CHECK(t, c->gb->apu.active[3] == 1u && n->delayed_start == 0u);
    GBT_CHECK(t, n->countdown == 12u && n->did_step == 1u);
    GBT_CHECK(t, d->gb->apu.active[3] == 0u);
    GBT_CHECK(t, d->gb->apu.noise.delayed_start == 6u);
    /* Divisor 0 takes nothing off. */
    wr(c, NR42, 0x00u);
    wr(c, NR42, 0xF0u);
    wr(c, NR43, 0x00u);
    n->alignment = 6u;
    n->countdown = 9u;
    wr(c, NR44, 0x80u);
    GBT_CHECK(t, n->countdown == 6u);
    /* The step a retrigger finds 2 cycles away is taken only on the
     * multiple of 4 (1324-1326): divisor 0 then counts as 8. */
    n->alignment = 6u;
    n->countdown = 2u;
    wr(c, NR44, 0x80u);
    GBT_CHECK(t, n->countdown == 6u);
    n->alignment = 8u;
    n->countdown = 2u;
    wr(c, NR44, 0x80u);
    GBT_CHECK(t, n->countdown == 34u);
    /* Stopped with its DAC off, started 2 cycles off: no 4 more. */
    wr(c, NR42, 0x00u);
    wr(c, NR43, 0x02u);
    n->alignment = 6u;
    wr(c, NR44, 0x80u);
    GBT_CHECK(t, n->countdown == 12u);
    n->alignment = 8u;
    wr(c, NR44, 0x80u);
    GBT_CHECK(t, n->countdown == 14u);
    bench_free(c);
    bench_free(d);
}

/* A CGB's LFSR shifts in the feedback its bits give as it is clocked,
 * a DMG's the one latched on the selected counter bit's last falling
 * edge (clock_lfsr(), 865-871): from 0, the first clock after a trigger
 * shifts in a 1 on a CGB and a 0 on a DMG. */
static void test_lfsr_feedback(gbt_ctx *t)
{
    bench *c = bench_new(GB_MODEL_CGB_E), *d = bench_new(GB_MODEL_DMG_B);
    bench *b[2];
    unsigned i;

    b[0] = c;
    b[1] = d;
    for (i = 0; i < 2u; i++) {
        gb_apu_noise *n = &b[i]->gb->apu.noise;
        unsigned k;

        wr(b[i], NR42, 0xF0u);
        wr(b[i], NR43, 0x00u);
        n->alignment = 0u;
        wr(b[i], NR44, 0x80u);
        for (k = 0; k < 8u && !(n->counter & 1u); k++)
            steps(b[i], 1u);
        GBT_CHECK(t, (n->counter & 1u) == 1u);
    }
    GBT_CHECK(t, c->gb->apu.noise.lfsr == 0x4000u);
    GBT_CHECK(t, d->gb->apu.noise.lfsr == 0x0000u);
    /* A CGB keeps what the last clock found, for its NR43 writes (H3). */
    for (i = 0; i < 2u; i++) {
        gb_apu_noise *n = &b[i]->gb->apu.noise;

        n->lfsr = 0x0080u;
        wr(b[i], NR43, 0x08u);
        steps(b[i], 2u); /* one clock */
        gb_apu_run(b[i]->gb);
        GBT_CHECK(t, n->bit7_before == (i == 0u ? 1u : 0u));
        GBT_CHECK(t, n->stepped_narrow == (i == 0u ? 1u : 0u));
    }
    bench_free(c);
    bench_free(d);
}

/* NR42 turning the DAC off stops CH4's counter for good on a DMG; a
 * CGB's goes on in the background unless CH4 was playing with a divisor
 * (2167-2180). */
static void test_noise_background(gbt_ctx *t)
{
    bench *c = bench_new(GB_MODEL_CGB_E), *d = bench_new(GB_MODEL_DMG_B);
    bench *b[2];
    uint16_t counter;
    unsigned i;

    b[0] = c;
    b[1] = d;
    for (i = 0; i < 2u; i++) {
        gb_apu_noise *n = &b[i]->gb->apu.noise;

        wr(b[i], NR42, 0xF0u);
        wr(b[i], NR43, 0x01u);
        n->alignment = 0u;
        wr(b[i], NR44, 0x80u);
        steps(b[i], 20u);
        b[i]->gb->apu.active[3] = 0u; /* as the length leaves it */
        wr(b[i], NR42, 0x00u);
    }
    GBT_CHECK(t, c->gb->apu.noise.background == 1u);
    GBT_CHECK(t, c->gb->apu.noise.counting == 0u);
    GBT_CHECK(t, d->gb->apu.noise.background == 0u);
    counter = c->gb->apu.noise.counter;
    steps(c, 20u);
    GBT_CHECK(t, c->gb->apu.noise.counter != counter);
    /* playing, with a divisor: stopped */
    wr(c, NR42, 0xF0u);
    wr(c, NR44, 0x80u);
    wr(c, NR42, 0x00u);
    GBT_CHECK(t, c->gb->apu.noise.background == 0u);
    /* playing, divisor 0: left counting */
    wr(c, NR42, 0xF0u);
    wr(c, NR43, 0x00u);
    wr(c, NR44, 0x80u);
    wr(c, NR42, 0x00u);
    GBT_CHECK(t, c->gb->apu.noise.background == 1u);
    bench_free(c);
    bench_free(d);
}

/* CH4 on the CGB-E with its counter and LFSR set, NR43 holding `old`. */
static bench *noise_at(uint8_t old, uint16_t counter)
{
    bench *b = bench_new(GB_MODEL_CGB_E);
    gb_apu_noise *n = &b->gb->apu.noise;

    wr(b, NR42, 0xF0u);
    n->alignment = 0u;
    wr(b, NR44, 0x80u);
    b->gb->apu.regs[NR43 - 0x10u] = old;
    n->counter = counter;
    n->lfsr = 0u;
    n->just_reloaded = 0u;
    return b;
}

/* An NR43 write on the CGB-D and E (nr43_write(), 1441-1775; 2196-2231).
 * The counter bit selected moves from the old shift to the new through
 * one selection between, the old shift with the new bit 7, and not
 * through $FF as before the CGB-D. A rising edge from the old to the new
 * steps the LFSR, with the feedback of the instant; so does a pulse of
 * the selection between, low or high, when the new bit 7 is clear. A
 * falling edge and a steady level do nothing. Written just as the
 * counter stepped, the countdown reloads from the new divisor, with
 * nothing added 2 cycles off a multiple of 4 and 2 added on it. */
static void test_nr43(gbt_ctx *t)
{
    bench *b;

    b = noise_at(0x00u, 0x0002u); /* bit 0 low, bit 1 high: a rise */
    wr(b, NR43, 0x10u);
    GBT_CHECK(t, b->gb->apu.noise.lfsr == 0x4000u);
    GBT_CHECK(t, b->gb->apu.noise.narrow == 0u);
    bench_free(b);
    b = noise_at(0x00u, 0x0002u); /* the 7-bit LFSR takes bit 6 too */
    wr(b, NR43, 0x18u);
    GBT_CHECK(t, b->gb->apu.noise.lfsr == 0x4040u);
    bench_free(b);
    b = noise_at(0x10u, 0x0002u); /* high to low: a fall */
    wr(b, NR43, 0x00u);
    GBT_CHECK(t, b->gb->apu.noise.lfsr == 0x0000u);
    bench_free(b);
    b = noise_at(0x00u, 0x0003u); /* high to high, nothing between */
    wr(b, NR43, 0x10u);
    GBT_CHECK(t, b->gb->apu.noise.lfsr == 0x0000u);
    bench_free(b);
    b = noise_at(0x80u, 0x0001u); /* bits 8, 0, 1: low, high, low */
    wr(b, NR43, 0x10u);
    GBT_CHECK(t, b->gb->apu.noise.lfsr == 0x4000u);
    bench_free(b);
    b = noise_at(0x80u, 0x0102u); /* high, low, high */
    wr(b, NR43, 0x10u);
    GBT_CHECK(t, b->gb->apu.noise.lfsr == 0x4000u);
    bench_free(b);
    b = noise_at(0x00u, 0x0000u); /* a steady low: through $FF it is not */
    wr(b, NR43, 0x10u);
    GBT_CHECK(t, b->gb->apu.noise.lfsr == 0x0000u);
    bench_free(b);
    /* nor does a selection that rose across the count just made clock the
     * LFSR first, as it does before the CGB-D (2209-2217): one step, the
     * rising edge's */
    b = noise_at(0x00u, 0x0082u);
    b->gb->apu.noise.just_reloaded = 1u;
    wr(b, NR43, 0x10u);
    GBT_CHECK(t, b->gb->apu.noise.lfsr == 0x4000u);
    bench_free(b);
    /* H3: with the new bit 7 set a low pulse from shift 5 to 8 steps
     * the LFSR and clears bit 13 when bits 14, 12 and 0 are clear
     * (1668-1750); with no hacks it only steps */
    b = noise_at(0x50u, 0x2000u);
    b->gb->apu.noise.lfsr = 0x4001u;
    wr(b, NR43, 0x80u);
#ifdef GB_HACKS
    GBT_CHECK(t, b->gb->apu.noise.lfsr == 0x0000u);
#else
    GBT_CHECK(t, b->gb->apu.noise.lfsr == 0x2000u);
#endif
    bench_free(b);
    /* the count before is not ORed in from the CGB-D on (1470-1472) */
    b = noise_at(0x00u, 0x0002u);
    b->gb->apu.noise.just_reloaded = 1u;
    b->gb->apu.noise.alignment = 4u;
    wr(b, NR43, 0x11u);
    GBT_CHECK(t, b->gb->apu.noise.lfsr == 0x4000u); /* bit 0 was 1 before */
    GBT_CHECK(t, b->gb->apu.noise.countdown == 6u);
    b->gb->apu.noise.alignment = 6u;
    wr(b, NR43, 0x12u);
    GBT_CHECK(t, b->gb->apu.noise.countdown == 8u);
    wr(b, NR43, 0x10u);
    GBT_CHECK(t, b->gb->apu.noise.countdown == 2u);
    bench_free(b);
}

/* A CGB's APU runs on in STOP mode, with DIV still and so no DIV-APU
 * events; a DMG's stands (SameBoy timers_run(), Core/timing.c:299-304). */
static void test_runs_in_stop(gbt_ctx *t)
{
    static const uint8_t code[] = {
        0x3E, 0x10, 0xE0, 0x00, /* LD A,$10; LDH (JOYP),A: the buttons */
        0x10, 0x00,             /* STOP */
        0x18, 0xFE,             /* JR -2 */
    };
    static const gb_model models[2] = {GB_MODEL_CGB_E, GB_MODEL_DMG_B};
    unsigned i;

    for (i = 0; i < 2u; i++) {
        bench *b = bench_new(models[i]);
        gb_apu *a = &b->gb->apu;
        uint8_t index, divider;
        unsigned k;

        memcpy(b->rom + 0x0100, code, sizeof code);
        wr(b, NR22, 0xF0u);
        wr(b, NR23, 0xFDu);
        wr(b, NR24, 0x87u); /* a step every 6 APU cycles */
        for (k = 0; k < 100u && !b->gb->cpu.stopped; k++)
            gb_step(b->gb);
        GBT_CHECK(t, b->gb->cpu.stopped);
        steps(b, 2u);
        gb_apu_run(b->gb);
        index = a->square[1].index;
        divider = a->div_divider;
        steps(b, 3u);
        gb_apu_run(b->gb);
        GBT_CHECK(t,
                  a->square[1].index == (i == 0u ? (index + 1u) & 7u : index));
        steps(b, 5000u); /* more than a DIV-APU period */
        GBT_CHECK(t, a->div_divider == divider);
        GBT_CHECK(t, a->cycles == 0u);
        bench_free(b);
    }
}

/* CH1's sweep on the CGB-C and older, which keep the DMG's cases: the
 * old negate counts as set when NR10 leaves negate mode (1859-1861); a
 * trigger's calculation waits a step more when lf_div is clear in single
 * speed and set in double (2003-2008); and an NR10 write while a
 * calculation is pending takes the DMG's branch of nr10_write_glitch()
 * (1250-1270): past a timer above 1 double speed alone gives the
 * countdown the new shift, and with no timer left the countdown steps on
 * a shift of 0 when lf_div differs from the speed, and on another shift
 * at 1 in double speed alone. */
static bench *sweep_c(int ds, uint8_t lf_div, uint8_t nr10, uint8_t reload,
                      uint8_t calc)
{
    bench *b = bench_new(GB_MODEL_CGB_C);
    gb_apu *a = &b->gb->apu;

    b->gb->cgb.double_speed = (uint8_t)ds;
    wr(b, NR12, 0xF0u);
    wr(b, NR14, 0x80u);
    a->regs[NR10 - 0x10u] = nr10;
    a->lf_div = lf_div;
    a->sweep_reload = reload;
    a->sweep_calc = calc;
    a->sweep_countdown = 0u;
    return b;
}

static void test_sweep_cgb_c(gbt_ctx *t)
{
    static const struct {
        int ds;
        uint8_t lf_div, reload;
    } trig[] = {{0, 0u, 4u}, {0, 1u, 3u}, {1, 0u, 3u}, {1, 1u, 4u}};
    bench *b;
    size_t i;

    b = sweep_c(0, 0u, 0x00u, 0u, 0u);
    b->gb->apu.sweep_shadow = 0x400u;
    b->gb->apu.completed_addend = 0x3FFu; /* $800 with the negate bit */
    wr(b, NR10, 0x00u);
    GBT_CHECK(t, b->gb->apu.active[0] == 0u);
    bench_free(b);
    for (i = 0; i < GBT_COUNT(trig); i++) {
        b = sweep_c(trig[i].ds, trig[i].lf_div, 0x00u, 0u, 0u);
        wr(b, NR12, 0xF0u);
        b->gb->apu.active[0] = 0u;
        wr(b, NR10, 0x11u);
        b->gb->apu.lf_div = trig[i].lf_div;
        wr(b, NR14, 0x80u); /* from off: one step more */
        GBT_CHECK(t, b->gb->apu.sweep_reload == trig[i].reload);
        bench_free(b);
    }
    b = sweep_c(0, 1u, 0x11u, 2u, 1u);
    wr(b, NR10, 0x15u); /* single speed: left alone */
    GBT_CHECK(t, b->gb->apu.sweep_calc == 1u && b->gb->apu.sweep_reload == 2u);
    bench_free(b);
    b = sweep_c(1, 1u, 0x11u, 2u, 1u);
    wr(b, NR10, 0x15u); /* double speed: the new shift */
    GBT_CHECK(t, b->gb->apu.sweep_calc == 5u);
    bench_free(b);
    b = sweep_c(1, 1u, 0x11u, 0u, 1u);
    wr(b, NR10, 0x12u); /* at 1, a shift, double speed: steps and lands */
    GBT_CHECK(t, b->gb->apu.sweep_calc == 0u);
    bench_free(b);
    b = sweep_c(0, 1u, 0x11u, 0u, 1u);
    wr(b, NR10, 0x12u); /* single speed: no step */
    GBT_CHECK(t, b->gb->apu.sweep_calc == 1u);
    bench_free(b);
    b = sweep_c(1, 0u, 0x10u, 0u, 3u);
    wr(b, NR10, 0x10u); /* shift 0, lf_div 0 in double speed: a step */
    GBT_CHECK(t, b->gb->apu.sweep_calc == 2u);
    bench_free(b);
    b = sweep_c(0, 0u, 0x10u, 0u, 3u);
    wr(b, NR10, 0x10u); /* and none in single speed */
    GBT_CHECK(t, b->gb->apu.sweep_calc == 3u);
    bench_free(b);
}

/* PCM12 and PCM34 on a CGB-C and older (memory.c:637-646, pcm_mask): a
 * channel that steps from a level of 0 on the last cycle the read runs
 * reads 0, its old level; a pulse channel on its duty step (1040-1042),
 * CH4 on a counter step that clocks its LFSR, in single speed alone
 * (1128-1130). A step before the last cycle, even one that ends a run
 * the APU splits, from a level other than 0, or on a CGB-D or E, reads
 * the new level, and so does a read after the next run. */
static unsigned pcm_after(gb_model model, unsigned ch, unsigned cycles, int ds,
                          uint8_t old)
{
    bench *b = bench_new(model);
    gb_apu *apu = &b->gb->apu;
    unsigned value;

    b->gb->cgb.double_speed = (uint8_t)ds;
    if (ch == 1u) {
        wr(b, NR21, 0xC0u); /* 75%: every position but one is high */
        wr(b, NR22, 0xF0u);
        wr(b, NR24, 0x80u);
        apu->square[1].delay = 0u;
        apu->square[1].suppressed = 0u;
        apu->square[1].index = 2u;
        apu->square[1].countdown = 1u; /* a step in 2 cycles */
    } else {
        wr(b, NR42, 0xF0u);
        wr(b, NR43, 0x00u); /* the counter's bit 0 clocks the LFSR */
        wr(b, NR44, 0x80u);
        apu->noise.delayed_start = 0u;
        apu->noise.counter = 0u;   /* bit 0 rises on the next step */
        apu->noise.lfsr = 0x02u;   /* and bit 0 of the LFSR with it */
        apu->noise.countdown = 2u; /* in 2 cycles */
    }
    apu->samples[ch] = old;
    if (cycles > 2u)
        apu->restart_hold = 8u; /* runs of 2 cycles, a step ending one */
    apu->cycles = (uint16_t)cycles;
    gb_apu_run(b->gb);
    value = gb_apu_pcm(b->gb, ch == 1u ? 0x76u : 0x77u) >> 4;
    if (apu->samples[ch] != 0xFu) /* the step did not come */
        value = 99u;
    apu->cycles = 1u; /* the next run shows the level */
    gb_apu_run(b->gb);
    if (gb_apu_pcm(b->gb, ch == 1u ? 0x76u : 0x77u) >> 4 != 0xFu)
        value = 98u;
    bench_free(b);
    return value;
}

static void test_pcm_mask(gbt_ctx *t)
{
    unsigned ch;

    for (ch = 1u; ch < 4u; ch += 2u) {
        GBT_CHECK(t, pcm_after(GB_MODEL_CGB_C, ch, 2u, 0, 0u) == 0u);
        GBT_CHECK(t, pcm_after(GB_MODEL_CGB_C, ch, 2u, 0, 5u) == 0xFu);
        GBT_CHECK(t, pcm_after(GB_MODEL_CGB_C, ch, 4u, 0, 0u) == 0xFu);
        GBT_CHECK(t, pcm_after(GB_MODEL_CGB_E, ch, 2u, 0, 0u) == 0xFu);
        GBT_CHECK(t, pcm_after(GB_MODEL_CGB_D, ch, 2u, 0, 0u) == 0xFu);
    }
    GBT_CHECK(t, pcm_after(GB_MODEL_CGB_C, 1u, 2u, 1, 0u) == 0u);
    GBT_CHECK(t, pcm_after(GB_MODEL_CGB_C, 3u, 2u, 1, 0u) == 0xFu);
}

/* Channel ch (0-3) of a core of `model` playing with its length disabled
 * at `left`, the next frame sequencer step one that does not clock
 * lengths. */
static bench *length_bench(gb_model model, unsigned ch, unsigned left)
{
    static const uint8_t nrx1[] = {NR11, 0x16u, NR31, NR41};
    static const uint8_t dac[] = {NR12, NR22, NR30, NR42};
    static const uint8_t nrx4[] = {NR14, NR24, NR34, NR44};
    bench *b = bench_new(model);

    wr(b, dac[ch], 0xF0u);
    wr(b, nrx1[ch], (uint8_t)(0u - left)); /* 64 or 256 minus left */
    b->gb->apu.div_divider = 0u;
    wr(b, nrx4[ch], 0x80u);
    b->gb->apu.div_divider = 1u;
    return b;
}

/* NR52's bit of channel ch. */
static int playing(bench *b, unsigned ch)
{
    return (gb_apu_read(b->gb, NR52) >> ch) & 1;
}

/* On the CGB-B, A and 0 an NRx4 write that finds length disabled clocks
 * it when the next step does not, whatever the write's bit 6 (SameBoy
 * GB_apu_write(), 2025, 2138, `model <= GB_MODEL_CGB_B`, CH1 to CH3;
 * SameSuite's channel_4_extra_length_clocking-cgb0B for CH4, where
 * SameBoy does not); on every other model the bit must be set. The write
 * that empties the counter stops the channel, but for CH3 on the CGB-B
 * (test_extra_length_clock_ch3_b). */
static void test_extra_length_clock(gbt_ctx *t)
{
    static const struct {
        gb_model model;
        int extra;
    } rows[] = {{GB_MODEL_DMG_B, 0}, {GB_MODEL_CGB_E, 0}, {GB_MODEL_CGB_D, 0},
                {GB_MODEL_CGB_C, 0}, {GB_MODEL_CGB_B, 1}, {GB_MODEL_CGB_A, 1},
                {GB_MODEL_CGB_0, 1}, {GB_MODEL_AGB_A, 0}};
    static const uint8_t nrx4[] = {NR14, NR24, NR34, NR44};
    unsigned m, ch;

    for (m = 0; m < GBT_COUNT(rows); m++) {
        unsigned x = rows[m].extra ? 1u : 0u;

        for (ch = 0; ch < 4u; ch++) {
            bench *b = length_bench(rows[m].model, ch, 3u);

            GBT_CHECK(t, b->gb->apu.length[ch] == 3u);
            wr(b, nrx4[ch], 0x00u);
            GBT_CHECK(t, b->gb->apu.length[ch] == 3u - x);
            b->gb->apu.div_divider = 0u; /* the next step clocks lengths */
            wr(b, nrx4[ch], 0x00u);
            GBT_CHECK(t, b->gb->apu.length[ch] == 3u - x);
            b->gb->apu.div_divider = 1u;
            wr(b, nrx4[ch], 0x40u); /* bit 6: every model clocks it */
            GBT_CHECK(t, b->gb->apu.length[ch] == 2u - x);
            wr(b, nrx4[ch], 0x40u); /* enabled already: none does */
            GBT_CHECK(t, b->gb->apu.length[ch] == 2u - x);
            GBT_CHECK(t, playing(b, ch));
            bench_free(b);
            b = length_bench(rows[m].model, ch, 3u);
            wr(b, nrx4[ch], 0x80u); /* a trigger with bit 6 clear */
            GBT_CHECK(t, b->gb->apu.length[ch] == 3u - x);
            bench_free(b);
            if (rows[m].model == GB_MODEL_CGB_B && ch == 2u)
                continue;
            b = length_bench(rows[m].model, ch, 1u);
            wr(b, nrx4[ch], 0x00u);
            GBT_CHECK(t, playing(b, ch) == (x == 0u));
            bench_free(b);
        }
    }
}

/* H9 (docs/HACKS.md): on the CGB-B alone CH3 needs two such writes, the
 * one that empties the counter and another; enabling length, or a write
 * at a step that clocks lengths, is as on the other models. Without
 * GB_HACKS the first stops it. */
static void test_extra_length_clock_ch3_b(gbt_ctx *t)
{
#ifdef GB_HACKS
    int late = 1;
#else
    int late = 0;
#endif
    bench *b = length_bench(GB_MODEL_CGB_B, 2u, 1u);

    wr(b, NR34, 0x00u);
    GBT_CHECK(t, b->gb->apu.length[2] == 0u);
    GBT_CHECK(t, playing(b, 2u) == late);
    b->gb->apu.div_divider = 0u;
    wr(b, NR34, 0x00u);
    GBT_CHECK(t, playing(b, 2u) == late);
    b->gb->apu.div_divider = 1u;
    wr(b, NR34, 0x00u);
    GBT_CHECK(t, !playing(b, 2u));
    bench_free(b);
    b = length_bench(GB_MODEL_CGB_B, 2u, 1u);
    wr(b, NR34, 0x00u);
    wr(b, NR34, 0x40u); /* the second one may enable the length */
    GBT_CHECK(t, !playing(b, 2u));
    bench_free(b);
    /* Enabled at a step that clocks lengths, that step stops it, where a
     * counter at 0 would otherwise play for ever. */
    b = length_bench(GB_MODEL_CGB_B, 2u, 1u);
    b->gb->timer.counter = 0u;
    wr(b, NR34, 0x00u);
    b->gb->apu.div_divider = 2u;
    wr(b, NR34, 0x40u);
    GBT_CHECK(t, playing(b, 2u) == late);
    steps(b, 0x2000u); /* 4 frame sequencer steps */
    GBT_CHECK(t, !playing(b, 2u));
    bench_free(b);
    b = length_bench(GB_MODEL_CGB_B, 2u, 1u);
    wr(b, NR34, 0x40u);
    GBT_CHECK(t, !playing(b, 2u));
    bench_free(b);
    b = length_bench(GB_MODEL_CGB_B, 2u, 1u);
    wr(b, NR34, 0x80u); /* a trigger reloads it, 256 less the clock */
    GBT_CHECK(t, b->gb->apu.length[2] == 255u);
    GBT_CHECK(t, playing(b, 2u));
    bench_free(b);
}

/* cgb0_boot.bin writes no wave RAM ("Initialized by CGB-A and newer, 0s
 * in CGB-0", SameBoy Core/gb.c:1583-1593). */
static void test_wave_ram_after_boot(gbt_ctx *t)
{
    bench *z = bench_new(GB_MODEL_CGB_0), *a = bench_new(GB_MODEL_CGB_A);
    unsigned i;

    for (i = 0; i < 16u; i++) {
        GBT_CHECK(t, z->gb->apu.regs[0x20u + i] == 0x00u);
        GBT_CHECK(t, a->gb->apu.regs[0x20u + i] == ((i & 1u) ? 0xFFu : 0u));
    }
    bench_free(z);
    bench_free(a);
}

int main(void)
{
    static const gbt_case cases[] = {
        {"wave_ram_while_playing", test_wave_ram_while_playing},
        {"wave_retrigger", test_wave_retrigger},
        {"nr30_off", test_nr30_off},
        {"wave_follows_address_bus", test_wave_follows_address_bus},
        {"lengths_while_off", test_lengths_while_off},
        {"duty_read_live", test_duty_read_live},
        {"duty_clock_stops", test_duty_clock_stops},
        {"trigger_phantom_step", test_trigger_phantom_step},
        {"nrx2_written_once", test_nrx2_written_once},
        {"sweep", test_sweep},
        {"sweep_cgb_c", test_sweep_cgb_c},
        {"noise_trigger", test_noise_trigger},
        {"lfsr_feedback", test_lfsr_feedback},
        {"noise_background", test_noise_background},
        {"nr43", test_nr43},
        {"runs_in_stop", test_runs_in_stop},
        {"pcm_mask", test_pcm_mask},
        {"extra_length_clock", test_extra_length_clock},
        {"extra_length_clock_ch3_b", test_extra_length_clock_ch3_b},
        {"wave_ram_after_boot", test_wave_ram_after_boot},
    };

    return gbt_run(cases, sizeof cases / sizeof cases[0]);
}
