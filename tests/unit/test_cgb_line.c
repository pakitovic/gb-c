/*
 * The CGB's line in single speed (docs/research/phase-15.md, step 6: M7,
 * and M5's palette lock; ROADMAP, phase 15 gate, "Unit tests for each
 * register and predicate, each citing its source").
 *
 * Each case runs a CGB-E and a DMG-B from the handoff, turns the LCD on
 * and walks the PPU dot by dot to the place it looks at, so that every
 * check shows where the CGB's line leaves the DMG's. The dots are
 * gb-c's, counted from the line's start (ppu.c: LY changes at dot 3,
 * mode 2 starts at dot 4, mode 3 at dot 84). Each expected value cites
 * SameBoy (Core/display.c, Core/memory.c and Core/sm83_cpu.c at commit
 * ea667ad7).
 */
#include "core.h"

#include <stdlib.h>
#include <string.h>

#include "gbt.h"

#define ROM_SIZE 0x8000u

#define IF   0xFF0Fu
#define LCDC 0xFF40u
#define STAT 0xFF41u
#define SCX  0xFF43u
#define LY   0xFF44u
#define LYC  0xFF45u
#define WY   0xFF4Au
#define WX   0xFF4Bu
#define BCPS 0xFF68u
#define BCPD 0xFF69u

#define OAM_R  GB_LOCK_OAM_READ
#define OAM_W  GB_LOCK_OAM_WRITE
#define VRAM_R GB_LOCK_VRAM_READ
#define VRAM_W GB_LOCK_VRAM_WRITE

/* The cases loop over the first two; the CGB-C and D are some's own. */
static const gb_model models[] = {GB_MODEL_CGB_E, GB_MODEL_DMG_B,
                                  GB_MODEL_CGB_C, GB_MODEL_CGB_D};
#define CGB_C 2u

typedef struct bench {
    gb_core_t *gb;
    uint8_t rom[ROM_SIZE];
    gb_pixel screen[GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT];
} bench;

static bench *bench_new_flag(gb_model model, uint8_t cgb_flag);

/* Model m of `models`, the LCD off and OAM cleared. */
static bench *bench_new(unsigned m)
{
    return bench_new_flag(models[m], 0x80u);
}

static bench *bench_new_flag(gb_model model, uint8_t cgb_flag)
{
    bench *b = calloc(1, sizeof *b);
    void *memory = malloc(gb_core_size());
    unsigned addr;

    if (b == NULL || memory == NULL)
        abort();
    b->rom[0x0100u] = 0x18u; /* JR -2 */
    b->rom[0x0101u] = 0xFEu;
    b->rom[0x0143u] = cgb_flag;
    if (gb_init(memory, gb_core_size(), model, &b->gb) != GB_OK
        || gb_load_rom(b->gb, b->rom, sizeof b->rom) != GB_OK)
        abort();
    gb_set_framebuffer(b->gb, b->screen);
    gb_reset(b->gb);
    gb_bus_write(b->gb, LCDC, 0x00u);
    for (addr = 0xFE00u; addr < 0xFEA0u; addr++)
        gb_bus_write(b->gb, (uint16_t)addr, 0x00u);
    gb_bus_write(b->gb, SCX, 0x00u);
    gb_bus_write(b->gb, STAT, 0x00u);
    gb_bus_write(b->gb, LYC, 0xFFu);
    return b;
}

static void bench_free(bench *b)
{
    free(b->gb);
    free(b);
}

static uint8_t rd(const bench *b, uint16_t addr)
{
    return gb_bus_read(b->gb, addr);
}

