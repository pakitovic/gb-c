/*
 * The battery-backed .sav buffer behind include/gb/gb.h
 * (docs/research/phase-7.md, M9, D1, D15): its size, saving and loading,
 * as SameBoy's GB_save_battery_size(), GB_save_battery_to_buffer() and
 * GB_load_battery_from_buffer() (Core/gb.c:827-890, :970-1075), with the
 * Unix time passed in by the frontend instead of SameBoy's time(NULL)
 * (D3). The cores run through the public API; the cartridge's RAM and
 * clock are set and read on gb_core_t itself (src/core/core.h).
 * `sameboy-compare battery` checks the same buffers against SameBoy after
 * the gate's battery ROMs (D22).
 */
#include "core.h"
#include "gbt.h"

#include <gb/gb.h>

#include <stdlib.h>
#include <string.h>

#define ROM_SIZE 0x8000u
#define SECOND   4194304u /* clocks: SameBoy timing.c:425 */
#define DAY      UINT64_C(86400)
#define FOOTER   48u /* BGB and VBA-M's footer (SameBoy rtc_save_t.vba64) */

/* 2026-12-06 00:00:00 UTC: any time after 1997, the earliest a footer may
 * hold (D15). */
#define UNIX_TIME UINT64_C(1796515200)

/* The registers in the order of their selectors and of the footer. */
#define RTC_S  0u
#define RTC_M  1u
#define RTC_H  2u
#define RTC_DL 3u
#define RTC_DH 4u

typedef struct bench {
    void *memory;
    gb_core_t *gb;
    uint8_t rom[ROM_SIZE];
} bench;

/* A 32 KiB ROM of cartridge type type and RAM size code ram (Pan Docs,
 * "The Cartridge Header", $0147 and $0149), filled with HALT, so the CPU
 * halts at $0100 and the clocks run on. */
static gb_model bench_model = GB_MODEL_DMG_B;

static bench *bench_new(uint8_t type, uint8_t ram)
{
    bench *b = calloc(1, sizeof *b);

    if (b == NULL)
        abort();
    memset(b->rom, 0x76, sizeof b->rom);
    memset(b->rom + 0x0104, 0x00, 0x4C);
    b->rom[0x0147] = type;
    b->rom[0x0149] = ram;
    b->memory = malloc(gb_core_size());
    if (b->memory == NULL
        || gb_init(b->memory, gb_core_size(), bench_model, &b->gb) != GB_OK
        || gb_load_rom(b->gb, b->rom, sizeof b->rom) != GB_OK)
        abort();
    gb_reset(b->gb);
    return b;
}

static void bench_free(bench *b)
{
    free(b->memory);
    free(b);
}

static gb_mbc3 *rtc(bench *b)
{
    return &b->gb->cart.regs.mbc3;
}

static void run_to(bench *b, uint64_t clock)
{
    while (gb_clock_count(b->gb) < clock)
        gb_step(b->gb);
}

/* MBC3+TIMER+RAM+BATTERY with 8 KiB of RAM: the RAM, then the footer. */
#define RTC_RAM  0x2000u
#define RTC_SAVE (RTC_RAM + FOOTER)

static bench *rtc_bench(void)
{
    return bench_new(0x10, 0x02);
}

/* Little-endian words of the footer: the live registers, the latched
 * ones, then the time (SameBoy gb.c:808-812). */
static uint32_t word(const uint8_t *footer, unsigned index)
{
    const uint8_t *p = footer + 4u * index;

    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16
           | (uint32_t)p[3] << 24;
}

static uint64_t footer_time(const uint8_t *footer)
{
    uint64_t t = 0u;
    unsigned i;

    for (i = 8u; i-- > 0u;)
        t = t << 8 | footer[40u + i];
    return t;
}

