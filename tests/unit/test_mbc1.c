/*
 * MBC1 (docs/research/phase-3.md, M5; GBCTR, "MBC1 mapper chip"; Pan
 * Docs, "MBC1"), tested on the cartridge unit itself (src/core/core.h):
 * the mapper registers are written as the CPU would, and every ROM bank
 * holds its own number at its first two bytes, so a read tells which
 * physical bank is mapped. Mooneye's emulator-only/mbc1 tests check the
 * same rules on ROMs verified against a real MBC1B1 chip (D7).
 */
#include "core.h"
#include "gbt.h"

#include <stdlib.h>
#include <string.h>

#define BANK 0x4000u

typedef struct bench {
    gb_cart cart;
    uint8_t *rom;
    size_t size;
} bench;

/* A ROM of size bytes, of cartridge type type and RAM size code ram, with
 * its bank number at the start of each bank and a logo at the front header
 * only, so that it is no MBC1M (phase-10.md, D9), loaded into a fresh
 * cart. */
static bench *bench_new(size_t size, uint8_t type, uint8_t ram)
{
    bench *b = calloc(1, sizeof *b);
    size_t i;

    if (b == NULL || (b->rom = malloc(size)) == NULL)
        abort();
    b->size = size;
    memset(b->rom, 0x00, size);
    for (i = 0; i < size / BANK; i++) {
        b->rom[i * BANK] = (uint8_t)i;
        b->rom[i * BANK + 1u] = (uint8_t)(i >> 8);
    }
    for (i = 0; i < 0x30u; i++)
        b->rom[0x0104u + i] = (uint8_t)(0xCEu + i * 37u);
    b->rom[0x0147] = type;
    b->rom[0x0149] = ram;
    if (gb_cart_load(&b->cart, b->rom, size) != GB_OK)
        abort();
    return b;
}

static void bench_free(bench *b)
{
    free(b->rom);
    free(b);
}

/* The physical bank mapped at $0000-$3FFF (area 0) or $4000-$7FFF. */
static unsigned bank_at(const bench *b, uint16_t base)
{
    return gb_cart_read(&b->cart, base)
           | (unsigned)gb_cart_read(&b->cart, (uint16_t)(base + 1u)) << 8;
}

static void w(bench *b, uint16_t addr, uint8_t value)
{
    gb_cart_write(&b->cart, addr, value);
}

/* --- ROM banking ---------------------------------------------------------- */

/* After power-on BANK1 is 1, BANK2 and MODE 0: bank 0 then bank 1. */
static void test_power_on_maps_banks_0_and_1(gbt_ctx *t)
{
    bench *b = bench_new(0x80000u, 0x01, 0x00);

    GBT_CHECK(t, bank_at(b, 0x0000u) == 0u);
    GBT_CHECK(t, bank_at(b, 0x4000u) == 1u);
    bench_free(b);
}

/* BANK1 holds 5 bits; a value of 0 in those 5 bits selects 1, so writes
 * of $00 and $20 both map bank 1 (GBCTR: the zero check looks at all 5
 * bits, whatever the ROM size). */
static void test_bank1_is_five_bits_and_zero_means_one(gbt_ctx *t)
{
    bench *b = bench_new(0x80000u, 0x01, 0x00);

    w(b, 0x2000u, 0x1F);
    GBT_CHECK(t, bank_at(b, 0x4000u) == 0x1Fu);
    w(b, 0x2000u, 0x00);
    GBT_CHECK(t, bank_at(b, 0x4000u) == 1u);
    w(b, 0x2000u, 0x20);
    GBT_CHECK(t, bank_at(b, 0x4000u) == 1u);
    w(b, 0x3FFFu, 0xE3);
    GBT_CHECK(t, bank_at(b, 0x4000u) == 3u);
    bench_free(b);
}

/* BANK2 supplies bank bits 6-5 of $4000-$7FFF, so BANK1 = 0 maps $21,
 * $41 or $61, never $20 (GBCTR; Pan Docs, "MBC1"). */
static void test_bank2_supplies_the_upper_bits(gbt_ctx *t)
{
    bench *b = bench_new(0x200000u, 0x01, 0x00);

    w(b, 0x4000u, 0x03);
    w(b, 0x2000u, 0x00);
    GBT_CHECK(t, bank_at(b, 0x4000u) == 0x61u);
    w(b, 0x2000u, 0x05);
    GBT_CHECK(t, bank_at(b, 0x4000u) == 0x65u);
    w(b, 0x5FFFu, 0xFE); /* 2 bits: 2 */
    GBT_CHECK(t, bank_at(b, 0x4000u) == 0x45u);
    bench_free(b);
}