static void wr(bench *b, uint16_t addr, uint8_t value)
{
    gb_bus_write(b->gb, addr, value);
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

static unsigned mode(const bench *b)
{
    return rd(b, STAT) & 3u;
}

/* Runs from mode 3 to the first dot of mode 0 and returns it. */
static unsigned run_to_mode0(bench *b)
{
    while (mode(b) == 3u)
        dots(b, 1u);
    return b->gb->ppu.dot;
}

static unsigned locks(const bench *b)
{
    return gb_ppu_locks(b->gb);
}

/* The locks of a line that is not the first after the LCD turns on.
 * A CGB locks OAM writes from the line's first dot, where a DMG leaves
 * them free until LY changes (display.c:1767-1772, `oam_write_blocked =
 * GB_is_cgb(gb)`), and keeps the write lock through the whole of mode 2
 * with no early VRAM read lock, where a DMG frees OAM writes and locks
 * VRAM reads for the last dots (:1817-1822). OAM reads stay locked one
 * dot into mode 0 on a CGB-D and E (:2091-2107). A read that only the
 * write lock covers returns the byte on a CGB and $FF on a DMG
 * (memory.c:548, `oam_write_blocked && !GB_is_cgb(gb)`). */
static void test_locks(gbt_ctx *t)
{
    unsigned m;

    for (m = 0; m < 2u; m++) {
        bench *b = bench_new(m);
        int cgb = m == 0u;
        unsigned dot, end;

        wr(b, 0xFE00u, 0x5Au);
        wr(b, LCDC, 0x91u);
        run_to(b, 8u, 0u);
        for (dot = 0; dot < 3u; dot++) {
            GBT_CHECK(t, locks(b) == (cgb ? OAM_W : 0u));
            GBT_CHECK(t, rd(b, 0xFE00u) == 0x5Au);
            dots(b, 1u);
        }
        GBT_CHECK(t, locks(b) == (cgb ? OAM_R | OAM_W : OAM_R));
        dots(b, 1u);
        GBT_CHECK(t, mode(b) == 2u && locks(b) == (OAM_R | OAM_W));
        run_to(b, 8u, 82u);
        GBT_CHECK(t, mode(b) == 2u);
        GBT_CHECK(t, locks(b) == (cgb ? OAM_R | OAM_W : OAM_R | VRAM_R));
        run_to(b, 8u, 84u);
        GBT_CHECK(t, mode(b) == 3u);
        GBT_CHECK(t, locks(b) == (OAM_R | OAM_W | VRAM_R | VRAM_W));
        end = run_to_mode0(b);
        GBT_CHECK(t, end == 256u);
        GBT_CHECK(t, locks(b) == (cgb ? OAM_R : 0u));
        GBT_CHECK(t, rd(b, 0xFE00u) == (cgb ? 0xFFu : 0x5Au));
        dots(b, 1u);
        GBT_CHECK(t, locks(b) == 0u && rd(b, 0xFE00u) == 0x5Au);
        /* The CPU's own read, on line 9's second dot. */
        run_to(b, 9u, 1u);
        GBT_CHECK(t, gb_cpu_cycle_read(&b->gb->cpu, 0xFE00u) == 0x5Au);
        bench_free(b);
    }
}

/* The first line after the LCD turns on: mode 3 starts two dots late
 * and a single-speed CGB leaves VRAM free for the five dots before the
 * fetcher starts, where a DMG locks it with OAM (display.c:1696-1711:
 * `vram_read_blocked = gb->cgb_double_speed`, set at once only `if
 * (!GB_is_cgb(gb))`, and for all after the sleeps of 2 and 3 dots). */
static void test_first_line_locks(gbt_ctx *t)
{
    unsigned m;

    for (m = 0; m < 2u; m++) {
        bench *b = bench_new(m);
        int cgb = m == 0u;
        unsigned all = OAM_R | OAM_W | VRAM_R | VRAM_W, dot;

        wr(b, LCDC, 0x91u);
        while (mode(b) != 3u)
            dots(b, 1u);
        GBT_CHECK(t, b->gb->ppu.line == 0u && b->gb->ppu.dot == 86u);
        for (dot = 0; dot < 5u; dot++) {
            GBT_CHECK(t, locks(b) == (cgb ? OAM_R | OAM_W : all));
            dots(b, 1u);
        }
        GBT_CHECK(t, locks(b) == all);
        bench_free(b);
    }
}

/* Line 0 after the vertical blank: for the dot LY has changed on and
 * mode 2 has not started, a DMG's STAT reads mode 0 and a CGB's still
 * mode 1 (display.c:1780-1786: on line 0 the mode bits are cleared only
 * `else if (!GB_is_cgb(gb))`). */
static void test_mode_at_line_0(gbt_ctx *t)
{
    unsigned m;

    for (m = 0; m < 2u; m++) {
        bench *b = bench_new(m);

        wr(b, LCDC, 0x91u);
        run_to(b, 153u, 400u);
        run_to(b, 0u, 2u);
        GBT_CHECK(t, mode(b) == 1u);
        dots(b, 1u);
        GBT_CHECK(t, mode(b) == (m == 0u ? 1u : 0u));
        dots(b, 1u);
        GBT_CHECK(t, mode(b) == 2u);
        bench_free(b);
    }
}

/* While the comparator sees no line (the dot LY changes on, before its
 * new value reaches the comparator), a DMG clears STAT's bit 2 and a
 * CGB-D or E keeps the bit as it was (GB_STAT_update, display.c:532:
 * the bit is updated `if (gb->ly_for_comparison != (uint16_t)-1 ||
 * (gb->model <= GB_MODEL_CGB_C && !gb->cgb_double_speed))`). */
static void test_lyc_bit_kept(gbt_ctx *t)
{
    unsigned m;

    for (m = 0; m < 2u; m++) {
        bench *b = bench_new(m);

        wr(b, LYC, 8u);
        wr(b, LCDC, 0x91u);
        run_to(b, 8u, 100u);
        GBT_CHECK(t, (rd(b, STAT) & 4u) != 0u);
        run_to(b, 9u, 3u);
        GBT_CHECK(t, b->gb->ppu.ly_cmp_valid == 0u);
        GBT_CHECK(t, ((rd(b, STAT) & 4u) != 0u) == (m == 0u));
        run_to(b, 9u, 4u);
        GBT_CHECK(t, (rd(b, STAT) & 4u) == 0u);
        bench_free(b);
    }
}

/* Line 153 on a CGB-D and E: the comparator sees 153 from dot 4, LY
 * reads 153 from dot 3 (ly_as_it_changes) and 0 from dot 8 with the comparator
 * still on 153, and the comparator sees 0 from dot 12 (display.c:2218-2237, the
 * `model > GB_MODEL_CGB_C` sides of each choice). A DMG's LY reads 0 from dot
 * 6. */
static void test_line_153(gbt_ctx *t)
{
    unsigned m, lyc;

    for (m = 0; m < 2u; m++) {
        for (lyc = 0; lyc < 2u; lyc++) {
            bench *b = bench_new(m);
            unsigned dot, zero = m == 0u ? 8u : 6u;

            wr(b, LYC, lyc == 0u ? 153u : 0u);
            wr(b, LCDC, 0x91u);
            run_to(b, 153u, 0u);
            for (dot = 0; dot < 16u; dot++) {
                unsigned ly = dot < 2u + (m == 0u) ? 152u
                              : dot < zero         ? 153u
                                                   : 0u;
                int set = lyc != 0u ? dot >= 12u : dot >= 4u && dot < 12u;
                unsigned bit = (rd(b, STAT) >> 2) & 1u;

                GBT_CHECK(t, rd(b, LY) == ly);
                if (m == 0u)
                    GBT_CHECK(t, bit == (set ? 1u : 0u));
                dots(b, 1u);
            }
            bench_free(b);
        }
    }
}

/* The palette memories are locked from three dots into mode 3 (two on
 * the first line after the LCD turns on) until five dots into mode 0:
 * a locked read gives $FF, and a locked write stores nothing yet moves
 * the index (cgb_palettes_blocked, display.c:1707, 1842 and 2113-2121;
 * memory.c:705-707 and 1681-1687). */
static void test_palette_lock(gbt_ctx *t)
{
    bench *b = bench_new(0u);
    unsigned end;

    wr(b, BCPS, 0x80u);
    wr(b, BCPD, 0x12u);
    wr(b, BCPD, 0x34u);
    wr(b, BCPS, 0x80u);
    wr(b, LCDC, 0x91u);
    run_to(b, 0u, 87u); /* mode 3 started at dot 86 */
    GBT_CHECK(t, mode(b) == 3u && rd(b, BCPD) == 0x12u);
    dots(b, 1u);
    GBT_CHECK(t, rd(b, BCPD) == 0xFFu);
    run_to(b, 8u, 86u); /* mode 3 started at dot 84 */
    GBT_CHECK(t, mode(b) == 3u && rd(b, BCPD) == 0x12u);
    dots(b, 1u);
    GBT_CHECK(t, rd(b, BCPD) == 0xFFu);
    wr(b, BCPD, 0x56u);
    GBT_CHECK(t, rd(b, BCPS) == 0xC1u);
    end = run_to_mode0(b);
    dots(b, 4u);
    GBT_CHECK(t, b->gb->ppu.dot == end + 4u && rd(b, BCPD) == 0xFFu);
    dots(b, 1u);
    GBT_CHECK(t, rd(b, BCPD) == 0x34u);
    run_to(b, 9u, 40u); /* the lock ended with its line */
    GBT_CHECK(t, mode(b) == 2u && rd(b, BCPD) == 0x34u);
    wr(b, BCPS, 0x00u);
    GBT_CHECK(t, rd(b, BCPD) == 0x12u);
    wr(b, BCPD, 0x56u);
    GBT_CHECK(t, rd(b, BCPD) == 0x56u);
    run_to(b, 10u, 100u); /* an LCD turned off under the lock drops it */
    run_to_mode0(b);
    GBT_CHECK(t, rd(b, BCPD) == 0xFFu);
    wr(b, LCDC, 0x00u);
    GBT_CHECK(t, rd(b, BCPD) == 0x56u);
    wr(b, LCDC, 0x91u);
    GBT_CHECK(t, rd(b, BCPD) == 0x56u);
    bench_free(b);
}

/* LCD on with the window at WX and SCX set; the dot line 8's mode 3
 * ends on. */
static unsigned window_line(bench *b, uint8_t wx, uint8_t scx)
{
    wr(b, LCDC, 0x00u);
    wr(b, WY, 0u);
    wr(b, WX, wx);
    wr(b, SCX, scx);
    wr(b, LCDC, 0xB1u);
    run_to(b, 8u, 88u);
    return run_to_mode0(b);
}

/* A CGB's window comparator holds the fetcher while it matches: its
 * map read keeps what it held and its last step does not push, so the
 * tile comes a dot late (display.c:900-914, GB_update_wx_glitch; :954,
 * 995 and 1045-1052, the three reads, the last one ending before its
 * push). With WX 0 it matches while the line's first tile is thrown
 * away, which with a fraction in SCX is the extra dot a DMG gets from
 * its own rule for WX 0 (:940); with WX 7 or more the window starts
 * with no extra dot on either. */
static void test_wx_glitch(gbt_ctx *t)
{
    unsigned m;

    for (m = 0; m < 2u; m++) {
        bench *b = bench_new(m);
        unsigned whole = window_line(b, 0u, 0u);

        GBT_CHECK(t, window_line(b, 0u, 1u) == whole + 2u);
        GBT_CHECK(t, window_line(b, 0u, 7u) == whole + 8u);
        GBT_CHECK(t, window_line(b, 15u, 0u) == window_line(b, 23u, 0u));
        bench_free(b);
    }
}

/* How long the match holds on a line with WX 0, in dots, for each SCX %
 * 8: it is taken again at each of the fetch's three address steps, so
 * it ends inside a fetch, at the low or the high byte's (display.c:954,
 * 995, 1045), and with a fraction in SCX it holds through the first
 * tile's last pixel, position -7, as well (:909-910; review of PR #269,
 * B1 and S1). */
static void test_wx_glitch_span(gbt_ctx *t)
{
    static const uint8_t held[8] = {0u, 9u, 11u, 11u, 15u, 15u, 15u, 15u};
    bench *b = bench_new(0u);
    unsigned scx;

    for (scx = 0; scx < 8u; scx++) {
        unsigned n = 0u;

        wr(b, LCDC, 0x00u);
        wr(b, WY, 0u);
        wr(b, WX, 0u);
        wr(b, SCX, (uint8_t)scx);
        wr(b, LCDC, 0xB1u);
        run_to(b, 8u, 88u);
        while (mode(b) == 3u) {
            n += b->gb->ppu.wx_glitch;
            dots(b, 1u);
        }
        GBT_CHECK(t, n == held[scx]);
    }
    wr(b, LCDC, 0xB1u); /* the fraction is the line's, and an LCD's on */
    run_to(b, 8u, 110u);
    GBT_CHECK(t, mode(b) == 3u && b->gb->ppu.fractional == 1u);
    run_to_mode0(b);
    GBT_CHECK(t, b->gb->ppu.fractional == 0u);
    run_to(b, 9u, 110u);
    GBT_CHECK(t, b->gb->ppu.fractional == 1u);
    wr(b, LCDC, 0x00u);
    GBT_CHECK(t, b->gb->ppu.fractional == 0u);
    bench_free(b);
}

/* The WY comparison: a DMG compares WY with the line the LY comparator
 * sees, which is 0 for the last dots of line 153, and a single-speed
 * CGB with the line being drawn, still 153 there; a CGB in double speed
 * compares as a DMG does (wy_check, display.c:512-515: `comparison =
 * gb->current_line`, replaced by ly_for_comparison only `if
 * (!GB_is_cgb(gb) || gb->cgb_double_speed)`). */
static void test_wy_compares_the_line(gbt_ctx *t)
{
    unsigned m;

    for (m = 0; m < 3u; m++) {
        bench *b = bench_new(m == 2u ? 0u : m);

        wr(b, WY, 0u);
        wr(b, LCDC, 0x91u);
        b->gb->cgb.double_speed = (uint8_t)(m == 2u);
        run_to(b, 153u, 100u);
        wr(b, LCDC, 0xB1u);
        dots(b, 8u);
        GBT_CHECK(t, b->gb->ppu.ly_cmp_valid && b->gb->ppu.ly_cmp == 0u);
        GBT_CHECK(t, b->gb->ppu.wy_triggered == (m == 0u ? 0u : 1u));
        run_to(b, 0u, 8u);
        GBT_CHECK(t, b->gb->ppu.wy_triggered == 1u);
        bench_free(b);
    }
}

/* The dots from a WY write made directly on `dot` of line 50 to the
 * check it schedules. */
static unsigned wy_check_delay(unsigned dot, int ds)
{
    bench *b = bench_new(0u);
    unsigned n = 0;

    wr(b, WY, 200u);
    wr(b, LCDC, 0xB1u);
    b->gb->cgb.double_speed = (uint8_t)ds;
    run_to(b, 50u, dot);
    gb_ppu_write(b->gb, 0x4Au, 50u);
    while (!b->gb->ppu.wy_triggered && n < 9u) {
        dots(b, 1u);
        n++;
    }
    bench_free(b);
    return n;
}

/* The check a WY write schedules runs at the next dot that is 3 modulo
 * 4 on a CGB, at either speed. SameBoy's figures differ, `8 -
 * ((wy_check_modulo + 0) & 7)` in single speed and `+ 6` in double
 * (display.c:1542-1547), but its clock and its CPU's writes stand
 * elsewhere there, and frame by frame the check falls on the same dots:
 * with any other phase in double speed the "ds-window-lcdc5-3",
 * "ds-window-wy-3" and "ds-objects-window-lcdc5" sweeps differ from
 * SameBoy (tests/sameboy-compare/cgb.cmake). */
static void test_wy_check_phase(gbt_ctx *t)
{
    int ds;

    for (ds = 0; ds < 2; ds++) {
        GBT_CHECK(t, wy_check_delay(120u, ds) == 3u);
        GBT_CHECK(t, wy_check_delay(121u, ds) == 2u);
        GBT_CHECK(t, wy_check_delay(122u, ds) == 1u);
        GBT_CHECK(t, wy_check_delay(123u, ds) == 4u);
    }
}

/* A halted CGB samples IF at the start of the M-cycle and a DMG two
 * clocks into it (sm83_cpu.c:1625-1633: `if (gb->halted &&
 * !GB_is_cgb(gb) && !gb->just_halted) GB_advance_cycles(gb, 2)` before
 * the sample, and after it `GB_advance_cycles(gb, (GB_is_cgb(gb) ||
 * gb->just_halted) ? 4 : 2)`). The VBlank request comes one dot into
 * the cycle here, so only the DMG's cycle sees it. */
static void test_halt_samples_if(gbt_ctx *t)
{
    unsigned m;

    for (m = 0; m < 2u; m++) {
        bench *b = bench_new(m);
        uint8_t seen;

        wr(b, LCDC, 0x91u);
        run_to(b, 144u, 0u);
        wr(b, IF, 0x00u);
        while ((rd(b, IF) & 1u) == 0u)
            dots(b, 1u);
        run_to(b, 144u, b->gb->ppu.dot - 1u);
        wr(b, IF, 0x00u);
        seen = gb_cpu_cycle_halted(&b->gb->cpu);
        GBT_CHECK(t, (seen & 1u) == (m == 0u ? 0u : 1u));
        gb_bus_sync(b->gb);
        GBT_CHECK(t, (rd(b, IF) & 1u) == 1u);
        bench_free(b);
    }
}

/* Runs to `dot` of `line`, clears IF and writes `value` to `addr` as
 * the CPU does; whether the STAT interrupt was requested. */
static int write_requests(bench *b, unsigned line, unsigned dot, uint16_t addr,
                          uint8_t value)
{
    run_to(b, line, dot);
    wr(b, IF, 0x00u);
    gb_cpu_cycle_write(&b->gb->cpu, addr, value);
    gb_bus_sync(b->gb);
    return (rd(b, IF) & 2u) != 0u;
}

/* Whether a STAT write that sets the mode 2 select, made directly on
 * `dot` of `line` of model m, requests the STAT interrupt. */
static int mode2_requests_on(unsigned m, unsigned line, unsigned dot, int ds)
{
    bench *b = bench_new(m);
    int requested;

    wr(b, LCDC, 0x91u);
    b->gb->cgb.double_speed = (uint8_t)ds;
    run_to(b, line, dot);
    wr(b, IF, 0x00u);
    gb_ppu_write(b->gb, 0x41u, 0x20u);
    requested = (rd(b, IF) & 2u) != 0u;
    bench_free(b);
    return requested;
}

static int mode2_select_requests(unsigned line, unsigned dot, int ds)
{
    return mode2_requests_on(0u, line, dot, ds);
}

/* A line's mode 2 condition is up from its first dot, with no update of
 * the interrupt line: a STAT write that selects mode 2 there requests
 * the interrupt, a dot sooner it does not (display.c:2135-2139, `GB_SLEEP
 * (gb, display, 31, 2)` to the line's end, then `mode_for_interrupt =
 * 2`). Neither line 144 nor line 0 has it: the condition is set as lines
 * 0-142 end. Gambatte's m0enable/late_enable_1 reads it in single speed,
 * m2enable/lyc1_m2irq_late_lyc255_ds_1 in double speed. A DMG is as a
 * CGB in single speed: SameBoy's lines there ask no model. */
static void test_next_line_mode2(gbt_ctx *t)
{
    int ds;

    for (ds = 0; ds < 2; ds++) {
        GBT_CHECK(t, !mode2_select_requests(9u, 455u, ds));
        GBT_CHECK(t, mode2_select_requests(10u, 0u, ds));
        GBT_CHECK(t, mode2_select_requests(1u, 0u, ds));
        GBT_CHECK(t, !mode2_select_requests(144u, 0u, ds));
        GBT_CHECK(t, !mode2_select_requests(0u, 0u, ds));
    }
    GBT_CHECK(t, !mode2_requests_on(1u, 9u, 455u, 0));
    GBT_CHECK(t, mode2_requests_on(1u, 10u, 0u, 0));
    GBT_CHECK(t, !mode2_requests_on(1u, 144u, 0u, 0));
}

/* In single speed the mode 0 condition is up on the dot STAT first
 * reads mode 0, though the PPU only updates the interrupt line a dot
 * later: a STAT write there that selects mode 0 requests the interrupt
 * (display.c:2090-2092, `mode_for_interrupt = 0` with no update). In
 * double speed it rises with the update (:2100-2105). A DMG is as a CGB
 * in single speed. Gambatte's m0enable/lycdisable_ff41_2. */
static void test_mode0_condition(gbt_ctx *t)
{
    unsigned m;

    for (m = 0; m < 3u; m++) { /* the CGB-E, the DMG, the E's double speed */
        bench *b = bench_new(m == 1u ? 1u : 0u);

        wr(b, LCDC, 0x91u);
        b->gb->cgb.double_speed = m == 2u ? 1u : 0u;
        run_to(b, 9u, 100u);
        while (b->gb->ppu.mode == 3u)
            dots(b, 1u);
        wr(b, IF, 0x00u);
        gb_ppu_write(b->gb, 0x41u, 0x08u);
        GBT_CHECK(t, ((rd(b, IF) & 2u) != 0u) == (m != 2u));
        dots(b, 1u);
        GBT_CHECK(t, (rd(b, IF) & 2u) != 0u);
        bench_free(b);
    }
}

/* On a CGB WX = 166 starts the window on the line's last pixel. Its
 * mode 0 condition rises on the dot after, while the pixel still waits
 * for the window's first tile and STAT reads mode 3 (display.c:1921-1923,
 * 2037-2041, wx_166_interrupt_glitch); WX = 165 waits for the pixel.
 * Gambatte's window/m2int_wxA6_m0irq_2. */
static void test_wx_166_interrupt(gbt_ctx *t)
{
    unsigned wx, ds;

    for (ds = 0; ds < 2u; ds++) {
        for (wx = 165u; wx < 167u; wx++) {
            bench *b = bench_new(0u);

            wr(b, WX, (uint8_t)wx);
            wr(b, WY, 0x00u);
            wr(b, STAT, 0x08u);
            wr(b, LCDC, 0xB1u);
            b->gb->cgb.double_speed = (uint8_t)ds;
            run_to(b, 9u, 100u);
            wr(b, IF, 0x00u);
            while ((rd(b, IF) & 2u) == 0u)
                dots(b, 1u);
            GBT_CHECK(t, b->gb->ppu.dot == (wx == 166u ? 257u : 263u));
            GBT_CHECK(t, mode(b) == (wx == 166u ? 3u : 0u));
            bench_free(b);
        }
    }
}

/* An object fetched on that last pixel, at X = 167, holds the condition
 * back with the dot: the check comes after the object's fetch, as
 * SameBoy's does in the same loop (display.c:1942-2041), so the
 * interrupt waits for it and STAT reads mode 0 by then. */
static void test_wx_166_waits_for_the_object(gbt_ctx *t)
{
    unsigned ds;

    for (ds = 0; ds < 2u; ds++) {
        bench *b = bench_new(0u);

        wr(b, 0xFE00u, 9u + 16u);
        wr(b, 0xFE01u, 167u);
        wr(b, WX, 0xA6u);
        wr(b, WY, 0x00u);
        wr(b, STAT, 0x08u);
        wr(b, LCDC, 0xB3u);
        b->gb->cgb.double_speed = (uint8_t)ds;
        run_to(b, 9u, 100u);
        wr(b, IF, 0x00u);
        while ((rd(b, IF) & 2u) == 0u)
            dots(b, 1u);
        GBT_CHECK(t, b->gb->ppu.dot == 274u && mode(b) == 0u);
        bench_free(b);
    }
}

/* H5 (docs/HACKS.md): in double speed a STAT write with the mode 2
 * select set, a dot after the scan starts, still requests the mode 2
 * interrupt, though the scan's first dot dropped the condition (SameBoy
 * memory.c:1568-1577, "Annoying edge timing case": display_state 8,
 * oam_search_index 0, display_cycles 0). Not a dot later, not in single
 * speed, and never with no hacks. */
static void test_stat_write_as_the_scan_starts(gbt_ctx *t)
{
#ifdef GB_HACKS
    GBT_CHECK(t, mode2_select_requests(10u, 5u, 1));
#else
    GBT_CHECK(t, !mode2_select_requests(10u, 5u, 1));
#endif
    GBT_CHECK(t, !mode2_select_requests(10u, 6u, 1));
    GBT_CHECK(t, !mode2_select_requests(10u, 5u, 0));
    GBT_CHECK(t, !mode2_select_requests(150u, 5u, 1)); /* no scan */
}

/* H5 again: half a dot sooner, with the dot's second tick still to come,
 * SameBoy's display_cycles is -1, not 0, and the case is not met.
 * Gambatte's m2enable/late_enable_ds_lcdoffset1_2. */
static void test_stat_write_half_a_dot_sooner(gbt_ctx *t)
{
    bench *b = bench_new(0u);

    wr(b, LCDC, 0x91u);
    b->gb->cgb.double_speed = 1u;
    run_to(b, 10u, 4u);
    wr(b, IF, 0x00u);
    gb_ppu_advance(b->gb, 1u);
    GBT_CHECK(t, b->gb->ppu.dot == 5u && b->gb->ppu.half_dot == 1u);
    gb_ppu_write(b->gb, 0x41u, 0x20u);
    GBT_CHECK(t, (rd(b, IF) & 2u) == 0u);
    bench_free(b);
}

/* Whether a LYC write of `value`, made directly on `dot` of `line` with
 * only the comparison selected, requests the STAT interrupt. */
static int lyc_requests(unsigned m, unsigned line, unsigned dot, int ds,
                        uint8_t value)
{
    bench *b = bench_new(m);
    int requested;

    wr(b, STAT, 0x40u);
    wr(b, LCDC, 0x91u);
    b->gb->cgb.double_speed = (uint8_t)ds;
    run_to(b, line, dot);
    wr(b, IF, 0x00u);
    gb_ppu_write(b->gb, 0x45u, value);
    requested = (rd(b, IF) & 2u) != 0u;
    bench_free(b);
    return requested;
}

/* H4 (docs/HACKS.md): on a CGB a LYC write in a line's first two dots
 * evaluates nothing (memory.c:1474-1491, display_state 35, the wait of 2
 * dots at display.c:1770); on the third, state 6, it is seen against the
 * last line again, and from the dot LY changes the comparator sees no
 * line. A DMG has no such case. Gambatte's
 * lycEnable/ff45_enable_weirdpoint_2. */
static void test_lyc_write_as_the_line_starts(gbt_ctx *t)
{
    int ds;

    for (ds = 0; ds < 2; ds++) {
        GBT_CHECK(t, lyc_requests(0u, 9u, 455u, ds, 9u));
#ifdef GB_HACKS
        GBT_CHECK(t, !lyc_requests(0u, 10u, 0u, ds, 9u));
        GBT_CHECK(t, !lyc_requests(0u, 10u, 1u, ds, 9u));
#else
        GBT_CHECK(t, lyc_requests(0u, 10u, 0u, ds, 9u));
        GBT_CHECK(t, lyc_requests(0u, 10u, 1u, ds, 9u));
#endif
        GBT_CHECK(t, lyc_requests(0u, 10u, 2u, ds, 9u));
        GBT_CHECK(t, !lyc_requests(0u, 10u, 3u, ds, 9u));
    }
    GBT_CHECK(t, lyc_requests(1u, 10u, 0u, 0, 9u));
    GBT_CHECK(t, lyc_requests(1u, 10u, 1u, 0, 9u));
}

/* Line 153's gap, dots 8-11, with LY already 0: the comparator sees no
 * line on every CGB and in both speeds, as on a DMG, so a LYC write
 * there raises nothing, neither for 153 nor for 0; where bit 2 is kept
 * through it, that is the D's, the E's and double speed's own rule
 * (stat_update). SameBoy holds 153 there and leaves the write out
 * (memory.c:1481, display_state 16). Gambatte's
 * lycEnable/lyc153_late_ff45_enable_ds_6. */
static void test_line_153_gap(gbt_ctx *t)
{
    unsigned m, dot;
    int ds;

    for (m = 0; m < 3u; m++) {
        for (ds = 0; ds < (m == 1u ? 1 : 2); ds++) {
            for (dot = 8u; dot < 12u; dot++) {
                GBT_CHECK(t, !lyc_requests(m, 153u, dot, ds, 153u));
                GBT_CHECK(t, !lyc_requests(m, 153u, dot, ds, 0u));
            }
            GBT_CHECK(t, lyc_requests(m, 153u, 7u, ds, 153u));
            GBT_CHECK(t, lyc_requests(m, 153u, 12u, ds, 0u));
        }
    }
}

/* H5's update stands in for the write's own (SameBoy's `else`,
 * memory.c:1577-1579), so the interrupt line it raised stays up until
 * the PPU's next update, as mode 3 starts: a source that rises during
 * the scan requests nothing more. Here LY = LYC, selected two dots
 * later. With no hacks the first write raises nothing and the second
 * requests (review of PR #283, B1). */
static void test_stat_write_keeps_the_line_up(gbt_ctx *t)
{
    bench *b = bench_new(0u);

    wr(b, LCDC, 0x91u);
    wr(b, LYC, 10u);
    b->gb->cgb.double_speed = 1u;
    run_to(b, 10u, 5u);
    gb_ppu_write(b->gb, 0x41u, 0x20u);
    wr(b, IF, 0x00u);
    dots(b, 2u);
    gb_ppu_write(b->gb, 0x41u, 0x60u);
#ifdef GB_HACKS
    GBT_CHECK(t, (rd(b, IF) & 2u) == 0u);
#else
    GBT_CHECK(t, (rd(b, IF) & 2u) != 0u);
#endif
    bench_free(b);
}

/* The comparator sees line 9 until LY changes on line 10. The last dot
 * of line 10 a write cycle may start on and still raise the STAT
 * interrupt through the comparison with 9: after it, the write lands
 * when the comparator has left the line. `stat` picks the write: STAT's
 * bit 6 with LYC already 9, or LYC with the bit already set. The cycle
 * starts are swept from line 9's dot 452, the result counted from it. */
static unsigned last_lyc_request(unsigned m, int stat)
{
    unsigned k, last = 99u;

    for (k = 0u; k < 12u; k++) {
        bench *b = bench_new(m);
        unsigned line = k < 4u ? 9u : 10u;
        unsigned dot = k < 4u ? 452u + k : k - 4u;

        wr(b, LCDC, 0x91u);
        wr(b, stat ? LYC : STAT, stat ? 9u : 0x40u);
        if (write_requests(b, line, dot, stat ? STAT : LYC, stat ? 0x40u : 9u))
            last = k;
        bench_free(b);
    }
    return last;
}

/* Where a write lands inside its M-cycle. A CGB's LYC write lands a
 * clock after a DMG's (sm83_cpu.c:34, cgb_conflict_map: LYC is
 * GB_CONFLICT_WRITE_CPU, `GB_advance_cycles(gb, gb->pending_cycles +
 * 1)`, :143-147; the DMG's is GB_CONFLICT_READ_OLD, :58). A CGB's STAT
 * write lands its bit 6 a clock after the others, at the same clock as
 * LYC (GB_CONFLICT_STAT_CGB, :168-178: the old bit 6 is written
 * first); it reaches a dot further than the LYC write, the dot LY
 * changes on, where the comparator sees no line and a CGB keeps the bit
 * of line 9 (display.c:532). The last one of LYC lands past the 2 dots
 * of H4 (test_lyc_write_as_the_line_starts). It never passes through $FF, which
 * on a DMG requests the interrupt in mode 0 with no source enabled
 * (GB_CONFLICT_STAT_DMG, :150-166). */
static void test_write_landings(gbt_ctx *t)
{
    unsigned m;

    /* counted from line 9's dot 452: 4 is line 10's dot 0 */
    GBT_CHECK(t, last_lyc_request(1u, 0) == 6u);
    GBT_CHECK(t, last_lyc_request(0u, 1) == 6u);
    GBT_CHECK(t, last_lyc_request(0u, 0) == 5u);
    for (m = 0; m < 2u; m++) {
        bench *b = bench_new(m);

        wr(b, LCDC, 0x91u);
        GBT_CHECK(t, write_requests(b, 9u, 300u, STAT, 0x00u) == (m == 1u));
        bench_free(b);
    }
}

/* The CGB-C's family on the line (docs/research/phase-15.md, step 17),
 * against the D and E above, each the `model <= GB_MODEL_CGB_C` side of
 * SameBoy's choice:
 *   - while the comparator sees no line, single speed clears STAT's bit 2
 *     as a DMG does, and double speed keeps it (display.c:532);
 *   - line 153 in single speed is the DMG's: LY reads 0 from dot 6 with
 *     the comparator on 153 for two dots, then on nothing, then 0 from
 *     dot 12; in double speed LY reads 153 to dot 8 and the comparator
 *     sees 153 from dot 6 to dot 12 (:2222-2232);
 *   - OAM reads are free on mode 0's first dot (:2093), and in double
 *     speed on the dot LY changes (:1775). */
static void test_cgb_c_line(gbt_ctx *t)
{
    unsigned ds, lyc, dot;

    for (ds = 0; ds < 2u; ds++) {
        bench *b = bench_new(CGB_C);

        b->gb->cgb.double_speed = (uint8_t)ds;
        wr(b, LYC, 8u);
        wr(b, LCDC, 0x91u);
        run_to(b, 8u, 100u);
        GBT_CHECK(t, (rd(b, STAT) & 4u) != 0u);
        run_to(b, 9u, 3u);
        GBT_CHECK(t, b->gb->ppu.ly_cmp_valid == 0u);
        GBT_CHECK(t, ((rd(b, STAT) & 4u) != 0u) == (ds != 0u));
        GBT_CHECK(t, (locks(b) & OAM_R) == (ds ? 0u : OAM_R));
        if (!ds) {
            run_to(b, 9u, 84u);
            run_to_mode0(b);
            GBT_CHECK(t, locks(b) == 0u);
        }
        bench_free(b);
        for (lyc = 0; lyc < 2u; lyc++) {
            unsigned zero = ds ? 8u : 7u; /* ly_as_it_changes */

            b = bench_new(CGB_C);
            b->gb->cgb.double_speed = (uint8_t)ds;
            wr(b, LYC, lyc == 0u ? 153u : 0u);
            wr(b, LCDC, 0x91u);
            run_to(b, 153u, 0u);
            for (dot = 0; dot < 16u; dot++) {
                unsigned ly = dot < 3u ? 152u : dot < zero ? 153u : 0u;
                int on153 = dot >= 6u && dot < (ds ? 12u : 8u);
                int set = lyc != 0u ? dot >= 12u : on153;
                unsigned bit = (rd(b, STAT) >> 2) & 1u;

                GBT_CHECK(t, rd(b, LY) == ly);
                /* Single speed clears the bit while the comparator sees
                 * no line; double speed keeps 0's, set at line 0. */
                if (!(ds && lyc != 0u && dot < 6u))
                    GBT_CHECK(t, bit == (set ? 1u : 0u));
                dots(b, 1u);
            }
            bench_free(b);
        }
    }
}

/* Turns the LCD off and on again `dots_later` dots after dot 5 of line
 * `line`, and runs to the end of the frame the panel does not show.
 * Returns whether it repeats the picture before. */
static int repeats_after(bench *b, unsigned line, unsigned dots_later)
{
    run_to(b, line, 5u);
    dots(b, dots_later);
    wr(b, LCDC, 0x11u);
    wr(b, LCDC, 0x91u);
    run_to(b, 144u, 5u);
    return gb_frame_repeated(b->gb);
}

/* A CGB keeps its picture through the frame after the LCD turns on if the
 * LCD went off and on in VBlank: that frame's VBlank comes within 144
 * lines and 1,820 clocks of the last start of a line from 144 to 152, 2,991
 * on the AGB (display.c:211-218, 2204-2212). A DMG goes blank whenever it is.
 */
static void test_repeated_frame(gbt_ctx *t)
{
    static const struct {
        gb_model model;
        uint8_t flag;
    } on[] = {{GB_MODEL_CGB_E, 0x80u}, {GB_MODEL_CGB_E, 0x00u},
              {GB_MODEL_CGB_D, 0x80u}, {GB_MODEL_CGB_C, 0x80u},
              {GB_MODEL_CGB_B, 0x80u}, {GB_MODEL_CGB_A, 0x80u},
              {GB_MODEL_CGB_0, 0x80u}, {GB_MODEL_AGB_A, 0x80u},
              {GB_MODEL_DMG_B, 0x80u}};
    static const struct {
        gb_model model;
        unsigned last;
    } edge[] = {{GB_MODEL_CGB_E, 1821u},
                {GB_MODEL_CGB_0, 1821u},
                {GB_MODEL_AGB_A, 2992u}};
    unsigned m, d;

    for (m = 0; m < GBT_COUNT(on); m++) {
        bench *b = bench_new_flag(on[m].model, on[m].flag);
        int cgb = gb_is_cgb(b->gb);

        wr(b, LCDC, 0x91u);
        run_to(b, 144u, 5u);
        GBT_CHECK(t, !gb_frame_repeated(b->gb)); /* off for long */
        run_to(b, 144u, 5u);
        GBT_CHECK(t, !gb_frame_repeated(b->gb)); /* an ordinary frame */
        GBT_CHECK(t, repeats_after(b, 144u, 0u) == cgb);
        GBT_CHECK(t, b->screen[0] != (gb_pixel)0u); /* blank all the same */
        GBT_CHECK(t, repeats_after(b, 150u, 0u) == cgb);
        GBT_CHECK(t, repeats_after(b, 152u, 0u) == cgb);
        GBT_CHECK(t, repeats_after(b, 152u, 3u * 456u) == cgb);
        GBT_CHECK(t, !repeats_after(b, 100u, 0u)); /* not in VBlank */
        /* More than ten lines after VBlank the write that turns the LCD on
         * hands over a frame of its own, which is no VBlank's and never a
         * repeat (GB_VBLANK_TYPE_ARTIFICIAL, memory.c:1519-1524); the next
         * one is. */
        run_to(b, 152u, 5u);
        dots(b, 3u * 456u);
        wr(b, LCDC, 0x11u);
        wr(b, LCDC, 0x91u);
        GBT_CHECK(t, b->gb->ppu.clocks_since_vblank < 456u);
        GBT_CHECK(t, !gb_frame_repeated(b->gb));
        run_to(b, 144u, 5u);
        GBT_CHECK(t, gb_frame_repeated(b->gb) == cgb);
        run_to(b, 144u, 5u);
        GBT_CHECK(t, !gb_frame_repeated(b->gb));
        bench_free(b);
    }
    /* Four lines after line 152's dot 5 the LCD still comes back in time,
     * and a clock later than 1,821 it does not: the first line is some
     * dots shorter, so this is a little over the 1,820. The AGB's is as
     * much over its 2,991, past the ten lines after which the LCD's return
     * hands over a frame of its own. */
    for (m = 0; m < GBT_COUNT(edge); m++) {
        unsigned last = 0u;

        for (d = edge[m].last - 100u; d < edge[m].last + 100u; d++) {
            bench *b = bench_new_flag(edge[m].model, 0x80u);

            wr(b, LCDC, 0x91u);
            run_to(b, 144u, 5u);
            run_to(b, 144u, 5u);
            if (repeats_after(b, 152u, d)) {
                GBT_CHECK(t, last == 0u || last == d - 1u);
                last = d;
            }
            bench_free(b);
        }
        GBT_CHECK(t, last == edge[m].last);
    }
}

/* The count crosses a state saved between the VBlank and the LCD's
 * return, and a frame's answer does not outlive a load. Saved with the LCD
 * off for 2,400 clocks from line 152, the picture is still the AGB's to
 * repeat and no longer a CGB's. */
static void check_repeat_state(gbt_ctx *t, gb_model model, unsigned wait,
                               int repeats)
{
    bench *b = bench_new_flag(model, 0x80u), *c = bench_new_flag(model, 0x80u);
    size_t size = gb_state_size(b->gb);
    uint8_t *state = malloc(size);

    if (state == NULL)
        abort();
    wr(b, LCDC, 0x91u);
    run_to(b, 144u, 5u);
    run_to(b, 152u, 5u);
    wr(b, LCDC, wait > 456u ? 0x11u : 0x91u);
    dots(b, wait);
    GBT_CHECK(t, gb_save_state(b->gb, state, size) == GB_OK);
    GBT_CHECK(t, gb_load_state(c->gb, state, size) == GB_OK);
    wr(c, LCDC, 0x11u);
    wr(c, LCDC, 0x91u);
    run_to(c, 144u, 5u);
    GBT_CHECK(t, gb_frame_repeated(c->gb) == repeats);
    gb_reset(c->gb);
    GBT_CHECK(t, !gb_frame_repeated(c->gb));
    GBT_CHECK(t, gb_load_state(c->gb, state, size) == GB_OK);
    GBT_CHECK(t, !gb_frame_repeated(c->gb));
    free(state);
    bench_free(b);
    bench_free(c);
}

/* What a state keeps of a count `since`: itself, up to the model's most. */
static uint32_t kept_count(gb_model model, uint32_t since)
{
    bench *b = bench_new_flag(model, 0x80u);
    size_t size = gb_state_size(b->gb);
    uint8_t *state = malloc(size);
    gb_ppu *p = &b->gb->ppu;

    if (state == NULL)
        abort();
    p->vblank_line_clocks = since - p->clocks_since_vblank;
    if (gb_save_state(b->gb, state, size) != GB_OK
        || gb_load_state(b->gb, state, size) != GB_OK)
        abort();
    since = p->vblank_line_clocks + p->clocks_since_vblank;
    free(state);
    bench_free(b);
    return since;
}

static void test_repeated_frame_state(gbt_ctx *t)
{
    const uint32_t cgb = 144u * 456u + 1820u, agb = 144u * 456u + 2991u;

    GBT_CHECK(t, kept_count(GB_MODEL_CGB_E, cgb - 1u) == cgb - 1u);
    GBT_CHECK(t, kept_count(GB_MODEL_CGB_E, agb) == cgb);
    GBT_CHECK(t, kept_count(GB_MODEL_AGB_A, agb - 1u) == agb - 1u);
    GBT_CHECK(t, kept_count(GB_MODEL_AGB_A, agb + 9u) == agb);
    check_repeat_state(t, GB_MODEL_CGB_E, 200u, 1);
    check_repeat_state(t, GB_MODEL_CGB_E, 2400u, 0);
    check_repeat_state(t, GB_MODEL_AGB_A, 200u, 1);
    check_repeat_state(t, GB_MODEL_AGB_A, 2400u, 1);
}

/* LY read as it changes, the AND of the two lines on a CGB, which SameBoy
 * does not give (docboy, ppu.cpp, generate_ly_update_table; Gambatte,
 * video.h, getLyReg): on dot 2, and on the CGB-C and older in single speed
 * on dot 1 too, where they also hold line 153 through dot 6 (AGE's
 * lcd-align-ly-cgbE and -cgbBC). Line 144 follows 143, $90 and $8F, so
 * $80. A DMG reads one line or the other. */
static void test_ly_as_it_changes(gbt_ctx *t)
{
    static const uint8_t lines[] = {1u,   2u,   3u,   8u,   16u,  127u,
                                    128u, 143u, 144u, 145u, 152u, 153u};
    static const gb_model kinds[] = {
        GB_MODEL_DMG_B, GB_MODEL_CGB_E, GB_MODEL_CGB_D, GB_MODEL_CGB_C,
        GB_MODEL_CGB_B, GB_MODEL_CGB_A, GB_MODEL_CGB_0};
    unsigned m, ds, i;

    for (m = 0; m < GBT_COUNT(kinds); m++) {
        for (ds = 0; ds < (m == 0u ? 1u : 2u); ds++) {
            bench *b = bench_new_flag(kinds[m], 0x80u);
            int early = m >= 3u && ds == 0u;

            b->gb->cgb.double_speed = (uint8_t)ds;
            wr(b, LCDC, 0x91u);
            for (i = 0; i < GBT_COUNT(lines); i++) {
                unsigned line = lines[i], was = line - 1u;

                run_to(b, line, 0u);
                GBT_CHECK(t, rd(b, LY) == was);
                dots(b, 1u);
                GBT_CHECK(t, rd(b, LY) == (early ? (line & was) : was));
                dots(b, 1u);
                GBT_CHECK(t, rd(b, LY)
                                 == (m != 0u        ? (line & was)
                                     : line >= 144u ? line
                                                    : was));
                dots(b, 1u);
                GBT_CHECK(t, rd(b, LY) == line);
            }
            run_to(b, 153u, 5u);
            GBT_CHECK(t, rd(b, LY) == 153u);
            dots(b, 1u);
            GBT_CHECK(t, rd(b, LY) == (m == 0u ? 0u : 153u));
            dots(b, 1u);
            GBT_CHECK(t, rd(b, LY) == (m == 0u || early ? 0u : 153u));
            dots(b, 1u);
            GBT_CHECK(t, rd(b, LY) == 0u);
            run_to(b, 0u, 1u); /* from 153's 0, nothing changes */
            GBT_CHECK(t, rd(b, LY) == 0u);
            dots(b, 1u);
            GBT_CHECK(t, rd(b, LY) == 0u);
            wr(b, LCDC, 0x11u);
            bench_free(b);
        }
    }
}

/* The first dot, counted from line 143's dot 448, on which a write cycle
 * that clears LCDC.7 starts too late to stop line 144's VBlank request;
 * 99 if every one stops it. The LCD is off when the cycle ends
 * either way. */
static unsigned first_vblank_through_lcd_off(gbt_ctx *t, gb_model model, int ds,
                                             uint8_t value)
{
    unsigned k, first = 99u;

    for (k = 0u; k < 16u; k++) {
        bench *b = bench_new_flag(model, 0x80u);
        uint64_t tick;

        wr(b, LCDC, 0x91u);
        b->gb->cgb.double_speed = (uint8_t)ds;
        run_to(b, 143u, 300u);
        wr(b, IF, 0x00u);
        run_to(b, k < 8u ? 143u : 144u, (448u + k) % 456u);
        gb_bus_sync(b->gb);
        tick = b->gb->ppu_tick;
        gb_cpu_cycle_write(&b->gb->cpu, LCDC, value);
        gb_bus_sync(b->gb);
        if ((rd(b, IF) & 1u) != 0u && first == 99u)
            first = k;
        /* the M-cycle is 4 T-cycles long all the same */
        GBT_CHECK(t, b->gb->ppu_tick - tick == 4u * GB_TICKS_PER_T(b->gb));
        GBT_CHECK(t, rd(b, LCDC) == value);
        GBT_CHECK(t, rd(b, LY) == 0u && mode(b) == 0u);
        bench_free(b);
    }
    return first;
}

/* An AGB in compatibility mode draws line 10 dark and turns the LCD off
 * with `value` in the middle of it: the dark pixels the line got. */
static unsigned dark_pixels_to_lcd_off(uint8_t value)
{
    bench *b = bench_new_flag(GB_MODEL_AGB_A, 0x00u);
    const gb_pixel *row = &b->screen[10u * GB_SCREEN_WIDTH];
    unsigned addr, x, dark = 0u;

    for (addr = 0x8000u; addr < 0x9800u; addr++)
        wr(b, (uint16_t)addr, 0xFFu);
    wr(b, 0xFF47u, 0xFCu); /* BGP: colour 3 dark, colour 0 white */
    wr(b, LCDC, 0x91u);
    run_to(b, 144u, 5u);
    run_to(b, 144u, 5u); /* a frame that is shown */
    memset(b->screen, 0, sizeof b->screen);
    run_to(b, 10u, 150u);
    gb_cpu_cycle_write(&b->gb->cpu, LCDC, value);
    gb_bus_sync(b->gb);
    for (x = 0u; x < GB_SCREEN_WIDTH; x++)
        dark += row[x] == row[0] ? 1u : 0u;
    bench_free(b);
    return dark;
}

/* An AGB's LCD stays on for half an M-cycle after LCDC.7 is cleared in
 * single speed: the clear lands 2 T-cycles, 2 dots, into the write's
 * M-cycle, where a CGB's lands as it starts (GB_CONFLICT_LCDC_CGB,
 * sm83_cpu.c:271-281), so an interrupt the PPU raises in those T-cycles
 * still reaches IF. A GBA's and a GBA SP's dumps of AntonioND's
 * gbc-hw-tests, vbl_mode1_lcdoff_dmg_mode and _gbc_mode, ask for at least
 * 2 T-cycles there (TCAGBD, 8.2; docs/research/phase-16.md, M9, "Step 8
 * as built"). In double speed no dump asks for a delay, and the clear
 * lands as a CGB's does, with the second step of
 * GB_CONFLICT_LCDC_CGB_DOUBLE (:288-295). SameBoy's AGB turns the LCD off
 * as its CGBs do in both. */
static void test_agb_lcd_off_lands_late(gbt_ctx *t)
{
    unsigned ds, k;

    /* $01 changes bit 4 too, whose landing takes a T-cycle of its own
     * (write_land.c): the clear still lands 2 T-cycles in. */
    for (ds = 0u; ds < 4u; ds++) {
        uint8_t value = ds < 2u ? 0x11u : 0x01u;
        int fast = (int)(ds & 1u);
        unsigned cgb =
            first_vblank_through_lcd_off(t, GB_MODEL_CGB_E, fast, value);
        unsigned agb =
            first_vblank_through_lcd_off(t, GB_MODEL_AGB_A, fast, value);

        GBT_CHECK(t, cgb != 99u && cgb >= 2u);
        GBT_CHECK(t, agb == cgb - (fast ? 0u : 2u));
    }
    /* The other bits land where a CGB's do: with LCDC.0 cleared in the
     * same write, in compatibility mode, the background is blank for the
     * 2 dots the LCD stays on. */
    GBT_CHECK(t, dark_pixels_to_lcd_off(0x11u)
                     == dark_pixels_to_lcd_off(0x10u) + 2u);
    /* Only the clear: the write that turns the LCD on starts the PPU on
     * the same dot as a CGB-E's. */
    for (ds = 0u; ds < 2u; ds++) {
        bench *cgb = bench_new_flag(GB_MODEL_CGB_E, 0x80u);
        bench *agb = bench_new_flag(GB_MODEL_AGB_A, 0x80u);

        cgb->gb->cgb.double_speed = agb->gb->cgb.double_speed = (uint8_t)ds;
        gb_cpu_cycle_write(&cgb->gb->cpu, LCDC, 0x91u);
        gb_cpu_cycle_write(&agb->gb->cpu, LCDC, 0x91u);
        gb_bus_sync(cgb->gb);
        gb_bus_sync(agb->gb);
        GBT_CHECK(t, agb->gb->ppu.dot == cgb->gb->ppu.dot);
        bench_free(cgb);
        bench_free(agb);
    }
    /* Nor a write that leaves bit 7 as it is, which lands once: a second
     * landing would schedule the WY check again, or turn on for those
     * T-cycles an LCD that is off. */
    for (k = 0u; k < 5u; k++) {
        bench *cgb = bench_new_flag(GB_MODEL_CGB_E, 0x80u);
        bench *agb = bench_new_flag(GB_MODEL_AGB_A, 0x80u);
        bench *both[2];
        unsigned i;

        both[0] = cgb;
        both[1] = agb;
        for (i = 0u; i < 2u; i++) {
            wr(both[i], WY, 200u);
            if (k < 4u) {
                wr(both[i], LCDC, 0x91u);
                run_to(both[i], 10u, 100u + k);
            }
            gb_cpu_cycle_write(&both[i]->gb->cpu, LCDC, k < 4u ? 0xB1u : 0x11u);
            gb_bus_sync(both[i]->gb);
        }
        GBT_CHECK(t, agb->gb->ppu.wy_check_in == cgb->gb->ppu.wy_check_in);
        GBT_CHECK(t, agb->gb->ppu.frame_hidden == cgb->gb->ppu.frame_hidden);
        bench_free(cgb);
        bench_free(agb);
    }
}

int main(void)
{
    static const gbt_case cases[] = {
        {"locks", test_locks},
        {"first_line_locks", test_first_line_locks},
        {"mode_at_line_0", test_mode_at_line_0},
        {"lyc_bit_kept", test_lyc_bit_kept},
        {"line_153", test_line_153},
        {"palette_lock", test_palette_lock},
        {"wx_glitch", test_wx_glitch},
        {"wx_glitch_span", test_wx_glitch_span},
        {"wy_compares_the_line", test_wy_compares_the_line},
        {"wy_check_phase", test_wy_check_phase},
        {"halt_samples_if", test_halt_samples_if},
        {"write_landings", test_write_landings},
        {"next_line_mode2", test_next_line_mode2},
        {"mode0_condition", test_mode0_condition},
        {"wx_166_interrupt", test_wx_166_interrupt},
        {"wx_166_waits_for_the_object", test_wx_166_waits_for_the_object},
        {"stat_write_half_a_dot_sooner", test_stat_write_half_a_dot_sooner},
        {"lyc_write_as_the_line_starts", test_lyc_write_as_the_line_starts},
        {"line_153_gap", test_line_153_gap},
        {"stat_write_as_the_scan_starts", test_stat_write_as_the_scan_starts},
        {"stat_write_keeps_the_line_up", test_stat_write_keeps_the_line_up},
        {"cgb_c_line", test_cgb_c_line},
        {"repeated_frame", test_repeated_frame},
        {"ly_as_it_changes", test_ly_as_it_changes},
        {"repeated_frame_state", test_repeated_frame_state},
        {"agb_lcd_off_lands_late", test_agb_lcd_off_lands_late},
    };

    return gbt_run(cases, GBT_COUNT(cases));
}
