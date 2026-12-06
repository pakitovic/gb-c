/*
 * MBC2 (docs/research/phase-7.md, M1, D12; GBCTR, "MBC2 mapper chip"; Pan
 * Docs, "MBC2"), tested on the cartridge unit itself (src/core/core.h), as
 * test_mbc1 does: every ROM bank holds its own number at its first byte,
 * so a read tells which physical bank is mapped. Mooneye's
 * emulator-only/mbc2 tests check the same rules on ROMs verified against
 * a real MBC2A chip.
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

/* A ROM of size bytes, of cartridge type type ($05 or $06) and RAM size
 * code ram, with its bank number at the start of each bank, loaded into a
 * fresh cart. */
static bench *bench_new(size_t size, uint8_t type, uint8_t ram)
{
    bench *b = calloc(1, sizeof *b);
    size_t i;

    if (b == NULL || (b->rom = malloc(size)) == NULL)
        abort();
    b->size = size;
    memset(b->rom, 0x00, size);
    for (i = 0; i < size / BANK; i++)
        b->rom[i * BANK] = (uint8_t)i;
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

static void w(bench *b, uint16_t addr, uint8_t value)
{
    gb_cart_write(&b->cart, addr, value);
}

static uint8_t r(const bench *b, uint16_t addr)
{
    return gb_cart_read(&b->cart, addr);
}

/* --- The header (M8) ------------------------------------------------------ */

/* Both MBC2 types hold the chip's 512 cells whatever $0149 says, and only
 * $06 has a battery (Pan Docs, "The Cartridge Header"; SameBoy
 * GB_cart_defs, mbc.c:14-15, and mbc_ram_size = 0x200, mbc.c:211-212). */
static void test_header_gives_512_cells(gbt_ctx *t)
{
    bench *plain = bench_new(0x40000u, 0x05, 0x00);
    bench *battery = bench_new(0x40000u, 0x06, 0x03);

    GBT_CHECK(t, plain->cart.ram_size == 0x200u);
    GBT_CHECK(t, plain->cart.battery == 0u);
    GBT_CHECK(t, battery->cart.ram_size == 0x200u);
    GBT_CHECK(t, battery->cart.battery == 1u);
    bench_free(plain);
    bench_free(battery);
}

/* --- ROM banking ---------------------------------------------------------- */

/* After power-on ROMB maps bank 1; $0000-$3FFF is always bank 0 (GBCTR;
 * SameBoy's ROMB of 0 after GB_reset(), read as 1 by mbc.c:82-87). */
static void test_power_on_maps_banks_0_and_1(gbt_ctx *t)
{
    bench *b = bench_new(0x40000u, 0x05, 0x00);

    GBT_CHECK(t, b->cart.regs.mbc2.romb == 0u); /* the raw register */
    GBT_CHECK(t, r(b, 0x0000u) == 0u);
    GBT_CHECK(t, r(b, 0x4000u) == 1u);
    w(b, 0x2100u, 0x0F);
    GBT_CHECK(t, r(b, 0x0000u) == 0u);
    bench_free(b);
}

/* ROMB holds 4 bits, and 0 in them selects 1: $10 maps bank 1, $13 bank 3
 * (GBCTR; SameBoy mbc2.rom_bank:4, gb.h:438, and mbc.c:82-87). */
static void test_romb_is_four_bits_and_zero_means_one(gbt_ctx *t)
{
    bench *b = bench_new(0x40000u, 0x05, 0x00);
    unsigned v;

    for (v = 0; v < 0x100u; v++) {
        unsigned want = (v & 0x0Fu) != 0u ? (v & 0x0Fu) : 1u;

        w(b, 0x0100u, (uint8_t)v);
        if (!GBT_CHECK(t, r(b, 0x4000u) == want))
            break;
    }
    bench_free(b);
}

/* Address bit 8 alone picks the register across $0000-$3FFF: A8 = 1 is
 * ROMB, A8 = 0 is RAMG (GBCTR; SameBoy addr & 0x4100, memory.c:853-856;
 * docboy test_bit<8>). Checked at every address of the range. */
static void test_a8_picks_the_register(gbt_ctx *t)
{
    bench *b = bench_new(0x40000u, 0x06, 0x00);
    unsigned addr;

    for (addr = 0; addr < 0x4000u; addr++) {
        uint8_t bank = (uint8_t)(2u + (addr & 0x07u)); /* never 0 or 1 */

        w(b, 0x0100u, 0x01);
        w(b, 0x0000u, 0x00);
        w(b, (uint16_t)addr, (addr & 0x0100u) ? bank : 0x0A);
        if (addr & 0x0100u) {
            if (!GBT_CHECK(t, r(b, 0x4000u) == bank)
                || !GBT_CHECK(t, r(b, 0xA000u) == 0xFFu))
                break;
        } else {
            w(b, 0xA000u, 0x05);
            if (!GBT_CHECK(t, r(b, 0x4000u) == 1u)
                || !GBT_CHECK(t, r(b, 0xA000u) == 0xF5u))
                break;
        }
    }
    bench_free(b);
}

/* Writes to $4000-$7FFF reach no register (GBCTR: the chip decodes A14;
 * SameBoy's addr & 0x4100 matches neither case there). */
static void test_upper_half_writes_go_nowhere(gbt_ctx *t)
{
    bench *b = bench_new(0x40000u, 0x06, 0x00);
    unsigned addr;

    w(b, 0x0100u, 0x03);
    for (addr = 0x4000u; addr < 0x8000u; addr += 0x80u) {
        w(b, (uint16_t)addr, 0x0A);
        w(b, (uint16_t)(addr | 0x0100u), 0x05);
    }
    GBT_CHECK(t, r(b, 0x4000u) == 3u);
    w(b, 0xA000u, 0x00);
    GBT_CHECK(t, r(b, 0xA000u) == 0xFFu);
    bench_free(b);
}

/* A bank past the ROM's end wraps on its size: a 128 KiB ROM has 8 banks,
 * so bank 9 maps bank 1 (SameBoy masks with rom_size - 1, memory.c:291). */
static void test_banks_wrap_on_rom_size(gbt_ctx *t)
{
    bench *b = bench_new(0x20000u, 0x05, 0x00);

    w(b, 0x0100u, 0x09);
    GBT_CHECK(t, r(b, 0x4000u) == 1u);
    w(b, 0x0100u, 0x0F);
    GBT_CHECK(t, r(b, 0x4000u) == 7u);
    bench_free(b);
}

/* --- RAM ------------------------------------------------------------------ */

/* RAMG's low nibble %1010 enables the RAM, whatever the upper bits; any
 * other value disables it. Disabled RAM reads $FF and keeps nothing
 * (GBCTR; SameBoy memory.c:854; phase-7.md, D24). */
static void test_ramg_enables_ram(gbt_ctx *t)
{
    bench *b = bench_new(0x40000u, 0x06, 0x00);

    GBT_CHECK(t, r(b, 0xA000u) == 0xFFu);
    w(b, 0xA000u, 0x01);
    w(b, 0x0000u, 0xFA);
    GBT_CHECK(t, r(b, 0xA000u) == 0xFFu); /* power-on cells read $F */
    w(b, 0xA000u, 0x02);
    GBT_CHECK(t, r(b, 0xA000u) == 0xF2u);
    w(b, 0x0000u, 0x0B);
    GBT_CHECK(t, r(b, 0xA000u) == 0xFFu);
    w(b, 0xA000u, 0x03);
    w(b, 0x0000u, 0x1A);
    GBT_CHECK(t, r(b, 0xA000u) == 0xF2u);
    bench_free(b);
}

/* The chip's 512 cells answer to A0-A8 alone, so they repeat 16 times
 * over $A000-$BFFF (GBCTR; SameBoy masks with mbc_ram_size - 1,
 * memory.c:452). */
static void test_ram_is_echoed_over_the_window(gbt_ctx *t)
{
    bench *b = bench_new(0x40000u, 0x06, 0x00);
    unsigned addr;

    w(b, 0x0000u, 0x0A);
    w(b, 0xA000u, 0x01);
    w(b, 0xA1FFu, 0x0E);
    for (addr = 0xA000u; addr < 0xC000u; addr += 0x200u) {
        if (!GBT_CHECK(t, r(b, (uint16_t)addr) == 0xF1u)
            || !GBT_CHECK(t, r(b, (uint16_t)(addr + 0x1FFu)) == 0xFEu))
            break;
    }
    w(b, 0xBE00u, 0x07);
    GBT_CHECK(t, r(b, 0xA000u) == 0xF7u);
    bench_free(b);
}

/* Each cell is 4 bits: the upper nibble is undriven on a read and reads
 * 1 (GBCTR, "usually 1"; SameBoy and docboy value | $F0, memory.c:453-455).
 * The cell array keeps the whole byte written, as SameBoy's mbc_ram does,
 * so the .sav holds what SameBoy's holds (D12). */
static void test_cells_read_four_bits_and_keep_the_byte(gbt_ctx *t)
{
    bench *b = bench_new(0x40000u, 0x06, 0x00);

    w(b, 0x0000u, 0x0A);
    w(b, 0xA010u, 0x00);
    w(b, 0xA011u, 0x5C);
    GBT_CHECK(t, r(b, 0xA010u) == 0xF0u);
    GBT_CHECK(t, r(b, 0xA011u) == 0xFCu);
    GBT_CHECK(t, b->cart.ram[0x10] == 0x00u);
    GBT_CHECK(t, b->cart.ram[0x11] == 0x5Cu);
    bench_free(b);
}

/* A type $05 cartridge has the same cells, with no battery: the RAM is
 * inside the chip (Pan Docs, "MBC2"). */
static void test_type_05_has_the_cells(gbt_ctx *t)
{
    bench *b = bench_new(0x40000u, 0x05, 0x00);

    w(b, 0x0000u, 0x0A);
    w(b, 0xA123u, 0x09);
    GBT_CHECK(t, r(b, 0xA123u) == 0xF9u);
    bench_free(b);
}

int main(void)
{
    static const gbt_case cases[] = {
        {"header gives 512 cells", test_header_gives_512_cells},
        {"power-on maps banks 0 and 1", test_power_on_maps_banks_0_and_1},
        {"ROMB is four bits and zero means one",
         test_romb_is_four_bits_and_zero_means_one},
        {"A8 picks the register", test_a8_picks_the_register},
        {"upper half writes go nowhere", test_upper_half_writes_go_nowhere},
        {"banks wrap on ROM size", test_banks_wrap_on_rom_size},
        {"RAMG enables RAM", test_ramg_enables_ram},
        {"RAM is echoed over the window", test_ram_is_echoed_over_the_window},
        {"cells read four bits and keep the byte",
         test_cells_read_four_bits_and_keep_the_byte},
        {"type $05 has the cells", test_type_05_has_the_cells},
    };
    return gbt_run(cases, GBT_COUNT(cases));
}
