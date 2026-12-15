/*
 * The DMG OAM corruption bug's write, IDU and read triggers
 * (docs/ROADMAP.md, phase 5; docs/research/phase-5.md, M1-M6, D1, D3,
 * D6, D7, D5's third to fifth steps).
 *
 * While the PPU scans OAM in mode 2, a CPU write to $FE00-$FEFF, or an IDU
 * cycle whose 16-bit value is in that range, corrupts the 8-byte row the
 * scan is reading (Pan Docs, "OAM Corruption Bug"): its first word becomes
 * the bitwise majority of itself and the first and third words of the row
 * before, and its other three words are copied from the row before. Rows
 * below $08 are not affected. The row is SameBoy's accessed_oam_row
 * (gb_ppu_oam_row(), D2) and the pattern SameBoy's GB_trigger_oam_bug()
 * (Core/memory.c:93-108, ea667ad7), which Pan Docs and docboy share. A
 * read takes the pattern of its row instead, SameBoy's DMG-B
 * GB_trigger_oam_bug_read() (memory.c:196-250; D6, D7); its row-specific
 * formulas for rows $20, $40, $60 and $80 are checked here as well as
 * against SameBoy by the synthetic sweep ROMs
 * (tools/sameboy-compare/oam_bug_rom.h).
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

/* A DMG-B with `code` at $0100, where the CPU starts (the post-boot
 * state), followed by JR -2. */
static bench *bench_new_code(const uint8_t *code, size_t size)
{
    bench *b = calloc(1, sizeof *b);

    if (b == NULL)
        abort();
    if (size != 0)
        memcpy(&b->rom[0x0100], code, size);
    b->rom[0x0100 + size] = 0x18u; /* JR -2 */
    b->rom[0x0101 + size] = 0xFEu;
    b->memory = malloc(gb_core_size());
    if (b->memory == NULL
        || gb_init(b->memory, gb_core_size(), GB_MODEL_DMG_B, &b->gb) != GB_OK
        || gb_load_rom(b->gb, b->rom, sizeof b->rom) != GB_OK)
        abort();
    gb_reset(b->gb);
    return b;
}

static bench *bench_new(void)
{
    return bench_new_code(NULL, 0);
}

static void bench_free(bench *b)
{
    free(b->memory);
    free(b);
}

/* OAM written directly, so filling it triggers nothing: bytes from a
 * 32-bit linear congruential generator (Numerical Recipes' constants), so
 * that no two rows a formula reads hold related values and a wrong formula
 * changes the result. */
static void fill_oam_from(bench *b, uint32_t seed)
{
    unsigned i;
    uint32_t x = seed;

    for (i = 0; i < 0xA0u; i++) {
        x = x * 1664525u + 1013904223u;
        b->gb->oam[i] = (uint8_t)(x >> 24);
    }
}

static void fill_oam(bench *b)
{
    fill_oam_from(b, 0x12345678u);
}

/* LCD restarted, then the PPU advanced to `dot` of `line`, with nothing
 * owed: the next access's M-cycle starts on that dot. */
