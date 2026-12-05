/*
 * The DMG OAM corruption bug's write and IDU triggers (docs/ROADMAP.md,
 * phase 5; docs/research/phase-5.md, M1-M4, M6, D1, D3, D5's third step).
 *
 * While the PPU scans OAM in mode 2, a CPU write to $FE00-$FEFF, or an IDU
 * cycle whose 16-bit value is in that range, corrupts the 8-byte row the
 * scan is reading (Pan Docs, "OAM Corruption Bug"): its first word becomes
 * the bitwise majority of itself and the first and third words of the row
 * before, and its other three words are copied from the row before. Rows
 * below $08 are not affected. The row is SameBoy's accessed_oam_row
 * (gb_ppu_oam_row(), D2) and the pattern SameBoy's GB_trigger_oam_bug()
 * (Core/memory.c:93-108, ea667ad7), which Pan Docs and docboy share.
 *
 * Each case drives the bus through the CPU's owner functions, with the
 * PPU placed so the access's M-cycle starts on a chosen dot of line 1
 * (the dots of a visible line: phase-5.md, M2), and OAM filled behind the
 * PPU's back with a pattern whose rows all differ.
 */
#include "core.h"
#include "gbt.h"

#include <stdlib.h>
#include <string.h>

#define ROM_SIZE 0x8000u
#define LCD_ON   0x80u

typedef struct bench {
    void *memory;
    gb_core_t *gb;
    uint8_t rom[ROM_SIZE];
    uint8_t before[0xA0];
} bench;