static void set_footer(uint8_t *footer, const uint8_t live[5],
                       const uint8_t latched[5], uint64_t unix_time)
{
    unsigned i;

    memset(footer, 0, FOOTER);
    for (i = 0; i < 5u; i++) {
        footer[4u * i] = live[i];
        footer[20u + 4u * i] = latched[i];
    }
    for (i = 0; i < 8u; i++)
        footer[40u + i] = (uint8_t)(unix_time >> (8u * i));
}

/* --- Size (SameBoy GB_save_battery_size(), gb.c:827-844) ----------------- */

/* The RAM the header gives, plus 48 bytes with MBC3's clock; nothing
 * without a battery, or with a battery but neither RAM nor clock. */
static void test_size(gbt_ctx *t)
{
    static const struct {
        uint8_t type, ram;
        size_t size;
    } want[] = {
        {0x00, 0x02, 0u},       /* ROM only: no RAM, no battery */
        {0x02, 0x02, 0u},       /* MBC1+RAM: no battery */
        {0x03, 0x00, 0u},       /* MBC1+RAM+BATTERY with no RAM */
        {0x03, 0x02, 0x2000u},  /* 8 KiB */
        {0x03, 0x04, 0x20000u}, /* 128 KiB, as SameBoy (D5) */
        {0x06, 0x00, 0x200u},   /* MBC2's 512 cells */
        {0x09, 0x01, 0x800u},   /* ROM+RAM+BATTERY, 2 KiB */
        {0x0F, 0x00, FOOTER},   /* MBC3+TIMER+BATTERY: the clock */
        {0x10, 0x03, 0x8000u + FOOTER},
        {0x13, 0x03, 0x8000u},  /* MBC3+RAM+BATTERY: no clock */
        {0x1B, 0x05, 0x10000u}, /* MBC5+RAM+BATTERY, 64 KiB */
        {0x1E, 0x00, 0u},       /* MBC5+RUMBLE+RAM+BATTERY, no RAM */
    };
    size_t i;

    for (i = 0; i < sizeof want / sizeof want[0]; i++) {
        bench *b = bench_new(want[i].type, want[i].ram);

        GBT_CHECK(t, gb_battery_size(b->gb) == want[i].size);
        bench_free(b);
    }
}

/* --- Saving (SameBoy GB_save_battery_to_buffer(), gb.c:846-890) ---------- */

/* Nothing to save: the call succeeds and writes nothing, as SameBoy's
 * returns 0 (gb.c:850-852). */
static void test_nothing_to_save(gbt_ctx *t)
{
    bench *b = bench_new(0x02, 0x02);
    uint8_t buffer[4] = {0xA5, 0xA5, 0xA5, 0xA5};

    GBT_CHECK(t, gb_save_battery(b->gb, buffer, sizeof buffer, UNIX_TIME)
                     == GB_OK);
    GBT_CHECK(t, buffer[0] == 0xA5u);
    GBT_CHECK(t, gb_save_battery(b->gb, NULL, 0u, UNIX_TIME) == GB_OK);
    bench_free(b);
}

/* The RAM as it is, byte for byte (gb.c:856). */
static void test_save_writes_the_ram(gbt_ctx *t)
{
    static uint8_t buffer[0x2000];
    bench *b = bench_new(0x03, 0x02);
    size_t i;

    for (i = 0; i < 0x2000u; i++)
        b->gb->cart.ram[i] = (uint8_t)(i * 7u + 3u);
    GBT_CHECK(t, gb_save_battery(b->gb, buffer, sizeof buffer, UNIX_TIME)
                     == GB_OK);
    GBT_CHECK(t, memcmp(buffer, b->gb->cart.ram, sizeof buffer) == 0);
    bench_free(b);
}

/* A buffer smaller than the size is refused and left alone, as SameBoy
 * returns EIO (gb.c:854); so is a NULL one. */
