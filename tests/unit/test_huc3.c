/*
 * HuC3 (docs/research/phase-10.md, M6, D13, D18, D19; Pan Docs, "HuC3"),
 * tested on the cartridge unit itself (src/core/cart/cart.h), as
 * test_mbc3 does: every ROM bank holds its own number at its first byte,
 * so a read tells which physical bank is mapped. The microcontroller is
 * reached as games reach it, through the mailbox (Pan Docs, "RTC
 * Communication Protocol"). The last tests run a ROM through the public
 * API. docboy's mbc/huc3 ROMs check the same rules end to end.
 */
#include "core.h"
#include "gbt.h"

#include <gb/gb.h>

#include <stdlib.h>
#include <string.h>

#define BANK   0x4000u
#define SECOND 4194304u /* clocks: as MBC3's (D19) */
#define MINUTE (60u * SECOND)
#define FOOTER 17u /* SameBoy GB_huc3_rtc_time_t, gb.h:89-95 */

/* Values written to $0000-$1FFF (Pan Docs, "HuC3"). */
#define MODE_RAM_RO 0x00u
#define MODE_RAM    0x0Au
#define MODE_CMD    0x0Bu
#define MODE_RESULT 0x0Cu
#define MODE_SEM    0x0Du
#define MODE_IR     0x0Eu

typedef struct bench {
    gb_cart cart;
    uint8_t *rom;
    size_t size;
} bench;

/* A ROM of size bytes, of type $FE (HuC3) and RAM size code ram, with its
 * bank number at the start of each bank, loaded into a fresh cart. */
static bench *bench_new(size_t size, uint8_t ram)
{
    bench *b = calloc(1, sizeof *b);
    size_t i;

    if (b == NULL || (b->rom = malloc(size)) == NULL)
        abort();
    b->size = size;
    memset(b->rom, 0x00, size);
    for (i = 0; i < size / BANK; i++)
        b->rom[i * BANK] = (uint8_t)i;
    b->rom[0x0147] = 0xFE;
    b->rom[0x0149] = ram;
    if (gb_cart_load(&b->cart, b->rom, size) != GB_OK)
        abort();
    return b;
}

