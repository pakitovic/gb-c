/*
 * The APU's registers and power (docs/research/phase-8.md, M2, D22 second
 * step), through the public API: the read masks, NR52's power switch and
 * channel flags, the DMG length writes taken while powered off, and a DAC
 * turned off stopping its channel.
 *
 * Each case runs LD A,n / LDH (r),A pairs from $0100 with no boot ROM, so
 * the APU starts as the boot ROM leaves it: powered, CH1 still on (D15),
 * and reads the registers back with gb_peek().
 */
#include "gb/gb.h"

#include <stdlib.h>
#include <string.h>

#include "gbt.h"

#define ROM_SIZE 0x8000u
#define NR52     0xFF26u

typedef struct bench {
    void *memory;
    gb_core_t *gb;
    uint8_t rom[ROM_SIZE];
} bench;

typedef struct write {
    uint8_t reg; /* low byte of $FF10-$FF3F */
    uint8_t value;
} write;

static bench *bench_new(void)
{
    bench *b = calloc(1, sizeof *b);

    if (b == NULL)
        abort();
    b->memory = malloc(gb_core_size());
    if (b->memory == NULL
        || gb_init(b->memory, gb_core_size(), GB_MODEL_DMG_B, &b->gb) != GB_OK
        || gb_load_rom(b->gb, b->rom, sizeof b->rom) != GB_OK)
        abort();
    return b;
}

/* Runs the writes from $0100 after a reset: LD A,value then LDH (reg),A,
 * two instructions each. */
static void run(bench *b, const write *w, size_t n)
{
    size_t i, pc = 0x0100u;

    for (i = 0; i < n; i++) {
        b->rom[pc++] = 0x3Eu; /* LD A,n */
        b->rom[pc++] = w[i].value;
        b->rom[pc++] = 0xE0u; /* LDH (n),A */
        b->rom[pc++] = w[i].reg;
    }
    gb_reset(b->gb);
    for (i = 0; i < 2u * n; i++)
        gb_step(b->gb);
}

static void bench_free(bench *b)
{
    free(b->memory);
    free(b);
}

static uint8_t peek(const bench *b, unsigned reg)
{
    return gb_peek(b->gb, (uint16_t)(0xFF00u | reg));
}

/* The bits that read 1 whatever was written (Pan Docs, "Audio Registers";
 * SameBoy Core/apu.c, GB_apu_read(), read_mask), $FF10-$FF2F. NR52's
 * entry is not used: NR52 reads its own way. */