static void test_save_refuses_a_short_buffer(gbt_ctx *t)
{
    static uint8_t buffer[0x2000];
    bench *b = bench_new(0x03, 0x02);

    memset(buffer, 0xA5, sizeof buffer);
    GBT_CHECK(t, gb_save_battery(b->gb, buffer, sizeof buffer - 1u, UNIX_TIME)
                     == GB_ERR_INVALID_ARGUMENT);
    GBT_CHECK(t, buffer[0] == 0xA5u);
    GBT_CHECK(t, gb_save_battery(b->gb, NULL, sizeof buffer, UNIX_TIME)
                     == GB_ERR_INVALID_ARGUMENT);
    bench_free(b);
}

/* The footer: five little-endian words of the live registers, five of
 * the latched ones, each holding its register in the low byte, then the
 * time passed in as a little-endian 64-bit word (gb.c:876-889). */
static void test_save_writes_the_footer(gbt_ctx *t)
{
    static const uint8_t live[5] = {0x3B, 0x2A, 0x17, 0xFE, 0xC1};
    static const uint8_t latched[5] = {0x01, 0x02, 0x03, 0x04, 0x40};
    static uint8_t buffer[RTC_SAVE];
    bench *b = rtc_bench();
    const uint8_t *footer = buffer + RTC_RAM;
    unsigned i;

    memcpy(rtc(b)->live, live, sizeof live);
    memcpy(rtc(b)->latched, latched, sizeof latched);
    b->gb->cart.ram[RTC_RAM - 1u] = 0x5Au;
    GBT_CHECK(t, gb_save_battery(b->gb, buffer, sizeof buffer, UNIX_TIME)
                     == GB_OK);
    GBT_CHECK(t, buffer[RTC_RAM - 1u] == 0x5Au);
    for (i = 0; i < 5u; i++) {
        GBT_CHECK(t, word(footer, i) == live[i]);
        GBT_CHECK(t, word(footer, 5u + i) == latched[i]);
    }
    GBT_CHECK(t, footer_time(footer) == UNIX_TIME);
    bench_free(b);
}

/* The clock runs lazily (the bus runs it before a cartridge write), and
 * saving takes a const core: the footer holds the clock as it is now, and
 * the core is left as it was, so the time is not counted twice. 2.5 s,
 * a save, 0.75 s more: 2 s in the footer, 3 s on the clock at the end. */
static void test_save_sees_the_clock_now(gbt_ctx *t)
{
    static uint8_t buffer[RTC_SAVE];
    bench *b = rtc_bench();

    run_to(b, SECOND * 5u / 2u);
    GBT_CHECK(t, gb_save_battery(b->gb, buffer, sizeof buffer, UNIX_TIME)
                     == GB_OK);
    GBT_CHECK(t, word(buffer + RTC_RAM, RTC_S) == 2u);
    GBT_CHECK(t, rtc(b)->live[RTC_S] == 0u);
    run_to(b, SECOND * 13u / 4u);
    gb_reset(b->gb); /* runs the clock up to now */
    GBT_CHECK(t, rtc(b)->live[RTC_S] == 3u);
    bench_free(b);
}

/* The cartridge's clock runs on its own 32,768 Hz crystal, so one second
 * of it is as many system clocks as the model's rate: 4,295,454 on an
 * NTSC SGB and 4,256,274 on a PAL one, whose clock is the Super NES's,
 * and 4,194,304 on an SGB2 as on a DMG (SameBoy rtc_run(), timing.c:425,
 * with GB_get_unmultiplied_clock_rate(); docs/research/phase-13.md, M2,
 * D4). Seen on each path that runs the clock: a save a few clocks short
 * of the third second and one past it, a reset, and a write to the
 * cartridge, by a program that writes the latch every 32 clocks. */