static void at(bench *b, unsigned line, unsigned dot)
{
    gb_bus_write(b->gb, 0xFF40u, 0x00u);
    gb_bus_write(b->gb, 0xFF40u, LCD_ON);
    while (b->gb->ppu.line != line || b->gb->ppu.dot != dot)
        gb_ppu_advance(b->gb, GB_TICKS_PER_CLOCK);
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

static uint8_t cpu_read(bench *b, uint16_t addr)
{
    uint8_t value = gb_cpu_cycle_read(&b->gb->cpu, addr);

    gb_bus_sync(b->gb);
    return value;
}

/* Whether OAM is the snapshot after a read at a row whose offset has bit
 * 3 set ($08, $18 ... $98): the row's first word and the first word of
 * the row before both become prev[0] | (row[0] & prev[2]), then the row
 * before is copied over the row (SameBoy bitwise_glitch_read and
 * GB_trigger_oam_bug_read, memory.c:34-37, 235-243; Pan Docs' read
 * formula, which writes only the row). */
static int corrupted_by_base_read(const bench *b, unsigned row)
{
    uint8_t want[0xA0];
    unsigned i;

    memcpy(want, b->before, sizeof want);
    for (i = 0; i < 2u; i++) {
        uint8_t a = b->before[row + i];
        uint8_t p0 = b->before[row - 8u + i];
        uint8_t p2 = b->before[row - 4u + i];

        want[row - 8u + i] = (uint8_t)(p0 | (a & p2));
    }
    for (i = 0; i < 8u; i++)
        want[row + i] = want[row - 8u + i];
    return memcmp(want, b->gb->oam, sizeof want) == 0;
}

/* Whether OAM is the snapshot after a read at a row whose offset's bits
 * 4-3 are 10 ($10, $30 ... $90): the first word of the row before becomes
 * (p0 & (q0 | a | p2)) | (q0 & a & p2), with q the row two before, then
 * the row before is copied over the row two before and over the row
 * (SameBoy bitwise_glitch_read_secondary and
 * oam_bug_secondary_read_corruption, memory.c:39-42, 111-122; Pan Docs'
 * "read with IDU" formula, D6). */
static int corrupted_by_secondary_read(const bench *b, unsigned row)
{
    uint8_t want[0xA0];
    unsigned i;

    memcpy(want, b->before, sizeof want);
    for (i = 0; i < 2u; i++) {
        uint8_t a = b->before[row + i];
        uint8_t p0 = b->before[row - 8u + i];
        uint8_t p2 = b->before[row - 4u + i];
        uint8_t q0 = b->before[row - 16u + i];

        want[row - 8u + i] = (uint8_t)((p0 & (q0 | a | p2)) | (q0 & a & p2));
    }
    for (i = 0; i < 8u; i++)
        want[row - 16u + i] = want[row + i] = want[row - 8u + i];
    return memcmp(want, b->gb->oam, sizeof want) == 0;
}

/* Whether OAM is the snapshot after a read at row $20, $40, $60 or $80
 * (bits 4-3 = 00), with SameBoy's DMG-B formula for each row
 * (GB_trigger_oam_bug_read, memory.c:204-226): with a = row[0], b =
 * prev[2], c = prev[0], d = prev2[0], e = the first word of the row four
 * before, and, for $40, f = prev[1] and g = prev2[1],
 *   $20 tertiary_read_2   (c & (a | b | d | e)) | (a & b & d & e)
 *   $40 quaternary (DMG)  (c & (e | d | (~f & g) | b | a)) | (b & d & e)
 *   $60 tertiary_read_3   (c & (a | b | d | e)) | (b & d & e)
 *   $80 tertiary_read_1   c | (a & b & d & e)
 * which becomes prev[0]; then the row before is copied over the rows two
 * and four before and over the row (memory.c:186-192, 239-241), and row
 * $80 over row $00 (:242-244). */
static int corrupted_by_tertiary_read(const bench *b, unsigned row)
{
    uint8_t want[0xA0];
    unsigned i;

    memcpy(want, b->before, sizeof want);
    for (i = 0; i < 2u; i++) {
        unsigned a = b->before[row + i];
        unsigned bb = b->before[row - 4u + i];
        unsigned c = b->before[row - 8u + i];
        unsigned d = b->before[row - 16u + i];
        unsigned e = b->before[row - 32u + i];
        unsigned f = b->before[row - 6u + i];
        unsigned g = b->before[row - 14u + i];
        unsigned v;

        if (row == 0x20u)
            v = (c & (a | bb | d | e)) | (a & bb & d & e);
        else if (row == 0x40u)
            v = (c & (e | d | (~f & g) | bb | a)) | (bb & d & e);
        else if (row == 0x60u)
            v = (c & (a | bb | d | e)) | (bb & d & e);
        else
            v = c | (a & bb & d & e);
        want[row - 8u + i] = (uint8_t)v;
    }
    for (i = 0; i < 8u; i++)
        want[row - 32u + i] = want[row - 16u + i] = want[row + i] =
            want[row - 8u + i];
    if (row == 0x80u)
        memcpy(want, want + 0x80, 8u);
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
 * is not blocked and lands, and corrupts a row chosen by the write's
 * address (memory.c:1390-1417; "write edge at row $00" and "... $A0"). */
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
        gb_ppu_advance(b->gb, GB_TICKS_PER_CLOCK);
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

/* A CPU read anywhere in $FE00-$FEFF while the scan holds OAM's write
 * lock reads $FF and corrupts with the pattern of the row being read,
 * whatever the address (SameBoy read_high_memory, memory.c:546-552;
 * phase-5.md, M1, D6). Dot 22 is on row $28 (bits 4-3 = 01, the base
 * read) and dot 26 on row $30 (10, the secondary read). */
static void test_read_takes_its_rows_pattern(gbt_ctx *t)
{
    static const uint16_t addrs[] = {0xFE00u, 0xFE28u, 0xFE9Fu, 0xFEA0u,
                                     0xFEFFu};
    size_t i;

    for (i = 0; i < GBT_COUNT(addrs); i++) {
        bench *b = bench_new();

        fill_oam(b);
        at(b, 1u, 22u);
        snapshot(b);
        GBT_CHECK(t, cpu_read(b, addrs[i]) == 0xFFu);
        GBT_CHECK(t, corrupted_by_base_read(b, 0x28u));
        bench_free(b);

        b = bench_new();
        fill_oam(b);
        at(b, 1u, 26u);
        GBT_CHECK(t, gb_ppu_oam_row(b->gb) == 0x30u);
        snapshot(b);
        GBT_CHECK(t, cpu_read(b, addrs[i]) == 0xFFu);
        GBT_CHECK(t, corrupted_by_secondary_read(b, 0x30u));
        bench_free(b);
    }
}

/* Rows $20, $40, $60 and $80 take SameBoy's DMG-B tertiary and
 * quaternary formulas (D7), each at the M-cycle starting on dot 6 + 4k
 * that finds row $08 + 8k (M2). The formulas differ from each other only
 * on a few combinations of bits, so each row is read over 16 fills. */
static void test_read_rows_20_40_60_80(gbt_ctx *t)
{
    static const unsigned rows[] = {0x20u, 0x40u, 0x60u, 0x80u};
    size_t i;
    uint32_t seed;

    for (i = 0; i < GBT_COUNT(rows); i++)
        for (seed = 0; seed < 16u; seed++) {
            bench *b = bench_new();

            fill_oam_from(b, seed);
            at(b, 1u, 6u + (rows[i] - 8u) / 2u);
            GBT_CHECK(t, gb_ppu_oam_row(b->gb) == rows[i]);
            snapshot(b);
            GBT_CHECK(t, cpu_read(b, 0xFEA0u) == 0xFFu);
            GBT_CHECK(t, corrupted_by_tertiary_read(b, rows[i]));
            bench_free(b);
        }
}

/* The row's read pattern needs the write lock: at dots 80-83 (rows $98
 * and $A0) SameBoy has lifted it and runs only its address-dependent
 * cases below $FEA0 (memory.c:561-614; "read edge at row $A0"), which a
 * read at $FEA0 does not reach; row $00 at dots 0-5 is below $08, and
 * its own edge case is below $FEA0 too; outside the scan there is no
 * row. */
static void test_read_outside_the_write_lock(gbt_ctx *t)
{
    static const unsigned dots[] = {0u, 5u, 80u, 83u, 84u, 200u};
    size_t i;

    for (i = 0; i < GBT_COUNT(dots); i++) {
        bench *b = bench_new();

        fill_oam(b);
        at(b, 1u, dots[i]);
        snapshot(b);
        (void)cpu_read(b, 0xFEA0u);
        GBT_CHECK(t, untouched(b));
        bench_free(b);
    }
}

/* The read pattern is the row's whether or not an IDU step shares the
 * read's M-cycle: LD A,(HL+) and LD A,(HL-) read [HL] as LD A,(HL) does,
 * with HL stepped beside it and no IDU cycle of their own (SameBoy
 * ld_a_dhli and ld_a_dhld, cycle_read(gb, gb->hl++), sm83_cpu.c:770-780;
 * phase-5.md, D6, which leaves out Pan Docs' "read with IDU" kind). Each
 * instruction runs on the CPU from $0100 with its opcode fetch on dot
 * `dot - 4`, so its read's M-cycle starts on `dot`: row $28 (base read),
 * $30 (secondary) and $20 (tertiary) at dots 22, 26 and 18 (M2). */
static void test_read_with_and_without_an_idu_step(gbt_ctx *t)
{
    static const struct {
        uint8_t opcode;
        uint16_t hl_after;
    } ops[] = {{0x7Eu, 0xFE10u}, {0x2Au, 0xFE11u}, {0x3Au, 0xFE0Fu}};
    static const unsigned rows[] = {0x28u, 0x30u, 0x20u};
    size_t i, j;

    for (i = 0; i < GBT_COUNT(ops); i++)
        for (j = 0; j < GBT_COUNT(rows); j++) {
            bench *b = bench_new_code(&ops[i].opcode, 1u);
            int ok;

            fill_oam(b);
            b->gb->cpu.h = 0xFEu;
            b->gb->cpu.l = 0x10u;
            at(b, 1u, 6u + (rows[j] - 8u) / 2u - 4u);
            snapshot(b);
            gb_step(b->gb);
            gb_bus_sync(b->gb);
            if (rows[j] == 0x28u)
                ok = corrupted_by_base_read(b, rows[j]);
            else if (rows[j] == 0x30u)
                ok = corrupted_by_secondary_read(b, rows[j]);
            else
                ok = corrupted_by_tertiary_read(b, rows[j]);
            GBT_CHECK(t, ok);
            GBT_CHECK(t, b->gb->cpu.a == 0xFFu);
            GBT_CHECK(t, (uint16_t)(b->gb->cpu.h << 8 | b->gb->cpu.l)
                             == ops[i].hl_after);
            bench_free(b);
        }
}

/* No read corrupts where there is no scan: with the LCD off, on the
 * first line after the LCD is turned on (no row, accessed_oam_row $FF),
 * in VBlank and in HBlank (Pan Docs: the bug happens only while the PPU
 * is in mode 2; SameBoy read_high_memory triggers only under
 * oam_write_blocked, memory.c:546-552; phase-5.md, M2). Mode 3 and the
 * dots past the write lock are in "read outside the write lock". */
static void test_no_read_corruption_without_the_scan(gbt_ctx *t)
{
    static const struct {
        unsigned line, dot;
    } where[] = {{1u, 300u}, {143u, 400u}, {144u, 22u}, {150u, 22u}};
    size_t i;
    bench *b;

    for (i = 0; i < GBT_COUNT(where); i++) {
        b = bench_new();
        fill_oam(b);
        at(b, where[i].line, where[i].dot);
        snapshot(b);
        (void)cpu_read(b, 0xFE00u);
        (void)cpu_read(b, 0xFEA0u);
        GBT_CHECK(t, untouched(b));
        bench_free(b);
    }

    b = bench_new();
    fill_oam(b);
    gb_bus_write(b->gb, 0xFF40u, 0x00u);
    snapshot(b);
    GBT_CHECK(t, cpu_read(b, 0xFE28u) == b->before[0x28]);
    (void)cpu_read(b, 0xFEA0u);
    GBT_CHECK(t, untouched(b));
    gb_bus_write(b->gb, 0xFF40u, LCD_ON);
    while (b->gb->ppu.dot != 22u)
        gb_ppu_advance(b->gb, GB_TICKS_PER_CLOCK);
    GBT_CHECK(t, b->gb->ppu.first_line);
    (void)cpu_read(b, 0xFE00u);
    (void)cpu_read(b, 0xFEA0u);
    GBT_CHECK(t, untouched(b));
    bench_free(b);
}

/* A CPU read in mode 2 corrupts with an OAM DMA running and still reads
 * $FF: SameBoy checks the PPU's write lock before the DMA
 * (read_high_memory, memory.c:546-557; phase-5.md, M6, D3). As for the
 * write, gb-c cannot tell the order of the two checks apart at $FE00 and
 * up (bus.c, cpu_read); this tests that the DMA does not stop the
 * corruption. */
static void test_read_corrupts_during_oam_dma(gbt_ctx *t)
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
    GBT_CHECK(t, cpu_read(b, 0xFE10u) == 0xFFu);
    GBT_CHECK(t, gb_dma_active(b->gb));
    /* Only the DMA's own bytes, below $08, may differ from the pattern. */
    memcpy(b->before, b->gb->oam, 8u);
    GBT_CHECK(t, corrupted_by_base_read(b, 0x28u));
    bench_free(b);
}

/* The triggers reached through instructions on the CPU, each with its
 * access's M-cycle starting on dot 22 (row $28): LD (HL),A writes in its
 * second M-cycle (SameBoy ld_dhl_r, cycle_write), and INC rr and DEC rr
 * put rr on the address bus before stepping it, so the value before the
 * step selects (SameBoy inc_rr and dec_rr, cycle_oam_bug(register_id)
 * before gb->registers[register_id]++, sm83_cpu.c:483-488, 593-598; Pan
 * Docs: "INC rr / DEC rr ... if rr is in $FE00-$FEFF"). INC BC from $FDFF
 * reaches $FE00 and corrupts nothing; DEC BC from $FE00 corrupts. */
static void test_triggers_through_instructions(gbt_ctx *t)
{
    static const struct {
        uint8_t opcode;
        uint16_t rr;
        int corrupts;
    } ops[] = {
        {0x77u, 0xFE00u, 1},                      /* LD (HL),A, HL */
        {0x03u, 0xFEFFu, 1},                      /* INC BC */
        {0x03u, 0xFDFFu, 0}, {0x0Bu, 0xFE00u, 1}, /* DEC BC */
        {0x0Bu, 0xFF00u, 0}, {0x23u, 0xFE80u, 1}, /* INC HL */
    };
    size_t i;

    for (i = 0; i < GBT_COUNT(ops); i++) {
        bench *b = bench_new_code(&ops[i].opcode, 1u);

        fill_oam(b);
        b->gb->cpu.b = b->gb->cpu.h = (uint8_t)(ops[i].rr >> 8);
        b->gb->cpu.c = b->gb->cpu.l = (uint8_t)ops[i].rr;
        at(b, 1u, 18u);
        snapshot(b);
        gb_step(b->gb);
        gb_bus_sync(b->gb);
        GBT_CHECK(t, ops[i].corrupts ? corrupted_by_write(b, 0x28u)
                                     : untouched(b));
        bench_free(b);
    }
}

/* --- The mode 2 edges (phase-5.md, M5) -----------------------------------
 *
 * Outside the write lock the scan still reports row $00 (dots 0-5) or row
 * $A0 (dots 82-83), and there SameBoy's DMG corrupts OAM by the CPU's
 * address, against Pan Docs' "the actual read/write address ... ha[s] no
 * effect" (read_high_memory, memory.c:561-614; write_high_memory,
 * memory.c:1390-1417). docboy's held-out oam_bug ROMs, verified on a DMG,
 * fail without them where SameBoy passes (phase-5.md, "Held-out run").
 * The expected OAM below is computed from the snapshot with SameBoy's
 * statements in their order, byte by byte (each formula is bitwise). */

static uint8_t majority(uint8_t a, uint8_t b, uint8_t c)
{
    return (uint8_t)((a & b) | (a & c) | (b & c));
}

/* A read at dot 3 of a visible line, where only reads are locked and the
 * row is $00 (gb_ppu_locks; M2), below $FEA0: the first word of OAM and
 * the first word of the address's row become
 * row[0] | (oam[0] & word at the address) (bitwise_glitch_read), and the
 * rest of the address's row is copied over row 0 (memory.c:565-573). At
 * $FEA0 and up nothing happens. */
static void test_read_edge_at_row_00(gbt_ctx *t)
{
    static const uint16_t addrs[] = {0xFE00u, 0xFE13u, 0xFE5Eu, 0xFE9Fu,
                                     0xFEA0u};
    size_t i;

    for (i = 0; i < GBT_COUNT(addrs); i++) {
        bench *b = bench_new();
        unsigned a = addrs[i] & 0xFFu, r = a & 0xF8u, w = a & 0xFEu, j;
        uint8_t want[0xA0];

        fill_oam(b);
        at(b, 1u, 3u);
        GBT_CHECK(t, gb_ppu_oam_row(b->gb) == 0x00u);
        GBT_CHECK(t, gb_ppu_locks(b->gb) == GB_LOCK_OAM_READ);
        snapshot(b);
        memcpy(want, b->before, sizeof want);
        if (addrs[i] < 0xFEA0u) {
            for (j = 0; j < 2u; j++)
                want[r + j] = want[j] =
                    (uint8_t)(want[r + j] | (want[j] & want[w + j]));
            for (j = 2; j < 8u; j++)
                want[j] = want[r + j];
        }
        GBT_CHECK(t, cpu_read(b, addrs[i]) == 0xFFu);
        GBT_CHECK(t, memcmp(want, b->gb->oam, sizeof want) == 0);
        bench_free(b);
    }
}

/* A read at dots 82-83, where only reads are locked and the row is $A0,
 * below $FEA0: with T = $98 | (address & 6), a the word at $9C, b the word
 * at T and c the word at the address's row, the word at T becomes, by the
 * address's bits 2-1, the majority of a, b and c (0-1, DMG), the majority
 * with c the word at the address (2-3), nothing (4-5) or b | (a & c)
 * (6-7); then row $98 is copied over the address's row (memory.c:574-611).
 */
static void test_read_edge_at_row_a0(gbt_ctx *t)
{
    static const uint16_t addrs[] = {0xFE00u, 0xFE21u, 0xFE42u,
                                     0xFE6Bu, 0xFE74u, 0xFE9Du,
                                     0xFE9Eu, 0xFE57u, 0xFEA0u};
    static const unsigned dots[] = {82u, 83u};
    size_t i, d;

    for (d = 0; d < GBT_COUNT(dots); d++)
        for (i = 0; i < GBT_COUNT(addrs); i++) {
            bench *b = bench_new();
            unsigned addr = addrs[i] & 0xFFu, j;
            unsigned tgt = 0x98u | (addr & 6u), r = addr & 0xF8u;
            uint8_t want[0xA0];

            fill_oam(b);
            at(b, 1u, dots[d]);
            GBT_CHECK(t, gb_ppu_oam_row(b->gb) == 0xA0u);
            GBT_CHECK(t, gb_ppu_locks(b->gb) & GB_LOCK_OAM_READ);
            GBT_CHECK(t, !(gb_ppu_locks(b->gb) & GB_LOCK_OAM_WRITE));
            snapshot(b);
            memcpy(want, b->before, sizeof want);
            if (addrs[i] < 0xFEA0u) {
                for (j = 0; j < 2u; j++) {
                    uint8_t a = want[0x9Cu + j], bb = want[tgt + j];
                    uint8_t c = want[r + j];

                    switch (addr & 6u) {
                    case 0u:
                        want[tgt + j] = majority(a, bb, c);
                        break;
                    case 2u:
                        want[tgt + j] =
                            majority(a, bb, want[(addr & 0xFEu) + j]);
                        break;
                    case 4u:
                        break;
                    default:
                        want[tgt + j] = (uint8_t)(bb | (a & c));
                        break;
                    }
                }
                for (j = 0; j < 8u; j++)
                    want[r + j] = want[0x98u + j];
            }
            GBT_CHECK(t, cpu_read(b, addrs[i]) == 0xFFu);
            GBT_CHECK(t, memcmp(want, b->gb->oam, sizeof want) == 0);
            bench_free(b);
        }
}

/* A write that goes through (no write lock, no OAM DMA) at row $00, dots
 * 0-3: below $FEA0 it lands, then the first two bytes of OAM become the
 * majority of themselves and the bytes at the address's row and at the
 * address (rounded to a word), and the rest of the address's row is
 * copied over row 0; at $FEA0 and up it lands at OAM byte address & 7
 * (memory.c:1403-1416). */
static void test_write_edge_at_row_00(gbt_ctx *t)
{
    static const uint16_t addrs[] = {0xFE00u, 0xFE13u, 0xFE5Eu,
                                     0xFE9Fu, 0xFEA5u, 0xFEFFu};
    static const unsigned dots[] = {0u, 3u};
    size_t i, d;

    for (d = 0; d < GBT_COUNT(dots); d++)
        for (i = 0; i < GBT_COUNT(addrs); i++) {
            bench *b = bench_new();
            unsigned a = addrs[i] & 0xFFu, r = a & 0xF8u, j;
            uint8_t want[0xA0];

            fill_oam(b);
            at(b, 1u, dots[d]);
            GBT_CHECK(t, gb_ppu_oam_row(b->gb) == 0x00u);
            GBT_CHECK(t, !(gb_ppu_locks(b->gb) & GB_LOCK_OAM_WRITE));
            snapshot(b);
            memcpy(want, b->before, sizeof want);
            if (addrs[i] < 0xFEA0u) {
                want[a] = 0x5Au;
                want[0] = majority(want[0], want[r], want[a & 0xFEu]);
                want[1] =
                    majority(want[1], want[r + 1u], want[(a & 0xFEu) | 1u]);
                for (j = 2; j < 8u; j++)
                    want[j] = want[r + j];
            } else {
                want[a & 7u] = 0x5Au;
            }
            cpu_write(b, addrs[i], 0x5Au);
            GBT_CHECK(t, memcmp(want, b->gb->oam, sizeof want) == 0);
            bench_free(b);
        }
}

/* A write that goes through at row $A0, dots 82-83, below $FEA0: before
 * it lands, each byte i of the address's row becomes byte $98 + i, except
 * the two bytes of the address's word, which become the majority of
 * themselves, byte $9C and byte $98 + i, in that order of i (byte $9C can
 * change on the way when the address is in row $98); at $FEA0 and up
 * nothing happens (memory.c:1390-1401). */
static void test_write_edge_at_row_a0(gbt_ctx *t)
{
    static const uint16_t addrs[] = {0xFE00u, 0xFE21u, 0xFE46u, 0xFE6Bu,
                                     0xFE9Cu, 0xFE99u, 0xFEC0u};
    size_t i;

    for (i = 0; i < GBT_COUNT(addrs); i++) {
        bench *b = bench_new();
        unsigned a = addrs[i] & 0xFFu, r = a & 0xF8u, j;
        uint8_t want[0xA0];

        fill_oam(b);
        at(b, 1u, 82u);
        GBT_CHECK(t, gb_ppu_oam_row(b->gb) == 0xA0u);
        snapshot(b);
        memcpy(want, b->before, sizeof want);
        if (addrs[i] < 0xFEA0u) {
            for (j = 0; j < 8u; j++)
                want[r + j] =
                    (j & 6u) != (a & 6u)
                        ? want[0x98u + j]
                        : majority(want[r + j], want[0x9Cu], want[0x98u + j]);
            want[a] = 0x5Au;
        }
        cpu_write(b, addrs[i], 0x5Au);
        GBT_CHECK(t, memcmp(want, b->gb->oam, sizeof want) == 0);
        bench_free(b);
    }
}

/* The edges need the scan's row: in VBlank a read or a write at the same
 * addresses changes nothing but the written byte (M2: no row there; the
 * first line after the LCD is turned on reports none either, "OAM row
 * with the LCD off and on its first line" in test_ppu.c). */
static void test_no_edge_without_the_scan(gbt_ctx *t)
{
    bench *b = bench_new();

    fill_oam(b);
    at(b, 150u, 3u);
    snapshot(b);
    (void)cpu_read(b, 0xFE13u);
    cpu_write(b, 0xFE13u, 0x5Au);
    cpu_write(b, 0xFEA5u, 0x5Au);
    b->before[0x13] = 0x5Au;
    GBT_CHECK(t, untouched(b));
    bench_free(b);
}

/* The read edge needs the read lock, which comes three clocks after the
 * row turns $00 at the line's start (SameBoy display.c:1768-1775): at
 * dots 0-2 a read below $FEA0 reads OAM and changes nothing; at dot 3 it
 * takes the edge ("read edge at row $00"). */
static void test_no_read_edge_before_the_read_lock(gbt_ctx *t)
{
    static const unsigned dots[] = {0u, 1u, 2u};
    size_t i;

    for (i = 0; i < GBT_COUNT(dots); i++) {
        bench *b = bench_new();

        fill_oam(b);
        at(b, 1u, dots[i]);
        GBT_CHECK(t, gb_ppu_oam_row(b->gb) == 0x00u);
        GBT_CHECK(t, !(gb_ppu_locks(b->gb) & GB_LOCK_OAM_READ));
        snapshot(b);
        GBT_CHECK(t, cpu_read(b, 0xFE13u) == b->before[0x13]);
        GBT_CHECK(t, untouched(b));
        bench_free(b);
    }
}

/* With an OAM DMA running the edges do nothing: a read gets the DMA's
 * $FF before the read lock is considered (memory.c:555-558) and a write
 * is dropped (:1380-1383). The transfer starts 16 dots before the access
 * (the write and the three M-cycles before its first copy, as in "write
 * corrupts during OAM DMA"), so it has copied a byte or two to the start
 * of OAM, which the check leaves out; the edges would change the bytes of
 * row $10 ($FE13) or row $98 at the other end. */
static void test_no_edge_during_oam_dma(gbt_ctx *t)
{
    static const struct {
        unsigned line, dot, access_dot;
    } where[] = {{0u, 443u, 3u}, {1u, 66u, 82u}};
    size_t i, k;

    for (i = 0; i < GBT_COUNT(where); i++)
        for (k = 0; k < 2u; k++) {
            bench *b = bench_new();
            unsigned d;

            fill_oam(b);
            at(b, where[i].line, where[i].dot);
            cpu_write(b, 0xFF46u, 0xC0u);
            gb_cpu_cycle_no_access(&b->gb->cpu);
            gb_cpu_cycle_no_access(&b->gb->cpu);
            gb_cpu_cycle_no_access(&b->gb->cpu);
            gb_bus_sync(b->gb);
            GBT_CHECK(t, b->gb->ppu.dot == where[i].access_dot);
            GBT_CHECK(t, gb_dma_blocks_oam_read(b->gb));
            snapshot(b);
            if (k == 0)
                GBT_CHECK(t, cpu_read(b, 0xFE13u) == 0xFFu);
            else
                cpu_write(b, 0xFE13u, 0x5Au);
            d = b->gb->dma.dest;
            GBT_CHECK(t, d < 0x10u);
            GBT_CHECK(t, memcmp(b->before + d, b->gb->oam + d, 0xA0u - d) == 0);
            bench_free(b);
        }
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
        {"read takes its row's pattern", test_read_takes_its_rows_pattern},
        {"read rows $20, $40, $60 and $80", test_read_rows_20_40_60_80},
        {"read outside the write lock", test_read_outside_the_write_lock},
        {"read with and without an IDU step",
         test_read_with_and_without_an_idu_step},
        {"no read corruption without the scan",
         test_no_read_corruption_without_the_scan},
        {"read corrupts during OAM DMA", test_read_corrupts_during_oam_dma},
        {"triggers through instructions", test_triggers_through_instructions},
        {"read edge at row $00", test_read_edge_at_row_00},
        {"read edge at row $A0", test_read_edge_at_row_a0},
        {"write edge at row $00", test_write_edge_at_row_00},
        {"write edge at row $A0", test_write_edge_at_row_a0},
        {"no edge without the scan", test_no_edge_without_the_scan},
        {"no read edge before the read lock",
         test_no_read_edge_before_the_read_lock},
        {"no edge during OAM DMA", test_no_edge_during_oam_dma},
    };

    return gbt_run(cases, GBT_COUNT(cases));
}