/* 512 KiB of ROM and 32 KiB of RAM, as Pocket Family GB's header ($03). */
static bench *huc3_bench(void)
{
    return bench_new(0x80000u, 0x03);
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

static uint8_t read_mode(bench *b, uint8_t mode)
{
    w(b, 0x0000u, mode);
    return r(b, 0xA000u);
}

/* Runs one command as games do (Pan Docs, "RTC Communication Protocol"):
 * the command and argument to $B, $FE to the semaphore, then the result's
 * nibble from $C. */
static uint8_t mcu(bench *b, uint8_t command)
{
    w(b, 0x0000u, MODE_CMD);
    w(b, 0xA000u, command);
    w(b, 0x0000u, MODE_SEM);
    w(b, 0xA000u, 0xFEu);
    return (uint8_t)(read_mode(b, MODE_RESULT) & 0x0Fu);
}

static void set_address(bench *b, uint8_t address)
{
    mcu(b, (uint8_t)(0x40u | (address & 0x0Fu)));
    mcu(b, (uint8_t)(0x50u | (address >> 4)));
}

static uint8_t peek(bench *b, uint8_t address)
{
    set_address(b, address);
    return mcu(b, 0x10u);
}

static void poke(bench *b, uint8_t address, uint8_t nibble)
{
    set_address(b, address);
    mcu(b, (uint8_t)(0x30u | nibble));
}

/* n nibbles from address up, least significant first. */
static uint32_t peek_n(bench *b, uint8_t address, unsigned n)
{
    uint32_t value = 0u;
    unsigned i;

    for (i = n; i-- > 0u;)
        value = value << 4 | peek(b, (uint8_t)(address + i));
    return value;
}

static void poke_n(bench *b, uint8_t address, unsigned n, uint32_t value)
{
    unsigned i;

    for (i = 0; i < n; i++)
        poke(b, (uint8_t)(address + i), (uint8_t)((value >> (4u * i)) & 0xFu));
}

/* The time through $60: minutes in $00-$02, days in $03-$05 (D18). */
static uint32_t minutes_of(bench *b)
{
    mcu(b, 0x60u);
    return peek_n(b, 0x00u, 3u);
}

static uint32_t days_of(bench *b)
{
    mcu(b, 0x60u);
    return peek_n(b, 0x03u, 3u);
}

/* Sets the time through $61. */
static void set_time(bench *b, uint32_t minutes, uint32_t days)
{
    poke_n(b, 0x00u, 3u, minutes);
    poke_n(b, 0x03u, 3u, days);
    mcu(b, 0x61u);
}

static uint64_t le(const uint8_t *p, unsigned n)
{
    uint64_t v = 0u;

    while (n-- > 0u)
        v = v << 8 | p[n];
    return v;
}

static void put_le(uint8_t *p, unsigned n, uint64_t v)
{
    unsigned i;

    for (i = 0; i < n; i++)
        p[i] = (uint8_t)(v >> (8u * i));
}

/* The days as the .sav footer keeps them, all 16 bits (D13). */
static uint64_t footer_days(const bench *b)
{
    uint8_t sav[0x8000u + FOOTER];

    gb_cart_save_battery(&b->cart, 0u, SECOND, sav, sizeof sav,
                         UINT64_C(1765000000));
    return le(sav + 0x8000u + 10u, 2u);
}

/* --- Banking -------------------------------------------------------------- */

/* Type $FE is a HuC3 with RAM, a battery and a clock (Pan Docs, "The
 * Cartridge Header"; SameBoy mbc.c:41). */
static void test_header(gbt_ctx *t)
{
    bench *b = huc3_bench();

    GBT_CHECK(t, b->cart.mapper == GB_MAPPER_HUC3);
    GBT_CHECK(t, b->cart.ram_size == 0x8000u);
    GBT_CHECK(t, b->cart.battery && b->cart.rtc);
    bench_free(b);
}

/* At power-on $4000-$7FFF maps bank 1 (SameBoy GB_reset_mbc(),
 * mbc.c:291; docboy huc3.tpp reset()). */
static void test_power_on_maps_banks_0_and_1(gbt_ctx *t)
{
    bench *b = huc3_bench();

    GBT_CHECK(t, r(b, 0x0000u) == 0u);
    GBT_CHECK(t, r(b, 0x4000u) == 1u);
    bench_free(b);
}

/* ROMB takes 7 bits and bank 0 maps bank 0, as MBC5 (Pan Docs; SameBoy
 * huc3.rom_bank:7, gb.h:494; docboy keep_bits<7>); banks wrap on the ROM
 * size. */
static void test_romb_is_seven_bits_and_zero_maps_zero(gbt_ctx *t)
{
    bench *b = huc3_bench();

    w(b, 0x2000u, 0x00);
    GBT_CHECK(t, r(b, 0x4000u) == 0u);
    w(b, 0x3FFFu, 0x1F);
    GBT_CHECK(t, r(b, 0x4000u) == 0x1Fu);
    w(b, 0x2000u, 0xA5); /* bit 7 dropped: $25, wrapped on 32 banks: 5 */
    GBT_CHECK(t, r(b, 0x4000u) == 5u);
    bench_free(b);
}

/* Mode $0 shows RAM read-only, $A read and write, with no other enable
 * (Pan Docs; SameBoy memory.c:375-377, huc3_write() false for 0 and $A,
 * mbc_ram_enable only for $A, :950). Only the low nibble counts. */
static void test_ram_modes(gbt_ctx *t)
{
    bench *b = huc3_bench();

    w(b, 0x0000u, MODE_RAM);
    w(b, 0xA123u, 0x5A);
    GBT_CHECK(t, r(b, 0xA123u) == 0x5Au);
    w(b, 0x0000u, MODE_RAM_RO);
    GBT_CHECK(t, r(b, 0xA123u) == 0x5Au);
    w(b, 0xA123u, 0x33);
    GBT_CHECK(t, r(b, 0xA123u) == 0x5Au);
    w(b, 0x0000u, 0xFA); /* low nibble $A */
    w(b, 0xA123u, 0x33);
    GBT_CHECK(t, r(b, 0xA123u) == 0x33u);
    bench_free(b);
}

/* RAMB selects a bank, masked by the RAM size (D18; SameBoy
 * memory.c:450-451): with 32 KiB, bank 5 is bank 1. */
static void test_ram_banks_wrap_on_ram_size(gbt_ctx *t)
{
    bench *b = huc3_bench();

    w(b, 0x0000u, MODE_RAM);
    w(b, 0x4000u, 0x01);
    w(b, 0xA000u, 0x11);
    w(b, 0x4000u, 0x02);
    w(b, 0xA000u, 0x22);
    w(b, 0x4000u, 0x05);
    GBT_CHECK(t, r(b, 0xA000u) == 0x11u);
    w(b, 0x4000u, 0x00);
    GBT_CHECK(t, r(b, 0xA000u) == 0xFFu);
    bench_free(b);
}

/* RAM modes with no RAM drive nothing; every other mode drives a value
 * (SameBoy read_mbc_ram(), memory.c:361-433). */
static void test_what_drives_the_bus(gbt_ctx *t)
{
    bench *b = bench_new(0x8000u, 0x00);
    bench *with_ram = huc3_bench();

    w(b, 0x0000u, MODE_RAM);
    GBT_CHECK(t, !gb_cart_drives(&b->cart, 0xA000u));
    GBT_CHECK(t, r(b, 0xA000u) == 0xFFu);
    w(b, 0x0000u, MODE_RAM_RO);
    GBT_CHECK(t, !gb_cart_drives(&b->cart, 0xA000u));
    w(b, 0x0000u, MODE_SEM);
    GBT_CHECK(t, gb_cart_drives(&b->cart, 0xA000u));
    w(b, 0x0000u, 0x05);
    GBT_CHECK(t, gb_cart_drives(&b->cart, 0xA000u));
    w(with_ram, 0x0000u, MODE_RAM_RO);
    GBT_CHECK(t, gb_cart_drives(&with_ram->cart, 0xA000u));
    bench_free(b);
    bench_free(with_ram);
}

/* --- The mailbox ---------------------------------------------------------- */

/* $D reads 1, always ready; $E reads $C0, no light (D18; docboy
 * huc3.tpp read_ram()); any other mode reads 1 (SameBoy memory.c:373). */
static void test_mode_reads(gbt_ctx *t)
{
    static const uint8_t others[] = {0x01, 0x02, 0x05, 0x09, 0x0B, 0x0F};
    bench *b = huc3_bench();
    size_t i;

    GBT_CHECK(t, read_mode(b, MODE_SEM) == 0x01u);
    GBT_CHECK(t, read_mode(b, MODE_IR) == 0xC0u);
    for (i = 0; i < sizeof others; i++)
        GBT_CHECK(t, read_mode(b, others[i]) == 0x01u);
    bench_free(b);
}

/* A $B write stores the command (bits 6-4) and argument (bits 3-0) and
 * runs nothing; $C reads $80 | command << 4 | result (Pan Docs; docboy
 * huc3.tpp; D18). */
static void test_b_stores_and_c_shows_the_command(gbt_ctx *t)
{
    bench *b = huc3_bench();

    poke(b, 0x20u, 0x7u);
    set_address(b, 0x20u);
    w(b, 0x0000u, MODE_CMD);
    w(b, 0xA000u, 0x9Au); /* bit 7 dropped: command 1, argument $A */
    GBT_CHECK(t, read_mode(b, MODE_RESULT) == 0x90u); /* last result 0 */
    w(b, 0x0000u, MODE_SEM);
    w(b, 0xA000u, 0xFEu);
    GBT_CHECK(t, read_mode(b, MODE_RESULT) == 0x97u);
    bench_free(b);
}

/* Only a semaphore write with bit 0 clear runs the command (Pan Docs;
 * docboy huc3.tpp write_ram()). */
static void test_semaphore_bit_0_runs_it(gbt_ctx *t)
{
    bench *b = huc3_bench();

    set_address(b, 0x30u);
    w(b, 0x0000u, MODE_CMD);
    w(b, 0xA000u, 0x39u);
    w(b, 0x0000u, MODE_SEM);
    w(b, 0xA000u, 0xFFu);
    GBT_CHECK(t, peek(b, 0x30u) == 0u);
    set_address(b, 0x30u);
    w(b, 0x0000u, MODE_CMD);
    w(b, 0xA000u, 0x39u);
    w(b, 0x0000u, MODE_SEM);
    w(b, 0xA000u, 0x00u);
    GBT_CHECK(t, peek(b, 0x30u) == 9u);
    bench_free(b);
}

/* $4 and $5 set the address's nibbles; $3 writes and $1 reads with an
 * increment, $2 and $0 without; the address wraps at 256 nibbles (Pan
 * Docs; docboy huc3.tpp execute_rtc_command()). */
static void test_memory_commands(gbt_ctx *t)
{
    bench *b = huc3_bench();

    set_address(b, 0xFEu);
    mcu(b, 0x31u);
    mcu(b, 0x32u);
    mcu(b, 0x33u); /* wrapped to $00 */
    GBT_CHECK(t, peek(b, 0xFEu) == 1u);
    GBT_CHECK(t, peek(b, 0xFFu) == 2u);
    GBT_CHECK(t, peek(b, 0x00u) == 3u);
    set_address(b, 0x80u);
    mcu(b, 0x2Cu);
    mcu(b, 0x2Du); /* no increment: overwrites */
    GBT_CHECK(t, mcu(b, 0x00u) == 0xDu);
    GBT_CHECK(t, mcu(b, 0x00u) == 0xDu); /* nor here */
    GBT_CHECK(t, mcu(b, 0x10u) == 0xDu);
    GBT_CHECK(t, mcu(b, 0x10u) == 0x0u); /* $81 */
    bench_free(b);
}

/* $62 answers 1, the status games wait for (Pan Docs; docboy huc3.tpp);
 * $6E, the tone, does nothing (D21). */
static void test_extended_status_and_tone(gbt_ctx *t)
{
    bench *b = huc3_bench();

    GBT_CHECK(t, mcu(b, 0x62u) == 1u);
    poke_n(b, 0x00u, 8u, 0x87654321u);
    mcu(b, 0x6Eu);
    mcu(b, 0x6Eu);
    GBT_CHECK(t, peek_n(b, 0x00u, 8u) == 0x87654321u);
    bench_free(b);
}

/* $61 copies $00-$05 to the time and $60 copies it back, three nibbles
 * of minutes and three of days, $06 untouched (docboy huc3.tpp). */
static void test_60_and_61_copy_the_time(gbt_ctx *t)
{
    bench *b = huc3_bench();

    set_time(b, 0x123u, 0xABCu);
    poke_n(b, 0x00u, 7u, 0x0u);
    poke(b, 0x06u, 0x9u);
    mcu(b, 0x60u);
    GBT_CHECK(t, peek_n(b, 0x00u, 3u) == 0x123u);
    GBT_CHECK(t, peek_n(b, 0x03u, 3u) == 0xABCu);
    GBT_CHECK(t, peek(b, 0x06u) == 0x9u);
    bench_free(b);
}

/* --- The clock (D19) ------------------------------------------------------ */

/* A minute is 60 emulated seconds of 4,194,304 clocks. */
static void test_a_minute_is_sixty_seconds(gbt_ctx *t)
{
    bench *b = huc3_bench();

    gb_cart_advance(&b->cart, MINUTE - 1u, SECOND);
    GBT_CHECK(t, minutes_of(b) == 0u);
    gb_cart_advance(&b->cart, 1u, SECOND);
    GBT_CHECK(t, minutes_of(b) == 1u);
    gb_cart_advance(&b->cart, 59u * SECOND, SECOND);
    gb_cart_advance(&b->cart, SECOND - 1u, SECOND);
    GBT_CHECK(t, minutes_of(b) == 1u);
    gb_cart_advance(&b->cart, 1u, SECOND);
    GBT_CHECK(t, minutes_of(b) == 2u);
    bench_free(b);
}

/* Its second is the model's rate, as MBC3's: 4,256,274 clocks on a PAL
 * SGB (SameBoy huc3 in rtc_run(), timing.c:425-433; docs/research/
 * phase-13.md, M2, D4). */
static void test_a_minute_is_sixty_of_the_models_seconds(gbt_ctx *t)
{
    const uint32_t pal = UINT32_C(21281370) / 5u;
    bench *b = huc3_bench();

    gb_cart_advance(&b->cart, 60u * (uint64_t)SECOND, pal);
    GBT_CHECK(t, minutes_of(b) == 0u);
    gb_cart_advance(&b->cart, 60u * (uint64_t)(pal - SECOND) - 1u, pal);
    GBT_CHECK(t, minutes_of(b) == 0u);
    gb_cart_advance(&b->cart, 1u, pal);
    GBT_CHECK(t, minutes_of(b) == 1u);
    bench_free(b);
}

/* 1,440 minutes make a day; days keep 12 bits (Pan Docs' $13-$15, docboy
 * tick_rtc()). A long stretch counts every minute. */
static void test_minutes_carry_into_twelve_bit_days(gbt_ctx *t)
{
    bench *b = huc3_bench();

    set_time(b, 1439u, 0xFFFu);
    gb_cart_advance(&b->cart, MINUTE, SECOND);
    GBT_CHECK(t, minutes_of(b) == 0u);
    GBT_CHECK(t, days_of(b) == 0u);
    GBT_CHECK(t, footer_days(b) == 0u); /* $60 shows 3 nibbles, this 16 */
    gb_cart_advance(&b->cart, (uint64_t)MINUTE * (1440u * 3u + 7u), SECOND);
    GBT_CHECK(t, minutes_of(b) == 7u);
    GBT_CHECK(t, days_of(b) == 3u);
    bench_free(b);
}

/* A minute set out of range by $61 carries into the days on the next
 * minute, as docboy's tick_rtc() divides by 1,440. */
static void test_out_of_range_minutes_carry(gbt_ctx *t)
{
    bench *b = huc3_bench();

    set_time(b, 0xFFFu, 5u);
    gb_cart_advance(&b->cart, MINUTE, SECOND);
    GBT_CHECK(t, minutes_of(b) == 4096u - 2u * 1440u);
    GBT_CHECK(t, days_of(b) == 7u);
    bench_free(b);
}

/* $61 leaves the seconds into the minute running (docboy keeps
 * cycles_since_last_tick and last_tick_time). */
static void test_setting_the_time_keeps_the_seconds(gbt_ctx *t)
{
    bench *b = huc3_bench();

    gb_cart_advance(&b->cart, 30u * SECOND, SECOND);
    set_time(b, 100u, 0u);
    gb_cart_advance(&b->cart, 30u * SECOND, SECOND);
    GBT_CHECK(t, minutes_of(b) == 101u);
    bench_free(b);
}

/* A reset puts the chip's registers back (mode, ROMB, RAMB) and keeps the
 * microcontroller, its memory and the clock: they run on the cartridge's
 * coin cell (D19). */
static void test_reset_keeps_the_clock_and_memory(gbt_ctx *t)
{
    bench *b = huc3_bench();

    poke(b, 0x58u, 0x7u);
    set_time(b, 10u, 2u);
    gb_cart_advance(&b->cart, 45u * SECOND, SECOND);
    w(b, 0x2000u, 0x05);
    w(b, 0x0000u, MODE_RAM);
    w(b, 0xA000u, 0x66);
    gb_cart_reset(&b->cart);
    GBT_CHECK(t, r(b, 0x4000u) == 1u);
    GBT_CHECK(t, r(b, 0xA000u) == 0x66u); /* mode 0: RAM read-only */
    GBT_CHECK(t, peek(b, 0x58u) == 0x7u);
    gb_cart_advance(&b->cart, 15u * SECOND, SECOND);
    GBT_CHECK(t, minutes_of(b) == 11u);
    GBT_CHECK(t, days_of(b) == 2u);
    bench_free(b);
}

/* Loading a cartridge starts its memory and clock at 0. */
static void test_load_clears_the_clock(gbt_ctx *t)
{
    bench *b = huc3_bench();

    poke(b, 0x58u, 0x7u);
    set_time(b, 10u, 2u);
    gb_cart_advance(&b->cart, 45u * SECOND, SECOND);
    GBT_CHECK(t, gb_cart_load(&b->cart, b->rom, b->size) == GB_OK);
    GBT_CHECK(t, peek(b, 0x58u) == 0u);
    gb_cart_advance(&b->cart, 15u * SECOND, SECOND);
    GBT_CHECK(t, minutes_of(b) == 0u);
    GBT_CHECK(t, days_of(b) == 0u);
    bench_free(b);
}

/* --- The .sav (D13, D19) -------------------------------------------------- */

#define T0 UINT64_C(1765000000)

/* The RAM, then SameBoy's 17 bytes (gb.c:864-876): the time of the last
 * minute counted, minutes, days, alarm minutes ($58-$5A), alarm days
 * ($5B-$5E) and the alarm flag ($5F bit 0), little-endian. The clock
 * runs `pending` clocks on, and the cartridge is left as it was. */
static void test_save_footer(gbt_ctx *t)
{
    bench *b = huc3_bench();
    uint8_t sav[0x8000u + FOOTER];
    const uint8_t *f = sav + 0x8000u;

    w(b, 0x0000u, MODE_RAM);
    w(b, 0xA000u, 0x42);
    set_time(b, 1439u, 0x234u);
    poke_n(b, 0x58u, 3u, 0x567u);
    poke_n(b, 0x5Bu, 4u, 0x89ABu);
    poke(b, 0x5Fu, 0xFu);
    gb_cart_advance(&b->cart, 50u * SECOND, SECOND);
    GBT_CHECK(t, gb_cart_battery_size(&b->cart) == sizeof sav);
    GBT_CHECK(t, gb_cart_save_battery(&b->cart, 20u * SECOND, SECOND, sav,
                                      sizeof sav, T0)
                     == GB_OK);
    GBT_CHECK(t, sav[0] == 0x42u);
    GBT_CHECK(t, le(f, 8u) == T0 - 10u); /* 10 s into the new minute */
    GBT_CHECK(t, le(f + 8, 2u) == 0u);
    GBT_CHECK(t, le(f + 10, 2u) == 0x235u);
    GBT_CHECK(t, le(f + 12, 2u) == 0x567u);
    GBT_CHECK(t, le(f + 14, 2u) == 0x89ABu);
    GBT_CHECK(t, f[16] == 1u);
    GBT_CHECK(t, minutes_of(b) == 1439u); /* left as it was */
    bench_free(b);
}

/* A load takes the footer and adds the whole minutes since its time, the
 * days at once, keeping the rest as seconds into the minute (D19). */
static void test_load_adds_the_minutes_elapsed(gbt_ctx *t)
{
    bench *b = huc3_bench();
    uint8_t sav[0x8000u + FOOTER];
    uint8_t *f = sav + 0x8000u;
    uint64_t elapsed = (uint64_t)(3u * 1440u + 5u) * 60u + 42u;

    memset(sav, 0x24, sizeof sav);
    put_le(f, 8u, T0);
    put_le(f + 8, 2u, 1438u);
    put_le(f + 10, 2u, 9u);
    put_le(f + 12, 2u, 0x321u);
    put_le(f + 14, 2u, 0xCDEFu);
    f[16] = 1u;
    GBT_CHECK(t, gb_cart_load_battery(&b->cart, sav, sizeof sav, T0 + elapsed)
                     == GB_OK);
    w(b, 0x0000u, MODE_RAM_RO);
    GBT_CHECK(t, r(b, 0xA000u) == 0x24u);
    GBT_CHECK(t, minutes_of(b) == 3u); /* 1438 + 5, past midnight */
    GBT_CHECK(t, days_of(b) == 13u);
    GBT_CHECK(t, peek_n(b, 0x58u, 3u) == 0x321u);
    GBT_CHECK(t, peek_n(b, 0x5Bu, 4u) == 0xCDEFu);
    GBT_CHECK(t, (peek(b, 0x5Fu) & 1u) == 1u);
    gb_cart_advance(&b->cart, 18u * SECOND - 1u, SECOND);
    GBT_CHECK(t, minutes_of(b) == 3u);
    gb_cart_advance(&b->cart, 1u, SECOND);
    GBT_CHECK(t, minutes_of(b) == 4u);
    bench_free(b);
}

/* Saving then loading at the same time gives back the same bytes. */
static void test_round_trip(gbt_ctx *t)
{
    bench *b = huc3_bench();
    bench *c = huc3_bench();
    uint8_t one[0x8000u + FOOTER], two[0x8000u + FOOTER];

    w(b, 0x0000u, MODE_RAM);
    w(b, 0xB000u, 0x77);
    set_time(b, 700u, 33u);
    poke_n(b, 0x58u, 8u, 0x10FEDCBAu);
    gb_cart_advance(&b->cart, 25u * SECOND, SECOND);
    gb_cart_save_battery(&b->cart, 0u, SECOND, one, sizeof one, T0);
    GBT_CHECK(t, gb_cart_load_battery(&c->cart, one, sizeof one, T0) == GB_OK);
    gb_cart_save_battery(&c->cart, 0u, SECOND, two, sizeof two, T0);
    GBT_CHECK(t, memcmp(one, two, sizeof one) == 0);
    bench_free(b);
    bench_free(c);
}

/* No footer, one shorter than 17 bytes, or a time after now: SameBoy's
 * lost clock (gb.c:974-977, :996-1010, :1067-1076): days $FFFF, minutes
 * $FFF and the alarm off. A footer longer than 17 bytes is read. */
static void test_a_lost_clock(gbt_ctx *t)
{
    static const size_t sizes[] = {0x8000u, 0x8000u + FOOTER - 1u};
    uint8_t sav[0x8000u + FOOTER + 4u];
    uint8_t *f = sav + 0x8000u;
    size_t i;

    memset(sav, 0, sizeof sav);
    put_le(f, 8u, T0);
    put_le(f + 8, 2u, 100u);
    f[16] = 1u;
    for (i = 0; i < 3u; i++) {
        bench *b = huc3_bench();
        uint8_t out[0x8000u + FOOTER];

        poke(b, 0x5Fu, 0x3u);
        if (i < 2u)
            gb_cart_load_battery(&b->cart, sav, sizes[i], T0);
        else
            gb_cart_load_battery(&b->cart, sav, sizeof sav, T0 - 1u);
        gb_cart_save_battery(&b->cart, 0u, SECOND, out, sizeof out, T0);
        GBT_CHECK(t, le(out + 0x8008u, 2u) == 0xFFFu);
        GBT_CHECK(t, le(out + 0x800Au, 2u) == 0xFFFFu);
        GBT_CHECK(t, out[0x8010u] == 0u);
        GBT_CHECK(t, peek(b, 0x5Fu) == 0x2u);
        bench_free(b);
    }
    {
        bench *b = huc3_bench();

        GBT_CHECK(t,
                  gb_cart_load_battery(&b->cart, sav, sizeof sav, T0) == GB_OK);
        GBT_CHECK(t, minutes_of(b) == 100u);
        bench_free(b);
    }
}

/* A lost clock reads lost ($FFF minutes, day $FFFF) until its first
 * minute, which docboy's tick_rtc() divides by 1,440: 4,096 minutes are
 * day 1 at 1,216 (D19). SameBoy keeps day $FFFF for good: its accurate
 * clock never counts (M6), and its sync-to-host count rolls the day only
 * at exactly 1,440 minutes (timing.c:349-353). A departure from SameBoy,
 * recorded in the dossier. */
static void test_a_lost_clock_after_a_minute(gbt_ctx *t)
{
    bench *b = huc3_bench();
    uint8_t sav[0x8000u];

    memset(sav, 0, sizeof sav);
    gb_cart_load_battery(&b->cart, sav, sizeof sav, T0);
    GBT_CHECK(t, footer_days(b) == 0xFFFFu);
    gb_cart_advance(&b->cart, MINUTE - 1u, SECOND);
    GBT_CHECK(t, minutes_of(b) == 0xFFFu);
    GBT_CHECK(t, footer_days(b) == 0xFFFFu);
    gb_cart_advance(&b->cart, 1u, SECOND);
    GBT_CHECK(t, minutes_of(b) == 1216u);
    GBT_CHECK(t, footer_days(b) == 1u);
    bench_free(b);
}

/* --- Through the bus ------------------------------------------------------ */

#define CORE_ROM 0x8000u

/* gb_reset() keeps the clock and runs it up to the reset (D19): from 59 s
 * into a minute, half a second, a reset, then another half make the
 * minute. Starting at 59 s runs the core one emulated second, not sixty: a
 * minute of frames took 12 minutes on the ARM32 job under QEMU and ASan
 * and cut it at its 45-minute limit. */
static void test_gb_reset_keeps_the_clock(gbt_ctx *t)
{
    void *memory = malloc(gb_core_size());
    uint8_t *rom = calloc(1, CORE_ROM);
    gb_core_t *gb = NULL;

    if (memory == NULL || rom == NULL)
        abort();
    memset(rom, 0x18, CORE_ROM); /* JR: loops in place */
    memset(rom + 0x0100, 0x00, 0x50);
    rom[0x0150] = 0x18;
    rom[0x0151] = 0xFE;
    rom[0x0147] = 0xFE;
    rom[0x0149] = 0x03;
    if (gb_init(memory, gb_core_size(), GB_MODEL_DMG_B, &gb) != GB_OK
        || gb_load_rom(gb, rom, CORE_ROM) != GB_OK)
        abort();
    gb_reset(gb);
    gb->cart.regs.huc3.second = 59u;
    while (gb_clock_count(gb) < SECOND / 2u)
        gb_step(gb);
    gb_reset(gb);
    GBT_CHECK(t, gb->cart.regs.huc3.minutes == 0u);
    GBT_CHECK(t, gb->cart.regs.huc3.second == 59u);
    while (gb_clock_count(gb) < SECOND / 2u)
        gb_step(gb);
    gb_reset(gb);
    GBT_CHECK(t, gb->cart.regs.huc3.minutes == 1u);
    free(memory);
    free(rom);
}

int main(void)
{
    static const gbt_case cases[] = {
        {"header", test_header},
        {"power-on maps banks 0 and 1", test_power_on_maps_banks_0_and_1},
        {"ROMB is seven bits and zero maps zero",
         test_romb_is_seven_bits_and_zero_maps_zero},
        {"RAM modes", test_ram_modes},
        {"RAM banks wrap on RAM size", test_ram_banks_wrap_on_ram_size},
        {"what drives the bus", test_what_drives_the_bus},
        {"mode reads", test_mode_reads},
        {"$B stores and $C shows the command",
         test_b_stores_and_c_shows_the_command},
        {"semaphore bit 0 runs it", test_semaphore_bit_0_runs_it},
        {"memory commands", test_memory_commands},
        {"extended status and tone", test_extended_status_and_tone},
        {"$60 and $61 copy the time", test_60_and_61_copy_the_time},
        {"a minute is sixty seconds", test_a_minute_is_sixty_seconds},
        {"a minute is sixty of the model's seconds",
         test_a_minute_is_sixty_of_the_models_seconds},
        {"minutes carry into twelve-bit days",
         test_minutes_carry_into_twelve_bit_days},
        {"out of range minutes carry", test_out_of_range_minutes_carry},
        {"setting the time keeps the seconds",
         test_setting_the_time_keeps_the_seconds},
        {"reset keeps the clock and memory",
         test_reset_keeps_the_clock_and_memory},
        {"load clears the clock", test_load_clears_the_clock},
        {"save footer", test_save_footer},
        {"load adds the minutes elapsed", test_load_adds_the_minutes_elapsed},
        {"round trip", test_round_trip},
        {"a lost clock", test_a_lost_clock},
        {"a lost clock after a minute", test_a_lost_clock_after_a_minute},
        {"gb_reset keeps the clock", test_gb_reset_keeps_the_clock},
    };
    return gbt_run(cases, GBT_COUNT(cases));
}