static void test_a_second_is_the_models_rate(gbt_ctx *t)
{
    static const gb_model models[] = {GB_MODEL_DMG_B, GB_MODEL_SGB_NTSC,
                                      GB_MODEL_SGB_PAL, GB_MODEL_SGB2};
    /* LD ($6000),A; JP $0150 */
    static const uint8_t latch_loop[] = {0xEAu, 0x00u, 0x60u,
                                         0xC3u, 0x50u, 0x01u};
    static uint8_t buffer[RTC_SAVE];
    unsigned i;

    for (i = 0; i < sizeof models / sizeof models[0]; i++) {
        uint64_t third = 3u * (uint64_t)gb_clock_rate(models[i]);
        bench *b;

        bench_model = models[i];
        b = rtc_bench();
        run_to(b, third - 8u);
        GBT_CHECK(t, gb_save_battery(b->gb, buffer, sizeof buffer, UNIX_TIME)
                         == GB_OK);
        GBT_CHECK(t, word(buffer + RTC_RAM, RTC_S) == 2u);
        run_to(b, third);
        GBT_CHECK(t, gb_save_battery(b->gb, buffer, sizeof buffer, UNIX_TIME)
                         == GB_OK);
        GBT_CHECK(t, word(buffer + RTC_RAM, RTC_S) == 3u);
        gb_reset(b->gb);
        GBT_CHECK(t, rtc(b)->live[RTC_S] == 3u);
        run_to(b, third - 8u);
        gb_reset(b->gb);
        GBT_CHECK(t, rtc(b)->live[RTC_S] == 5u);
        bench_free(b);

        b = rtc_bench();
        memset(b->rom + 0x0100, 0x00, 0x50); /* NOPs up to the loop */
        memcpy(b->rom + 0x0150, latch_loop, sizeof latch_loop);
        run_to(b, third - 64u);
        GBT_CHECK(t, rtc(b)->live[RTC_S] == 2u);
        run_to(b, third + 64u);
        GBT_CHECK(t, rtc(b)->live[RTC_S] == 3u);
        bench_free(b);
    }
    bench_model = GB_MODEL_DMG_B;
}

/* --- Loading (SameBoy GB_load_battery_from_buffer(), gb.c:970-1075) ------ */

/* RAM, both register sets, and with the footer's time equal to the time
 * passed in nothing elapses: saving again gives the same buffer. */
static void test_load_round_trip(gbt_ctx *t)
{
    static const uint8_t live[5] = {0x3B, 0x2A, 0x17, 0xFE, 0x01};
    static const uint8_t latched[5] = {0x01, 0x02, 0x03, 0x04, 0x40};
    static uint8_t buffer[RTC_SAVE];
    static uint8_t again[RTC_SAVE];
    bench *b = rtc_bench();
    size_t i;

    for (i = 0; i < RTC_RAM; i++)
        buffer[i] = (uint8_t)(i ^ 0x5Au);
    set_footer(buffer + RTC_RAM, live, latched, UNIX_TIME);
    GBT_CHECK(t, gb_load_battery(b->gb, buffer, sizeof buffer, UNIX_TIME)
                     == GB_OK);
    GBT_CHECK(t, memcmp(b->gb->cart.ram, buffer, RTC_RAM) == 0);
    GBT_CHECK(t, memcmp(rtc(b)->live, live, sizeof live) == 0);
    GBT_CHECK(t, memcmp(rtc(b)->latched, latched, sizeof latched) == 0);
    GBT_CHECK(t,
              gb_save_battery(b->gb, again, sizeof again, UNIX_TIME) == GB_OK);
    GBT_CHECK(t, memcmp(again, buffer, sizeof buffer) == 0);
    bench_free(b);
}

/* Loading advances the live clock by the time elapsed since the footer's,
 * whole days first, then seconds (GB_rtc_set_time(), timing.c:345-417);
 * the latched copy stays. 1 day, 1 h, 2 min, 3 s. */
