/*
 * M161, the latch of Mani's 4 in 1 (docs/research/phase-10.md, M4, D12;
 * Pan Docs, "M161"; docboy cartridge/m161/m161.tpp), tested on the
 * cartridge unit itself (src/core/core.h), as test_mbc1 does. Every 16 KiB
 * half of a 32 KiB bank holds its half's number at its first byte, so a
 * read tells which bank is mapped where. SameBoy has no M161, so docboy
 * is the oracle (D4).
 */
#include "core.h"
#include "gbt.h"

#include <stdlib.h>
#include <string.h>

#define HALF 0x4000u

typedef struct bench {
    gb_cart cart;
    uint8_t *rom;
} bench;

/* A ROM of size bytes titled TETRIS SET, the menu's title the loader
 * knows M161 by (board.c; docboy is_m161()), with type $10 as Mani's
 * dump declares and no RAM, loaded into a fresh cart. */
static bench *bench_new(size_t size)
{
    static const char title[] = "TETRIS SET";
    bench *b = calloc(1, sizeof *b);
    size_t i;

    if (b == NULL || (b->rom = calloc(1, size)) == NULL)
        abort();
    for (i = 0; i < size / HALF; i++)
        b->rom[i * HALF] = (uint8_t)i;
    for (i = 0; i + 1u < sizeof title; i++)
        b->rom[0x0134u + i] = (uint8_t)title[i];
    b->rom[0x0147] = 0x10;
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

/* The 32 KiB bank mapped at $0000-$7FFF, read from both halves: -1 if
 * they do not belong to the same bank. */
static int bank(const bench *b)
{
    unsigned low = r(b, 0x0000u), high = r(b, 0x4000u);

    return high == low + 1u && low % 2u == 0u ? (int)(low / 2u) : -1;
}

/* The title makes it an M161 whatever its type byte, with no RAM and no
 * battery (Pan Docs, "M161": no RAM). */
static void test_loads_as_m161(gbt_ctx *t)
{
    bench *b = bench_new(0x40000u);

    GBT_CHECK(t, b->cart.mapper == GB_MAPPER_M161);
    GBT_CHECK(t, b->cart.ram_size == 0u);
    GBT_CHECK(t, gb_cart_battery_size(&b->cart) == 0u);
    bench_free(b);
}

/* At power-on bank 0, the menu, fills $0000-$7FFF (Pan Docs; docboy
 * reset(), m161.tpp:156-159). */
static void test_power_on_maps_bank_0(gbt_ctx *t)
{
    bench *b = bench_new(0x40000u);

    GBT_CHECK(t, bank(b) == 0);
    bench_free(b);
}

/* A write anywhere in $0000-$7FFF latches data bits 0-2 as the 32 KiB
 * bank of the whole $0000-$7FFF; the upper bits are not wired (Pan Docs;
 * docboy write_rom(), m161.tpp). One fresh chip per address checked. */
static void test_first_write_latches_bits_0_to_2(gbt_ctx *t)
{
    static const uint16_t addrs[] = {0x0000u, 0x1FFFu, 0x2000u,
                                     0x4000u, 0x6000u, 0x7FFFu};
    size_t i;

    for (i = 0; i < GBT_COUNT(addrs); i++) {
        bench *b = bench_new(0x40000u);

        w(b, addrs[i], (uint8_t)(0xF8u | (i % 8u)));
        GBT_CHECK(t, bank(b) == (int)(i % 8u));
        bench_free(b);
    }
}

/* The latch's fourth input is tied high, so after the first write, even
 * one that selects bank 0, every later write is ignored until power-off
 * (Pan Docs; docboy locked). */
static void test_later_writes_are_ignored(gbt_ctx *t)
{
    bench *b = bench_new(0x40000u);
    bench *zero = bench_new(0x40000u);

    w(b, 0x0000u, 0x03);
    w(b, 0x0000u, 0x05);
    w(b, 0x7FFFu, 0x07);
    GBT_CHECK(t, bank(b) == 3);
    w(zero, 0x2000u, 0x00);
    w(zero, 0x2000u, 0x06);
    GBT_CHECK(t, bank(zero) == 0);
    bench_free(b);
    bench_free(zero);
}

/* The latch has three outputs: on a 512 KiB image, where a fourth bit
 * would reach bank 8, a write of $08 maps bank 0 (docboy keep_bits<3>). */
static void test_latch_is_three_bits(gbt_ctx *t)
{
    bench *b = bench_new(0x80000u);

    w(b, 0x0000u, 0x08);
    GBT_CHECK(t, bank(b) == 0);
    bench_free(b);
}

/* A bank past a smaller ROM's end wraps on its size: four banks in 128
 * KiB, so bank 6 maps bank 2 (docboy mask_by_pow2; gb_cart's rom_mask). */
static void test_banks_wrap_on_rom_size(gbt_ctx *t)
{
    bench *b = bench_new(0x20000u);

    w(b, 0x0000u, 0x06);
    GBT_CHECK(t, bank(b) == 2);
    bench_free(b);
}

/* No RAM: nothing drives $A000-$BFFF, so gb_cart_read() gives $FF and the
 * bus its last value (bus.c), as with ROM only; a write there
 * stores nothing and does not close the latch (docboy read_ram() $FF,
 * write_ram() nothing). */
static void test_no_ram(gbt_ctx *t)
{
    bench *b = bench_new(0x40000u);

    GBT_CHECK(t, !gb_cart_drives(&b->cart, 0xA000u));
    w(b, 0xA000u, 0x12);
    w(b, 0xBFFFu, 0x01);
    GBT_CHECK(t, r(b, 0xA000u) == 0xFFu);
    GBT_CHECK(t, bank(b) == 0);
    w(b, 0x0000u, 0x04);
    GBT_CHECK(t, bank(b) == 4);
    bench_free(b);
}

/* A reset is a power cycle for the cartridge: the latch opens again on
 * bank 0, as docboy's reset() (m161.tpp:156-159; D12), so the menu runs
 * and the next write picks a game. */
static void test_reset_opens_the_latch(gbt_ctx *t)
{
    bench *b = bench_new(0x40000u);

    w(b, 0x0000u, 0x05);
    gb_cart_reset(&b->cart);
    GBT_CHECK(t, bank(b) == 0);
    w(b, 0x0000u, 0x02);
    GBT_CHECK(t, bank(b) == 2);
    bench_free(b);
}

int main(void)
{
    static const gbt_case cases[] = {
        {"loads as M161", test_loads_as_m161},
        {"power-on maps bank 0", test_power_on_maps_bank_0},
        {"first write latches bits 0-2", test_first_write_latches_bits_0_to_2},
        {"later writes are ignored", test_later_writes_are_ignored},
        {"latch is three bits", test_latch_is_three_bits},
        {"banks wrap on ROM size", test_banks_wrap_on_rom_size},
        {"no RAM", test_no_ram},
        {"reset opens the latch", test_reset_opens_the_latch},
    };
    return gbt_run(cases, GBT_COUNT(cases));
}
