/*
 * MBC3 and its real-time clock (docs/research/phase-7.md, M2-M4, D12, D14,
 * D20, D21; Pan Docs, "MBC3"), tested on the cartridge unit itself
 * (src/core/core.h), as test_mbc2 does: every ROM bank holds its own
 * number at its first byte, so a read tells which physical bank is
 * mapped. The last tests run a ROM through the public API, to see the
 * clock count while the CPU is in STOP. docboy's mbc/mbc3 ROMs and
 * CasualPokePlayer's three MBC3 ROMs check the same rules end to end.
 */
#include "core.h"
#include "gbt.h"

#include <gb/gb.h>

#include <stdlib.h>
#include <string.h>

#define BANK   0x4000u
#define SECOND 4194304u /* clocks: SameBoy timing.c:425; docboy CPU freq */

/* RTC selectors written to $4000-$5FFF (Pan Docs, "MBC3"). */
#define RTC_S  0x08u
#define RTC_M  0x09u
#define RTC_H  0x0Au
#define RTC_DL 0x0Bu
#define RTC_DH 0x0Cu

typedef struct bench {
    gb_cart cart;
    uint8_t *rom;
    size_t size;
} bench;

/* A ROM of size bytes, of cartridge type type and RAM size code ram, with
 * its bank number at the start of each bank, loaded into a fresh cart. */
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