static void test_load_advances_by_the_elapsed_time(gbt_ctx *t)
{
    static const uint8_t live[5] = {10, 20, 5, 100, 0x00};
    static const uint8_t latched[5] = {1, 2, 3, 4, 0x00};
    static uint8_t buffer[RTC_SAVE];
    bench *b = rtc_bench();
    const uint64_t elapsed = DAY + 3600u + 2u * 60u + 3u;

    set_footer(buffer + RTC_RAM, live, latched, UNIX_TIME);
    GBT_CHECK(t,
              gb_load_battery(b->gb, buffer, sizeof buffer, UNIX_TIME + elapsed)
                  == GB_OK);
    GBT_CHECK(t, rtc(b)->live[RTC_S] == 13u);
    GBT_CHECK(t, rtc(b)->live[RTC_M] == 22u);
    GBT_CHECK(t, rtc(b)->live[RTC_H] == 6u);
    GBT_CHECK(t, rtc(b)->live[RTC_DL] == 101u);
    GBT_CHECK(t, rtc(b)->live[RTC_DH] == 0u);
    GBT_CHECK(t, memcmp(rtc(b)->latched, latched, sizeof latched) == 0);
    bench_free(b);
}

/* The seconds carry into minutes, hours and days as the clock's own
 * count: one second from 23:59:59 on day 255 is day 256, bit 8 of the
 * day counter in DH (timing.c:388-417). */
static void test_load_carries_the_seconds(gbt_ctx *t)
{
    static const uint8_t live[5] = {59, 59, 23, 255, 0x00};
    static const uint8_t latched[5] = {0, 0, 0, 0, 0};
    static uint8_t buffer[RTC_SAVE];
    bench *b = rtc_bench();

    set_footer(buffer + RTC_RAM, live, latched, UNIX_TIME);
    GBT_CHECK(t, gb_load_battery(b->gb, buffer, sizeof buffer, UNIX_TIME + 1u)
                     == GB_OK);
    GBT_CHECK(t, rtc(b)->live[RTC_S] == 0u && rtc(b)->live[RTC_M] == 0u
                     && rtc(b)->live[RTC_H] == 0u);
    GBT_CHECK(t, rtc(b)->live[RTC_DL] == 0u);
    GBT_CHECK(t, rtc(b)->live[RTC_DH] == 0x01u);
    bench_free(b);
}

/* Whole days step the 9-bit day counter alone, and its overflow sets the
 * carry (timing.c:369-385): day 511 and two days more is day 1 with the
 * carry. SameBoy's day loop stops a day short of the time (`last + 1 day
 * < now`), so an elapsed time of exactly one day is 86,400 seconds, which
 * comes to the same. */
static void test_load_steps_whole_days(gbt_ctx *t)
{
    static const uint8_t live[5] = {7, 8, 9, 255, 0x01};
    static const uint8_t latched[5] = {0, 0, 0, 0, 0};
    static uint8_t buffer[RTC_SAVE];
    bench *b = rtc_bench();

    set_footer(buffer + RTC_RAM, live, latched, UNIX_TIME);
    GBT_CHECK(
        t, gb_load_battery(b->gb, buffer, sizeof buffer, UNIX_TIME + 2u * DAY)
               == GB_OK);
    GBT_CHECK(t, rtc(b)->live[RTC_S] == 7u && rtc(b)->live[RTC_M] == 8u
                     && rtc(b)->live[RTC_H] == 9u);
    GBT_CHECK(t, rtc(b)->live[RTC_DL] == 1u);
    GBT_CHECK(t, rtc(b)->live[RTC_DH] == 0x80u);
    bench_free(b);
}

/* The split between days and seconds is SameBoy's: exactly two days are
 * one whole day, then 86,400 seconds. With S out of range, at 62, the
 * seconds show it: S wraps at its width with no carry (D21), 62, 63, then
 * 0, so the 86,400 seconds end 2 s short of a day on, at 23:59:58 of day
 * 1; two whole days would leave 00:00:62 on day 2. */