static bench *bench_new(void)
{
    bench *b = calloc(1, sizeof *b);

    if (b == NULL)
        abort();
    b->rom[0x0100] = 0x18u; /* JR -2 */
    b->rom[0x0101] = 0xFEu;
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

/* OAM written directly, so filling it triggers nothing: every byte
 * differs from its neighbours in each row and from the same byte of the
 * other rows. */
static void fill_oam(bench *b)
{
    unsigned i;

    for (i = 0; i < 0xA0u; i++)
        b->gb->oam[i] = (uint8_t)(i * 0x3Bu + 0x5Cu);
}

/* LCD restarted, then the PPU advanced to `dot` of `line`, with nothing
 * owed: the next access's M-cycle starts on that dot. */
static void at(bench *b, unsigned line, unsigned dot)
{
    gb_bus_write(b->gb, 0xFF40u, 0x00u);
    gb_bus_write(b->gb, 0xFF40u, LCD_ON);
    while (b->gb->ppu.line != line || b->gb->ppu.dot != dot)
        gb_ppu_advance(b->gb, 1u);
}

static void snapshot(bench *b)
{
    memcpy(b->before, b->gb->oam, sizeof b->before);
}

static void cpu_write(bench *b, uint16_t addr, uint8_t value)
{
    gb_cpu_cycle_write(&b->gb->cpu, addr, value);
    gb_bus_sync(b->gb);
}

static void idu(bench *b, uint16_t addr)
{
    gb_cpu_cycle_idu(&b->gb->cpu, addr);
    gb_bus_sync(b->gb);
}

/* Whether OAM is the snapshot with row `row` corrupted by the write
 * pattern, written here as a majority vote so that it is not the same
 * expression as the core's: (a & b) | (a & c) | (b & c) is
 * ((a ^ c) & (b ^ c)) ^ c (SameBoy bitwise_glitch, memory.c:29-32; Pan
 * Docs' write formula). */
static int corrupted_by_write(const bench *b, unsigned row)
{
    uint8_t want[0xA0];
    unsigned i;

    memcpy(want, b->before, sizeof want);
    for (i = 0; i < 2u; i++) {
        uint8_t a = b->before[row + i];
        uint8_t p0 = b->before[row - 8u + i];
        uint8_t p2 = b->before[row - 4u + i];

        want[row + i] = (uint8_t)((a & p0) | (a & p2) | (p0 & p2));
    }
    for (i = 2; i < 8u; i++)
        want[row + i] = b->before[row - 8u + i];
    return memcmp(want, b->gb->oam, sizeof want) == 0;
}

static int untouched(const bench *b)
{
    return memcmp(b->before, b->gb->oam, sizeof b->before) == 0;
}

/* A CPU write anywhere in $FE00-$FEFF during the scan corrupts the row
 * being read, whatever the address and the value (Pan Docs: "the actual
 * read/write address ... ha[s] no effect"), and is itself dropped
 * (SameBoy write_high_memory, memory.c:1373-1378). At dot 22 of a visible
 * line the scan is on row $28 (M2). $FEA0-$FEFF, past the 160 bytes of
 * OAM, triggers it too. */
static void test_write_corrupts_the_row_being_read(gbt_ctx *t)
{
    static const uint16_t addrs[] = {0xFE00u, 0xFE28u, 0xFE9Fu, 0xFEA0u,
                                     0xFEFFu};
    size_t i;

    for (i = 0; i < GBT_COUNT(addrs); i++) {
        bench *b = bench_new();

        fill_oam(b);
        at(b, 1u, 22u);
        GBT_CHECK(t, gb_ppu_oam_row(b->gb) == 0x28u);
        snapshot(b);
        cpu_write(b, addrs[i], 0x00u);
        GBT_CHECK(t, corrupted_by_write(b, 0x28u));
        bench_free(b);
    }
}

/* The IDU drives its 16-bit value on the address bus, so an IDU cycle
 * with a value in $FE00-$FEFF corrupts as a write does (Pan Docs; SameBoy
 * cycle_oam_bug, sm83_cpu.c:326-333, calls GB_trigger_oam_bug); a value
 * just outside the range does nothing. */
static void test_idu_cycle_corrupts_like_a_write(gbt_ctx *t)
{
    static const uint16_t inside[] = {0xFE00u, 0xFE80u, 0xFEFFu};
    static const uint16_t outside[] = {0xFDFFu, 0xFF00u, 0x0000u};
    size_t i;

    for (i = 0; i < GBT_COUNT(inside); i++) {
        bench *b = bench_new();

        fill_oam(b);
        at(b, 1u, 22u);
        snapshot(b);
        idu(b, inside[i]);
        GBT_CHECK(t, corrupted_by_write(b, 0x28u));
        bench_free(b);
    }
    for (i = 0; i < GBT_COUNT(outside); i++) {
        bench *b = bench_new();

        fill_oam(b);
        at(b, 1u, 22u);
        snapshot(b);
        idu(b, outside[i]);
        GBT_CHECK(t, untouched(b));
        bench_free(b);
    }
}

/* Every row the scan reads from $08 to $98 takes the pattern: the M-cycle
 * starting on dot 6 + 4k finds row $08 + 8k (M2). */
static void test_every_row_from_08_to_98(gbt_ctx *t)
{
    unsigned k;

    for (k = 0; k < 19u; k++) {
        bench *b = bench_new();
        unsigned row = 8u + 8u * k;

        fill_oam(b);
        at(b, 1u, 6u + 4u * k);
        snapshot(b);
        idu(b, 0xFE00u);
        GBT_CHECK(t, corrupted_by_write(b, row));
        bench_free(b);
    }
}

/* Row $00 is not affected (Pan Docs: "objects 0 and 1 are not affected";
 * SameBoy skips rows below 8, memory.c:98). Row $A0, reported after the
 * scan's last entry (dots 82-83), is past OAM: SameBoy's pattern there
 * writes 8 bytes beyond its OAM array, into CGB palette memory a DMG does
 * not use, and changes no OAM byte; gb-c changes nothing (phase-5.md,
 * M2). Only the IDU cycle is tested here: a CPU write at rows $00 and $A0
 * is not blocked and lands, where SameBoy also corrupts a row chosen by
 * the write's address (memory.c:1390-1417). That address-dependent case
 * is one of M5's, kept out until a gate test needs it (D4), so "untouched"
 * here is gb-c's behaviour, not SameBoy's. */
static void test_rows_00_and_a0_untouched(gbt_ctx *t)
{
    static const unsigned dots[] = {0u, 2u, 5u, 82u, 83u};
    size_t i;

    for (i = 0; i < GBT_COUNT(dots); i++) {
        bench *b = bench_new();

        fill_oam(b);
        at(b, 1u, dots[i]);
        snapshot(b);
        idu(b, 0xFE00u);
        GBT_CHECK(t, untouched(b));
        bench_free(b);
    }
}

/* Dots 80-81: SameBoy reports row $98 (oam_search_index 37) but has
 * already cleared oam_write_blocked on DMG (display.c:1815-1822). An IDU
 * cycle there corrupts row $98, since GB_trigger_oam_bug checks no lock;
 * a CPU write is not blocked, lands, and corrupts nothing (memory.c:
 * 1373-1378 trigger only on a blocked write). */
static void test_row_98_after_the_write_lock(gbt_ctx *t)
{
    bench *b = bench_new();

    fill_oam(b);
    at(b, 1u, 80u);
    GBT_CHECK(t, gb_ppu_oam_row(b->gb) == 0x98u);
    GBT_CHECK(t, !(gb_ppu_locks(b->gb) & GB_LOCK_OAM_WRITE));
    snapshot(b);
    idu(b, 0xFE00u);
    GBT_CHECK(t, corrupted_by_write(b, 0x98u));
    bench_free(b);

    b = bench_new();
    fill_oam(b);
    at(b, 1u, 80u);
    snapshot(b);
    cpu_write(b, 0xFE40u, 0xAAu);
    GBT_CHECK(t, b->gb->oam[0x40] == 0xAAu);
    b->gb->oam[0x40] = b->before[0x40];
    GBT_CHECK(t, untouched(b));
    bench_free(b);
}

/* Outside the scan nothing is corrupted: with the LCD off, in mode 3, in
 * HBlank, in VBlank and on the first line after the LCD is turned on,
 * which scans no OAM (SameBoy reports no row then, accessed_oam_row
 * $FF; phase-5.md, M2). */
static void test_no_corruption_outside_the_scan(gbt_ctx *t)
{
    static const struct {
        unsigned line, dot;
    } where[] = {{1u, 84u}, {1u, 200u}, {1u, 400u}, {150u, 22u}};
    size_t i;
    bench *b;

    for (i = 0; i < GBT_COUNT(where); i++) {
        b = bench_new();
        fill_oam(b);
        at(b, where[i].line, where[i].dot);
        snapshot(b);
        idu(b, 0xFE00u);
        cpu_write(b, 0xFE00u, 0x00u);
        b->gb->oam[0] = b->before[0]; /* a write outside the locks lands */
        GBT_CHECK(t, untouched(b));
        bench_free(b);
    }

    b = bench_new();
    fill_oam(b);
    gb_bus_write(b->gb, 0xFF40u, 0x00u);
    snapshot(b);
    idu(b, 0xFE00u);
    GBT_CHECK(t, untouched(b));
    gb_bus_write(b->gb, 0xFF40u, LCD_ON);
    while (b->gb->ppu.dot != 22u)
        gb_ppu_advance(b->gb, 1u);
    GBT_CHECK(t, b->gb->ppu.first_line);
    idu(b, 0xFE00u);
    GBT_CHECK(t, untouched(b));
    bench_free(b);
}

/* The trigger takes the row at the start of its M-cycle, with the PPU
 * caught up there, as SameBoy's cycle_write and cycle_oam_bug do: they
 * apply the pending clocks, then trigger (sm83_cpu.c:113-135, 326-333;
 * phase-5.md, M4, D3). An M-cycle starting on dot 21 finds row $20 even
 * though the scan moves to row $28 one clock later. */
static void test_row_at_the_start_of_the_m_cycle(gbt_ctx *t)
{
    bench *b = bench_new();

    fill_oam(b);
    at(b, 1u, 17u);
    gb_cpu_cycle_no_access(&b->gb->cpu); /* dots 17-20, owed */
    snapshot(b);
    idu(b, 0xFE00u); /* starts on dot 21 */
    GBT_CHECK(t, corrupted_by_write(b, 0x20u));
    bench_free(b);

    b = bench_new();
    fill_oam(b);
    at(b, 1u, 17u);
    gb_cpu_cycle_no_access(&b->gb->cpu);
    snapshot(b);
    gb_cpu_cycle_write(&b->gb->cpu, 0xFE00u, 0x00u);
    gb_bus_sync(b->gb);
    GBT_CHECK(t, corrupted_by_write(b, 0x20u));
    bench_free(b);
}

/* A CPU write in mode 2 corrupts with an OAM DMA running: SameBoy checks
 * the PPU's write lock before the DMA (write_high_memory,
 * memory.c:1373-1383; phase-5.md, M6, D3). This tests that the corruption
 * happens with the DMA active, not the order of the two checks, which
 * gb-c cannot tell apart (bus.c, cpu_write). The transfer here is two
 * bytes in, far from rows $20 and $28. */
static void test_write_corrupts_during_oam_dma(gbt_ctx *t)
{
    bench *b = bench_new();

    fill_oam(b);
    at(b, 1u, 6u);
    cpu_write(b, 0xFF46u, 0xC0u); /* dot 6: from $C000 */
    gb_cpu_cycle_no_access(&b->gb->cpu);
    gb_cpu_cycle_no_access(&b->gb->cpu);
    gb_cpu_cycle_no_access(&b->gb->cpu);
    gb_bus_sync(b->gb);
    GBT_CHECK(t, gb_dma_active(b->gb));
    GBT_CHECK(t, b->gb->ppu.dot == 22u);
    snapshot(b);
    cpu_write(b, 0xFE10u, 0x00u);
    GBT_CHECK(t, gb_dma_active(b->gb));
    /* Only the DMA's own bytes, below $08, may differ from the pattern. */
    memcpy(b->before, b->gb->oam, 8u);
    GBT_CHECK(t, corrupted_by_write(b, 0x28u));
    bench_free(b);
}

int main(void)
{
    static const gbt_case cases[] = {
        {"write corrupts the row being read",
         test_write_corrupts_the_row_being_read},
        {"IDU cycle corrupts like a write",
         test_idu_cycle_corrupts_like_a_write},
        {"every row from $08 to $98", test_every_row_from_08_to_98},
        {"rows $00 and $A0 untouched", test_rows_00_and_a0_untouched},
        {"row $98 after the write lock", test_row_98_after_the_write_lock},
        {"no corruption outside the scan", test_no_corruption_outside_the_scan},
        {"row at the start of the M-cycle",
         test_row_at_the_start_of_the_m_cycle},
        {"write corrupts during OAM DMA", test_write_corrupts_during_oam_dma},
    };

    return gbt_run(cases, GBT_COUNT(cases));
}
