/*
 * A CGB's writes in mode 3, in single speed (docs/research/phase-15.md,
 * step 7: M9's first column and M6's fetcher cases; ROADMAP, phase 15
 * gate, "Unit tests for each register and predicate, each citing its
 * source").
 *
 * Each case runs a CGB-E and a DMG-B from the handoff, so that every
 * check shows where the CGB leaves the DMG. A write is made as the CPU
 * makes it, in the M-cycle after one with no access, and line 8's pixels
 * tell where it landed. The dots are gb-c's (ppu.c). Each expected value
 * cites SameBoy (Core/display.c, Core/memory.c and Core/sm83_cpu.c at
 * commit ea667ad7) or the hardware reference that shows it.
 */
#include "core.h"

#include <stdlib.h>
#include <string.h>

#include "gbt.h"

#define ROM_SIZE 0x8000u

#define LCDC 0xFF40u
#define SCY  0xFF42u
#define SCX  0xFF43u
#define BGP  0xFF47u
#define WY   0xFF4Au
#define WX   0xFF4Bu
#define BCPS 0xFF68u
#define BCPD 0xFF69u

#define LINE  8u
#define WIDTH GB_SCREEN_WIDTH

static const gb_model models[] = {
    GB_MODEL_CGB_E, GB_MODEL_DMG_B, GB_MODEL_CGB_C, GB_MODEL_CGB_D,
    GB_MODEL_CGB_B, GB_MODEL_CGB_A, GB_MODEL_CGB_0, GB_MODEL_AGB_A};

/* Background palette 0 of a bench in CGB mode, one colour per index. */
static const gb_pixel colours[4] = {0x7FFFu, 0x001Fu, 0x03E0u, 0x7C00u};

typedef struct bench {
    gb_core_t *gb;
    uint8_t rom[ROM_SIZE];
    gb_pixel screen[GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT];
} bench;

static void wr(bench *b, uint16_t addr, uint8_t value)
{
    gb_bus_write(b->gb, addr, value);
}

/* Model m of `models`, the LCD off, OAM cleared, and a cartridge that
 * asks for CGB mode or, with `compat`, a DMG's. */
static bench *bench_new(unsigned m, int compat)
{
    bench *b = calloc(1, sizeof *b);
    void *memory = malloc(gb_core_size());
    unsigned i;

    if (b == NULL || memory == NULL)
        abort();
    b->rom[0x0100u] = 0x18u; /* JR -2 */
    b->rom[0x0101u] = 0xFEu;
    b->rom[0x0143u] = compat ? 0x00u : 0x80u;
    if (gb_init(memory, gb_core_size(), models[m], &b->gb) != GB_OK
        || gb_load_rom(b->gb, b->rom, sizeof b->rom) != GB_OK)
        abort();
    gb_set_framebuffer(b->gb, b->screen);
    gb_reset(b->gb);
    wr(b, LCDC, 0x00u);
    for (i = 0xFE00u; i < 0xFEA0u; i++)
        wr(b, (uint16_t)i, 0x00u);
    wr(b, SCX, 0x00u);
    wr(b, SCY, 0x00u);
    wr(b, BGP, 0xE4u);
    wr(b, BCPS, 0x80u);
    for (i = 0; i < 4u; i++) {
        wr(b, BCPD, (uint8_t)colours[i]);
        wr(b, BCPD, (uint8_t)(colours[i] >> 8));
    }
    return b;
}

static void bench_free(bench *b)
{
    free(b->gb);
    free(b);
}

/* Fills VRAM from `first` to `last` with a byte, or with noise. */
static void fill(bench *b, unsigned first, unsigned last, int noise,
                 uint8_t value)
{
    unsigned addr, seed = first;

    for (addr = first; addr <= last; addr++) {
        seed = (seed * 75u + 74u) % 65537u;
        wr(b, (uint16_t)addr, noise ? (uint8_t)(seed >> 3) : value);
    }
}

/* Both sets of every tile hold `lo` and `hi` on row `row` (0-7). */
static void tile_rows(bench *b, unsigned row, uint8_t lo, uint8_t hi)
{
    unsigned addr;

    for (addr = 0x8000u + row * 2u; addr < 0x9800u; addr += 16u) {
        wr(b, (uint16_t)addr, lo);
        wr(b, (uint16_t)(addr + 1u), hi);
    }
}