static void test_load_splits_days_as_sameboy(gbt_ctx *t)
{
    static const uint8_t live[5] = {62, 0, 0, 0, 0x00};
    static const uint8_t latched[5] = {0, 0, 0, 0, 0};
    static uint8_t buffer[RTC_SAVE];
    bench *b = rtc_bench();

    set_footer(buffer + RTC_RAM, live, latched, UNIX_TIME);
    GBT_CHECK(
        t, gb_load_battery(b->gb, buffer, sizeof buffer, UNIX_TIME + 2u * DAY)
               == GB_OK);
    GBT_CHECK(t, rtc(b)->live[RTC_S] == 58u);
    GBT_CHECK(t, rtc(b)->live[RTC_M] == 59u);
    GBT_CHECK(t, rtc(b)->live[RTC_H] == 23u);
    GBT_CHECK(t, rtc(b)->live[RTC_DL] == 1u);
    bench_free(b);
}

/* However long ago the footer was written, the load is bounded: the days
 * are counted at once, not one by one, and land where SameBoy's loop
 * would. 1,000 years from day 0 at 00:00:00: 365,250 days, which is
 * 194 past a multiple of 512, with the carry. */
static void test_load_is_bounded(gbt_ctx *t)
{
    static const uint8_t live[5] = {0, 0, 0, 0, 0x00};
    static const uint8_t latched[5] = {0, 0, 0, 0, 0};
    static uint8_t buffer[RTC_SAVE];
    bench *b = rtc_bench();
    const uint64_t days = UINT64_C(365250);

    set_footer(buffer + RTC_RAM, live, latched, UNIX_TIME);
    GBT_CHECK(
        t, gb_load_battery(b->gb, buffer, sizeof buffer, UNIX_TIME + days * DAY)
               == GB_OK);
    GBT_CHECK(t, rtc(b)->live[RTC_S] == 0u && rtc(b)->live[RTC_H] == 0u);
    GBT_CHECK(t, rtc(b)->live[RTC_DL] == (uint8_t)(days % 512u));
    GBT_CHECK(t, rtc(b)->live[RTC_DH] == (0x80u | (days % 512u) >> 8));
    bench_free(b);
}

/* A halted clock does not advance (GB_rtc_set_time(), timing.c:359-367). */
static void test_load_keeps_a_halted_clock(gbt_ctx *t)
{
    static const uint8_t live[5] = {1, 2, 3, 4, 0x40};
    static const uint8_t latched[5] = {0, 0, 0, 0, 0};
    static uint8_t buffer[RTC_SAVE];
    bench *b = rtc_bench();

    set_footer(buffer + RTC_RAM, live, latched, UNIX_TIME);
    GBT_CHECK(t, gb_load_battery(b->gb, buffer, sizeof buffer,
                                 UNIX_TIME + 5u * DAY + 17u)
                     == GB_OK);
    GBT_CHECK(t, memcmp(rtc(b)->live, live, sizeof live) == 0);
    bench_free(b);
}

/* A footer from the future, or from before 1997-01-01 (852,076,800), is
 * not a time: the registers are taken, nothing elapses and DH's carry is
 * set, SameBoy's hint that the clock was lost (gb.c:1054-1069). */
static void test_load_distrusts_a_bad_time(gbt_ctx *t)
{
    static const uint8_t live[5] = {1, 2, 3, 4, 0x00};
    static const uint8_t latched[5] = {5, 6, 7, 8, 0x00};
    static const uint64_t times[] = {UNIX_TIME + 1u, UINT64_C(852076799)};
    static uint8_t buffer[RTC_SAVE];
    size_t i;

    for (i = 0; i < sizeof times / sizeof times[0]; i++) {
        bench *b = rtc_bench();

        set_footer(buffer + RTC_RAM, live, latched, times[i]);
        GBT_CHECK(t, gb_load_battery(b->gb, buffer, sizeof buffer, UNIX_TIME)
                         == GB_OK);
        GBT_CHECK(t, memcmp(rtc(b)->live, live, 4u) == 0);
        GBT_CHECK(t, rtc(b)->live[RTC_DH] == 0x80u);
        GBT_CHECK(t, memcmp(rtc(b)->latched, latched, sizeof latched) == 0);
        bench_free(b);
    }
}

