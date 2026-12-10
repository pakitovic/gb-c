/*
 * MMM01 (docs/research/phase-10.md, M3, D11; Pan Docs, "MMM01"), tested on
 * the cartridge unit itself (src/core/core.h), as test_mbc1 does: every
 * ROM bank holds its bank number at its first two bytes (low, then high),
 * so a read tells which physical bank is mapped. The chip follows SameBoy
 * (write_mbc(), memory.c:905-938; GB_update_mbc_mappings(), mbc.c:106-139;
 * GB_reset_mbc(), mbc.c:270-278), the oracle of the gate's two commercial
 * MMM01 ROMs. No test ROM exists for the chip (M3).
 */
#include "core.h"
#include "gbt.h"

#include <stdlib.h>
#include <string.h>

#define BANK    0x4000u
#define RAMBANK 0x2000u
#define MENU    0x8000u /* the menu: the image's last 32 KiB */

typedef struct bench {
    gb_cart cart;
    uint8_t *rom;
    size_t size;
} bench;

/* A stand-in for the 48-byte logo, the same at every header: detection
 * only compares the two copies (D9). */
static void put_logo(uint8_t *rom, uint32_t base)
{
    unsigned i;

    for (i = 0; i < 0x30u; i++)
        rom[base + 0x0104u + i] = (uint8_t)(0xCEu + i * 37u);
}

/* An MMM01 of size bytes whose menu, of type type ($0B-$0D, or Mani's
 * $11) and RAM size code ram, sits in the last 32 KiB as on the chip;
 * the front header is the first game's, an MBC1. With menu_first, the
 * menu was dumped first instead: its header is the front one (D9). Every
 * bank holds its number in the file. */