static void dots(bench *b, unsigned n)
{
    while (n-- != 0u)
        gb_ppu_advance(b->gb, GB_TICKS_PER_CLOCK);
}

/* Runs to the next time the PPU stands on `dot` of `line`. */
static void run_to(bench *b, unsigned line, unsigned dot)
{
    do
        dots(b, 1u);
    while (b->gb->ppu.line != line || b->gb->ppu.dot != dot);
}

/* Runs to the end of the line's mode 3; its pixels. */
static const gb_pixel *finish(bench *b)
{
    while (b->gb->ppu.dot < 84u || (gb_bus_read(b->gb, 0xFF41u) & 3u) == 3u)
        dots(b, 1u);
    return b->screen + LINE * WIDTH;
}

/* Turns the LCD on with `lcdc` and runs to `dot` of line 8, then writes
 * `value` to `addr`: directly `clock` clocks later, or, with a negative
 * `clock`, as the CPU does, in the M-cycle after one with no access.
 * The line's pixels. */
static const gb_pixel *line_with(bench *b, uint8_t lcdc, unsigned dot,
                                 int clock, uint16_t addr, uint8_t value)
{
    wr(b, LCDC, lcdc);
    run_to(b, LINE, dot);
    if (clock < 0) {
        gb_cpu_cycle_no_access(&b->gb->cpu);
        gb_cpu_cycle_write(&b->gb->cpu, addr, value);
        gb_bus_sync(b->gb);
    } else {
        dots(b, (unsigned)clock);
        wr(b, addr, value);
    }
    return finish(b);
}

/* How many clocks after the start of the M-cycle before its own a CPU
 * write to `addr` lands: the one count at which a direct write gives the
 * same line for a write cycle started on each of 48 dots of mode 3; 99
 * if no count or more than one does. The background is noise, so every
 * register a case writes changes the pixels wherever it lands. */
static unsigned landing_at(unsigned m, int compat, int ds, uint16_t addr,
                           uint8_t value)
{
    unsigned clock, found = 99u, count = 0u;

    for (clock = 0u; clock <= 6u; clock++) {
        unsigned dot, same = 1u;

        for (dot = 100u; dot < 148u && same; dot++) {
            gb_pixel cpu[WIDTH];
            bench *b = bench_new(m, compat);

            fill(b, 0x8000u, 0x9FFFu, 1, 0u);
            b->gb->cgb.double_speed = (uint8_t)ds;
            memcpy(cpu, line_with(b, 0x91u, dot, -1, addr, value), sizeof cpu);
            bench_free(b);
            b = bench_new(m, compat);
            fill(b, 0x8000u, 0x9FFFu, 1, 0u);
            b->gb->cgb.double_speed = (uint8_t)ds;
            same =
                memcmp(cpu, line_with(b, 0x91u, dot, (int)clock, addr, value),
                       sizeof cpu)
                        == 0
                    ? 1u
                    : 0u;
            bench_free(b);
        }
        if (same) {
            found = clock;
            count++;
        }
    }
    return count == 1u ? found : 99u;
}

static unsigned landing(unsigned m, int compat, uint16_t addr, uint8_t value)
{
    return landing_at(m, compat, 0, addr, value);
}

/* Where a write lands on a single-speed CGB (cgb_conflict_map,
 * sm83_cpu.c:31-42). The M-cycle of the write starts 4 clocks after the
 * one before it. LCDC, SCX and SCY land as it starts (GB_CONFLICT_LCDC_
 * CGB, :263-281, and GB_CONFLICT_READ_OLD for the two the map does not
 * name), where a DMG's SCX lands 2 clocks before and its SCY 1 (:60-61,
 * 241-261); WX a clock in (GB_CONFLICT_WRITE_CPU, :41, 143-147); and a
 * palette of compatibility mode 2 clocks before, whole, with no clock of
 * the old value OR the new one (GB_CONFLICT_PALETTE_CGB on a CGB-D and
 * E, :205-216). */
