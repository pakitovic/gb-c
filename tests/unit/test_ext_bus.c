/*
 * The DMG's external data bus (docs/research/phase-8.md, step 8; the
 * phase 7 open question D24, reopened by the maintainer): a read that no
 * chip answers, such as disabled or absent cartridge RAM, returns the
 * last value driven on the external bus, which reads $FF once it has
 * decayed (GBCTR, "Undriven bus values"). The model is SameBoy's
 * (Core/memory.c:396-433 and 805-818, read_mbc_ram() and GB_read_memory();
 * :1828-1832, GB_write_memory(); timing.c:543-551, GB_advance_cycles()):
 *   - every CPU read that a chip answers and every CPU write on the
 *     external bus below $FF00 (ROM, cartridge RAM, WRAM and its echo,
 *     OAM on a DMG; not VRAM, I/O or HRAM) leaves its value there;
 *   - a read that nothing answers returns that value and leaves it be;
 *   - the value decays to $FF 12 of SameBoy's 8 MiHz ticks, 6 clocks,
 *     after it was driven: the next M-cycle still sees it, the one after
 *     does not.
 * Accesses go M-cycle by M-cycle through the CPU's owner functions, on an
 * MBC1 cartridge with 8 KiB of RAM, disabled unless a test enables it.
 */
#include "core.h"
#include "gbt.h"

#include <stdlib.h>
#include <string.h>

#define ROM_SIZE 0x8000u

typedef struct bench {
    void *memory;
    gb_core_t *gb;
    uint8_t rom[ROM_SIZE];
} bench;

/* A ROM of cartridge type type and RAM size code ram whose $1000-$10FF
 * holds i ^ $C3, with the LCD off so that the PPU locks nothing. */
static bench *bench_new(uint8_t type, uint8_t ram)
{
    bench *b = calloc(1, sizeof *b);
    unsigned i;

    if (b == NULL)
        abort();
    for (i = 0; i < 0x100u; i++)
        b->rom[0x1000u + i] = (uint8_t)(i ^ 0xC3u);
    b->rom[0x0147] = type;
    b->rom[0x0149] = ram;
    b->memory = malloc(gb_core_size());
    if (b->memory == NULL
        || gb_init(b->memory, gb_core_size(), GB_MODEL_DMG_B, &b->gb) != GB_OK
        || gb_load_rom(b->gb, b->rom, sizeof b->rom) != GB_OK)
        abort();
    gb_reset(b->gb);
    gb_cpu_cycle_write(&b->gb->cpu, 0xFF40u, 0x00u); /* LCD off */
    gb_cpu_cycle_no_access(&b->gb->cpu);
    gb_cpu_cycle_no_access(&b->gb->cpu);
    return b;
}

static void bench_free(bench *b)
{
    free(b->memory);
    free(b);
}

static uint8_t rd(bench *b, uint16_t addr)
{
    return gb_cpu_cycle_read(&b->gb->cpu, addr);
}

static void wr(bench *b, uint16_t addr, uint8_t value)
{
    gb_cpu_cycle_write(&b->gb->cpu, addr, value);
}

/* A ROM read leaves its byte on the bus for the next M-cycle: disabled
 * RAM reads it there (memory.c:400-406), and $FF one M-cycle later. */
static void test_read_leaves_its_value(gbt_ctx *t)
{
    bench *b = bench_new(0x03u, 0x02u);

    GBT_CHECK(t, rd(b, 0x1005u) == (0x05u ^ 0xC3u));
    GBT_CHECK(t, rd(b, 0xA000u) == (0x05u ^ 0xC3u));
    GBT_CHECK(t, rd(b, 0x1007u) == (0x07u ^ 0xC3u));
    gb_cpu_cycle_no_access(&b->gb->cpu);
    GBT_CHECK(t, rd(b, 0xA000u) == 0xFFu);
    bench_free(b);
}

/* A read nothing answers does not drive the bus: a second one in a row,
 * two M-cycles after the last driven value, reads $FF (memory.c:812-814),
 * as SameBoy's POP from disabled RAM gives E the byte and D $FF. */
static void test_undriven_read_leaves_the_bus(gbt_ctx *t)
{
    bench *b = bench_new(0x03u, 0x02u);

    GBT_CHECK(t, rd(b, 0x1011u) == (0x11u ^ 0xC3u));
    GBT_CHECK(t, rd(b, 0xA000u) == (0x11u ^ 0xC3u));
    GBT_CHECK(t, rd(b, 0xA001u) == 0xFFu);
    bench_free(b);
}

/* A write on the external bus drives it, WRAM's, a mapper register's and
 * one to disabled RAM alike (memory.c:1828-1832). */
static void test_write_leaves_its_value(gbt_ctx *t)
{
    bench *b = bench_new(0x03u, 0x02u);

    wr(b, 0xC000u, 0x5Au);
    GBT_CHECK(t, rd(b, 0xBFFFu) == 0x5Au);
    wr(b, 0x6000u, 0x00u); /* MBC1 mode: a register */
    GBT_CHECK(t, rd(b, 0xA123u) == 0x00u);
    wr(b, 0xA000u, 0x3Cu); /* disabled RAM: dropped, but driven */
    GBT_CHECK(t, rd(b, 0xA000u) == 0x3Cu);
    bench_free(b);
}