/* The earliest trusted time, 1997-01-01, is taken: 852,076,800 itself is
 * not "before" it (gb.c:1059). */
static void test_load_trusts_1997(gbt_ctx *t)
{
    static const uint8_t live[5] = {1, 2, 3, 4, 0x00};
    static const uint8_t latched[5] = {0, 0, 0, 0, 0};
    static uint8_t buffer[RTC_SAVE];
    bench *b = rtc_bench();

    set_footer(buffer + RTC_RAM, live, latched, UINT64_C(852076800));
    GBT_CHECK(t,
              gb_load_battery(b->gb, buffer, sizeof buffer, UINT64_C(852076802))
                  == GB_OK);
    GBT_CHECK(t, rtc(b)->live[RTC_S] == 3u);
    GBT_CHECK(t, rtc(b)->live[RTC_DH] == 0x00u);
    bench_free(b);
}

/* With no footer, or one of another size, the RAM is taken and the clock
 * kept as it was, with DH's carry set (gb.c:975-977, :1050-1051). gb-c
 * reads only the 48-byte footer (D1), so SameBoy's 44-byte VBA one is
 * such a size. */
static void test_load_without_a_footer(gbt_ctx *t)
{
    static const uint8_t live[5] = {1, 2, 3, 4, 0x00};
    static uint8_t buffer[RTC_SAVE + 1u];
    static const size_t sizes[] = {RTC_RAM, RTC_RAM + 44u, RTC_RAM + 49u};
    size_t i;

    for (i = 0; i < sizeof sizes / sizeof sizes[0]; i++) {
        bench *b = rtc_bench();

        memset(buffer, 0x33, sizeof buffer);
        memcpy(rtc(b)->live, live, sizeof live);
        GBT_CHECK(t,
                  gb_load_battery(b->gb, buffer, sizes[i], UNIX_TIME) == GB_OK);
        GBT_CHECK(t, b->gb->cart.ram[0] == 0x33u);
        GBT_CHECK(t, b->gb->cart.ram[RTC_RAM - 1u] == 0x33u);
        GBT_CHECK(t, memcmp(rtc(b)->live, live, 4u) == 0);
        GBT_CHECK(t, rtc(b)->live[RTC_DH] == 0x80u);
        bench_free(b);
    }
}

/* A buffer shorter than the RAM fills what it holds and leaves the rest
 * (SameBoy copies MIN(mbc_ram_size, size), gb.c:974). */
static void test_load_a_short_buffer(gbt_ctx *t)
{
    static const uint8_t buffer[2] = {0x12, 0x34};
    bench *b = bench_new(0x03, 0x02);

    b->gb->cart.ram[2] = 0x56u;
    GBT_CHECK(t, gb_load_battery(b->gb, buffer, sizeof buffer, UNIX_TIME)
                     == GB_OK);
    GBT_CHECK(t, b->gb->cart.ram[0] == 0x12u && b->gb->cart.ram[1] == 0x34u);
    GBT_CHECK(t, b->gb->cart.ram[2] == 0x56u);
    GBT_CHECK(t, gb_load_battery(b->gb, NULL, 2u, UNIX_TIME)
                     == GB_ERR_INVALID_ARGUMENT);
    bench_free(b);
}

/* A register keeps only its bits (D21), whatever the footer's word holds:
 * a footer SameBoy wrote after a program set unused bits loads as the
 * register would have kept them. */
static void test_load_keeps_the_registers_bits(gbt_ctx *t)
{
    static const uint8_t live[5] = {0xFF, 0xFF, 0xFF, 0xFF, 0xBF};
    static const uint8_t latched[5] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
    static const uint8_t bits[5] = {0x3F, 0x3F, 0x1F, 0xFF, 0x81};
    static const uint8_t latched_bits[5] = {0x3F, 0x3F, 0x1F, 0xFF, 0xC1};
    static uint8_t buffer[RTC_SAVE];
    bench *b = rtc_bench();

    set_footer(buffer + RTC_RAM, live, latched, UNIX_TIME);
    buffer[RTC_RAM + 1u] = 0xFFu; /* a word's high bytes count for nothing */
    GBT_CHECK(t, gb_load_battery(b->gb, buffer, sizeof buffer, UNIX_TIME)
                     == GB_OK);
    GBT_CHECK(t, memcmp(rtc(b)->live, bits, sizeof bits) == 0);
    GBT_CHECK(t, memcmp(rtc(b)->latched, latched_bits, 5u) == 0);
    bench_free(b);
}