static bench *bench_new(size_t size, uint8_t type, uint8_t ram, int menu_first)
{
    bench *b = calloc(1, sizeof *b);
    uint32_t menu = menu_first ? 0u : (uint32_t)(size - MENU);
    size_t i;

    if (b == NULL || (b->rom = calloc(1, size)) == NULL)
        abort();
    b->size = size;
    for (i = 0; i < size / BANK; i++) {
        b->rom[i * BANK] = (uint8_t)(i & 0xFFu);
        b->rom[i * BANK + 1u] = (uint8_t)(i >> 8);
    }
    put_logo(b->rom, 0u);
    put_logo(b->rom, menu);
    b->rom[0x0147] = 0x01;
    b->rom[menu + 0x0147u] = type;
    b->rom[menu + 0x0149u] = ram;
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

/* The bank mapped at base: the number written at its first two bytes. */
static unsigned bank_at(const bench *b, uint16_t base)
{
    return r(b, base) | (unsigned)r(b, (uint16_t)(base + 1u)) << 8;
}

/* --- Unmapped: the menu (M3) ---------------------------------------------- */

/* Until the menu locks it, $0000-$7FFF shows the last 32 KiB, where the
 * menu lives (Pan Docs, "MMM01"): SameBoy's banks -2 and -1, wrapped on
 * the ROM size (mbc.c:135-138, GB_reset_mbc() mbc.c:273-276). The bank
 * registers it writes change nothing while unmapped. */
static void test_power_on_maps_the_menu(gbt_ctx *t)
{
    bench *b = bench_new(0x80000u, 0x0B, 0x00, 0);

    GBT_CHECK(t, b->cart.mapper == GB_MAPPER_MMM01);
    GBT_CHECK(t, bank_at(b, 0x0000u) == 30u);
    GBT_CHECK(t, bank_at(b, 0x4000u) == 31u);
    w(b, 0x2000u, 0x65);
    w(b, 0x4000u, 0x3F);
    w(b, 0x6000u, 0x3D);
    w(b, 0x0000u, 0x3A);
    GBT_CHECK(t, bank_at(b, 0x0000u) == 30u);
    GBT_CHECK(t, bank_at(b, 0x4000u) == 31u);
    bench_free(b);
}

/* --- Mapped: the game ------------------------------------------------------
 */

/* Bit 6 of $0000 maps the game: $0000-$3FFF its bank 0, $4000-$7FFF the
 * selected bank, raised by 1 when it equals bank 0's, as SameBoy does
 * (mbc.c:131-133; docboy and Pan Docs set bit 0 from the bits outside the
 * mask instead, M3, difference 2). */
static void test_lock_maps_the_game(gbt_ctx *t)
{
    bench *b = bench_new(0x80000u, 0x0B, 0x00, 0);

    w(b, 0x2000u, 0x05);
    w(b, 0x0000u, 0x40);
    GBT_CHECK(t, bank_at(b, 0x0000u) == 0u);
    GBT_CHECK(t, bank_at(b, 0x4000u) == 5u);
    w(b, 0x2000u, 0x00);
    GBT_CHECK(t, bank_at(b, 0x4000u) == 1u);
    w(b, 0x2000u, 0x1F);
    GBT_CHECK(t, bank_at(b, 0x4000u) == 31u);
    /* Clearing bit 6 again does not give the menu back. */
    w(b, 0x0000u, 0x00);
    GBT_CHECK(t, bank_at(b, 0x0000u) == 0u);
    GBT_CHECK(t, bank_at(b, 0x4000u) == 31u);
    bench_free(b);
}

/* The ROM bank mask ($6000 bits 5-2) freezes ROM bank low's bits 4-1 that
 * it covers, before the lock too, and makes them bank 0's too
 * (memory.c:918-919; mbc.c:118-123): the game sees its own 0 -> 1. */
static void test_rom_mask_freezes_the_game_s_bank_bits(gbt_ctx *t)
{
    bench *b = bench_new(0x80000u, 0x0B, 0x00, 0);

    w(b, 0x2000u, 0x06);
    w(b, 0x6000u, 0x0C); /* mask 3: bits 2-1 */
    w(b, 0x2000u, 0x00); /* the masked bits keep 6 */
    w(b, 0x0000u, 0x40);
    GBT_CHECK(t, bank_at(b, 0x0000u) == 6u);
    GBT_CHECK(t, bank_at(b, 0x4000u) == 7u);
    w(b, 0x2000u, 0x19);
    GBT_CHECK(t, bank_at(b, 0x0000u) == 6u);
    GBT_CHECK(t, bank_at(b, 0x4000u) == 0x1Fu);
    /* The mask is frozen by the lock. */
    w(b, 0x6000u, 0x00);
    w(b, 0x2000u, 0x00);
    GBT_CHECK(t, bank_at(b, 0x4000u) == 7u);
    bench_free(b);
}

/* ROM bank mid ($2000 bits 6-5) and high ($4000 bits 5-4) pick the game's
 * place in an 8 MiB space, and freeze at the lock (memory.c:915-917,
 * :924-928; mbc.c:118-123). */
static void test_rom_bank_mid_and_high_freeze(gbt_ctx *t)
{
    bench *b = bench_new(0x800000u, 0x0B, 0x00, 0);

    w(b, 0x2000u, 0x61); /* mid 3, low 1 */
    w(b, 0x4000u, 0x30); /* high 3 */
    w(b, 0x0000u, 0x40);
    GBT_CHECK(t, bank_at(b, 0x0000u) == 0x1E0u);
    GBT_CHECK(t, bank_at(b, 0x4000u) == 0x1E1u);
    w(b, 0x2000u, 0x02);
    w(b, 0x4000u, 0x00);
    GBT_CHECK(t, bank_at(b, 0x0000u) == 0x1E0u);
    GBT_CHECK(t, bank_at(b, 0x4000u) == 0x1E2u);
    bench_free(b);
}

/* --- RAM (M3) --------------------------------------------------------------
 */

/* $xA to $0000 enables RAM, locked or not; its bank is RAM bank low | high
 * << 2, wrapped on the RAM size; RAM bank high ($4000 bits 3-2) freezes at
 * the lock (memory.c:908, :924-926; mbc.c:123-128). Disabled RAM drives
 * nothing (read_mbc_ram(), memory.c:400-406). */
static void test_ram_banks_and_enable(gbt_ctx *t)
{
    bench *b = bench_new(0x80000u, 0x0D, 0x04, 0); /* 128 KiB */

    GBT_CHECK(t, b->cart.ram_size == 0x20000u && b->cart.battery);
    GBT_CHECK(t, !gb_cart_drives(&b->cart, 0xA000u));
    w(b, 0xA000u, 0x11);
    GBT_CHECK(t, r(b, 0xA000u) == 0xFFu);
    w(b, 0x0000u, 0x0A); /* enable; RAM mask 0 */
    GBT_CHECK(t, gb_cart_drives(&b->cart, 0xA000u));
    w(b, 0xA000u, 0x22); /* unmapped: bank 0 */
    GBT_CHECK(t, b->cart.ram[0] == 0x22u);
    w(b, 0x0000u, 0x30); /* RAM mask 3, disabled */
    w(b, 0x4000u, 0x06); /* RAM bank high 1, low 2 */
    w(b, 0x0000u, 0x7A); /* lock, enable */
    w(b, 0xA001u, 0x33);
    GBT_CHECK(t, b->cart.ram[6u * RAMBANK + 1u] == 0x33u);
    w(b, 0x4000u, 0x01); /* high frozen at 1, low 1 */
    w(b, 0xA001u, 0x44);
    GBT_CHECK(t, b->cart.ram[5u * RAMBANK + 1u] == 0x44u);
    GBT_CHECK(t, r(b, 0xA001u) == 0x44u);
    w(b, 0x0000u, 0x00);
    GBT_CHECK(t, r(b, 0xA001u) == 0xFFu);
    bench_free(b);
}

/* The RAM bank mask ($0000 bits 5-4) forces to 1 the bits of RAM bank low
 * it leaves free, as SameBoy writes value | ~mask (memory.c:922); docboy
 * and Pan Docs keep them instead (M3, difference 1). Mask 0 pins bank 3,
 * mask 1 bit 1. */
static void test_ram_mask_forces_the_free_bits(gbt_ctx *t)
{
    bench *b = bench_new(0x80000u, 0x0C, 0x03, 0); /* 32 KiB */

    GBT_CHECK(t, !b->cart.battery);
    w(b, 0x0000u, 0x4A); /* RAM mask 0, lock, enable */
    w(b, 0x4000u, 0x00);
    w(b, 0xA000u, 0x55);
    GBT_CHECK(t, b->cart.ram[3u * RAMBANK] == 0x55u);
    bench_free(b);

    b = bench_new(0x80000u, 0x0C, 0x03, 0);
    w(b, 0x0000u, 0x5A); /* RAM mask 1, lock, enable */
    w(b, 0x4000u, 0x00);
    w(b, 0xA000u, 0x66);
    w(b, 0x4000u, 0x01);
    w(b, 0xA000u, 0x77);
    GBT_CHECK(t, b->cart.ram[2u * RAMBANK] == 0x66u);
    GBT_CHECK(t, b->cart.ram[3u * RAMBANK] == 0x77u);
    bench_free(b);
}

/* Unmapped, the RAM bank stays the power-on 0 whatever $4000 says:
 * SameBoy maps mbc_ram_bank only once locked (mbc.c:106-139), and its
 * reset zeroes it (gb.c:1715); docboy and Pan Docs bank RAM before the
 * lock too. */
static void test_ram_bank_is_0_until_the_lock(gbt_ctx *t)
{
    bench *b = bench_new(0x80000u, 0x0C, 0x04, 0); /* 128 KiB */

    w(b, 0x4000u, 0x0F); /* RAM bank low 3, high 3 */
    w(b, 0x0000u, 0x3A); /* enable, RAM mask 3, no lock */
    w(b, 0xA000u, 0x5A);
    GBT_CHECK(t, b->cart.ram[0] == 0x5Au);
    GBT_CHECK(t, r(b, 0xA000u) == 0x5Au);
    w(b, 0x0000u, 0x7A); /* lock: bank 15 */
    GBT_CHECK(t, r(b, 0xA000u) == 0xFFu);
    bench_free(b);
}

/* --- Multiplex (M3) --------------------------------------------------------
 */

/* With multiplex ($6000 bit 6), RAM bank low gives ROM bits 6-5 and ROM
 * bank mid the RAM bank; in mode 1 ($6000 bit 0) bank 0 drops RAM bank
 * low's bits (mbc.c:107-116). */
static void test_multiplex_swaps_mid_and_ram_low(gbt_ctx *t)
{
    bench *b = bench_new(0x200000u, 0x0C, 0x03, 0);

    w(b, 0x6000u, 0x40); /* multiplex, mode 0 */
    w(b, 0x2000u, 0x23); /* mid 1, low 3 */
    w(b, 0x4000u, 0x02); /* RAM bank low 2 */
    w(b, 0x0000u, 0x7A); /* lock, enable, RAM mask 3 */
    GBT_CHECK(t, bank_at(b, 0x0000u) == 0x40u);
    GBT_CHECK(t, bank_at(b, 0x4000u) == 0x43u);
    w(b, 0xA000u, 0x88);
    GBT_CHECK(t, b->cart.ram[1u * RAMBANK] == 0x88u);
    w(b, 0x6000u, 0x01); /* mode 1 */
    GBT_CHECK(t, bank_at(b, 0x0000u) == 0x00u);
    GBT_CHECK(t, bank_at(b, 0x4000u) == 0x43u);
    bench_free(b);
}

/* Without multiplex the mode changes nothing: both of SameBoy's branches
 * map bank 0 with ROM bank mid (mbc.c:117-128). */
static void test_mode_without_multiplex_keeps_mid(gbt_ctx *t)
{
    bench *b = bench_new(0x200000u, 0x0B, 0x00, 0);

    w(b, 0x2000u, 0x45); /* mid 2, low 5 */
    w(b, 0x0000u, 0x40);
    w(b, 0x6000u, 0x01);
    GBT_CHECK(t, bank_at(b, 0x0000u) == 0x40u);
    GBT_CHECK(t, bank_at(b, 0x4000u) == 0x45u);
    bench_free(b);
}

/* Bit 6 of $4000 before the lock freezes the mode (memory.c:927, :931). */
static void test_mode_write_lock(gbt_ctx *t)
{
    bench *b = bench_new(0x200000u, 0x0B, 0x00, 0);

    w(b, 0x6000u, 0x40);
    w(b, 0x2000u, 0x23);
    w(b, 0x4000u, 0x42); /* RAM bank low 2, mode locked */
    w(b, 0x0000u, 0x70);
    w(b, 0x6000u, 0x01);
    GBT_CHECK(t, bank_at(b, 0x0000u) == 0x40u);
    bench_free(b);

    /* The mode lock is itself frozen by the lock: set after it, it does
     * nothing (memory.c:924-928). */
    b = bench_new(0x200000u, 0x0B, 0x00, 0);
    w(b, 0x6000u, 0x40);
    w(b, 0x2000u, 0x23);
    w(b, 0x4000u, 0x02);
    w(b, 0x0000u, 0x70);
    w(b, 0x4000u, 0x42);
    w(b, 0x6000u, 0x01);
    GBT_CHECK(t, bank_at(b, 0x0000u) == 0x00u);
    bench_free(b);
}

/* --- The dump, the reset and the battery -----------------------------------
 */

/* A menu dumped first is where SameBoy's rotated copy puts it
 * (mbc.c:161-167): the chip's bank b is the file's bank b + 2, wrapped,
 * mapped by address arithmetic on the lent ROM (D9). */
static void test_menu_dumped_first(gbt_ctx *t)
{
    bench *b = bench_new(0x80000u, 0x0B, 0x00, 1);

    GBT_CHECK(t, bank_at(b, 0x0000u) == 0u);
    GBT_CHECK(t, bank_at(b, 0x4000u) == 1u);
    w(b, 0x2000u, 0x05);
    w(b, 0x0000u, 0x40);
    GBT_CHECK(t, bank_at(b, 0x0000u) == 2u);
    GBT_CHECK(t, bank_at(b, 0x4000u) == 7u);
    w(b, 0x2000u, 0x1E);
    GBT_CHECK(t, bank_at(b, 0x4000u) == 0u);
    bench_free(b);
}

/* A reset is a power cycle: unmapped, with SameBoy's RAM bank mask of 3
 * (GB_reset_mbc(), mbc.c:277; D11), the RAM kept. */
static void test_reset_unmaps_and_keeps_ram(gbt_ctx *t)
{
    bench *b = bench_new(0x80000u, 0x0D, 0x03, 0);

    w(b, 0x2000u, 0x05);
    w(b, 0x0000u, 0x4A); /* RAM bank low never written: bank 0 */
    w(b, 0xA000u, 0x99);
    gb_cart_reset(&b->cart);
    GBT_CHECK(t, bank_at(b, 0x0000u) == 30u);
    GBT_CHECK(t, bank_at(b, 0x4000u) == 31u);
    GBT_CHECK(t, !gb_cart_drives(&b->cart, 0xA000u));
    w(b, 0x4000u, 0x01); /* mask 3: RAM bank low as written */
    w(b, 0x0000u, 0x4A);
    w(b, 0xA000u, 0x12);
    GBT_CHECK(t, b->cart.ram[0] == 0x99u);
    GBT_CHECK(t, b->cart.ram[1u * RAMBANK] == 0x12u);
    bench_free(b);
}

/* The battery keeps the raw RAM (SameBoy GB_save_battery_size(),
 * gb.c:827; D13); a Mani menu ($11) has none. */
static void test_battery_is_the_raw_ram(gbt_ctx *t)
{
    bench *b = bench_new(0x80000u, 0x0D, 0x02, 0);
    bench *mani = bench_new(0x80000u, 0x11, 0x02, 0);

    GBT_CHECK(t, gb_cart_battery_size(&b->cart) == 0x2000u);
    GBT_CHECK(t, mani->cart.mapper == GB_MAPPER_MMM01);
    GBT_CHECK(t, mani->cart.ram_size == 0u);
    GBT_CHECK(t, gb_cart_battery_size(&mani->cart) == 0u);
    bench_free(b);
    bench_free(mani);
}

int main(void)
{
    static const gbt_case cases[] = {
        {"power-on maps the menu", test_power_on_maps_the_menu},
        {"lock maps the game", test_lock_maps_the_game},
        {"ROM mask freezes the game's bank bits",
         test_rom_mask_freezes_the_game_s_bank_bits},
        {"ROM bank mid and high freeze", test_rom_bank_mid_and_high_freeze},
        {"RAM banks and enable", test_ram_banks_and_enable},
        {"RAM mask forces the free bits", test_ram_mask_forces_the_free_bits},
        {"RAM bank is 0 until the lock", test_ram_bank_is_0_until_the_lock},
        {"multiplex swaps mid and RAM low",
         test_multiplex_swaps_mid_and_ram_low},
        {"mode without multiplex keeps mid",
         test_mode_without_multiplex_keeps_mid},
        {"mode write lock", test_mode_write_lock},
        {"menu dumped first", test_menu_dumped_first},
        {"reset unmaps and keeps RAM", test_reset_unmaps_and_keeps_ram},
        {"battery is the raw RAM", test_battery_is_the_raw_ram},
    };

    return gbt_run(cases, GBT_COUNT(cases));
}