static const uint8_t mask[0x20] = {
    0x80, 0x3F, 0x00, 0xFF, 0xBF, 0xFF, 0x3F, 0x00, 0xFF, 0xBF, 0x7F,
    0xFF, 0x9F, 0xFF, 0xBF, 0xFF, 0xFF, 0x00, 0x00, 0xBF, 0x00, 0x00,
    0x70, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

/* Writing 0 to every register but NR52 reads back its mask; writing $FF
 * reads $FF (Pan Docs, "Audio Registers"). */
static void test_read_masks(gbt_ctx *t)
{
    bench *b = bench_new();
    write w[0x20];
    unsigned reg;
    size_t n;

    for (n = 0, reg = 0x10u; reg <= 0x2Fu; reg++)
        if (reg != 0x26u)
            w[n++] = (write){(uint8_t)reg, 0x00u};
    run(b, w, n);
    for (reg = 0x10u; reg <= 0x2Fu; reg++)
        if (reg != 0x26u)
            GBT_CHECK(t, peek(b, reg) == mask[reg - 0x10u]);
    for (n = 0, reg = 0x10u; reg <= 0x2Fu; reg++)
        if (reg != 0x26u)
            w[n++] = (write){(uint8_t)reg, 0xFFu};
    run(b, w, n);
    for (reg = 0x10u; reg <= 0x2Fu; reg++)
        if (reg != 0x26u)
            GBT_CHECK(t, peek(b, reg) == 0xFFu);
    bench_free(b);
}

/* Wave RAM reads as written while CH3 is off (Pan Docs, "Wave pattern
 * RAM"). */
static void test_wave_ram(gbt_ctx *t)
{
    bench *b = bench_new();
    static const write w[] = {{0x30u, 0x12u}, {0x3Fu, 0xEDu}};

    run(b, w, 2);
    GBT_CHECK(t, peek(b, 0x30u) == 0x12u);
    GBT_CHECK(t, peek(b, 0x3Fu) == 0xEDu);
    bench_free(b);
}

/* Bits 3-0 of NR52 are the channels' flags, read-only; bits 6-4 read 1
 * (Pan Docs, "NR52"). The boot ROM leaves CH1 on. */
static void test_nr52_flags_read_only(gbt_ctx *t)
{
    bench *b = bench_new();
    static const write w[] = {{0x26u, 0x8Eu}};

    run(b, NULL, 0);
    GBT_CHECK(t, gb_peek(b->gb, NR52) == 0xF1u);
    run(b, w, 1);
    GBT_CHECK(t, gb_peek(b->gb, NR52) == 0xF1u);
    bench_free(b);
}

/* Turning the APU off clears NR10-NR51 and every channel's flag, and keeps
 * wave RAM (Pan Docs, "NR52"; SameBoy GB_apu_write(), NR52 case). */
static void test_power_off_clears(gbt_ctx *t)
{
    bench *b = bench_new();
    static const write w[] = {{0x30u, 0x5Au}, {0x26u, 0x00u}};
    unsigned reg;

    run(b, w, 2);
    GBT_CHECK(t, gb_peek(b->gb, NR52) == 0x70u);
    for (reg = 0x10u; reg <= 0x2Fu; reg++)
        if (reg != 0x26u)
            GBT_CHECK(t, peek(b, reg) == mask[reg - 0x10u]);
    GBT_CHECK(t, peek(b, 0x30u) == 0x5Au);
    bench_free(b);
}

/* Powered off, NR10-NR51 ignore writes, but a DMG takes NR11, NR21, NR31
 * and NR41, minus the duty bits of NR11 and NR21 (Pan Docs, "NR52";
 * SameBoy GB_apu_write(), the guard and the NR11/NR21 case). Wave RAM
 * stays writable. Turning the APU on again keeps what was written. */
static void test_writes_while_off(gbt_ctx *t)
{
    bench *b = bench_new();
    static const write w[] = {{0x26u, 0x00u}, {0x12u, 0xF0u}, {0x24u, 0x77u},
                              {0x25u, 0xFFu}, {0x11u, 0xFFu}, {0x16u, 0xC5u},
                              {0x30u, 0xA5u}, {0x26u, 0x80u}};

    run(b, w, 8);
    GBT_CHECK(t, gb_peek(b->gb, NR52) == 0xF0u);
    GBT_CHECK(t, peek(b, 0x12u) == 0x00u);
    GBT_CHECK(t, peek(b, 0x24u) == 0x00u);
    GBT_CHECK(t, peek(b, 0x25u) == 0x00u);
    GBT_CHECK(t, peek(b, 0x11u) == 0x3Fu);
    GBT_CHECK(t, peek(b, 0x16u) == 0x3Fu);
    GBT_CHECK(t, peek(b, 0x30u) == 0xA5u);
    bench_free(b);
}

/* Powered on, a write of NR11's duty is kept (the off case above drops
 * it). */
static void test_duty_kept_while_on(gbt_ctx *t)
{
    bench *b = bench_new();
    static const write w[] = {{0x11u, 0x40u}};

    run(b, w, 1);
    GBT_CHECK(t, peek(b, 0x11u) == 0x7Fu);
    bench_free(b);
}

/* Turning the APU on while it is on changes nothing. */
static void test_power_on_twice(gbt_ctx *t)
{
    bench *b = bench_new();
    static const write w[] = {{0x26u, 0x80u}};

    run(b, w, 1);
    GBT_CHECK(t, gb_peek(b->gb, NR52) == 0xF1u);
    GBT_CHECK(t, peek(b, 0x24u) == 0x77u);
    bench_free(b);
}

/* A DAC is on while NRx2's top five bits are not all 0; turning it off
 * turns its channel off, while volume 0 with an increasing envelope keeps
 * it on (Pan Docs, "Audio Details", "DACs"; SameBoy GB_apu_write(), NR12
 * case). */
static void test_dac_off_stops_channel(gbt_ctx *t)
{
    bench *b = bench_new();
    static const write on[] = {{0x12u, 0x08u}};
    static const write off[] = {{0x12u, 0x07u}};

    run(b, on, 1);
    GBT_CHECK(t, gb_peek(b->gb, NR52) == 0xF1u);
    run(b, off, 1);
    GBT_CHECK(t, gb_peek(b->gb, NR52) == 0xF0u);
    bench_free(b);
}

/* A trigger turns its channel on if its DAC is on, and only then (Pan
 * Docs, "NRx4", "Audio Details"; SameBoy GB_apu_write(), NRx4 cases). */
static void test_trigger_needs_dac(gbt_ctx *t)
{
    bench *b = bench_new();
    static const write w[] = {{0x17u, 0xF0u},
                              {0x19u, 0x80u}, /* CH2 */
                              {0x21u, 0x00u},
                              {0x23u, 0x80u}}; /* CH4 */

    run(b, w, 4);
    GBT_CHECK(t, gb_peek(b->gb, NR52) == 0xF3u);
    bench_free(b);
}

/* While CH3 plays, a DMG reaches wave RAM only on the clock CH3 reads it
 * (Pan Docs, "Wave pattern RAM"; SameBoy GB_apu_read(), GB_apu_write()):
 * reads meet $FF and writes are lost until that window is modelled. */
static void test_wave_ram_while_ch3_plays(gbt_ctx *t)
{
    bench *b = bench_new();
    static const write w[] = {
        {0x30u, 0x12u}, {0x1Au, 0x80u}, {0x1Eu, 0x80u}, {0x30u, 0x34u}};
    static const write stop[] = {{0x30u, 0x12u},
                                 {0x1Au, 0x80u},
                                 {0x1Eu, 0x80u},
                                 {0x30u, 0x34u},
                                 {0x1Au, 0x00u}};

    run(b, w, 4);
    GBT_CHECK(t, gb_peek(b->gb, NR52) == 0xF5u);
    GBT_CHECK(t, peek(b, 0x30u) == 0xFFu);
    run(b, stop, 5);
    GBT_CHECK(t, gb_peek(b->gb, NR52) == 0xF1u);
    GBT_CHECK(t, peek(b, 0x30u) == 0x12u);
    bench_free(b);
}

/* CH3's DAC is NR30 bit 7 alone: $7F turns a playing CH3 off, and a
 * trigger after it leaves CH3 off (Pan Docs, "NR30"; SameBoy
 * GB_apu_is_DAC_enabled(), NR30 case). */
static void test_ch3_dac_is_bit_7(gbt_ctx *t)
{
    bench *b = bench_new();
    static const write w[] = {{0x1Au, 0x80u}, {0x1Eu, 0x80u}, {0x1Au, 0x7Fu}};
    static const write again[] = {{0x1Au, 0x7Fu}, {0x1Eu, 0x80u}};

    run(b, w, 3);
    GBT_CHECK(t, gb_peek(b->gb, NR52) == 0xF1u);
    run(b, again, 2);
    GBT_CHECK(t, gb_peek(b->gb, NR52) == 0xF1u);
    bench_free(b);
}

/* SameBoy draws wave RAM's bytes 0-14 only and leaves $FF3F at the 0 of
 * its reset, which zeroes io_registers (Core/gb.c:1612, the loop's bound,
 * and :1715, GB_reset()'s memset): a byte written there does not survive
 * gb_reset(). */
static void test_reset_clears_last_wave_byte(gbt_ctx *t)
{
    bench *b = bench_new();
    static const write w[] = {{0x3Fu, 0x5Au}};

    run(b, w, 1);
    GBT_CHECK(t, peek(b, 0x3Fu) == 0x5Au);
    gb_reset(b->gb);
    GBT_CHECK(t, peek(b, 0x3Fu) == 0x00u);
    bench_free(b);
}

/* With a boot ROM, gb_reset() is a power-on: the APU starts off and every
 * register 0 (SameBoy GB_reset(), a memset of its state; docs/research/
 * phase-8.md, D14). The boot ROM here only loops. */
static void test_power_on_state(gbt_ctx *t)
{
    bench *b = bench_new();
    static uint8_t boot[GB_DMG_BOOT_ROM_SIZE] = {0x18u, 0xFEu}; /* JR -2 */
    unsigned reg;

    if (gb_load_boot_rom(b->gb, boot, sizeof boot) != GB_OK)
        abort();
    gb_reset(b->gb);
    GBT_CHECK(t, gb_peek(b->gb, NR52) == 0x70u);
    for (reg = 0x10u; reg <= 0x2Fu; reg++)
        if (reg != 0x26u)
            GBT_CHECK(t, peek(b, reg) == mask[reg - 0x10u]);
    bench_free(b);
}

int main(void)
{
    static const gbt_case cases[] = {
        {"each register reads its mask", test_read_masks},
        {"wave RAM reads as written", test_wave_ram},
        {"NR52's channel flags are read-only", test_nr52_flags_read_only},
        {"power-off clears NR10-NR51, keeps wave RAM", test_power_off_clears},
        {"powered off, only the length registers take writes",
         test_writes_while_off},
        {"powered on, NR11 keeps its duty", test_duty_kept_while_on},
        {"power-on while on changes nothing", test_power_on_twice},
        {"a DAC turned off stops its channel", test_dac_off_stops_channel},
        {"a trigger turns its channel on only with its DAC on",
         test_trigger_needs_dac},
        {"wave RAM reads $FF and drops writes while CH3 plays",
         test_wave_ram_while_ch3_plays},
        {"a power-on starts the APU off and cleared", test_power_on_state},
        {"CH3's DAC is NR30 bit 7 alone", test_ch3_dac_is_bit_7},
        {"gb_reset() clears $FF3F, which power-on does not draw",
         test_reset_clears_last_wave_byte},
    };

    return gbt_run(cases, GBT_COUNT(cases));
}