/* Loading runs the lazy clock up to the load first, so the time before it
 * is not added to the loaded registers; the sub-second counter goes on, as
 * SameBoy's rtc_cycles, which loading leaves alone. 1.5 s, a load of
 * S = 10, then 0.6 s: S = 11. */
static void test_load_runs_the_clock_up_to_the_load(gbt_ctx *t)
{
    static const uint8_t live[5] = {10, 0, 0, 0, 0x00};
    static const uint8_t latched[5] = {0, 0, 0, 0, 0};
    static uint8_t buffer[RTC_SAVE];
    bench *b = rtc_bench();

    run_to(b, SECOND * 3u / 2u);
    set_footer(buffer + RTC_RAM, live, latched, UNIX_TIME);
    GBT_CHECK(t, gb_load_battery(b->gb, buffer, sizeof buffer, UNIX_TIME)
                     == GB_OK);
    run_to(b, gb_clock_count(b->gb) + SECOND * 6u / 10u);
    gb_reset(b->gb);
    GBT_CHECK(t, rtc(b)->live[RTC_S] == 11u);
    bench_free(b);
}

/* MBC2's cells come and go as bytes, one per cell (SameBoy's mbc_ram,
 * mbc.c:211-212). */
static void test_mbc2_round_trip(gbt_ctx *t)
{
    static uint8_t buffer[0x200];
    static uint8_t again[0x200];
    bench *b = bench_new(0x06, 0x00);
    size_t i;

    for (i = 0; i < sizeof buffer; i++)
        buffer[i] = (uint8_t)i;
    GBT_CHECK(t, gb_load_battery(b->gb, buffer, sizeof buffer, 0u) == GB_OK);
    GBT_CHECK(t, gb_save_battery(b->gb, again, sizeof again, 0u) == GB_OK);
    GBT_CHECK(t, memcmp(again, buffer, sizeof buffer) == 0);
    bench_free(b);
}

int main(void)
{
    static const gbt_case cases[] = {
        {"size", test_size},
        {"nothing to save", test_nothing_to_save},
        {"save writes the RAM", test_save_writes_the_ram},
        {"save refuses a short buffer", test_save_refuses_a_short_buffer},
        {"save writes the footer", test_save_writes_the_footer},
        {"save sees the clock now", test_save_sees_the_clock_now},
        {"a second is the model's rate", test_a_second_is_the_models_rate},
        {"load round trip", test_load_round_trip},
        {"load advances by the elapsed time",
         test_load_advances_by_the_elapsed_time},
        {"load carries the seconds", test_load_carries_the_seconds},
        {"load steps whole days", test_load_steps_whole_days},
        {"load splits days as SameBoy", test_load_splits_days_as_sameboy},
        {"load is bounded", test_load_is_bounded},
        {"load keeps a halted clock", test_load_keeps_a_halted_clock},
        {"load distrusts a bad time", test_load_distrusts_a_bad_time},
        {"load trusts 1997", test_load_trusts_1997},
        {"load without a footer", test_load_without_a_footer},
        {"load a short buffer", test_load_a_short_buffer},
        {"load keeps the registers' bits", test_load_keeps_the_registers_bits},
        {"load runs the clock up to the load",
         test_load_runs_the_clock_up_to_the_load},
        {"MBC2 round trip", test_mbc2_round_trip},
    };
    return gbt_run(cases, GBT_COUNT(cases));
}