static void test_landings(gbt_ctx *t)
{
    GBT_CHECK(t, landing(0u, 0, LCDC, 0x99u) == 4u);
    GBT_CHECK(t, landing(0u, 0, SCX, 0x15u) == 4u);
    GBT_CHECK(t, landing(0u, 0, SCY, 0x2Bu) == 4u);
    GBT_CHECK(t, landing(0u, 1, BGP, 0x1Bu) == 2u);
    GBT_CHECK(t, landing(1u, 0, SCX, 0x15u) == 2u);
    GBT_CHECK(t, landing(1u, 0, SCY, 0x2Bu) == 3u);
}

/* A CGB-C and older lands a palette of compatibility mode a clock before
 * its M-cycle, 3 clocks into the one before, where a CGB-D and E land it
 * 2 before (GB_CONFLICT_PALETTE_CGB, sm83_cpu.c:205-216: `pending_cycles
 * - 1` below `GB_MODEL_CGB_D`), and LCDC and SCX land as on the E. */
static void test_landings_on_cgb_c(gbt_ctx *t)
{
    unsigned m;

    GBT_CHECK(t, landing(2u, 1, BGP, 0x1Bu) == 3u);
    for (m = 4u; m < 7u; m++) /* the CGB-B, A and 0 */
        GBT_CHECK(t, landing(m, 1, BGP, 0x1Bu) == 3u);
    GBT_CHECK(t, landing(2u, 0, LCDC, 0x99u) == 4u);
    GBT_CHECK(t, landing(2u, 0, SCX, 0x15u) == 4u);
}

/* Where a write lands in double speed (cgb_double_conflict_map,
 * sm83_cpu.c:44-54). The M-cycle of the write starts 2 dots after the
 * one before it, 4 T-cycles. SCX lands 2 T-cycles before it, a dot
 * (GB_CONFLICT_SCX_DMG_AND_CGB_DOUBLE, :296-300). LCDC lands in two
 * steps: all but bits 0 and 7 with SCX, the whole value as the M-cycle
 * starts (GB_CONFLICT_LCDC_CGB_DOUBLE, :283-295), so a write that moves
 * the background's map lands a dot before one that clears bit 0, which
 * blanks the background of a DMG cartridge. SCY, which the map does not
 * name, lands as the M-cycle starts (GB_CONFLICT_READ_OLD). */
static void test_landings_in_double_speed(gbt_ctx *t)
{
    GBT_CHECK(t, landing_at(0u, 0, 1, SCX, 0x15u) == 1u);
    GBT_CHECK(t, landing_at(0u, 0, 1, LCDC, 0x99u) == 1u);
    GBT_CHECK(t, landing_at(0u, 1, 1, LCDC, 0x90u) == 2u);
    GBT_CHECK(t, landing_at(0u, 0, 1, SCY, 0x2Bu) == 2u);
}

/* A CGB-C and older lands SCY with SCX in double speed, a dot before the
 * M-cycle: 15 of Gambatte's pictures of a CGB-CPU-04 (scy/
 * scy_during_m3*_ds_*_cgb04c.png), where SameBoy names no SCY and draws a
 * dot late. SCX and LCDC land as the E's do. No reference shows it on a
 * CGB-D, which stays as SameBoy, like the E. */
static void test_landings_in_double_speed_on_cgb_c(gbt_ctx *t)
{
    unsigned m;

    GBT_CHECK(t, landing_at(3u, 0, 1, SCY, 0x2Bu) == 2u);
    GBT_CHECK(t, landing_at(2u, 0, 1, SCY, 0x2Bu) == 1u);
    for (m = 4u; m < 7u; m++) /* the CGB-B, A and 0 */
        GBT_CHECK(t, landing_at(m, 0, 1, SCY, 0x2Bu) == 1u);
    GBT_CHECK(t, landing_at(2u, 0, 1, SCX, 0x15u) == 1u);
    GBT_CHECK(t, landing_at(2u, 0, 1, LCDC, 0x99u) == 1u);
}