/* MODE 1 also applies BANK2 to $0000-$3FFF: bank BANK2 << 5 (GBCTR). */
static void test_mode_1_banks_area_0(gbt_ctx *t)
{
    bench *b = bench_new(0x200000u, 0x01, 0x00);

    w(b, 0x4000u, 0x02);
    GBT_CHECK(t, bank_at(b, 0x0000u) == 0u);
    w(b, 0x6000u, 0x01);
    GBT_CHECK(t, bank_at(b, 0x0000u) == 0x40u);
    GBT_CHECK(t, bank_at(b, 0x4000u) == 0x41u);
    w(b, 0x7FFFu, 0x00);
    GBT_CHECK(t, bank_at(b, 0x0000u) == 0u);
    bench_free(b);
}

/* Bank numbers wrap on the ROM size: on 256 KiB (16 banks), BANK1 = $11
 * maps bank 1, and MODE 1 with BANK2 = 1 maps bank 0 at $0000. */
static void test_banks_wrap_on_rom_size(gbt_ctx *t)
{
    bench *b = bench_new(0x40000u, 0x01, 0x00);

    w(b, 0x2000u, 0x11);
    GBT_CHECK(t, bank_at(b, 0x4000u) == 1u);
    w(b, 0x4000u, 0x01);
    w(b, 0x6000u, 0x01);
    GBT_CHECK(t, bank_at(b, 0x0000u) == 0u);
    bench_free(b);
}

/* --- RAM ------------------------------------------------------------------ */

/* RAMG enables RAM when its low nibble is $A, whatever the high nibble;
 * disabled RAM ignores writes and nothing drives the bus, $FF (GBCTR;
 * Mooneye bits_ramg). */
static void test_ramg_enables_ram(gbt_ctx *t)
{
    bench *b = bench_new(0x10000u, 0x03, 0x02);

    w(b, 0xA000u, 0x12);
    GBT_CHECK(t, gb_cart_read(&b->cart, 0xA000u) == 0xFFu);
    w(b, 0x0000u, 0x0A);
    w(b, 0xA000u, 0x12);
    GBT_CHECK(t, gb_cart_read(&b->cart, 0xA000u) == 0x12u);
    w(b, 0x1FFFu, 0x0B);
    GBT_CHECK(t, gb_cart_read(&b->cart, 0xA000u) == 0xFFu);
    w(b, 0x1000u, 0xFA);
    GBT_CHECK(t, gb_cart_read(&b->cart, 0xA000u) == 0x12u);
    bench_free(b);
}

/* With 32 KiB of RAM, MODE 1 maps the RAM bank in BANK2 and MODE 0 always
 * bank 0 (GBCTR; Mooneye ram_256kb). */
static void test_ram_banks_follow_mode(gbt_ctx *t)
{
    bench *b = bench_new(0x10000u, 0x03, 0x03);
    unsigned i;

    w(b, 0x0000u, 0x0A);
    w(b, 0x6000u, 0x01);
    for (i = 0; i < 4u; i++) {
        w(b, 0x4000u, (uint8_t)i);
        w(b, 0xBFFFu, (uint8_t)(0x40u + i));
    }
    for (i = 0; i < 4u; i++) {
        w(b, 0x4000u, (uint8_t)i);
        GBT_CHECK(t, gb_cart_read(&b->cart, 0xBFFFu) == 0x40u + i);
    }
    w(b, 0x6000u, 0x00);
    GBT_CHECK(t, gb_cart_read(&b->cart, 0xBFFFu) == 0x40u);
    bench_free(b);
}

/* With one 8 KiB bank every RAM bank number reaches it (Mooneye
 * ram_64kb), and a cartridge type without RAM reads $FF even when
 * enabled. */
static void test_ram_wraps_and_absent_ram_reads_ff(gbt_ctx *t)
{
    bench *b = bench_new(0x10000u, 0x03, 0x02);
    bench *none = bench_new(0x10000u, 0x01, 0x00);

    w(b, 0x0000u, 0x0A);
    w(b, 0x6000u, 0x01);
    w(b, 0xA123u, 0x77);
    w(b, 0x4000u, 0x03);
    GBT_CHECK(t, gb_cart_read(&b->cart, 0xA123u) == 0x77u);

    w(none, 0x0000u, 0x0A);
    w(none, 0xA000u, 0x00);
    GBT_CHECK(t, gb_cart_read(&none->cart, 0xA000u) == 0xFFu);
    bench_free(b);
    bench_free(none);
}

int main(void)
{
    static const gbt_case cases[] = {
        {"power-on maps banks 0 and 1", test_power_on_maps_banks_0_and_1},
        {"BANK1 is five bits and zero means one",
         test_bank1_is_five_bits_and_zero_means_one},
        {"BANK2 supplies the upper bits", test_bank2_supplies_the_upper_bits},
        {"MODE 1 banks area 0", test_mode_1_banks_area_0},
        {"banks wrap on the ROM size", test_banks_wrap_on_rom_size},
        {"RAMG enables RAM", test_ramg_enables_ram},
        {"RAM banks follow MODE", test_ram_banks_follow_mode},
        {"RAM wraps and absent RAM reads $FF",
         test_ram_wraps_and_absent_ram_reads_ff},
    };
    return gbt_run(cases, GBT_COUNT(cases));
}