/* MBC3+TIMER+RAM+BATTERY with 32 KiB of RAM, enabled. */
static bench *rtc_bench(void)
{
    bench *b = bench_new(0x20000u, 0x10, 0x03);

    gb_cart_write(&b->cart, 0x0000u, 0x0A);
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

/* Writes value to one RTC register. */
static void set_reg(bench *b, uint8_t selector, uint8_t value)
{
    w(b, 0x4000u, selector);
    w(b, 0xA000u, value);
}

/* Latches, then reads one RTC register's latched copy. */
static uint8_t get_reg(bench *b, uint8_t selector)
{
    w(b, 0x6000u, 0x01);
    w(b, 0x4000u, selector);
    return r(b, 0xA000u);
}

/* --- The header (M8) ------------------------------------------------------ */

/* $0F-$13: the timer on $0F and $10, RAM on $10, $12 and $13, a battery on
 * $0F, $10 and $13 (Pan Docs, "The Cartridge Header"; SameBoy
 * GB_cart_defs, mbc.c:20-24). A type without RAM has none whatever $0149
 * says (D10). */
static void test_header_types(gbt_ctx *t)
{
    /* clang-format off */
    static const struct { uint8_t type, ram, battery, rtc; } want[] = {
        {0x0F, 0u, 1u, 1u}, {0x10, 1u, 1u, 1u}, {0x11, 0u, 0u, 0u},
        {0x12, 1u, 0u, 0u}, {0x13, 1u, 1u, 0u},
    };
    /* clang-format on */
    size_t i;

    for (i = 0; i < sizeof want / sizeof want[0]; i++) {
        bench *b = bench_new(0x8000u, want[i].type, 0x03);

        GBT_CHECK(t, b->cart.mapper == GB_MAPPER_MBC3);
        GBT_CHECK(t, b->cart.ram_size == (want[i].ram ? 0x8000u : 0u));
        GBT_CHECK(t, b->cart.battery == want[i].battery);
        GBT_CHECK(t, b->cart.rtc == want[i].rtc);
        bench_free(b);
    }
}

/* --- ROM banking (M2) ----------------------------------------------------- */

/* After power-on ROMB maps bank 1; $0000-$3FFF is always bank 0 (Pan Docs;
 * SameBoy zeroes mbc3.rom_bank and maps 0 to 1, mbc.c:88-97). */
static void test_power_on_maps_banks_0_and_1(gbt_ctx *t)
{
    bench *b = bench_new(0x20000u, 0x11, 0x00);

    GBT_CHECK(t, r(b, 0x0000u) == 0u);
    GBT_CHECK(t, r(b, 0x4000u) == 1u);
    w(b, 0x2000u, 0x05);
    GBT_CHECK(t, r(b, 0x0000u) == 0u);
    GBT_CHECK(t, r(b, 0x4000u) == 5u);
    bench_free(b);
}

/* ROMB keeps 7 bits over $2000-$3FFF, and 0 maps bank 1 (Pan Docs; SameBoy
 * & 0x7F then 0 -> 1, mbc.c:88-97). On a 2 MiB ROM, the largest that is no
 * MBC30 (phase-10.md, D9), $80 maps bank 1, where an 8-bit ROMB would map
 * bank 128, wrapped to 0, and $FF bank 127. */
static void test_romb_is_seven_bits_and_zero_means_one(gbt_ctx *t)
{
    bench *b = bench_new(0x200000u, 0x11, 0x00);

    w(b, 0x2000u, 0x00);
    GBT_CHECK(t, r(b, 0x4000u) == 1u);
    w(b, 0x3FFFu, 0x7F);
    GBT_CHECK(t, r(b, 0x4000u) == 127u);
    w(b, 0x2000u, 0x80);
    GBT_CHECK(t, r(b, 0x4000u) == 1u);
    w(b, 0x2000u, 0xFF);
    GBT_CHECK(t, r(b, 0x4000u) == 127u);
    w(b, 0x2000u, 0x81);
    GBT_CHECK(t, r(b, 0x4000u) == 1u);
    bench_free(b);
}

/* Banks past the ROM wrap on its size (SameBoy read_mbc_rom, memory.c). */
static void test_banks_wrap_on_rom_size(gbt_ctx *t)
{
    bench *b = bench_new(0x20000u, 0x11, 0x00); /* 8 banks */

    w(b, 0x2000u, 0x0B);
    GBT_CHECK(t, r(b, 0x4000u) == 3u);
    bench_free(b);
}

/* --- RAM (M2) ------------------------------------------------------------- */

/* RAMG enables RAM when its low nibble is $A, over $0000-$1FFF (Pan Docs;
 * SameBoy (value & 0xF) == 0xA, memory.c:860; CasualPokePlayer
 * ramg-mbc3-test). Disabled RAM reads $FF and keeps nothing (D24). */
static void test_ramg_low_nibble_enables_ram(gbt_ctx *t)
{
    bench *b = bench_new(0x8000u, 0x13, 0x03);

    GBT_CHECK(t, r(b, 0xA000u) == 0xFFu);
    w(b, 0xA000u, 0x12);
    w(b, 0x1FFFu, 0x1A);
    GBT_CHECK(t, r(b, 0xA000u) == 0xFFu); /* the write above was dropped */
    w(b, 0xA000u, 0x34);
    GBT_CHECK(t, r(b, 0xA000u) == 0x34u);
    w(b, 0x0000u, 0x0B);
    GBT_CHECK(t, r(b, 0xA000u) == 0xFFu);
    w(b, 0x0000u, 0xFA);
    GBT_CHECK(t, r(b, 0xA000u) == 0x34u);
    w(b, 0x2000u, 0x0A); /* ROMB, not RAMG */
    w(b, 0x0000u, 0x00);
    w(b, 0x2000u, 0x0A);
    GBT_CHECK(t, r(b, 0xA000u) == 0xFFu);
    bench_free(b);
}

/* Four banks of 8 KiB; RAMB keeps 3 bits and bit 3 maps the clock
 * (SameBoy mbc3.ram_bank:3, rtc_mapped, memory.c:862-865), so $10 is bank
 * 0. With a clock, banks 4-7 read $FF and keep nothing (memory.c:450,
 * :1311). */
static void test_ram_banks_with_a_clock(gbt_ctx *t)
{
    bench *b = rtc_bench();
    unsigned bank;

    for (bank = 0; bank < 4u; bank++) {
        w(b, 0x4000u, (uint8_t)bank);
        w(b, 0xA000u, (uint8_t)(0x40u + bank));
        w(b, 0xBFFFu, (uint8_t)(0x50u + bank));
    }
    for (bank = 0; bank < 4u; bank++) {
        w(b, 0x5FFFu, (uint8_t)bank);
        GBT_CHECK(t, r(b, 0xA000u) == 0x40u + bank);
        GBT_CHECK(t, r(b, 0xBFFFu) == 0x50u + bank);
    }
    w(b, 0x4000u, 0x12);
    GBT_CHECK(t, r(b, 0xA000u) == 0x42u);
    for (bank = 4; bank < 8u; bank++) {
        w(b, 0x4000u, (uint8_t)bank);
        w(b, 0xA000u, 0x99);
        GBT_CHECK(t, r(b, 0xA000u) == 0xFFu);
    }
    for (bank = 0; bank < 4u; bank++) {
        w(b, 0x4000u, (uint8_t)bank);
        GBT_CHECK(t, r(b, 0xA000u) == 0x40u + bank);
    }
    bench_free(b);
}

/* Without a clock, banks 4-7 alias 0-3, and bit 3 maps no clock: RAM bank
 * (RAMB & 3) answers (SameBoy effective_bank &= 3, memory.c:447-452; the
 * RTC branch needs has_rtc, :414). */
static void test_ram_banks_without_a_clock(gbt_ctx *t)
{
    bench *b = bench_new(0x8000u, 0x13, 0x03);

    w(b, 0x0000u, 0x0A);
    w(b, 0x4000u, 0x01);
    w(b, 0xA000u, 0x11);
    w(b, 0x4000u, 0x05);
    GBT_CHECK(t, r(b, 0xA000u) == 0x11u);
    w(b, 0xA000u, 0x22);
    w(b, 0x4000u, 0x09); /* the RTC bit, with bank 1 */
    GBT_CHECK(t, r(b, 0xA000u) == 0x22u);
    w(b, 0x4000u, 0x0D);
    GBT_CHECK(t, r(b, 0xA000u) == 0x22u);
    bench_free(b);
}

/* A smaller RAM wraps (SameBoy & (mbc_ram_size - 1)); a type with no RAM
 * reads $FF and keeps nothing (D10, D24). */
static void test_ram_wraps_and_absent_ram_reads_ff(gbt_ctx *t)
{
    bench *small = bench_new(0x8000u, 0x13, 0x02); /* 8 KiB */
    bench *none = bench_new(0x8000u, 0x11, 0x03);

    w(small, 0x0000u, 0x0A);
    w(small, 0x4000u, 0x02);
    w(small, 0xA123u, 0x77);
    w(small, 0x4000u, 0x00);
    GBT_CHECK(t, r(small, 0xA123u) == 0x77u);
    w(none, 0x0000u, 0x0A);
    w(none, 0xA000u, 0x77);
    GBT_CHECK(t, r(none, 0xA000u) == 0xFFu);
    bench_free(small);
    bench_free(none);
}

/* --- MBC30 (phase-10.md, M2, D10) ---------------------------------------- */

/* The loader takes an MBC3 with a file over 2 MiB or RAM over 32 KiB as an
 * MBC30 (SameBoy mbc.c:260-265), and any other MBC3 as an MBC3. */
static void test_loader_wires_mbc30(gbt_ctx *t)
{
    bench *by_rom = bench_new(0x400000u, 0x11, 0x00);
    bench *by_ram = bench_new(0x8000u, 0x13, 0x05);
    bench *plain = bench_new(0x200000u, 0x13, 0x03);

    GBT_CHECK(t, by_rom->cart.mapper == GB_MAPPER_MBC3 && by_rom->cart.mbc30);
    GBT_CHECK(t, by_ram->cart.mapper == GB_MAPPER_MBC3 && by_ram->cart.mbc30);
    GBT_CHECK(t, by_ram->cart.ram_size == 0x10000u);
    GBT_CHECK(t, plain->cart.mapper == GB_MAPPER_MBC3 && !plain->cart.mbc30);
    bench_free(by_rom);
    bench_free(by_ram);
    bench_free(plain);
}

/* The MBC30's ROMB keeps 8 bits, 4 MiB (Pan Docs, "MBC3"; SameBoy keeps
 * rom_bank:8 and masks it to 7 bits only without is_mbc30, mbc.c:88-97);
 * 0 still maps bank 1. */
static void test_mbc30_romb_is_eight_bits(gbt_ctx *t)
{
    bench *b = bench_new(0x400000u, 0x11, 0x00);

    w(b, 0x2000u, 0x80);
    GBT_CHECK(t, r(b, 0x4000u) == 128u);
    w(b, 0x3FFFu, 0xFF);
    GBT_CHECK(t, r(b, 0x4000u) == 255u);
    w(b, 0x2000u, 0x7F);
    GBT_CHECK(t, r(b, 0x4000u) == 127u);
    w(b, 0x2000u, 0x00);
    GBT_CHECK(t, r(b, 0x4000u) == 1u);
    GBT_CHECK(t, r(b, 0x0000u) == 0u);
    bench_free(b);
}

/* Writes a distinct byte to each of RAM banks 0-7, then reads them back:
 * 1 when the eight banks hold eight bytes. */
static int eight_ram_banks(bench *b)
{
    unsigned bank;
    int ok = 1;

    for (bank = 0; bank < 8u; bank++) {
        w(b, 0x4000u, (uint8_t)bank);
        w(b, 0xA000u, (uint8_t)(0x60u + bank));
        w(b, 0xBFFFu, (uint8_t)(0x70u + bank));
    }
    for (bank = 0; bank < 8u; bank++) {
        w(b, 0x5FFFu, (uint8_t)bank);
        ok &= r(b, 0xA000u) == 0x60u + bank;
        ok &= r(b, 0xBFFFu) == 0x70u + bank;
    }
    return ok;
}

/* The MBC30's RAMB reaches eight banks, 64 KiB: banks 4-7 are RAM, with a
 * clock or without, where the MBC3 reads $FF or aliases 0-3 (SameBoy
 * skips both cases when is_mbc30, memory.c:447-452, :1305-1311; docboy
 * zoomten/mbc30). The clock's selectors still show its registers. */
static void test_mbc30_ram_has_eight_banks(gbt_ctx *t)
{
    bench *rtc = bench_new(0x8000u, 0x10, 0x05);
    bench *none = bench_new(0x8000u, 0x13, 0x05);

    w(rtc, 0x0000u, 0x0A);
    w(none, 0x0000u, 0x0A);
    GBT_CHECK(t, eight_ram_banks(rtc));
    GBT_CHECK(t, eight_ram_banks(none));
    set_reg(rtc, RTC_M, 0x2A);
    GBT_CHECK(t, get_reg(rtc, RTC_M) == 0x2Au);
    w(rtc, 0x4000u, 0x04);
    GBT_CHECK(t, r(rtc, 0xA000u) == 0x64u);
    w(none, 0x4000u, 0x0C); /* no clock: bit 3 maps nothing, bank 4 */
    GBT_CHECK(t, r(none, 0xA000u) == 0x64u);
    bench_free(rtc);
    bench_free(none);
}

/* An MBC30 by its ROM size with 32 KiB of RAM: banks 4-7 wrap on the RAM
 * size onto 0-3, with a clock too, where the MBC3 reads $FF (SameBoy masks
 * with mbc_ram_size - 1 and skips the $FF when is_mbc30, memory.c:447-453). */
static void test_mbc30_ram_wraps_on_its_size(gbt_ctx *t)
{
    bench *b = bench_new(0x400000u, 0x10, 0x03);

    w(b, 0x0000u, 0x0A);
    w(b, 0x4000u, 0x01);
    w(b, 0xA000u, 0x31);
    w(b, 0x4000u, 0x05);
    GBT_CHECK(t, r(b, 0xA000u) == 0x31u);
    w(b, 0xA000u, 0x35);
    w(b, 0x4000u, 0x01);
    GBT_CHECK(t, r(b, 0xA000u) == 0x35u);
    bench_free(b);
}

/* --- The clock's registers (M3, M4) --------------------------------------- */

/* All registers power on at 0, halt clear (SameBoy zeroes them; docboy
 * mbc3_rtc_initial_values). $08-$0C map S, M, H, DL and DH over the whole
 * window; $0D-$0F read $FF (open bus, D24) and keep nothing (SameBoy
 * memory.c:414-424, :1286-1297; CasualPokePlayer rtc-invalid-banks-test). */
static void test_selectors_map_the_registers(gbt_ctx *t)
{
    bench *b = rtc_bench();
    unsigned sel;

    for (sel = RTC_S; sel <= RTC_DH; sel++)
        GBT_CHECK(t, get_reg(b, (uint8_t)sel) == 0u);
    set_reg(b, RTC_S, 11);
    set_reg(b, RTC_M, 22);
    set_reg(b, RTC_H, 13);
    set_reg(b, RTC_DL, 0xA5);
    set_reg(b, RTC_DH, 0x41);
    GBT_CHECK(t, get_reg(b, RTC_S) == 11u);
    GBT_CHECK(t, get_reg(b, RTC_M) == 22u);
    GBT_CHECK(t, get_reg(b, RTC_H) == 13u);
    GBT_CHECK(t, get_reg(b, RTC_DL) == 0xA5u);
    GBT_CHECK(t, get_reg(b, RTC_DH) == 0x41u);
    GBT_CHECK(t, r(b, 0xBFFFu) == 0x41u);
    for (sel = 0x0D; sel <= 0x0Fu; sel++) {
        set_reg(b, (uint8_t)sel, 0x00);
        GBT_CHECK(t, get_reg(b, (uint8_t)sel) == 0xFFu);
    }
    GBT_CHECK(t, get_reg(b, RTC_S) == 11u);
    w(b, 0x4000u, 0x00); /* RAM bank 0 untouched by the RTC writes */
    GBT_CHECK(t, r(b, 0xA000u) == 0xFFu);
    bench_free(b);
}

/* With RAMG off the registers read $FF and keep nothing (SameBoy checks
 * mbc_ram_enable first, memory.c:400-404; docboy mbc3.tpp:68). */
static void test_ramg_gates_the_registers(gbt_ctx *t)
{
    bench *b = rtc_bench();

    set_reg(b, RTC_M, 7);
    w(b, 0x0000u, 0x00);
    set_reg(b, RTC_M, 9);
    GBT_CHECK(t, get_reg(b, RTC_M) == 0xFFu);
    w(b, 0x0000u, 0x0A);
    GBT_CHECK(t, get_reg(b, RTC_M) == 7u);
    bench_free(b);
}

/* A write keeps only each register's bits: 6 for S and M, 5 for H, 8 for
 * DL, bits 0, 6 and 7 for DH (D21; docboy mbc3.tpp:116-130;
 * write_read_out_of_range_unused_bits). */
static void test_writes_keep_the_registers_bits(gbt_ctx *t)
{
    bench *b = rtc_bench();

    set_reg(b, RTC_S, 0xFF);
    set_reg(b, RTC_M, 0xFF);
    set_reg(b, RTC_H, 0xFF);
    set_reg(b, RTC_DL, 0xFF);
    set_reg(b, RTC_DH, 0xFF);
    GBT_CHECK(t, get_reg(b, RTC_S) == 0x3Fu);
    GBT_CHECK(t, get_reg(b, RTC_M) == 0x3Fu);
    GBT_CHECK(t, get_reg(b, RTC_H) == 0x1Fu);
    GBT_CHECK(t, get_reg(b, RTC_DL) == 0xFFu);
    GBT_CHECK(t, get_reg(b, RTC_DH) == 0xC1u);
    GBT_CHECK(t, b->cart.regs.mbc3.live[0] == 0x3Fu);
    GBT_CHECK(t, b->cart.regs.mbc3.live[4] == 0xC1u);
    bench_free(b);
}

/* Any write to $6000-$7FFF copies the live registers into the latched
 * ones, whatever its value (D20; SameBoy memory.c:866-869); reads give
 * the latched copy only. */
static void test_any_write_latches(gbt_ctx *t)
{
    static const uint8_t values[] = {0x00, 0x01, 0x00, 0x42, 0xFF, 0x00};
    bench *b = rtc_bench();
    size_t i;

    w(b, 0x4000u, RTC_M);
    for (i = 0; i < sizeof values; i++) {
        w(b, 0xA000u, (uint8_t)(10u + i));
        GBT_CHECK(t, r(b, 0xA000u) == (i == 0 ? 0u : 10u + i - 1u));
        w(b, (uint16_t)(i & 1u ? 0x7FFFu : 0x6000u), values[i]);
        GBT_CHECK(t, r(b, 0xA000u) == 10u + i);
    }
    bench_free(b);
}

/* --- Counting (M3) -------------------------------------------------------- */

/* One second is 4,194,304 clocks (SameBoy rtc_second_length, timing.c:425;
 * docboy Specs::Frequencies::CPU), counted from power-on (D14). */
static void test_a_second_is_4194304_clocks(gbt_ctx *t)
{
    bench *b = rtc_bench();

    gb_cart_advance(&b->cart, SECOND - 1u, SECOND);
    GBT_CHECK(t, get_reg(b, RTC_S) == 0u);
    gb_cart_advance(&b->cart, 1u, SECOND);
    GBT_CHECK(t, get_reg(b, RTC_S) == 1u);
    gb_cart_advance(&b->cart, 10u * SECOND, SECOND);
    GBT_CHECK(t, get_reg(b, RTC_S) == 11u);
    bench_free(b);
}

/* On an SGB the system's clock is the Super NES's, so a second of the
 * cartridge's crystal is more of its clocks: 4,295,454 on NTSC (SameBoy
 * rtc_run(), timing.c:425, with GB_get_unmultiplied_clock_rate();
 * docs/research/phase-13.md, M2, D4). The core passes the model's rate
 * (test_battery). */
static void test_a_second_is_as_long_as_it_is_told(gbt_ctx *t)
{
    const uint32_t ntsc = UINT32_C(21477272) / 5u;
    bench *b = rtc_bench();

    gb_cart_advance(&b->cart, SECOND, ntsc);
    GBT_CHECK(t, get_reg(b, RTC_S) == 0u);
    gb_cart_advance(&b->cart, ntsc - SECOND - 1u, ntsc);
    GBT_CHECK(t, get_reg(b, RTC_S) == 0u);
    gb_cart_advance(&b->cart, 1u, ntsc);
    GBT_CHECK(t, get_reg(b, RTC_S) == 1u);
    gb_cart_advance(&b->cart, 10u * (uint64_t)ntsc, ntsc);
    GBT_CHECK(t, get_reg(b, RTC_S) == 11u);
    bench_free(b);
}

/* S rolls at 60 into M, M at 60 into H, H at 24 into the 9-bit day
 * counter, whose overflow sets the carry, which stays (Pan Docs; SameBoy
 * GB_rtc_set_time, timing.c:388-417; docboy tick_rtc). */
static void test_registers_carry(gbt_ctx *t)
{
    bench *b = rtc_bench();

    set_reg(b, RTC_S, 59);
    set_reg(b, RTC_M, 59);
    set_reg(b, RTC_H, 23);
    set_reg(b, RTC_DL, 0xFF);
    set_reg(b, RTC_DH, 0x00);
    gb_cart_advance(&b->cart, SECOND, SECOND);
    GBT_CHECK(t, get_reg(b, RTC_S) == 0u);
    GBT_CHECK(t, get_reg(b, RTC_M) == 0u);
    GBT_CHECK(t, get_reg(b, RTC_H) == 0u);
    GBT_CHECK(t, get_reg(b, RTC_DL) == 0u);
    GBT_CHECK(t, get_reg(b, RTC_DH) == 0x01u); /* day 256 */
    set_reg(b, RTC_S, 59);
    set_reg(b, RTC_M, 59);
    set_reg(b, RTC_H, 23);
    set_reg(b, RTC_DL, 0xFF); /* day 511 */
    gb_cart_advance(&b->cart, SECOND, SECOND);
    GBT_CHECK(t, get_reg(b, RTC_DL) == 0u);
    GBT_CHECK(t, get_reg(b, RTC_DH) == 0x80u); /* day 0, carry */
    gb_cart_advance(&b->cart, 86400u * (uint64_t)SECOND, SECOND);
    GBT_CHECK(t, get_reg(b, RTC_DL) == 1u);
    GBT_CHECK(t, get_reg(b, RTC_DH) == 0x80u); /* the carry stays */
    bench_free(b);
}

/* A value the program wrote out of range counts up and wraps at the
 * register's width, with no carry, since the cells hold only those bits
 * (D21): $7B written to S keeps 59, which rolls into M a second later
 * (docboy write_out_of_range_tick); 63 in S becomes 0 and M stays; 31 in
 * H becomes 0 and the day stays. */
static void test_out_of_range_wraps_at_the_width(gbt_ctx *t)
{
    bench *b = rtc_bench();

    set_reg(b, RTC_S, 0x7B);
    gb_cart_advance(&b->cart, SECOND, SECOND);
    GBT_CHECK(t, get_reg(b, RTC_S) == 0u);
    GBT_CHECK(t, get_reg(b, RTC_M) == 1u);
    set_reg(b, RTC_S, 63);
    gb_cart_advance(&b->cart, SECOND, SECOND);
    GBT_CHECK(t, get_reg(b, RTC_S) == 0u);
    GBT_CHECK(t, get_reg(b, RTC_M) == 1u);
    set_reg(b, RTC_S, 59);
    set_reg(b, RTC_M, 59);
    set_reg(b, RTC_H, 31);
    gb_cart_advance(&b->cart, SECOND, SECOND);
    GBT_CHECK(t, get_reg(b, RTC_H) == 0u);
    GBT_CHECK(t, get_reg(b, RTC_DL) == 0u);
    bench_free(b);
}

/* DH bit 6 halts the clock and its sub-second counter holds (SameBoy
 * timing.c:435-438 gives the clocks back; docboy on_tick returns). */
static void test_halt_holds_the_sub_second(gbt_ctx *t)
{
    bench *b = rtc_bench();

    gb_cart_advance(&b->cart, SECOND * 3u / 4u, SECOND);
    set_reg(b, RTC_DH, 0x40);
    gb_cart_advance(&b->cart, 10u * SECOND, SECOND);
    GBT_CHECK(t, get_reg(b, RTC_S) == 0u);
    set_reg(b, RTC_DH, 0x00);
    gb_cart_advance(&b->cart, SECOND / 4u - 1u, SECOND);
    GBT_CHECK(t, get_reg(b, RTC_S) == 0u);
    gb_cart_advance(&b->cart, 1u, SECOND);
    GBT_CHECK(t, get_reg(b, RTC_S) == 1u);
    bench_free(b);
}

/* A write to S clears the sub-second counter; a write to another register
 * does not (SameBoy memory.c:1291-1293; docboy mbc3.tpp:118;
 * reset_on_write_seconds_* and _minutes_multiple). */
static void test_a_write_to_s_clears_the_sub_second(gbt_ctx *t)
{
    bench *b = rtc_bench();

    gb_cart_advance(&b->cart, SECOND * 3u / 4u, SECOND);
    set_reg(b, RTC_S, 0);
    gb_cart_advance(&b->cart, SECOND - 1u, SECOND);
    GBT_CHECK(t, get_reg(b, RTC_S) == 0u);
    gb_cart_advance(&b->cart, 1u, SECOND);
    GBT_CHECK(t, get_reg(b, RTC_S) == 1u);
    gb_cart_advance(&b->cart, SECOND * 3u / 4u, SECOND);
    set_reg(b, RTC_M, 0);
    gb_cart_advance(&b->cart, SECOND / 4u, SECOND);
    GBT_CHECK(t, get_reg(b, RTC_S) == 2u);
    bench_free(b);
}

/* A long stretch counts every second in it, whole days included. */
static void test_a_long_stretch_counts_every_second(gbt_ctx *t)
{
    bench *b = rtc_bench();
    const uint64_t secs = 3u * 86400u + 5u * 3600u + 7u * 60u + 9u;

    gb_cart_advance(&b->cart, secs * SECOND, SECOND);
    GBT_CHECK(t, get_reg(b, RTC_S) == 9u);
    GBT_CHECK(t, get_reg(b, RTC_M) == 7u);
    GBT_CHECK(t, get_reg(b, RTC_H) == 5u);
    GBT_CHECK(t, get_reg(b, RTC_DL) == 3u);
    bench_free(b);
}

/* An MBC3 without a clock has none to advance (docboy
 * mbc3_without_rtc_tick). */
static void test_no_clock_without_the_timer(gbt_ctx *t)
{
    bench *b = bench_new(0x8000u, 0x13, 0x03);

    w(b, 0x0000u, 0x0A);
    w(b, 0x4000u, 0x00);
    w(b, 0xA000u, 0x5A);
    gb_cart_advance(&b->cart, 100u * SECOND, SECOND);
    w(b, 0x6000u, 0x01);
    w(b, 0x4000u, RTC_S);
    GBT_CHECK(t, r(b, 0xA000u) == 0x5Au); /* RAM bank 0, not S */
    bench_free(b);
}

/* gb_cart_reset() returns the mapper registers to power-on but keeps
 * RAM and the clock, latched copy and sub-second counter included, which
 * run on the cartridge's battery (SameBoy keeps its rtc section through
 * GB_reset(), gb.c:1713-1716; D14). */
static void test_reset_keeps_the_clock(gbt_ctx *t)
{
    bench *b = rtc_bench();

    w(b, 0x2000u, 0x05);
    w(b, 0x4000u, 0x00);
    w(b, 0xA000u, 0x66);
    set_reg(b, RTC_H, 5);
    set_reg(b, RTC_DH, 0x01);
    gb_cart_advance(&b->cart, SECOND * 3u / 4u, SECOND);
    gb_cart_reset(&b->cart);
    GBT_CHECK(t, r(b, 0x4000u) == 1u);
    GBT_CHECK(t, r(b, 0xA000u) == 0xFFu); /* RAMG off */
    w(b, 0x0000u, 0x0A);
    GBT_CHECK(t, r(b, 0xA000u) == 0x66u); /* RAMB 0, RTC unmapped */
    GBT_CHECK(t, get_reg(b, RTC_H) == 5u);
    GBT_CHECK(t, get_reg(b, RTC_DH) == 0x01u);
    gb_cart_advance(&b->cart, SECOND / 4u - 1u, SECOND);
    GBT_CHECK(t, get_reg(b, RTC_S) == 0u);
    gb_cart_advance(&b->cart, 1u, SECOND);
    GBT_CHECK(t, get_reg(b, RTC_S) == 1u);
    bench_free(b);
}

/* Loading a cartridge starts its registers and clock at 0 (D14). */
static void test_load_clears_the_clock(gbt_ctx *t)
{
    bench *b = rtc_bench();

    set_reg(b, RTC_M, 9);
    gb_cart_advance(&b->cart, SECOND * 3u / 4u, SECOND);
    GBT_CHECK(t, gb_cart_load(&b->cart, b->rom, b->size) == GB_OK);
    w(b, 0x0000u, 0x0A);
    GBT_CHECK(t, get_reg(b, RTC_M) == 0u);
    gb_cart_advance(&b->cart, SECOND - 1u, SECOND);
    GBT_CHECK(t, get_reg(b, RTC_S) == 0u);
    bench_free(b);
}

/* --- Through the bus ------------------------------------------------------ */

#define CORE_ROM  0x8000u
#define HALT_ADDR 0x0119u

typedef struct core_bench {
    void *memory;
    gb_core_t *gb;
    uint8_t rom[CORE_ROM];
} core_bench;

/* From $0100: enable RAM, map S, select the action buttons, STOP, then
 * latch, copy S to $C000 and HALT at HALT_ADDR. */
static core_bench *core_bench_new(void)
{
    static const uint8_t code[] = {
        0x3E, 0x0A, 0xEA, 0x00, 0x00, /* LD A,$0A; LD ($0000),A */
        0x3E, 0x08, 0xEA, 0x00, 0x40, /* LD A,$08; LD ($4000),A */
        0x3E, 0x10, 0xE0, 0x00,       /* LD A,$10; LDH ($00),A */
        0x10, 0x00,                   /* STOP */
        0xEA, 0x00, 0x60,             /* LD ($6000),A */
        0xFA, 0x00, 0xA0,             /* LD A,($A000) */
        0xEA, 0x00, 0xC0,             /* LD ($C000),A */
        0x76,                         /* HALT */
    };
    core_bench *b = calloc(1, sizeof *b);

    _Static_assert(0x0100u + sizeof code - 1u == HALT_ADDR,
                   "HALT_ADDR is the address of the HALT");
    if (b == NULL)
        abort();
    memset(b->rom, 0x76, sizeof b->rom);
    memset(b->rom + 0x0104, 0x00, 0x4C);
    b->rom[0x0147] = 0x0F; /* MBC3+TIMER+BATTERY */
    memcpy(b->rom + 0x0100, code, sizeof code);
    b->memory = malloc(gb_core_size());
    if (b->memory == NULL
        || gb_init(b->memory, gb_core_size(), GB_MODEL_DMG_B, &b->gb) != GB_OK
        || gb_load_rom(b->gb, b->rom, sizeof b->rom) != GB_OK)
        abort();
    gb_reset(b->gb);
    return b;
}

static void core_bench_free(core_bench *b)
{
    free(b->memory);
    free(b);
}

static uint16_t pc_of(const core_bench *b)
{
    gb_cpu_regs regs;

    gb_get_cpu_regs(b->gb, &regs);
    return regs.pc;
}

/* The clock runs on the cartridge's own crystal, so it counts while the
 * CPU is in STOP (M3; SameBoy runs rtc_run on every advance, timing.c:560;
 * docboy 88b2033, interactive/mbc3_rtc_gb_stopped_recover). The program
 * stops for 2.5 s of emulated time, wakes on A, latches and reads S: 2. */
static void test_the_clock_counts_in_stop(gbt_ctx *t)
{
    core_bench *b = core_bench_new();
    unsigned guard;

    while (gb_clock_count(b->gb) < SECOND * 5u / 2u)
        gb_step(b->gb);
    GBT_CHECK(t, b->gb->cpu.stopped);
    gb_set_joypad(b->gb, GB_BUTTON_A);
    for (guard = 0; guard < 1000u && pc_of(b) <= HALT_ADDR; guard++)
        gb_step(b->gb);
    GBT_CHECK(t, gb_peek(b->gb, 0xC000u) == 2u);
    core_bench_free(b);
}

/* Runs the core until gb_clock_count() reaches clock. */
static void run_to(core_bench *b, uint64_t clock)
{
    while (gb_clock_count(b->gb) < clock)
        gb_step(b->gb);
}

/* gb_reset() keeps the clock: it runs it up to the reset, then counts on
 * from the system's clock 0 (SameBoy gb.c:1713-1716; D14). 1.5 s, a
 * reset, then 0.75 s: 2 s on the clock. */
static void test_gb_reset_keeps_the_clock(gbt_ctx *t)
{
    core_bench *b = core_bench_new();
    const gb_mbc3 *m = &b->gb->cart.regs.mbc3;

    run_to(b, SECOND * 3u / 2u);
    gb_reset(b->gb);
    GBT_CHECK(t, m->live[0] == 1u);
    run_to(b, SECOND * 3u / 4u);
    gb_reset(b->gb);
    GBT_CHECK(t, m->live[0] == 2u);
    core_bench_free(b);
}

/* gb_load_rom() starts the new cartridge's clock at the current clock:
 * 0.9 s after a load at 1.5 s, the clock has not reached a second. */
static void test_gb_load_rom_starts_the_clock_now(gbt_ctx *t)
{
    core_bench *b = core_bench_new();
    const gb_mbc3 *m = &b->gb->cart.regs.mbc3;
    uint64_t loaded;

    run_to(b, SECOND * 3u / 2u);
    GBT_CHECK(t, gb_load_rom(b->gb, b->rom, sizeof b->rom) == GB_OK);
    loaded = gb_clock_count(b->gb);
    run_to(b, loaded + SECOND * 9u / 10u);
    gb_reset(b->gb); /* runs the clock up to now */
    GBT_CHECK(t, m->live[0] == 0u);
    core_bench_free(b);
}

int main(void)
{
    static const gbt_case cases[] = {
        {"header types", test_header_types},
        {"power-on maps banks 0 and 1", test_power_on_maps_banks_0_and_1},
        {"ROMB is seven bits and zero means one",
         test_romb_is_seven_bits_and_zero_means_one},
        {"banks wrap on ROM size", test_banks_wrap_on_rom_size},
        {"RAMG low nibble enables RAM", test_ramg_low_nibble_enables_ram},
        {"RAM banks with a clock", test_ram_banks_with_a_clock},
        {"RAM banks without a clock", test_ram_banks_without_a_clock},
        {"RAM wraps and absent RAM reads $FF",
         test_ram_wraps_and_absent_ram_reads_ff},
        {"loader wires MBC30", test_loader_wires_mbc30},
        {"MBC30 ROMB is eight bits", test_mbc30_romb_is_eight_bits},
        {"MBC30 RAM has eight banks", test_mbc30_ram_has_eight_banks},
        {"MBC30 RAM wraps on its size", test_mbc30_ram_wraps_on_its_size},
        {"selectors map the registers", test_selectors_map_the_registers},
        {"RAMG gates the registers", test_ramg_gates_the_registers},
        {"writes keep the registers' bits",
         test_writes_keep_the_registers_bits},
        {"any write latches", test_any_write_latches},
        {"a second is 4194304 clocks", test_a_second_is_4194304_clocks},
        {"a second is as long as it is told",
         test_a_second_is_as_long_as_it_is_told},
        {"registers carry", test_registers_carry},
        {"out of range wraps at the width",
         test_out_of_range_wraps_at_the_width},
        {"halt holds the sub-second", test_halt_holds_the_sub_second},
        {"a write to S clears the sub-second",
         test_a_write_to_s_clears_the_sub_second},
        {"a long stretch counts every second",
         test_a_long_stretch_counts_every_second},
        {"no clock without the timer", test_no_clock_without_the_timer},
        {"reset keeps the clock", test_reset_keeps_the_clock},
        {"load clears the clock", test_load_clears_the_clock},
        {"the clock counts in STOP", test_the_clock_counts_in_stop},
        {"gb_reset keeps the clock", test_gb_reset_keeps_the_clock},
        {"gb_load_rom starts the clock now",
         test_gb_load_rom_starts_the_clock_now},
    };
    return gbt_run(cases, GBT_COUNT(cases));
}