/* WX lands a clock into its M-cycle on a CGB (GB_CONFLICT_WRITE_CPU,
 * sm83_cpu.c:41, 143-147): with the window on from line 0 and out of
 * reach, a write of the position the line is about to reach starts the
 * window or comes too late for it, and the last dot it starts from is
 * a direct write's 5 clocks later. In double speed it lands as its
 * M-cycle starts, 2 dots after the one before it
 * (cgb_double_conflict_map, :53, GB_CONFLICT_READ_OLD). */
static unsigned wx_landing(int ds)
{
    unsigned clock, at = 99u, count = 0u;

    for (clock = 0u; clock <= 6u; clock++) {
        unsigned dot, same = 1u;

        for (dot = 150u; dot < 176u && same; dot++) {
            gb_pixel cpu[WIDTH];
            bench *b = bench_new(0u, 0);

            fill(b, 0x8000u, 0x9FFFu, 1, 0u);
            wr(b, WX, 0xA7u);
            b->gb->cgb.double_speed = (uint8_t)ds;
            memcpy(cpu, line_with(b, 0xB1u, dot, -1, WX, 0x47u), sizeof cpu);
            bench_free(b);
            b = bench_new(0u, 0);
            fill(b, 0x8000u, 0x9FFFu, 1, 0u);
            wr(b, WX, 0xA7u);
            b->gb->cgb.double_speed = (uint8_t)ds;
            same = memcmp(cpu, line_with(b, 0xB1u, dot, (int)clock, WX, 0x47u),
                          sizeof cpu)
                           == 0
                       ? 1u
                       : 0u;
            bench_free(b);
        }
        if (same) {
            at = clock;
            count++;
        }
    }
    return count == 1u ? at : 99u;
}

static void test_wx_landing(gbt_ctx *t)
{
    GBT_CHECK(t, wx_landing(0) == 5u);
    GBT_CHECK(t, wx_landing(1) == 2u);
}

/* The colour index (0-3) of a pixel of a bench in CGB mode. */
static unsigned index_of(gb_pixel pixel)
{
    unsigned i;

    for (i = 0; i < 4u; i++)
        if (colours[i] == pixel)
            return i;
    return 4u;
}

/* Whether one of the line's 20 tiles shows `byte` as one of its two
 * planes, the leftmost pixel bit 7. */
static int shows(const gb_pixel *line, uint8_t byte)
{
    unsigned tile, x;

    for (tile = 0; tile < WIDTH / 8u; tile++) {
        unsigned lo = 0u, hi = 0u;

        for (x = 0; x < 8u; x++) {
            unsigned i = index_of(line[tile * 8u + x]);

            lo = lo << 1 | (i & 1u);
            hi = hi << 1 | (i >> 1 & 1u);
        }
        if (lo == byte || hi == byte)
            return 1;
    }
    return 0;
}

/* On how many of 8 dots in a row a CPU write of `lcdc` that starts there
 * leaves a tile showing `byte` on a line of tiles `tile`, whose rows
 * hold $FF and $00 in every set, with the LCD turned on with `on`. A
 * fetch takes 8 dots and reads its two bytes on two of them. With
 * `object`, an object at the left of the line has `byte` in its data. */
static unsigned glitches(unsigned m, uint8_t tile, uint8_t on, uint8_t lcdc,
                         uint8_t byte, int object)
{
    unsigned dot, n = 0u;

    for (dot = 120u; dot < 128u; dot++) {
        bench *b = bench_new(m, 0);

        fill(b, 0x8000u, 0x97FFu, 0, 0x00u);
        tile_rows(b, 0u, 0xFFu, 0x00u);
        fill(b, 0x9800u, 0x9FFFu, 0, tile);
        if (object) {
            wr(b, 0xFE00u, LINE + 16u);
            wr(b, 0xFE01u, 12u);
            wr(b, 0xFE02u, 0x7Fu);
            wr(b, 0x87F0u, byte);
            wr(b, 0x87F1u, byte);
        }
        n += (unsigned)shows(line_with(b, on, dot, -1, LCDC, lcdc), byte);
        bench_free(b);
    }
    return n;
}

