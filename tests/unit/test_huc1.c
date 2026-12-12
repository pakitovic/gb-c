/*
 * HuC1 (docs/research/phase-10.md, M5, M8, D12, D13; Pan Docs, "HuC1"),
 * tested on the cartridge unit itself (src/core/core.h), as test_mbc1
 * does: every ROM bank holds its bank number at its first byte, so a read
 * tells which bank is mapped. SameBoy is the oracle (write_mbc(),
 * memory.c:940-945; read_mbc_ram(), :400-411; write_mbc_ram(),
 * :1274-1282), docboy (huc1.tpp) read beside it.
 */
#include "core.h"
#include "gbt.h"

#include <stdlib.h>
#include <string.h>

#define BANK    0x4000u
#define RAMBANK 0x2000u

typedef struct bench {
    gb_cart cart;
    uint8_t *rom;
} bench;

/* A HuC1 ROM ($FF) of size bytes with RAM size code ram, loaded into a
 * fresh cart. */
static bench *bench_new(size_t size, uint8_t ram)
{
    bench *b = calloc(1, sizeof *b);
    size_t i;

    if (b == NULL || (b->rom = calloc(1, size)) == NULL)
        abort();
    for (i = 0; i < size / BANK; i++)
        b->rom[i * BANK] = (uint8_t)i;
    b->rom[0x0147] = 0xFF;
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

static void w(bench *b, uint16_t addr, uint8_t value)
{
    gb_cart_write(&b->cart, addr, value);
}

static uint8_t r(const bench *b, uint16_t addr)
{
    return gb_cart_read(&b->cart, addr);
}

/* --- The header and the battery (D9, D13) --------------------------------- */

/* $FF is HuC1 with RAM and a battery (SameBoy GB_cart_defs, mbc.c:43); the
 * .sav is the raw RAM, as SameBoy's (D13). The local games declare 32 KiB
 * ($03, M5). */
static void test_header_and_sav(gbt_ctx *t)
{
    bench *b = bench_new(0x100000u, 0x03);
    uint8_t *sav = malloc(0x8000u);
    size_t i;

    if (sav == NULL)
        abort();
    GBT_CHECK(t, b->cart.mapper == GB_MAPPER_HUC1);
    GBT_CHECK(t, b->cart.ram_size == 0x8000u);
    GBT_CHECK(t, gb_cart_battery_size(&b->cart) == 0x8000u);
    for (i = 0; i < 4u; i++) {
        w(b, 0x4000u, (uint8_t)i);
        w(b, 0xA000u, (uint8_t)(0x10u + i));
    }
    GBT_CHECK(t,
              gb_cart_save_battery(&b->cart, 0u, GB_CLOCK_HZ, sav, 0x8000u, 0u)
                  == GB_OK);
    for (i = 0; i < 4u; i++)
        GBT_CHECK(t, sav[i * RAMBANK] == 0x10u + i);
    GBT_CHECK(t, sav[1] == 0xFFu);
    free(sav);
    bench_free(b);
}

/* --- ROM banking ---------------------------------------------------------- */

/* At power-on $0000-$3FFF maps bank 0 and $4000-$7FFF bank 1 (SameBoy
 * GB_reset_mbc(), mbc.c:291; docboy reset(), huc1.tpp:175-180). */
static void test_power_on_maps_banks_0_and_1(gbt_ctx *t)
{
    bench *b = bench_new(0x100000u, 0x03);

    GBT_CHECK(t, r(b, 0x0000u) == 0u);
    GBT_CHECK(t, r(b, 0x4000u) == 1u);
    bench_free(b);
}

/* $2000-$3FFF selects a 6-bit bank for $4000-$7FFF, bank 0 included: no
 * 0 -> 1 rule (SameBoy bank_low:6, gb.h:486, mapped as is, mbc.c:140-143;
 * docboy turns 0 into 1, M5). $0000-$3FFF stays bank 0. Checked on a
 * 1 MiB ROM, 64 banks, at every bank, through both ends of the range. */
static void test_rom_bank_is_six_bits_with_bank_0(gbt_ctx *t)
{
    bench *b = bench_new(0x100000u, 0x03);
    unsigned bank;

    for (bank = 0; bank < 0x100u; bank++) {
        w(b, (uint16_t)(bank % 2u ? 0x3FFFu : 0x2000u), (uint8_t)bank);
        if (!GBT_CHECK(t, r(b, 0x4000u) == (bank & 0x3Fu)))
            break;
    }
    GBT_CHECK(t, r(b, 0x0000u) == 0u);
    bench_free(b);
}

/* A bank past a smaller ROM's end wraps on its size: 16 banks in 256 KiB,
 * so bank $23 maps bank 3 (SameBoy rom_size - 1). */
static void test_banks_wrap_on_rom_size(gbt_ctx *t)
{
    bench *b = bench_new(0x40000u, 0x03);

    w(b, 0x2000u, 0x23);
    GBT_CHECK(t, r(b, 0x4000u) == 3u);
    bench_free(b);
}

/* --- RAM ------------------------------------------------------------------ */

/* No RAM enable: in RAM mode the RAM answers at once (SameBoy leaves HuC1
 * out of its mbc_ram_enable checks, memory.c:400-403, :1270; Pan Docs).
 * It powers on at $FF, as every board's (D12). */
static void test_ram_needs_no_enable(gbt_ctx *t)
{
    bench *b = bench_new(0x100000u, 0x03);

    GBT_CHECK(t, gb_cart_drives(&b->cart, 0xA000u));
    GBT_CHECK(t, r(b, 0xA000u) == 0xFFu);
    w(b, 0xA000u, 0x12);
    w(b, 0xBFFFu, 0x34);
    GBT_CHECK(t, r(b, 0xA000u) == 0x12u);
    GBT_CHECK(t, r(b, 0xBFFFu) == 0x34u);
    bench_free(b);
}

/* $4000-$5FFF selects a 3-bit RAM bank (SameBoy bank_high:3, gb.h:487;
 * docboy keeps 2), masked by the RAM's size: with 128 KiB the eighth bank
 * is the last one reached, with 32 KiB bank 5 is bank 1. */
static void test_ram_bank_is_three_bits(gbt_ctx *t)
{
    bench *big = bench_new(0x100000u, 0x04);
    bench *b = bench_new(0x100000u, 0x03);
    unsigned bank;

    for (bank = 0; bank < 16u; bank++) {
        w(big, 0x4000u, (uint8_t)bank);
        w(big, 0xA000u, (uint8_t)(0x40u + bank));
    }
    for (bank = 0; bank < 16u; bank++)
        GBT_CHECK(t, big->cart.ram[bank * RAMBANK]
                         == (bank < 8u ? 0x48u + bank : 0xFFu));
    w(b, 0x4000u, 0x01);
    w(b, 0xA000u, 0x11);
    w(b, 0x5FFFu, 0x05);
    GBT_CHECK(t, r(b, 0xA000u) == 0x11u);
    bench_free(big);
    bench_free(b);
}

/* --- Infrared (M8) -------------------------------------------------------- */

/* $0000-$1FFF picks the mode by its low nibble: $xE is IR mode, anything
 * else RAM mode (SameBoy (value & 0xF) == 0xE; docboy the same). In IR
 * mode $A000-$BFFF reads $C0, the receiver dark with no peer, and a
 * write, the LED, goes nowhere and leaves the RAM alone (SameBoy's
 * infrared callback is not set; phase 20). */
static void test_ir_mode_reads_dark(gbt_ctx *t)
{
    static const uint8_t ir[] = {0x0E, 0x1E, 0xFE};
    static const uint8_t ram[] = {0x00, 0x0A, 0x0F, 0xEF};
    bench *b = bench_new(0x100000u, 0x03);
    size_t i;

    w(b, 0xA000u, 0x5A);
    for (i = 0; i < GBT_COUNT(ir); i++) {
        w(b, (uint16_t)(i % 2u ? 0x1FFFu : 0x0000u), ir[i]);
        GBT_CHECK(t, gb_cart_drives(&b->cart, 0xA000u));
        GBT_CHECK(t, r(b, 0xA000u) == 0xC0u);
        GBT_CHECK(t, r(b, 0xBFFFu) == 0xC0u);
        w(b, 0xA000u, 0x01);
        w(b, 0xA000u, 0x00);
    }
    for (i = 0; i < GBT_COUNT(ram); i++) {
        w(b, 0x0000u, 0x0E);
        w(b, 0x1000u, ram[i]);
        GBT_CHECK(t, r(b, 0xA000u) == 0x5Au);
    }
    bench_free(b);
}

/* With no RAM, RAM mode drives nothing and reads $FF, as SameBoy's open
 * bus when it has no RAM (memory.c:435-438); IR mode still answers $C0,
 * which SameBoy returns before it looks for RAM (:409-411). */
static void test_no_ram(gbt_ctx *t)
{
    bench *b = bench_new(0x40000u, 0x00);

    GBT_CHECK(t, !gb_cart_drives(&b->cart, 0xA000u));
    w(b, 0xA000u, 0x12);
    GBT_CHECK(t, r(b, 0xA000u) == 0xFFu);
    GBT_CHECK(t, gb_cart_battery_size(&b->cart) == 0u);
    w(b, 0x0000u, 0x0E);
    GBT_CHECK(t, gb_cart_drives(&b->cart, 0xA000u));
    GBT_CHECK(t, r(b, 0xA000u) == 0xC0u);
    bench_free(b);
}

/* --- The rest ------------------------------------------------------------- */

/* $6000-$7FFF decodes nothing (SameBoy's HuC1 case has no $6000 or $7000
 * branch; Pan Docs). */
static void test_upper_writes_go_nowhere(gbt_ctx *t)
{
    bench *b = bench_new(0x100000u, 0x03);
    unsigned addr;

    w(b, 0x2000u, 0x05);
    w(b, 0x4000u, 0x02);
    w(b, 0xA000u, 0x77);
    for (addr = 0x6000u; addr < 0x8000u; addr += 0x100u)
        w(b, (uint16_t)addr, 0x0E);
    GBT_CHECK(t, r(b, 0x4000u) == 5u);
    GBT_CHECK(t, r(b, 0xA000u) == 0x77u);
    bench_free(b);
}

/* A reset maps banks 0 and 1 again in RAM mode and keeps the RAM, as
 * SameBoy's reset zeroes the registers and GB_reset_mbc() maps bank 1. */
static void test_reset_restores_the_registers(gbt_ctx *t)
{
    bench *b = bench_new(0x100000u, 0x03);

    w(b, 0x4000u, 0x02);
    w(b, 0xA000u, 0x42);
    w(b, 0x2000u, 0x09);
    w(b, 0x0000u, 0x0E);
    gb_cart_reset(&b->cart);
    GBT_CHECK(t, r(b, 0x4000u) == 1u);
    GBT_CHECK(t, r(b, 0xA000u) == 0xFFu);
    w(b, 0x4000u, 0x02);
    GBT_CHECK(t, r(b, 0xA000u) == 0x42u);
    bench_free(b);
}

int main(void)
{
    static const gbt_case cases[] = {
        {"header and .sav", test_header_and_sav},
        {"power-on maps banks 0 and 1", test_power_on_maps_banks_0_and_1},
        {"ROM bank is six bits with bank 0",
         test_rom_bank_is_six_bits_with_bank_0},
        {"banks wrap on ROM size", test_banks_wrap_on_rom_size},
        {"RAM needs no enable", test_ram_needs_no_enable},
        {"RAM bank is three bits", test_ram_bank_is_three_bits},
        {"IR mode reads dark", test_ir_mode_reads_dark},
        {"no RAM", test_no_ram},
        {"upper writes go nowhere", test_upper_writes_go_nowhere},
        {"reset restores the registers", test_reset_restores_the_registers},
    };
    return gbt_run(cases, GBT_COUNT(cases));
}
