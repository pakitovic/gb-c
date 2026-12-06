/*
 * MBC5 and its rumble motor (docs/research/phase-7.md, M5, M10, D9, D13,
 * D16; GBCTR, "MBC5 mapper chip"; Pan Docs, "MBC5"), tested on the
 * cartridge unit itself (src/core/core.h), as test_mbc1 does: every ROM
 * bank holds its bank number at its first two bytes (low, then high), so a
 * read tells which physical bank is mapped. The motor callback is tested
 * through the public API, on a core running a synthetic ROM. Mooneye's
 * emulator-only/mbc5 tests check the banking on ROMs verified against a
 * real MBC5 chip.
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
    size_t size;
} bench;

/* A ROM of size bytes, of cartridge type type ($19-$1E) and RAM size code
 * ram, with its bank number at the start of each bank, loaded into a
 * fresh cart. */
static bench *bench_new(size_t size, uint8_t type, uint8_t ram)
{
    bench *b = calloc(1, sizeof *b);
    size_t i;

    if (b == NULL || (b->rom = malloc(size)) == NULL)
        abort();
    b->size = size;
    memset(b->rom, 0x00, size);
    for (i = 0; i < size / BANK; i++) {
        b->rom[i * BANK] = (uint8_t)(i & 0xFFu);
        b->rom[i * BANK + 1u] = (uint8_t)(i >> 8);
    }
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

/* The bank mapped at base: the number written at its first two bytes. */
static unsigned bank_at(const bench *b, uint16_t base)
{
    return r(b, base) | (unsigned)r(b, (uint16_t)(base + 1u)) << 8;
}

/* --- The header (M8) ------------------------------------------------------ */

/* $19-$1E are MBC5: RAM on $1A, $1B, $1D and $1E, a battery on $1B and
 * $1E, the motor on $1C-$1E (Pan Docs, "The Cartridge Header"; SameBoy
 * GB_cart_defs, mbc.c). A type without RAM keeps none whatever $0149 says
 * (D10). */
static void test_header_types(gbt_ctx *t)
{
    static const struct {
        uint8_t type, ram, battery, rumble;
    } types[] = {
        {0x19, 0, 0, 0}, {0x1A, 1, 0, 0}, {0x1B, 1, 1, 0},
        {0x1C, 0, 0, 1}, {0x1D, 1, 0, 1}, {0x1E, 1, 1, 1},
    };
    size_t i;

    for (i = 0; i < sizeof types / sizeof types[0]; i++) {
        bench *b = bench_new(0x80000u, types[i].type, 0x04);

        GBT_CHECK(t, b->cart.mapper == GB_MAPPER_MBC5);
        GBT_CHECK(t, b->cart.ram_size == (types[i].ram ? 0x20000u : 0u));
        GBT_CHECK(t, b->cart.battery == types[i].battery);
        GBT_CHECK(t, b->cart.rumble == types[i].rumble);
        bench_free(b);
    }
}

/* --- ROM banking ---------------------------------------------------------- */

/* After power-on ROMB is 1: $4000-$7FFF maps bank 1, $0000-$3FFF bank 0
 * (Pan Docs, "MBC5"; SameBoy GB_reset_mbc(), mbc.c). */
static void test_power_on_maps_banks_0_and_1(gbt_ctx *t)
{
    bench *b = bench_new(0x80000u, 0x19, 0x00);

    GBT_CHECK(t, bank_at(b, 0x0000u) == 0u);
    GBT_CHECK(t, bank_at(b, 0x4000u) == 1u);
    bench_free(b);
}

/* Bank 0 is a valid bank for $4000-$7FFF: no 0 -> 1 rule (GBCTR; Pan Docs;
 * SameBoy mbc.c; docboy). $0000-$3FFF stays bank 0 whatever ROMB says. */
static void test_bank_0_maps_in_the_upper_half(gbt_ctx *t)
{
    bench *b = bench_new(0x80000u, 0x19, 0x00);

    w(b, 0x2000u, 0x00);
    GBT_CHECK(t, bank_at(b, 0x4000u) == 0u);
    w(b, 0x2000u, 0x1F);
    GBT_CHECK(t, bank_at(b, 0x0000u) == 0u);
    bench_free(b);
}

/* ROMB is 9 bits: the low 8 at $2000-$2FFF, bit 8 at $3000-$3FFF, which
 * keeps only bit 0 of the value written (GBCTR; SameBoy rom_bank_high:1).
 * Checked on an 8 MiB ROM, 512 banks, at every bank. */
static void test_romb_is_nine_bits(gbt_ctx *t)
{
    bench *b = bench_new(0x800000u, 0x19, 0x00);
    unsigned bank;

    for (bank = 0; bank < 0x200u; bank++) {
        w(b, 0x2000u, (uint8_t)(bank & 0xFFu));
        w(b, 0x3000u, (uint8_t)(0xFEu | (bank >> 8)));
        if (!GBT_CHECK(t, bank_at(b, 0x4000u) == bank)
            || !GBT_CHECK(t, b->cart.regs.mbc5.romb == bank)) /* raw */
            break;
    }
    bench_free(b);
}

/* The two halves of ROMB answer across their whole 4 KiB ranges, and each
 * write leaves the other half as it was (GBCTR; SameBoy addr & 0xF000). */
static void test_romb_halves_answer_their_ranges(gbt_ctx *t)
{
    bench *b = bench_new(0x800000u, 0x19, 0x00);
    unsigned addr;

    for (addr = 0x2000u; addr < 0x3000u; addr += 0x40u) {
        w(b, 0x3000u, 0x01);
        w(b, (uint16_t)(addr | 0x3Fu), 0x23);
        if (!GBT_CHECK(t, bank_at(b, 0x4000u) == 0x123u))
            break;
    }
    for (addr = 0x3000u; addr < 0x4000u; addr += 0x40u) {
        w(b, 0x2000u, 0x45);
        w(b, (uint16_t)(addr | 0x3Fu), 0x00);
        if (!GBT_CHECK(t, bank_at(b, 0x4000u) == 0x045u))
            break;
        w(b, (uint16_t)addr, 0x01);
        if (!GBT_CHECK(t, bank_at(b, 0x4000u) == 0x145u))
            break;
    }
    bench_free(b);
}

/* A bank past the ROM's end wraps on its size: a 256 KiB ROM has 16 banks,
 * so bank $111 maps bank 1 (SameBoy masks with rom_size - 1). */
static void test_banks_wrap_on_rom_size(gbt_ctx *t)
{
    bench *b = bench_new(0x40000u, 0x19, 0x00);

    w(b, 0x2000u, 0x11);
    w(b, 0x3000u, 0x01);
    GBT_CHECK(t, bank_at(b, 0x4000u) == 1u);
    bench_free(b);
}

/* $6000-$7FFF decodes nothing (GBCTR; SameBoy's MBC5 case has no $6000
 * or $7000 branch). */
static void test_upper_writes_go_nowhere(gbt_ctx *t)
{
    bench *b = bench_new(0x80000u, 0x1B, 0x03);
    unsigned addr;

    w(b, 0x0000u, 0x0A);
    w(b, 0x2000u, 0x05);
    w(b, 0x4000u, 0x02);
    w(b, 0xA000u, 0x77);
    for (addr = 0x6000u; addr < 0x8000u; addr += 0x100u)
        w(b, (uint16_t)addr, 0x00);
    GBT_CHECK(t, bank_at(b, 0x4000u) == 5u);
    GBT_CHECK(t, r(b, 0xA000u) == 0x77u);
    bench_free(b);
}

/* --- RAM ------------------------------------------------------------------ */

/* RAMG is a full 8-bit compare: only $0A enables; $1A, $8A and $0B
 * disable (GBCTR, "upper bits matter"; SameBoy value == 0x0A; not docboy's
 * nibble compare, M5). Disabled RAM reads $FF and keeps nothing (D24). */
static void test_ramg_is_a_full_byte(gbt_ctx *t)
{
    bench *b = bench_new(0x80000u, 0x1A, 0x02);
    unsigned v;

    w(b, 0x0000u, 0x0A);
    w(b, 0xA000u, 0x42);
    for (v = 0; v < 0x100u; v++) {
        w(b, 0x1FFFu, (uint8_t)v);
        w(b, 0xA001u, 0x99);
        if (!GBT_CHECK(t, r(b, 0xA000u) == (v == 0x0Au ? 0x42u : 0xFFu)))
            break;
    }
    w(b, 0x0000u, 0x0A);
    GBT_CHECK(t, r(b, 0xA001u) == 0x99u); /* written while $0A */
    w(b, 0x0000u, 0x00);
    w(b, 0xA001u, 0x11);
    w(b, 0x0000u, 0x0A);
    GBT_CHECK(t, r(b, 0xA001u) == 0x99u);
    bench_free(b);
}

/* RAMB holds 4 bits at $4000-$5FFF: 16 banks of 8 KiB on a 128 KiB RAM
 * (GBCTR; Pan Docs; SameBoy ram_bank, mbc.c). Each bank keeps its own byte,
 * and $10 selects bank 0 again. */
static void test_ramb_selects_sixteen_banks(gbt_ctx *t)
{
    bench *b = bench_new(0x80000u, 0x1B, 0x04);
    unsigned bank;

    w(b, 0x0000u, 0x0A);
    for (bank = 0; bank < 16u; bank++) {
        w(b, (uint16_t)(0x4000u + bank * 0x100u), (uint8_t)bank);
        w(b, 0xA000u, (uint8_t)(0x80u + bank));
    }
    for (bank = 0; bank < 16u; bank++) {
        w(b, 0x5FFFu, (uint8_t)bank);
        if (!GBT_CHECK(t, r(b, 0xA000u) == 0x80u + bank)
            || !GBT_CHECK(t, b->cart.ram[bank * RAMBANK] == 0x80u + bank))
            break;
    }
    w(b, 0x4000u, 0x10);
    GBT_CHECK(t, r(b, 0xA000u) == 0x80u);
    bench_free(b);
}

/* A RAM smaller than the banks address wraps on its size: on 32 KiB, bank
 * 5 is bank 1 (SameBoy masks with mbc_ram_size - 1). A type with RAM whose
 * header gives none reads $FF (D24). */
static void test_ram_wraps_and_absent_ram_reads_ff(gbt_ctx *t)
{
    bench *b = bench_new(0x80000u, 0x1B, 0x03);
    bench *none = bench_new(0x80000u, 0x1B, 0x00);

    w(b, 0x0000u, 0x0A);
    w(b, 0x4000u, 0x01);
    w(b, 0xA123u, 0x5A);
    w(b, 0x4000u, 0x05);
    GBT_CHECK(t, r(b, 0xA123u) == 0x5Au);
    bench_free(b);

    w(none, 0x0000u, 0x0A);
    w(none, 0xA000u, 0x12);
    GBT_CHECK(t, r(none, 0xA000u) == 0xFFu);
    bench_free(none);
}

/* --- Rumble (M10, D9, D13) ------------------------------------------------ */

/* With a motor, RAMB's bit 3 drives it and only bits 0-2 select RAM: banks
 * 8-15 do not exist, even on a 128 KiB RAM (Pan Docs, "MBC5"; SameBoy
 * value &= 7 when has_rumble, memory.c). */
static void test_rumble_bit_3_is_the_motor(gbt_ctx *t)
{
    bench *b = bench_new(0x80000u, 0x1E, 0x04);

    GBT_CHECK(t, gb_cart_motor(&b->cart) == 0u);
    w(b, 0x0000u, 0x0A);
    w(b, 0x4000u, 0x02);
    w(b, 0xA000u, 0x22);
    w(b, 0x4000u, 0x0A); /* bank 2, motor on */
    GBT_CHECK(t, gb_cart_motor(&b->cart) == 1u);
    /* RAMB keeps bits 0-2 and the motor is held apart, as SameBoy's
     * ram_bank and rumble_strength (memory.c:878-884). */
    GBT_CHECK(t, b->cart.regs.mbc5.ramb == 2u);
    GBT_CHECK(t, b->cart.regs.mbc5.motor == 1u);
    GBT_CHECK(t, r(b, 0xA000u) == 0x22u);
    w(b, 0xA000u, 0x33);
    w(b, 0x4000u, 0x02); /* motor off */
    GBT_CHECK(t, gb_cart_motor(&b->cart) == 0u);
    GBT_CHECK(t, r(b, 0xA000u) == 0x33u);
    bench_free(b);
}

/* Without a motor, bit 3 is a RAM bank bit and drives nothing. */
static void test_no_motor_without_rumble(gbt_ctx *t)
{
    bench *b = bench_new(0x80000u, 0x1B, 0x04);

    w(b, 0x0000u, 0x0A);
    w(b, 0x4000u, 0x02);
    w(b, 0xA000u, 0x22);
    w(b, 0x4000u, 0x0A);
    GBT_CHECK(t, gb_cart_motor(&b->cart) == 0u);
    GBT_CHECK(t, r(b, 0xA000u) == 0xFFu); /* bank 10, untouched */
    bench_free(b);
}

/* --- Reset ---------------------------------------------------------------- */

/* gb_reset() puts the registers back to power-on (SameBoy GB_reset_mbc()):
 * banks 0 and 1, RAM disabled and RAM bank 0, the motor off. RAM is kept. */
static void test_reset_restores_the_registers(gbt_ctx *t)
{
    bench *b = bench_new(0x80000u, 0x1E, 0x03);

    w(b, 0x0000u, 0x0A);
    w(b, 0xA000u, 0x42);
    w(b, 0x4000u, 0x09);
    w(b, 0x2000u, 0x07);
    w(b, 0x3000u, 0x01);
    gb_cart_reset(&b->cart);
    GBT_CHECK(t, bank_at(b, 0x4000u) == 1u);
    GBT_CHECK(t, gb_cart_motor(&b->cart) == 0u);
    GBT_CHECK(t, r(b, 0xA000u) == 0xFFu);
    w(b, 0x0000u, 0x0A);
    GBT_CHECK(t, r(b, 0xA000u) == 0x42u);
    bench_free(b);
}

/* --- The motor callback, through the public API (D16) --------------------- */

#define CORE_ROM 0x8000u

typedef struct core_bench {
    void *memory;
    gb_core_t *gb;
    uint8_t rom[CORE_ROM];
    unsigned calls;
    int on[4];
    uint64_t clock[4];
    uint64_t seen[4]; /* gb_clock_count() inside the callback */
} core_bench;

static void on_rumble(void *user, int on, uint64_t clock)
{
    core_bench *b = user;

    if (b->calls < 4u) {
        b->on[b->calls] = on;
        b->clock[b->calls] = clock;
        b->seen[b->calls] = gb_clock_count(b->gb);
    }
    b->calls++;
}

/* LD A,$08; LD ($4000),A; LD A,$09; LD ($4000),A; LD A,$00;
 * LD ($4000),A; LD A,$08; LD ($6000),A; then HALT. */
static core_bench *core_bench_new(uint8_t type)
{
    static const uint8_t code[] = {
        0x3E, 0x08, 0xEA, 0x00, 0x40, 0x3E, 0x09, 0xEA, 0x00, 0x40, 0x3E,
        0x00, 0xEA, 0x00, 0x40, 0x3E, 0x08, 0xEA, 0x00, 0x60, 0x76,
    };
    core_bench *b = calloc(1, sizeof *b);
    gb_callbacks cb;

    if (b == NULL)
        abort();
    memset(b->rom, 0x76, sizeof b->rom);
    memset(b->rom + 0x0104, 0x00, 0x4C);
    b->rom[0x0147] = type;
    memcpy(b->rom + 0x0100, code, sizeof code);
    b->memory = malloc(gb_core_size());
    if (b->memory == NULL
        || gb_init(b->memory, gb_core_size(), GB_MODEL_DMG_B, &b->gb) != GB_OK
        || gb_load_rom(b->gb, b->rom, sizeof b->rom) != GB_OK)
        abort();
    memset(&cb, 0, sizeof cb);
    cb.user = b;
    cb.rumble = on_rumble;
    gb_set_callbacks(b->gb, &cb);
    gb_reset(b->gb);
    return b;
}

static void core_bench_free(core_bench *b)
{
    free(b->memory);
    free(b);
}

/* Each change of the motor line calls back once, with the line and the
 * clock of the write that changed it, which gb_clock_count() also gives
 * inside the callback (D16). A write that leaves bit 3 as it was calls
 * nothing (SameBoy and docboy compare with the previous state), nor does
 * a write outside RAMB. From $0100 at clock 0, LD A,n takes 8 clocks and
 * LD (nn),A writes in its fourth M-cycle, 12 clocks in (Pan Docs, "CPU
 * Instruction Set"): the writes land at clocks 20, 44 and 68. */
static void test_motor_changes_call_back(gbt_ctx *t)
{
    core_bench *b = core_bench_new(0x1C);
    unsigned i;

    for (i = 0; i < 8u; i++)
        gb_step(b->gb);
    GBT_CHECK(t, b->calls == 2u);
    GBT_CHECK(t, b->on[0] == 1 && b->clock[0] == 20u);
    GBT_CHECK(t, b->on[1] == 0 && b->clock[1] == 68u);
    GBT_CHECK(t, b->seen[0] == b->clock[0] && b->seen[1] == b->clock[1]);
    core_bench_free(b);
}

/* gb_reset() and gb_load_rom() turn the line off: with the motor on, each
 * calls back once with 0, at the clock the core is then at (0 after a
 * reset), so a frontend that follows the calls stops the motor, as
 * SameBoy's reset zeroes rumble_strength and its next report is 0
 * (Core/rumble.c). With the motor off, or for a refused ROM, which keeps
 * the cartridge, nothing is called. */
static void test_reset_and_load_turn_the_motor_off(gbt_ctx *t)
{
    core_bench *b = core_bench_new(0x1C);
    uint64_t clock;

    gb_step(b->gb);
    gb_step(b->gb); /* motor on */
    GBT_CHECK(t, b->calls == 1u && b->on[0] == 1);
    gb_reset(b->gb);
    GBT_CHECK(t, b->calls == 2u);
    GBT_CHECK(t, b->on[1] == 0 && b->clock[1] == 0u);
    gb_reset(b->gb);
    GBT_CHECK(t, b->calls == 2u);

    gb_step(b->gb);
    gb_step(b->gb); /* motor on again */
    GBT_CHECK(t, b->calls == 3u && b->on[2] == 1);
    clock = gb_clock_count(b->gb);
    GBT_CHECK(t, gb_load_rom(b->gb, b->rom, 0x14Fu) == GB_ERR_BAD_ROM);
    GBT_CHECK(t, b->calls == 3u);
    GBT_CHECK(t, gb_load_rom(b->gb, b->rom, sizeof b->rom) == GB_OK);
    GBT_CHECK(t, b->calls == 4u);
    GBT_CHECK(t, b->on[3] == 0 && b->clock[3] == clock);
    core_bench_free(b);
}

/* An MBC5 without a motor never calls back (D16). */
static void test_no_callback_without_rumble(gbt_ctx *t)
{
    core_bench *b = core_bench_new(0x19);
    unsigned i;

    for (i = 0; i < 8u; i++)
        gb_step(b->gb);
    GBT_CHECK(t, b->calls == 0u);
    core_bench_free(b);
}

int main(void)
{
    static const gbt_case cases[] = {
        {"header types", test_header_types},
        {"power-on maps banks 0 and 1", test_power_on_maps_banks_0_and_1},
        {"bank 0 maps in the upper half", test_bank_0_maps_in_the_upper_half},
        {"ROMB is nine bits", test_romb_is_nine_bits},
        {"ROMB halves answer their ranges",
         test_romb_halves_answer_their_ranges},
        {"banks wrap on ROM size", test_banks_wrap_on_rom_size},
        {"upper writes go nowhere", test_upper_writes_go_nowhere},
        {"RAMG is a full byte", test_ramg_is_a_full_byte},
        {"RAMB selects sixteen banks", test_ramb_selects_sixteen_banks},
        {"RAM wraps and absent RAM reads $FF",
         test_ram_wraps_and_absent_ram_reads_ff},
        {"rumble bit 3 is the motor", test_rumble_bit_3_is_the_motor},
        {"no motor without rumble", test_no_motor_without_rumble},
        {"reset restores the registers", test_reset_restores_the_registers},
        {"motor changes call back", test_motor_changes_call_back},
        {"reset and load turn the motor off",
         test_reset_and_load_turn_the_motor_off},
        {"no callback without rumble", test_no_callback_without_rumble},
    };
    return gbt_run(cases, GBT_COUNT(cases));
}