/* A write that changes LCDC.4 on the clock of a tile data read, on a
 * CGB: the read of a tile under $80 gives the tile's index if the bit
 * was cleared (SameBoy tile_sel_glitch, sm83_cpu.c:272-281,
 * display.c:874-898, 1003-1011; Mealybug's PPU document, "TILE_SEL"),
 * and if it was set, the last byte the PPU read with unsigned tile
 * numbers, here an object's (docboy last_unsigned_fetch_data; AGE
 * m3-bg-lcdc, verified on the CGB-B, C and E). A tile from $80 on has
 * the same address in both sets and reads its byte; a DMG has no such
 * read. The index $35 and the byte $C3 are neither $00 nor $FF, the
 * only bytes the tiles hold. */
static void test_tile_sel_glitch(gbt_ctx *t)
{
    GBT_CHECK(t, glitches(0u, 0x35u, 0x91u, 0x81u, 0x35u, 0) == 2u);
    GBT_CHECK(t, glitches(0u, 0xB5u, 0x91u, 0x81u, 0xB5u, 0) == 0u);
    GBT_CHECK(t, glitches(1u, 0x35u, 0x91u, 0x81u, 0x35u, 0) == 0u);
    GBT_CHECK(t, glitches(0u, 0x35u, 0x83u, 0x93u, 0xC3u, 1) == 2u);
    GBT_CHECK(t, glitches(0u, 0xB5u, 0x83u, 0x93u, 0xC3u, 1) == 0u);
    GBT_CHECK(t, glitches(1u, 0x35u, 0x83u, 0x93u, 0xC3u, 1) == 0u);
    /* a write that leaves the bit alone raises nothing */
    GBT_CHECK(t, glitches(0u, 0x35u, 0x91u, 0x99u, 0x35u, 0) == 0u);
}

/* The byte a set LCDC.4 can give is the last one read with unsigned
 * tile numbers: a line of tiles read that way leaves its last byte, and
 * one read with signed numbers leaves what was there. */
static void test_sel_data(gbt_ctx *t)
{
    unsigned set;

    for (set = 0; set < 2u; set++) {
        bench *b = bench_new(0u, 0);

        fill(b, 0x8000u, 0x97FFu, 0, 0x5Au);
        wr(b, LCDC, set ? 0x91u : 0x81u);
        run_to(b, LINE, 200u);
        finish(b);
        GBT_CHECK(t, b->gb->ppu.sel_data == (set ? 0x5Au : 0x00u));
        bench_free(b);
    }
}

/* An object's two bytes are read with unsigned tile numbers whatever
 * LCDC.4 says, so each is the last such byte as it is read (docboy
 * last_unsigned_fetch_data, set by the object's reads too). */
static void test_sel_data_from_objects(gbt_ctx *t)
{
    bench *b = bench_new(0u, 0);
    const gb_ppu *p = &b->gb->ppu;
    unsigned lo = 0u, hi = 0u;

    wr(b, 0xFE00u, LINE + 16u);
    wr(b, 0xFE01u, 12u);
    wr(b, 0xFE02u, 0x7Fu);
    wr(b, 0x87F0u, 0xC3u);
    wr(b, 0x87F1u, 0x3Cu);
    wr(b, LCDC, 0x83u);
    run_to(b, LINE, 84u);
    GBT_CHECK(t, p->sel_data == 0x00u); /* signed numbers so far */
    while (p->dot < 110u) {
        dots(b, 1u);
        if (p->sel_data == 0xC3u)
            lo++;
        else if (lo != 0u && p->sel_data == 0x3Cu)
            hi++;
    }
    GBT_CHECK(t, lo == 2u && hi != 0u);
    bench_free(b);
}

/* Line 8 with the registers given: the PPU as mode 3 ends, the line
 * batched (ppu.c, "Batched mode 3") or, with `replay`, run dot by dot
 * from a write that changes nothing. */
static gb_ppu line_end(uint8_t lcdc, uint8_t scx, uint8_t scy, int replay)
{
    bench *b = bench_new(0u, 0);
    gb_ppu p;

    fill(b, 0x8000u, 0x9FFFu, 1, 0u);
    wr(b, 0xFF4Fu, 0x01u); /* VBK: the attributes, and bank 1's tiles */
    fill(b, 0x8000u, 0x9FFFu, 1, 0u);
    wr(b, SCX, scx);
    wr(b, SCY, scy);
    wr(b, LCDC, lcdc);
    run_to(b, LINE, 90u);
    if (replay)
        wr(b, SCX, scx);
    finish(b);
    p = b->gb->ppu;
    bench_free(b);
    return p;
}

