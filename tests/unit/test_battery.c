/*
 * The battery-backed .sav buffer behind include/gb/gb.h
 * (docs/research/phase-7.md, M9, D1, D15): its size, saving and loading.
 *
 * D18's first step lays down the interface only: the size is 0 and saving
 * and loading report GB_ERR_UNSUPPORTED, as gb.h promises for a valid
 * request this build does not implement yet. The sixth step (M9, D15)
 * gives them SameBoy's layout and these checks change with it.
 */
#include "gb/gb.h"

#include <stdlib.h>
#include <string.h>

#include "gbt.h"

#define ROM_SIZE 0x8000u

/* 2026-12-06 00:00:00 UTC: any time after 1997, the earliest a footer may
 * hold (D15). */
#define UNIX_TIME UINT64_C(1796515200)

typedef struct bench {
    void *memory;
    gb_core_t *gb;
    uint8_t rom[ROM_SIZE];
} bench;

/* A 32 KiB ROM of cartridge type type and RAM size code ram (Pan Docs,
 * "The Cartridge Header", $0147 and $0149), filled with HALT. */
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
        || gb_init(b->memory, gb_core_size(), GB_MODEL_DMG_B, &b->gb) != GB_OK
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

/* A cartridge without a battery keeps nothing: SameBoy's
 * GB_save_battery_size() is 0 for it (Core/gb.c:827-844). */
static void test_no_battery_saves_nothing(gbt_ctx *t)
{
    bench *b = bench_new(0x00, 0x00);

    GBT_CHECK(t, gb_battery_size(b->gb) == 0u);
    bench_free(b);
}

/* MBC1+RAM+BATTERY ($03) with 8 KiB of RAM ($02): until the sixth step of
 * D18 the core keeps no .sav, and says so rather than writing or reading
 * a buffer it does not fill. */
static void test_battery_is_unsupported_for_now(gbt_ctx *t)
{
    static uint8_t buffer[0x2000];
    bench *b = bench_new(0x03, 0x02);

    GBT_CHECK(t, gb_battery_size(b->gb) == 0u);
    memset(buffer, 0xA5, sizeof buffer);
    GBT_CHECK(t, gb_save_battery(b->gb, buffer, sizeof buffer, UNIX_TIME)
                     == GB_ERR_UNSUPPORTED);
    GBT_CHECK(t, buffer[0] == 0xA5u && buffer[sizeof buffer - 1u] == 0xA5u);
    GBT_CHECK(t, gb_load_battery(b->gb, buffer, sizeof buffer, UNIX_TIME)
                     == GB_ERR_UNSUPPORTED);
    bench_free(b);
}

int main(void)
{
    static const gbt_case cases[] = {
        {"no battery saves nothing", test_no_battery_saves_nothing},
        {"battery is unsupported for now", test_battery_is_unsupported_for_now},
    };
    return gbt_run(cases, GBT_COUNT(cases));
}