/* VRAM has a bus of its own, and HRAM and I/O are inside the SoC: their
 * accesses leave the external bus alone (bus_for_addr(), memory.c:15-27,
 * and addr < $FF00). OAM is on the external bus on a DMG. */
static void test_other_buses_do_not_drive(gbt_ctx *t)
{
    bench *b = bench_new(0x03u, 0x02u);

    wr(b, 0x8000u, 0x12u);
    GBT_CHECK(t, rd(b, 0xA000u) == 0xFFu);
    GBT_CHECK(t, rd(b, 0x8000u) == 0x12u);
    GBT_CHECK(t, rd(b, 0xA000u) == 0xFFu);
    wr(b, 0xFF80u, 0x34u);
    GBT_CHECK(t, rd(b, 0xA000u) == 0xFFu);
    GBT_CHECK(t, rd(b, 0xFF80u) == 0x34u);
    GBT_CHECK(t, rd(b, 0xA000u) == 0xFFu);
    wr(b, 0xFE00u, 0x56u);
    GBT_CHECK(t, rd(b, 0xA000u) == 0x56u);
    GBT_CHECK(t, rd(b, 0xFE00u) == 0x56u);
    GBT_CHECK(t, rd(b, 0xA000u) == 0x56u);
    bench_free(b);
}

/* Enabled RAM answers and drives the bus; with no RAM the cartridge
 * answers nothing even enabled (memory.c:429-433). */
static void test_enabled_and_absent_ram(gbt_ctx *t)
{
    bench *b = bench_new(0x03u, 0x02u);
    bench *none = bench_new(0x01u, 0x00u);

    wr(b, 0x0000u, 0x0Au); /* RAMG on */
    wr(b, 0xA000u, 0x77u);
    GBT_CHECK(t, rd(b, 0x1000u) == 0xC3u);
    GBT_CHECK(t, rd(b, 0xA000u) == 0x77u);
    GBT_CHECK(t, rd(b, 0xA000u) == 0x77u);
    wr(none, 0x0000u, 0x0Au);
    GBT_CHECK(t, rd(none, 0x1000u) == 0xC3u);
    GBT_CHECK(t, rd(none, 0xA000u) == 0xC3u);
    GBT_CHECK(t, rd(none, 0xA000u) == 0xFFu);
    bench_free(none);
    bench_free(b);
}

/* gb_peek() sees the bus as a read would but drives nothing. */
static void test_peek_leaves_the_bus(gbt_ctx *t)
{
    bench *b = bench_new(0x03u, 0x02u);

    GBT_CHECK(t, rd(b, 0x1020u) == (0x20u ^ 0xC3u));
    GBT_CHECK(t, gb_peek(b->gb, 0xA000u) == (0x20u ^ 0xC3u));
    GBT_CHECK(t, gb_peek(b->gb, 0x1021u) == (0x21u ^ 0xC3u));
    GBT_CHECK(t, rd(b, 0xA000u) == (0x20u ^ 0xC3u));
    bench_free(b);
}

/* Each mapper answers nothing where SameBoy's read_mbc_ram() returns the
 * bus: disabled RAM (MBC2's built-in RAM included), absent RAM, and the
 * MBC3's clock selectors $0D-$0F. */
static void test_mappers_leave_the_bus(gbt_ctx *t)
{
    static const struct {
        uint8_t type, ram, enable, ramb;
        uint16_t ramb_addr;
    } cases[] = {
        {0x00u, 0x00u, 0x00u, 0x00u, 0x0000u}, /* no mapper, no RAM */
        {0x06u, 0x00u, 0x00u, 0x00u, 0x0000u}, /* MBC2, disabled */
        {0x13u, 0x03u, 0x00u, 0x00u, 0x0000u}, /* MBC3, disabled */
        {0x11u, 0x00u, 0x0Au, 0x00u, 0x0000u}, /* MBC3, no RAM */
        {0x10u, 0x03u, 0x0Au, 0x0Du, 0x4000u}, /* MBC3, selector $0D */
        {0x1Bu, 0x03u, 0x00u, 0x00u, 0x0000u}, /* MBC5, disabled */
        {0x19u, 0x00u, 0x0Au, 0x00u, 0x0000u}, /* MBC5, no RAM */
    };
    size_t i;

    for (i = 0; i < GBT_COUNT(cases); i++) {
        bench *b = bench_new(cases[i].type, cases[i].ram);

        if (cases[i].enable != 0u)
            wr(b, 0x0000u, cases[i].enable);
        if (cases[i].ramb_addr != 0u)
            wr(b, cases[i].ramb_addr, cases[i].ramb);
        GBT_CHECK(t, rd(b, 0x1042u) == (0x42u ^ 0xC3u));
        GBT_CHECK(t, rd(b, 0xA000u) == (0x42u ^ 0xC3u));
        bench_free(b);
    }
}

int main(void)
{
    static const gbt_case cases[] = {
        {"a read leaves its value", test_read_leaves_its_value},
        {"an undriven read leaves the bus", test_undriven_read_leaves_the_bus},
        {"a write leaves its value", test_write_leaves_its_value},
        {"other buses do not drive", test_other_buses_do_not_drive},
        {"enabled and absent RAM", test_enabled_and_absent_ram},
        {"peek leaves the bus", test_peek_leaves_the_bus},
        {"mappers leave the bus", test_mappers_leave_the_bus},
    };

    return gbt_run(cases, GBT_COUNT(cases));
}