/* A batched line leaves the fetcher's latches as the pipeline does: the
 * tile and attributes it held, its two bytes (the high one the low one's
 * if mode 3 ended between the two reads, display.c:2050-2053), the row
 * and the last byte read with unsigned tile numbers, all of which a later
 * line can show on a CGB (ppu.c, wx_glitch_update and tile_data_read). */
static void test_batch_leaves_the_latches(gbt_ctx *t)
{
    static const uint8_t lcdcs[] = {0x81u, 0x89u, 0x91u, 0x99u};
    unsigned i, scx, between = 0u;

    for (i = 0; i < 4u; i++)
        for (scx = 0; scx < 256u; scx += 3u) {
            uint8_t scy = (uint8_t)(scx * 5u + i);
            gb_ppu a = line_end(lcdcs[i], (uint8_t)scx, scy, 0);
            gb_ppu b = line_end(lcdcs[i], (uint8_t)scx, scy, 1);

            GBT_CHECK(
                t, a.hblank_dot == b.hblank_dot && a.fetch_step == b.fetch_step
                       && a.fetch_tile == b.fetch_tile
                       && a.fetch_attr == b.fetch_attr
                       && a.fetch_row == b.fetch_row && a.fetch_lo == b.fetch_lo
                       && a.fetch_hi == b.fetch_hi && a.sel_data == b.sel_data);
            /* steps 4 and 5: the high byte's address and its read */
            if (b.fetch_step == 4u || b.fetch_step == 5u) {
                between++;
                GBT_CHECK(t, b.fetch_hi == b.fetch_lo);
            }
        }
    GBT_CHECK(t, between != 0u);
}

/* A CGB-D, E and AGB's fetcher keeps the row it read the tile's index
 * on for the tile's two data reads (fetcher_y, display.c:945-948, 974, 1023:
 * `if (gb->model > GB_MODEL_CGB_C)`), where a DMG reads SCY again for
 * each. Rows 0 and 1 of every tile hold one plane each, so a tile that
 * takes its two bytes from different rows shows both planes, index 3,
 * and a SCY write between the reads does that on a DMG and a CGB-C only
 * (Pan Docs, "Scrolling": models before the CGB-D read SCY again). */
static void test_row_is_kept(gbt_ctx *t)
{
    static const struct {
        unsigned m; /* of `models` */
        int kept;
    } rows[] = {{0u, 1}, {1u, 0}, {2u, 0}, {3u, 1}, {7u, 1}};
    size_t i;

    for (i = 0; i < GBT_COUNT(rows); i++) {
        unsigned m = rows[i].m, dot, torn = 0u;

        for (dot = 120u; dot < 128u; dot++) {
            bench *b = bench_new(m, 0);
            const gb_pixel *line;
            gb_pixel both;
            unsigned x;

            fill(b, 0x8000u, 0x9FFFu, 0, 0x00u);
            tile_rows(b, 0u, 0xFFu, 0x00u);
            tile_rows(b, 1u, 0x00u, 0xFFu);
            line = line_with(b, 0x91u, dot, 0, SCY, 0x01u);
            both = m == 1u ? (gb_pixel)3u : colours[3];
            for (x = 0; x < WIDTH; x++)
                if (line[x] == both) {
                    torn++;
                    break;
                }
            bench_free(b);
        }
        GBT_CHECK(t, rows[i].kept ? torn == 0u : torn != 0u);
    }
}

/* A write to WX takes the CGB's window comparator again, where step 6
 * took it at the fetcher's address steps only (memory.c:1430-1433,
 * GB_update_wx_glitch on the write), and from WX 1 on it matches at the
 * position the window starts on (display.c:911-913). A DMG has no such
 * comparator. */
