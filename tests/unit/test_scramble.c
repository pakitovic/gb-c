/*
 * The save-state round trip's scrambler (tests/harness/scramble.h;
 * docs/research/phase-11.md, D22, M2): it must pour its pattern into every
 * emulated field, or a field a state forgets could keep its old value and
 * pass the round trip, and put back exactly what a state leaves out, or
 * the run would lose its ROM, framebuffer or callbacks.
 */
#include "core.h"
#include "gbt.h"
#include "scramble.h"

#include <stdlib.h>
#include <string.h>

#define ROM_SIZE 0x8000u

typedef struct bench {
    gb_core_t *gb;
    uint8_t *rom;
    gb_pixel framebuffer[GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT];
    uint8_t boot[GB_DMG_BOOT_ROM_SIZE];
    int user;
} bench;

static void on_vblank(void *user)
{
    (void)user;
}

/* A core with a ROM ($00, no mapper), a boot ROM, a framebuffer, a
 * callback, hidden layers and a few emulated steps behind it. */
static bench *bench_new(void)
{
    bench *b = calloc(1, sizeof *b);
    void *memory;
    gb_callbacks callbacks;
    size_t i;

    if (b == NULL || (b->rom = calloc(1, ROM_SIZE)) == NULL
        || (memory = malloc(gb_core_size())) == NULL)
        abort();
    for (i = 0; i < sizeof b->boot; i++)
        b->boot[i] = (uint8_t)(i * 7u);
    if (gb_init(memory, gb_core_size(), GB_MODEL_DMG_B, &b->gb) != GB_OK
        || gb_load_rom(b->gb, b->rom, ROM_SIZE) != GB_OK
        || gb_load_boot_rom(b->gb, b->boot, sizeof b->boot) != GB_OK)
        abort();
    memset(&callbacks, 0, sizeof callbacks);
    callbacks.user = &b->user;
    callbacks.vblank = on_vblank;
    gb_set_callbacks(b->gb, &callbacks);
    gb_set_framebuffer(b->gb, b->framebuffer);
    gb_set_hidden_layers(b->gb, GB_LAYER_OBJ);
    gb_reset(b->gb);
    for (i = 0; i < 100u; i++)
        (void)gb_step(b->gb);
    return b;
}

static void bench_free(bench *b)
{
    free(b->gb);
    free(b->rom);
    free(b);
}

static int all_bytes(const void *p, size_t n, uint8_t v)
{
    const uint8_t *bytes = p;
    size_t i;

    for (i = 0; i < n; i++)
        if (bytes[i] != v)
            return 0;
    return 1;
}

/* Byte for byte, padding included: both cores were set to the pattern
 * whole before any member was assigned, and the members copied (pointers
 * and integers) hold no padding of their own on any CI target. */
static int same_bytes(const void *a, const void *b, size_t n)
{
    const uint8_t *x = a, *y = b;
    size_t i;

    for (i = 0; i < n; i++)
        if (x[i] != y[i])
            return 0;
    return 1;
}

/* Every emulated unit, memory and the bus's owed time take the pattern. */
static void check_poured(gbt_ctx *t, uint8_t pattern)
{
    bench *b = bench_new();
    struct gb_core *gb = b->gb;

    GBT_CHECK(t, gbt_scramble_core(b->gb, pattern) == 1);
    GBT_CHECK(t, all_bytes(&gb->cpu, sizeof gb->cpu, pattern));
    GBT_CHECK(t, all_bytes(&gb->clocks, sizeof gb->clocks, pattern));
    GBT_CHECK(t, all_bytes(&gb->cart_clock, sizeof gb->cart_clock, pattern));
    GBT_CHECK(t, all_bytes(&gb->ppu_owed, sizeof gb->ppu_owed, pattern));
    GBT_CHECK(t,
              all_bytes(&gb->ext_bus_clock, sizeof gb->ext_bus_clock, pattern));
    GBT_CHECK(t, gb->boot_rom_mapped == pattern);
    GBT_CHECK(t, gb->ie == pattern && gb->iflag == pattern);
    GBT_CHECK(t, all_bytes(&gb->cart.regs, sizeof gb->cart.regs, pattern));
    GBT_CHECK(t, all_bytes(gb->cart.ram, sizeof gb->cart.ram, pattern));
    GBT_CHECK(t, all_bytes(&gb->timer, sizeof gb->timer, pattern));
    GBT_CHECK(t, all_bytes(&gb->serial, sizeof gb->serial, pattern));
    GBT_CHECK(t, all_bytes(&gb->joypad, sizeof gb->joypad, pattern));
    GBT_CHECK(t, all_bytes(&gb->ppu, sizeof gb->ppu, pattern));
    GBT_CHECK(t, all_bytes(&gb->dma, sizeof gb->dma, pattern));
    GBT_CHECK(t, all_bytes(&gb->apu, sizeof gb->apu, pattern));
    GBT_CHECK(t, all_bytes(gb->vram, sizeof gb->vram, pattern));
    GBT_CHECK(t, all_bytes(gb->wram, sizeof gb->wram, pattern));
    GBT_CHECK(t, all_bytes(gb->oam, sizeof gb->oam, pattern));
    GBT_CHECK(t, all_bytes(gb->hram, sizeof gb->hram, pattern));
    bench_free(b);
}