static void test_wx_write_matches(gbt_ctx *t)
{
    unsigned m;

    for (m = 0; m < 2u; m++) {
        bench *b = bench_new(m, 0);
        gb_ppu *p = &b->gb->ppu;

        wr(b, WX, 0xA6u);
        wr(b, LCDC, 0xB1u);
        run_to(b, LINE, 130u);
        GBT_CHECK(t, p->wy_triggered == 1u && p->wx_glitch == 0u);
        wr(b, WX, (uint8_t)(p->x_pos + 7u));
        GBT_CHECK(t, p->wx_glitch == (m == 0u ? 1u : 0u));
        wr(b, WX, (uint8_t)(p->x_pos + 9u));
        GBT_CHECK(t, p->wx_glitch == 0u);
        bench_free(b);
    }
}

/* The high byte's latch takes the low one's on a CGB only: nothing reads
 * it before a fetch fills it on another model, whose states keep their
 * bytes. A DMG's line that ends between the two reads keeps the byte of
 * the tile before. Rows hold $FF and $00; SCX 4 ends the line there. */
static void test_latch_at_line_end(gbt_ctx *t)
{
    unsigned m;

    for (m = 0; m < 2u; m++) {
        bench *b = bench_new(m, 0);
        const gb_ppu *p = &b->gb->ppu;

        fill(b, 0x8000u, 0x97FFu, 0, 0x00u);
        tile_rows(b, 0u, 0xFFu, 0x00u);
        wr(b, SCX, 4u);
        wr(b, LCDC, 0x91u);
        run_to(b, LINE, 90u);
        wr(b, SCX, 4u); /* dot by dot from here */
        finish(b);
        GBT_CHECK(t, p->fetch_step == 4u && p->fetch_lo == 0xFFu);
        GBT_CHECK(t, p->fetch_hi == (m == 0u ? 0xFFu : 0x00u));
        bench_free(b);
    }
}

/* The dot of line 8, counted from `from`, on which a WY write made there
 * starts the window's frame. */
static unsigned wy_check_dot(bench *b, unsigned from)
{
    wr(b, LCDC, 0x00u);
    wr(b, WY, 0x90u);
    wr(b, LCDC, 0xB1u);
    run_to(b, LINE, from);
    wr(b, WY, (uint8_t)LINE);
    while (!b->gb->ppu.wy_triggered)
        dots(b, 1u);
    return b->gb->ppu.dot;
}

/* A WY write schedules its comparison: a DMG runs it on the dots that
 * are 1 modulo 4 and a single-speed CGB on those that are 3
 * (wy_check_modulo, display.c:1542-1550: `+ 0` against `+ 2`, in half
 * clocks, and the dot a CGB's first line skips, :1660-1662). A CGB whose
 * check ran on a dot of mode 3 that looks for the window looks for none
 * on the next (wy_just_checked, :1554-1558, 1880-1882). */
static void test_wy_check_phase(gbt_ctx *t)
{
    unsigned m, from;

    for (m = 0; m < 2u; m++) {
        bench *b = bench_new(m, 0);
        const gb_ppu *p = &b->gb->ppu;
        unsigned phase = m == 0u ? 3u : 1u;

        wr(b, LCDC, 0x91u);
        GBT_CHECK(t, p->dot == (m == 0u ? 7u : 6u));
        for (from = 20u; from < 28u; from++) {
            unsigned dot = wy_check_dot(b, from);

            GBT_CHECK(t, dot > from && dot <= from + 4u && dot % 4u == phase);
            GBT_CHECK(t, p->wy_just_checked == 0u); /* mode 2 */
        }
        for (from = 120u; from < 128u; from++) {
            unsigned dot = wy_check_dot(b, from);

            GBT_CHECK(t, dot > from && dot <= from + 4u && dot % 4u == phase);
            GBT_CHECK(t, p->wy_just_checked == (m == 0u ? 1u : 0u));
            dots(b, 1u);
            GBT_CHECK(t, p->wy_just_checked == 0u);
        }
        bench_free(b);
    }
}

/* The flag is the pixels' loop's alone (display_state 21): a check that
 * runs on the dot mode 3 ends, or on a dot of an object's fetch (states
 * 20 and 39), leaves none, and the LCD turning off drops it
 * (`wy_just_checked = false` as the display restarts, display.c:1647),
 * so that a state saved there loads (review of PR #273, B1 and S1). */
static void test_wy_flag_ends(gbt_ctx *t)
{
    bench *b = bench_new(0u, 0);
    const gb_ppu *p = &b->gb->ppu;
    size_t size = gb_state_size(b->gb);
    uint8_t *state = malloc(size);
    unsigned from, at_end = 0u, in_fetch = 0u, dropped = 0u;

    if (state == NULL)
        abort();
    wr(b, SCX, 3u); /* mode 3 ends on a dot that is 3 modulo 4 */
    for (from = 236u; from < 262u; from++) {
        unsigned dot = wy_check_dot(b, from);

        if (p->hblank_dot == dot) {
            at_end++;
            GBT_CHECK(t, p->drawing == 2u && p->wy_just_checked == 0u);
        }
    }
    wr(b, SCX, 0u);
    for (from = 120u; from < 128u; from++) {
        wy_check_dot(b, from);
        dropped += p->wy_just_checked;
        wr(b, LCDC, 0x00u);
        GBT_CHECK(t, p->wy_just_checked == 0u);
        GBT_CHECK(t, gb_save_state(b->gb, state, size) == GB_OK
                         && gb_load_state(b->gb, state, size) == GB_OK);
    }
    wr(b, 0xFE00u, LINE + 16u);
    wr(b, 0xFE01u, 40u);
    for (from = 110u; from < 140u; from++) {
        wy_check_dot(b, from);
        if (p->drawing == 1u && p->obj_step != 0u) { /* PPU_OBJ_NONE is 0 */
            in_fetch++;
            GBT_CHECK(t, p->wy_just_checked == 0u);
        }
    }
    GBT_CHECK(t, at_end != 0u && in_fetch != 0u && dropped == 8u);
    free(state);
    bench_free(b);
}

/* An LCD turned off inside an object's fetch leaves no fetch: the line
 * it was on is gone, and a state saved there loads (state.c refuses a
 * fetch with no object selected). On any model, with LCDC.1 left set. */
static void test_lcd_off_ends_object_fetch(gbt_ctx *t)
{
    unsigned m, dot, in_fetch = 0u;

    for (m = 0; m < 2u; m++) {
        bench *b = bench_new(m, 0);
        const gb_ppu *p = &b->gb->ppu;
        size_t size = gb_state_size(b->gb);
        uint8_t *state = malloc(size);

        if (state == NULL)
            abort();
        wr(b, 0xFE00u, LINE + 16u);
        wr(b, 0xFE01u, 40u);
        for (dot = 125u; dot < 140u; dot++) {
            wr(b, LCDC, 0x93u);
            run_to(b, LINE, dot);
            in_fetch += p->obj_step != 0u ? 1u : 0u;
            wr(b, LCDC, 0x13u);
            GBT_CHECK(t, p->obj_step == 0u);
            GBT_CHECK(t, gb_save_state(b->gb, state, size) == GB_OK
                             && gb_load_state(b->gb, state, size) == GB_OK);
        }
        free(state);
        bench_free(b);
    }
    GBT_CHECK(t, in_fetch >= 10u);
}

int main(void)
{
    static const gbt_case cases[] = {
        {"landings", test_landings},
        {"landings_on_cgb_c", test_landings_on_cgb_c},
        {"landings_in_double_speed", test_landings_in_double_speed},
        {"landings in double speed on a CGB-C",
         test_landings_in_double_speed_on_cgb_c},
        {"wx_landing", test_wx_landing},
        {"tile_sel_glitch", test_tile_sel_glitch},
        {"sel_data", test_sel_data},
        {"sel_data_from_objects", test_sel_data_from_objects},
        {"batch_leaves_the_latches", test_batch_leaves_the_latches},
        {"row_is_kept", test_row_is_kept},
        {"wx_write_matches", test_wx_write_matches},
        {"latch_at_line_end", test_latch_at_line_end},
        {"wy_check_phase", test_wy_check_phase},
        {"wy_flag_ends", test_wy_flag_ends},
        {"lcd_off_ends_object_fetch", test_lcd_off_ends_object_fetch},
    };

    return gbt_run(cases, GBT_COUNT(cases));
}