static void test_pours_a5(gbt_ctx *t)
{
    check_poured(t, 0xA5u);
}

static void test_pours_5a(gbt_ctx *t)
{
    check_poured(t, 0x5Au);
}

static void test_pours_00_and_ff(gbt_ctx *t)
{
    check_poured(t, 0x00u);
    check_poured(t, 0xFFu);
}

/* The scrambled core is exactly the pattern with what a state leaves out
 * (M2) copied from the core before, built here field by field: a field
 * added to the scrambler's keep list, the easy way to make a round trip
 * pass, turns this red until it is added here too (review of PR #158,
 * S3). */
static void test_keeps_only_what_a_state_leaves_out(gbt_ctx *t)
{
    bench *b = bench_new();
    struct gb_core *gb = b->gb;
    struct gb_core *want = malloc(sizeof *want);

    if (want == NULL)
        abort();
    memset(want, 0xA5, sizeof *want);
    want->model = gb->model;
    want->callbacks = gb->callbacks;
    want->framebuffer = gb->framebuffer;
    memcpy(want->layer_bg_mask, gb->layer_bg_mask, sizeof gb->layer_bg_mask);
    want->layer_obj_mask = gb->layer_obj_mask;
    want->power_on_seed = gb->power_on_seed;
    memcpy(want->boot_rom, gb->boot_rom, sizeof gb->boot_rom);
    want->boot_rom_loaded = gb->boot_rom_loaded;
    want->cart.rom = gb->cart.rom;
    want->cart.rom_size = gb->cart.rom_size;
    want->cart.rom_mask = gb->cart.rom_mask;
    want->cart.ram_size = gb->cart.ram_size;
    want->cart.mapper = gb->cart.mapper;
    want->cart.battery = gb->cart.battery;
    want->cart.rumble = gb->cart.rumble;
    want->cart.rtc = gb->cart.rtc;
    want->cart.mbc1m = gb->cart.mbc1m;
    want->cart.mbc30 = gb->cart.mbc30;
    want->cart.menu_first = gb->cart.menu_first;

    GBT_CHECK(t, gbt_scramble_core(b->gb, 0xA5u) == 1);
    GBT_CHECK(t, same_bytes(gb, want, sizeof *want));
    /* And those fields hold what the bench lent and loaded. */
    GBT_CHECK(t, gb->framebuffer == b->framebuffer);
    GBT_CHECK(t, gb->callbacks.user == &b->user);
    GBT_CHECK(t, gb->callbacks.vblank == on_vblank);
    GBT_CHECK(t, memcmp(gb->boot_rom, b->boot, sizeof b->boot) == 0);
    GBT_CHECK(t, gb->boot_rom_loaded == 1u);
    GBT_CHECK(t, gb->cart.rom == b->rom);
    GBT_CHECK(t, gb->cart.rom_size == ROM_SIZE);
    free(want);
    bench_free(b);
}

int main(void)
{
    static const gbt_case cases[] = {
        {"pours_a5", test_pours_a5},
        {"pours_5a", test_pours_5a},
        {"pours_00_and_ff", test_pours_00_and_ff},
        {"keeps_only_what_a_state_leaves_out",
         test_keeps_only_what_a_state_leaves_out},
    };
    return gbt_run(cases, GBT_COUNT(cases));
}
