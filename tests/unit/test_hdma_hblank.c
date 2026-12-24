/*
 * The CGB's VRAM DMA, its HBlank transfer (docs/research/phase-15.md,
 * M10, step 10; Pan Docs, "LCD VRAM DMA Transfers"). Every expected value
 * is SameBoy's (Core/ at commit ea667ad7): a block of 16 bytes starts 2
 * dots after STAT reads mode 0 at the end of a visible line's mode 3,
 * unless the CPU is halted or stopped (display.c:2113-2117); HDMA5 armed
 * while STAT reads mode 0 starts one at once, but on the dot before mode
 * 2 (memory.c:1740-1742); turning the LCD off outside mode 0 starts one
 * (display.c:569-571); and a wake in mode 0 starts one if HALT or STOP
 * came outside mode 0 (sm83_cpu.c:364, 373-375, 1051, 1645-1658). The
 * block runs after the next opcode's fetch and holds the CPU 9 M-cycles
 * (memory.c:1919-1983).
 *
 * Each case starts a CGB-E from the boot ROM's handoff, the LCD on, on a
 * cartridge of NOPs that jumps back to $0100, with HALT at $4000 and
 * STOP at $5000, and reads the PPU's place after a sync.
 */
#include "core.h"

#include <stdlib.h>
#include <string.h>

#include "gbt.h"

#define ROM_SIZE   0x8000u
#define BLOCK_STEP (4u + 36u) /* a NOP and the block after its fetch */
#define DOT_LY     3u         /* ppu.c: the dot before mode 2 */

typedef struct bench {
    gb_core_t *gb;
    uint8_t rom[ROM_SIZE];
    gb_pixel screen[GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT];
} bench;

static gb_model bench_model = GB_MODEL_CGB_E;

static bench *bench_new(void)
{
    bench *b = calloc(1, sizeof *b);
    void *memory = malloc(gb_core_size());
    unsigned i;

    if (b == NULL || memory == NULL)
        abort();
    b->rom[0x0143u] = 0x80u; /* the CGB flag, run as ADD A,B */
    b->rom[0x3FFDu] = 0xC3u; /* JP $0100 */
    b->rom[0x3FFFu] = 0x01u;
    b->rom[0x4000u] = 0x76u; /* HALT */
    b->rom[0x5000u] = 0x10u; /* STOP */
    if (gb_init(memory, gb_core_size(), bench_model, &b->gb) != GB_OK
        || gb_load_rom(b->gb, b->rom, sizeof b->rom) != GB_OK)
        abort();
    gb_reset(b->gb);
    gb_set_framebuffer(b->gb, b->screen);
    for (i = 0; i < 0x1000u; i++)
        b->gb->wram[i] = (uint8_t)(i * 7u + 1u); /* the source, $C000 */
    memset(b->gb->vram, 0x00, 0x4000u);
    memset(b->gb->oam, 0x00, sizeof b->gb->oam);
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
    gb_bus_sync(b->gb);
    gb_bus_write(b->gb, addr, value);
}

static unsigned stat_mode(bench *b)
{
    gb_bus_sync(b->gb);
    return rd(b, 0xFF41u) & 3u;
}

/* Steps until the PPU is on `line` and STAT reads `mode`; for mode 0,
 * the one after mode 3, not the line's first dots. */
static void run_to(bench *b, unsigned line, unsigned mode)
{
    unsigned n;

    for (n = 0; n < 200000u; n++) {
        if (stat_mode(b) == mode && b->gb->ppu.line == line
            && (mode != 0u || b->gb->ppu.dot > 80u))
            return;
        gb_step(b->gb);
    }
    abort();
}

/* Sets the addresses, source $C000 + src and destination $8000 + dest,
 * and writes HDMA5. */
static void arm(bench *b, unsigned src, unsigned dest, uint8_t hdma5)
{
    wr(b, 0xFF51u, (uint8_t)(0xC0u + (src >> 8)));
    wr(b, 0xFF52u, (uint8_t)src);
    wr(b, 0xFF53u, (uint8_t)(dest >> 8));
    wr(b, 0xFF54u, (uint8_t)dest);
    wr(b, 0xFF55u, hdma5);
}

/* The bytes of VRAM, bank 0, from `dest` on that hold the source's from
 * `src` on: the transfer's progress. */
static unsigned copied(const bench *b, unsigned src, unsigned dest)
{
    unsigned n = 0;

    while (n < 0x800u && b->gb->vram[dest + n] == b->gb->wram[src + n])
        n++;
    return n;
}

/* Steps until `line` ends: how many steps ran a block. */
static unsigned blocks_until(bench *b, unsigned line)
{
    unsigned blocks = 0, n;

    for (n = 0; n < 200000u; n++) {
        uint32_t clocks;

        gb_bus_sync(b->gb);
        if (b->gb->ppu.line == line)
            return blocks;
        clocks = gb_step(b->gb);
        if (clocks == BLOCK_STEP)
            blocks++;
        else if (clocks != 4u)
            abort();
    }
    abort();
}

/* Armed in mode 2 with three blocks, each of the next three HBlanks
 * copies one, in mode 0, HDMA5 reading the blocks left minus one with
 * bit 7 clear, and $FF once the last has run. The transfer then is over:
 * the next lines copy nothing. */
static void test_block_each_hblank(gbt_ctx *t)
{
    bench *b = bench_new();
    unsigned i;

    run_to(b, 10u, 2u);
    arm(b, 0x000u, 0x000u, 0x82u);
    GBT_CHECK(t, rd(b, 0xFF55u) == 0x02u && !b->gb->dma.hdma.on);
    for (i = 0; i < 3u; i++) {
        GBT_CHECK(t, blocks_until(b, 11u + i) == 1u);
        GBT_CHECK(t, copied(b, 0u, 0u) == 16u * (i + 1u));
        GBT_CHECK(t, rd(b, 0xFF55u) == (i == 2u ? 0xFFu : 1u - i));
    }
    GBT_CHECK(t, blocks_until(b, 20u) == 0u);
    GBT_CHECK(t, !b->gb->dma.hdma.on_hblank);
    bench_free(b);
}

/* The block follows the first fetch at or after the second dot of
 * STAT's mode 0, 3 dots after mode 3's last (hblank_dot): SCX moves the
 * end of mode 3 a dot at a time under the CPU's M-cycles, so over eight
 * values the fetch is 0, 1, 2 and 3 dots past that dot, and never
 * before it. */
static void test_block_dot(gbt_ctx *t)
{
    unsigned scx, seen = 0u;

    for (scx = 0; scx < 8u; scx++) {
        bench *b = bench_new();
        unsigned n, late = 99u;

        wr(b, 0xFF43u, (uint8_t)scx);
        run_to(b, 10u, 2u);
        arm(b, 0x000u, 0x000u, 0x80u);
        for (n = 0; n < 200u && late == 99u; n++) {
            unsigned dot;

            gb_bus_sync(b->gb);
            dot = b->gb->ppu.dot;
            if (gb_step(b->gb) == BLOCK_STEP)
                late = dot - (b->gb->ppu.hblank_dot + 3u);
        }
        GBT_CHECK(t, late < 4u);
        if (late < 4u)
            seen |= 1u << late;
        bench_free(b);
    }
    GBT_CHECK(t, seen == 0xFu);
}

/* No HBlank comes in VBlank: a transfer armed on line 143's mode 0 runs
 * its first block at once and no other until line 0's mode 0. */
static void test_no_block_in_vblank(gbt_ctx *t)
{
    bench *b = bench_new();

    run_to(b, 143u, 0u);
    arm(b, 0x000u, 0x000u, 0x87u);
    GBT_CHECK(t, b->gb->dma.hdma.on);
    GBT_CHECK(t, gb_step(b->gb) == BLOCK_STEP);
    GBT_CHECK(t, blocks_until(b, 153u) == 0u);
    GBT_CHECK(t, blocks_until(b, 1u) == 1u);
    GBT_CHECK(t, copied(b, 0u, 0u) == 32u);
    bench_free(b);
}

/* HDMA5's write starts the first block at once while STAT reads mode 0:
 * in HBlank, on line 144's first dots, before mode 1, and with the LCD
 * off; not in modes 1, 2 and 3, and not on the dot before a visible
 * line's mode 2, where STAT still reads mode 0. */
static void test_armed_in_mode_0(gbt_ctx *t)
{
    bench *b = bench_new();
    unsigned n;

    run_to(b, 20u, 0u);
    arm(b, 0x000u, 0x000u, 0x81u);
    GBT_CHECK(t, b->gb->dma.hdma.on && rd(b, 0xFF55u) == 0x01u);
    GBT_CHECK(t, gb_step(b->gb) == BLOCK_STEP);
    GBT_CHECK(t, copied(b, 0u, 0u) == 16u && rd(b, 0xFF55u) == 0x00u);
    wr(b, 0xFF55u, 0x00u); /* cancelled */
    run_to(b, 21u, 3u);
    arm(b, 0x000u, 0x100u, 0x81u);
    GBT_CHECK(t, !b->gb->dma.hdma.on && b->gb->dma.hdma.on_hblank);
    wr(b, 0xFF55u, 0x00u);
    run_to(b, 22u, 2u);
    arm(b, 0x000u, 0x100u, 0x81u);
    GBT_CHECK(t, !b->gb->dma.hdma.on);
    wr(b, 0xFF55u, 0x00u);
    run_to(b, 150u, 1u);
    arm(b, 0x000u, 0x100u, 0x81u);
    GBT_CHECK(t, !b->gb->dma.hdma.on);
    wr(b, 0xFF55u, 0x00u);

    /* The LCD turned on puts the CPU's M-cycles on dots 3, 7, ... of each
     * line (ppu.c, DOT_LCD_ON), so a write can land on the dot before
     * mode 2. */
    run_to(b, 150u, 1u);
    wr(b, 0xFF40u, 0x11u);
    wr(b, 0xFF40u, 0x91u);
    run_to(b, 30u, 0u);
    for (n = 0; n < 200u; n++) {
        gb_bus_sync(b->gb);
        if (b->gb->ppu.line == 31u)
            break;
        gb_step(b->gb);
    }
    GBT_CHECK(t, b->gb->ppu.dot == DOT_LY && stat_mode(b) == 0u);
    arm(b, 0x000u, 0x100u, 0x81u);
    GBT_CHECK(t, !b->gb->dma.hdma.on && b->gb->dma.hdma.on_hblank);
    wr(b, 0xFF55u, 0x00u);
    for (n = 0; n < 60000u; n++) {
        gb_bus_sync(b->gb);
        if (b->gb->ppu.line == 144u)
            break;
        gb_step(b->gb);
    }
    GBT_CHECK(t, b->gb->ppu.dot == DOT_LY && stat_mode(b) == 0u);
    arm(b, 0x000u, 0x100u, 0x81u);
    GBT_CHECK(t, b->gb->dma.hdma.on);
    wr(b, 0xFF55u, 0x00u);
    b->gb->dma.hdma.on = 0u;

    wr(b, 0xFF40u, 0x11u); /* the LCD off, in VBlank */
    arm(b, 0x000u, 0x200u, 0x81u);
    GBT_CHECK(t, b->gb->dma.hdma.on);
    GBT_CHECK(t, gb_step(b->gb) == BLOCK_STEP);
    GBT_CHECK(t, copied(b, 0u, 0x200u) == 16u);
    GBT_CHECK(t, gb_step(b->gb) == 4u); /* and no other with it off */

    /* the first line after the LCD turns on has no such dot (SameBoy
     * display.c:1661-1678); no single speed write reaches it, so the
     * PPU is put there */
    wr(b, 0xFF40u, 0x11u);
    wr(b, 0xFF40u, 0x91u);
    GBT_CHECK(t, b->gb->ppu.first_line);
    b->gb->ppu.dot = 3u;
    GBT_CHECK(t, gb_ppu_hdma_starts(b->gb));
    b->gb->ppu.first_line = 0u;
    GBT_CHECK(t, !gb_ppu_hdma_starts(b->gb));
    bench_free(b);
}

/* Turning the LCD off outside mode 0 is an HBlank to an armed transfer,
 * STAT falling to mode 0; turned off in mode 0, it is not. */
static void test_lcd_off(gbt_ctx *t)
{
    bench *b = bench_new();

    run_to(b, 30u, 3u);
    arm(b, 0x000u, 0x000u, 0x83u);
    wr(b, 0xFF40u, 0x11u);
    GBT_CHECK(t, b->gb->dma.hdma.on);
    GBT_CHECK(t, gb_step(b->gb) == BLOCK_STEP);
    GBT_CHECK(t, copied(b, 0u, 0u) == 16u && rd(b, 0xFF55u) == 0x02u);
    wr(b, 0xFF55u, 0x00u);

    wr(b, 0xFF40u, 0x91u);
    run_to(b, 30u, 0u);
    arm(b, 0x000u, 0x100u, 0x83u);
    GBT_CHECK(t, gb_step(b->gb) == BLOCK_STEP);
    wr(b, 0xFF40u, 0x11u);
    GBT_CHECK(t, !b->gb->dma.hdma.on && b->gb->dma.hdma.on_hblank);
    GBT_CHECK(t, gb_step(b->gb) == 4u);
    bench_free(b);
}

/* Whether the write cycle that turns the LCD off, started k dots after
 * line 30's mode 3 was first read, starts a block of an armed transfer:
 * the cycle alone, whatever the HBlank before it started. */
static int lcd_off_starts_block(gb_model model, unsigned k)
{
    bench *b;
    int on;

    bench_model = model;
    b = bench_new();
    bench_model = GB_MODEL_CGB_E;
    run_to(b, 30u, 3u);
    arm(b, 0x000u, 0x000u, 0x83u);
    gb_bus_sync(b->gb);
    while (k-- != 0u)
        gb_ppu_advance(b->gb, GB_TICKS_PER_CLOCK);
    b->gb->dma.hdma.on = 0u;
    gb_cpu_cycle_write(&b->gb->cpu, 0xFF40u, 0x11u);
    gb_bus_sync(b->gb);
    on = b->gb->dma.hdma.on != 0u;
    bench_free(b);
    return on;
}

/* In single speed an AGB's LCD goes off 2 T-cycles into the write's M-cycle
 * (write_land.c, gb_land_write; docs/research/phase-16.md, "Step 8 as
 * built"), so STAT's mode is read 2 dots later than a CGB-E's, and the
 * block of test_lcd_off follows that mode at both of the line's edges.
 * As mode 3 ends, the last two writes that start a block on the CGB-E
 * start none on the AGB, whose clear lands in mode 0 before the HBlank's
 * own block; as mode 2 starts, the last two that start none on the CGB-E
 * start one on the AGB. SameBoy's AGB has the CGB-E's side of both. */
static void test_agb_lcd_off_late(gbt_ctx *t)
{
    unsigned k, m0 = 0u, m2 = 0u;

    for (k = 1u; k < 456u && m2 == 0u; k++) {
        int on = lcd_off_starts_block(GB_MODEL_CGB_E, k);

        if (m0 == 0u && !on)
            m0 = k; /* the first clear that lands in mode 0 */
        else if (m0 != 0u && on)
            m2 = k; /* the first that lands in the next line's mode 2 */
    }
    GBT_CHECK(t, m0 > 2u && m2 > m0 + 2u);
    for (k = 1u; k <= 2u; k++) {
        GBT_CHECK(t, lcd_off_starts_block(GB_MODEL_CGB_E, m0 - k));
        GBT_CHECK(t, !lcd_off_starts_block(GB_MODEL_AGB_A, m0 - k));
        GBT_CHECK(t, !lcd_off_starts_block(GB_MODEL_CGB_E, m2 - k));
        GBT_CHECK(t, lcd_off_starts_block(GB_MODEL_AGB_A, m2 - k));
    }
    GBT_CHECK(t, lcd_off_starts_block(GB_MODEL_AGB_A, m0 - 3u));
    GBT_CHECK(t, !lcd_off_starts_block(GB_MODEL_AGB_A, m2 - 3u));
}

/* Halts the CPU on `line` as STAT reads `mode`, with the timer's
 * interrupt enabled and IME clear, so a request wakes it with no
 * dispatch. In mode 0 the HBlank's block, if it has not run, runs at
 * HALT's own fetch. */
static void halt_at(bench *b, unsigned line, unsigned mode)
{
    run_to(b, line, mode);
    b->gb->ie = 0x04u;
    b->gb->cpu.ime = 0u;
    b->gb->cpu.pc = 0x4000u;
    gb_step(b->gb);
    if (!b->gb->cpu.halted)
        abort();
    gb_step(b->gb); /* the first M-cycle halted */
}

/* Runs the halted CPU until `line` and `mode`, then wakes it: the clocks
 * of the first instruction after the wake. */
static uint32_t wake_at(bench *b, unsigned line, unsigned mode)
{
    run_to(b, line, mode);
    gb_bus_sync(b->gb);
    b->gb->iflag |= 0x04u;
    gb_step(b->gb); /* the wake */
    if (b->gb->cpu.halted)
        abort();
    b->gb->iflag = 0x00u;
    return gb_step(b->gb);
}

/* An HBlank that starts with the CPU halted copies nothing. The wake
 * copies its block if it comes in mode 0 and HALT came outside it: the
 * HBlank's block is still owed. Halted in mode 0, after that HBlank's
 * block, the wake in the same mode 0 copies no second one; and a wake
 * outside mode 0 copies none, the next HBlank its own. */
static void test_halt(gbt_ctx *t)
{
    bench *b = bench_new();

    run_to(b, 40u, 2u);
    arm(b, 0x000u, 0x000u, 0x87u);
    halt_at(b, 40u, 3u);
    GBT_CHECK(t, b->gb->dma.hdma.wake == 1u);
    GBT_CHECK(t, wake_at(b, 40u, 0u) == BLOCK_STEP);
    GBT_CHECK(t, copied(b, 0u, 0u) == 16u);

    halt_at(b, 41u, 3u); /* through line 41's HBlank and line 42's */
    run_to(b, 43u, 3u);
    GBT_CHECK(t, copied(b, 0u, 0u) == 16u && b->gb->cpu.halted);
    GBT_CHECK(t, wake_at(b, 43u, 3u) == 4u);
    GBT_CHECK(t, blocks_until(b, 44u) == 1u);
    GBT_CHECK(t, copied(b, 0u, 0u) == 32u);

    run_to(b, 44u, 0u);
    GBT_CHECK(t, blocks_until(b, 45u) == 1u);
    halt_at(b, 45u, 0u);
    GBT_CHECK(t, b->gb->dma.hdma.wake == 0u);
    GBT_CHECK(t, copied(b, 0u, 0u) == 64u);
    GBT_CHECK(t, wake_at(b, 45u, 0u) == 4u);
    GBT_CHECK(t, copied(b, 0u, 0u) == 64u);
    bench_free(b);
}

/* SameBoy reads what HALT last saw whenever an interrupt is dispatched,
 * the CPU running too (GB_cpu_run, sm83_cpu.c:1654-1658): after a HALT
 * outside mode 0, a dispatch in mode 0 starts a block, a second one in
 * an HBlank whose own has run. After a HALT in mode 0 it starts none. */
static void test_dispatch_after_halt(gbt_ctx *t)
{
    unsigned mode;

    for (mode = 0; mode < 4u; mode += 3u) {
        bench *b = bench_new();

        run_to(b, 40u, 2u);
        arm(b, 0x000u, 0x000u, 0x87u);
        if (mode == 0u)
            GBT_CHECK(t, blocks_until(b, 41u) == 1u);
        halt_at(b, 41u, mode);
        GBT_CHECK(t, wake_at(b, 42u, 2u) == 4u);
        run_to(b, 42u, 0u);
        gb_bus_sync(b->gb);
        b->gb->dma.hdma.on = 0u; /* line 42's own block, set aside */
        b->gb->cpu.ime = 1u;
        b->gb->iflag |= 0x04u;
        GBT_CHECK(t, gb_step(b->gb) == 20u); /* the dispatch */
        GBT_CHECK(t, b->gb->cpu.pc == 0x0050u);
        GBT_CHECK(t, b->gb->dma.hdma.on == (mode == 3u ? 1u : 0u));
        bench_free(b);
    }
}

/* STOP as HALT: no block while the CPU is stopped, and the joypad's
 * wake in mode 0 copies one if STOP came outside mode 0. */
static void test_stop(gbt_ctx *t)
{
    unsigned mode;

    for (mode = 0; mode < 4u; mode += 3u) {
        bench *b = bench_new();
        unsigned before;

        wr(b, 0xFF00u, 0x10u); /* the buttons: none pressed */
        run_to(b, 40u, 2u);
        arm(b, 0x000u, 0x000u, 0x87u);
        if (mode == 0u)
            GBT_CHECK(t, blocks_until(b, 41u) == 1u);
        run_to(b, 41u, mode);
        b->gb->cpu.pc = 0x5000u;
        gb_step(b->gb); /* in mode 0, line 41's block at STOP's fetch */
        before = copied(b, 0u, 0u);
        GBT_CHECK(t, b->gb->cpu.stopped);
        GBT_CHECK(t, b->gb->dma.hdma.wake == (mode == 3u ? 1u : 0u));
        run_to(b, 43u, 3u); /* two HBlanks pass */
        GBT_CHECK(t, copied(b, 0u, 0u) == before && b->gb->cpu.stopped);
        run_to(b, 43u, 0u);
        gb_set_joypad(b->gb, GB_BUTTON_A);
        while (b->gb->cpu.stopped)
            gb_step(b->gb);
        GBT_CHECK(t, stat_mode(b) == 0u && b->gb->ppu.line == 43u);
        GBT_CHECK(t, b->gb->dma.hdma.on == (mode == 3u ? 1u : 0u));
        gb_step(b->gb);
        GBT_CHECK(t, copied(b, 0u, 0u) == before + (mode == 3u ? 16u : 0u));
        bench_free(b);
    }
}

/* The bytes a general transfer of 16 leaves in VRAM when it starts 4
 * NOPs into mode 3 of line 50: bit i set if byte i landed in bank 0, and
 * *both set if every byte that landed did so in bank 1 too, and the
 * line was batched until then unless it has an object. */
static unsigned landed(bench *b, int *both)
{
    unsigned i, mask = 0u;

    run_to(b, 50u, 3u);
    for (i = 0; i < 4u; i++)
        gb_step(b->gb); /* past the fetch's start */
    *both = b->gb->ppu.batched || b->gb->ppu.object_count != 0u;
    arm(b, 0x000u, 0x000u, 0x00u);
    if (gb_step(b->gb) != BLOCK_STEP || stat_mode(b) != 3u)
        abort();
    for (i = 0; i < 16u; i++) {
        if (b->gb->vram[i] == b->gb->wram[i])
            mask |= 1u << i;
        if (b->gb->vram[0x2000u + i] != b->gb->vram[i])
            *both = 0;
    }
    return mask;
}

/* A byte written while the PPU holds the VRAM bus is lost (docboy
 * hdma.cpp and vrambus.tpp; its gdma_ppu_on_pixel_transfer_conflict
 * ROMs): the background's fetcher holds it for 6 dots of every 8, its
 * three reads of 2 dots each, so of a transfer's bytes, 2 dots apart,
 * one in four lands, and an object's fetch holds it 4 dots more. A byte
 * that lands while the PPU locks VRAM writes lands in both banks
 * (SameBoy memory.c:1951-1953); one written in mode 0 lands in the CPU's
 * bank alone. The line is batched until the transfer starts, and run dot
 * by dot from there. */
static void test_ppu_holds_the_bus(gbt_ctx *t)
{
    bench *b = bench_new();
    int both;
    unsigned mask, i, white;

    /* the background: tile 2, colour 3, red on white */
    memset(b->gb->vram + 0x20u, 0xFF, 16u);
    memset(b->gb->vram + 0x1800u, 0x02, 0x400u);
    wr(b, 0xFF68u, 0x80u);
    for (i = 0; i < 8u; i++)
        wr(b, 0xFF69u,
           (uint8_t)(i == 0u   ? 0xFFu
                     : i == 1u ? 0x7Fu
                     : i == 6u ? 0x1Fu
                               : 0x00u));
    mask = landed(b, &both);
    GBT_CHECK(t, !b->gb->ppu.batched);
    GBT_CHECK(t, mask == 0x8888u && both);
    /* the PPU's reads during the transfer give $00 (SameBoy vram_read,
     * display.c:829-832): the six tiles with a read inside its 36 dots
     * are colour 0 */
    run_to(b, 50u, 0u);
    for (i = 0, white = 0u; i < GB_SCREEN_WIDTH; i++) {
        gb_pixel px = b->screen[50u * GB_SCREEN_WIDTH + i];

        GBT_CHECK(t, px == 0x7FFFu || px == 0x001Fu);
        white += px == 0x7FFFu;
    }
    GBT_CHECK(t, white == 48u);

    run_to(b, 51u, 0u);
    arm(b, 0x000u, 0x100u, 0x00u);
    GBT_CHECK(t, gb_step(b->gb) == BLOCK_STEP);
    GBT_CHECK(t, copied(b, 0u, 0x100u) == 16u);
    GBT_CHECK(t, b->gb->vram[0x2100u] == 0x00u);
    bench_free(b);

    /* an object on the line: its fetch holds the bus for 4 dots and
     * puts the background's fetcher 6 dots later, so other bytes land,
     * and which ones moves with its X, dot by dot. The frame after, with
     * the object gone, the line loses what a line with none does: the
     * object's dots are not remembered. */
    for (i = 0; i < 4u; i++) {
        static const uint8_t xs[4] = {24u, 26u, 30u, 32u};
        static const uint16_t masks[4] = {0x1C88u, 0x8C88u, 0x4488u, 0xC888u};

        b = bench_new();
        b->gb->oam[0] = 16u + 50u;
        b->gb->oam[1] = xs[i];
        wr(b, 0xFF40u, 0x93u);
        GBT_CHECK(t, landed(b, &both) == masks[i] && both);
        b->gb->oam[0] = 0u;
        memset(b->gb->vram, 0x00, 0x4000u);
        run_to(b, 60u, 0u);
        GBT_CHECK(t, landed(b, &both) == 0x8888u && both);
        bench_free(b);
    }
}

/* A general transfer of 32 blocks started in mode 3 of line 142 runs
 * through line 143 and ends in VBlank: line 143's mode 3 is run dot by
 * dot though the line starts with the transfer under way, so it loses
 * bytes too, the last of them bytes 300 to 302; every byte after it
 * lands, the PPU's reads of line 143 forgotten when the same dots come
 * again on line 144. */
static void test_long_transfer(gbt_ctx *t)
{
    bench *b = bench_new();
    unsigned i, landed_bytes = 0u, last_lost = 0u;

    run_to(b, 142u, 3u);
    for (i = 0; i < 4u; i++)
        gb_step(b->gb);
    arm(b, 0x000u, 0x000u, 0x1Fu);
    GBT_CHECK(t, gb_step(b->gb) == 4u + 4u + 32u * 32u);
    GBT_CHECK(t, b->gb->ppu.line == 144u);
    for (i = 0; i < 512u; i++) {
        if (b->gb->vram[i] == b->gb->wram[i])
            landed_bytes++;
        else
            last_lost = i;
    }
    GBT_CHECK(t, landed_bytes == 393u);
    GBT_CHECK(t, last_lost == 302u);
    bench_free(b);

    /* and one across the frame's first dots, where the PPU reads
     * nothing, loses none */
    b = bench_new();
    run_to(b, 153u, 1u);
    arm(b, 0x000u, 0x000u, 0x0Fu);
    gb_step(b->gb);
    GBT_CHECK(t, b->gb->ppu.line == 0u && stat_mode(b) == 2u);
    GBT_CHECK(t, copied(b, 0u, 0u) == 256u);
    bench_free(b);
}

#define DOUBLE_SPEED 0x100u /* with nops: the console in double speed */

/* An OAM DMA from $C100 in VBlank, then `nops` NOPs and a general
 * transfer of `blocks` from $C040. Returns the OAM bytes the DMA did not
 * copy, *first the first of them. */
static bench *dma_then_transfer_from(unsigned src, unsigned nops,
                                     uint8_t blocks, unsigned *first,
                                     unsigned *skipped)
{
    bench *b = bench_new();
    unsigned i;

    b->gb->cgb.double_speed = (nops & DOUBLE_SPEED) != 0u ? 1u : 0u;
    nops &= DOUBLE_SPEED - 1u;

    for (i = 0; i < 0xA0u; i++)
        b->gb->wram[0x100u + i] = (uint8_t)(i ^ 0x5Au);
    memset(b->gb->oam, 0xEE, sizeof b->gb->oam);
    run_to(b, 145u, 1u);
    wr(b, 0xFF46u, 0xC1u);
    for (i = 0; i < nops; i++)
        gb_step(b->gb);
    arm(b, src, 0x000u, (uint8_t)(blocks - 1u));
    gb_step(b->gb);
    for (i = 0; i < 200u; i++)
        gb_step(b->gb);
    *first = 0xA0u;
    *skipped = 0u;
    for (i = 0xA0u; i-- != 0u;) {
        if (b->gb->oam[i] == 0xEEu) {
            *first = i;
            (*skipped)++;
        }
    }
    return b;
}

static bench *dma_then_transfer(unsigned nops, uint8_t blocks, unsigned *first,
                                unsigned *skipped)
{
    return dma_then_transfer_from(0x040u, nops, blocks, first, skipped);
}

/* An OAM DMA's steps inside a VRAM DMA's block copy nothing, but the
 * step of the last byte of the transfer's last block (SameBoy GB_dma_run,
 * memory.c:1895-1897): one block holds the CPU 9 M-cycles and 8 OAM
 * bytes are skipped, two hold it 17 and skip 16. A byte the transfer
 * reads when the OAM DMA is 2 T-cycles into its step also lands in OAM,
 * at the low byte of its address (memory.c:1943-1945): every other one,
 * here the odd ones, kept where the OAM DMA has already been. */
static void test_oam_dma(gbt_ctx *t)
{
    unsigned first, skipped, i, from_transfer = 0u, from_dma = 0u;
    bench *b = dma_then_transfer(20u, 1u, &first, &skipped);

    GBT_CHECK(t, first == 0x13u && skipped == 8u);
    for (i = 0; i < 0xA0u; i++)
        if (i < first || i >= first + skipped)
            from_dma += b->gb->oam[i] == b->gb->wram[0x100u + i];
    GBT_CHECK(t, from_dma == 0xA0u - 8u);
    GBT_CHECK(t, copied(b, 0x40u, 0u) == 16u);
    bench_free(b);

    b = dma_then_transfer(20u, 2u, &first, &skipped);
    GBT_CHECK(t, first == 0x13u && skipped == 16u);
    bench_free(b);

    b = dma_then_transfer(100u, 1u, &first, &skipped);
    GBT_CHECK(t, first == 0x63u && skipped == 8u);
    for (i = 0x40u; i < 0x50u; i++) {
        if (i & 1u)
            from_transfer += b->gb->oam[i] == b->gb->wram[i];
        else
            from_transfer += b->gb->oam[i] == b->gb->wram[0x100u + i];
    }
    GBT_CHECK(t, from_transfer == 16u);
    bench_free(b);

    /* In double speed each wait is a whole M-cycle and there is no last
     * one (memory.c:1921, 1983), so each byte is read an M-cycle after
     * the one before, on the same T-cycle of the OAM DMA's step: every
     * one lands in OAM. */
    b = dma_then_transfer(DOUBLE_SPEED | 100u, 1u, &first, &skipped);
    GBT_CHECK(t, first == 0x63u && skipped == 16u);
    from_transfer = 0u;
    for (i = 0x40u; i < 0x50u; i++)
        from_transfer += b->gb->oam[i] == b->gb->wram[i];
    GBT_CHECK(t, from_transfer == 16u);
    GBT_CHECK(t, copied(b, 0x40u, 0u) == 16u);
    bench_free(b);

    /* A source whose low byte is $A0 and up lands past OAM: in the CGB-D's
     * RAM there (write_oam, memory.c:1340-1345; cgb.c, gb_cgb_fea0), and
     * nowhere on the CGB-E. */
    for (i = 0; i < 2u; i++) {
        unsigned k, landed = 0u;

        bench_model = i == 0u ? GB_MODEL_CGB_E : GB_MODEL_CGB_D;
        b = dma_then_transfer_from(0x0A0u, 100u, 1u, &first, &skipped);
        bench_model = GB_MODEL_CGB_E;
        for (k = 1u; k < 0x10u; k += 2u)
            landed += b->gb->cgb.fea0[k] == b->gb->wram[0xA0u + k];
        GBT_CHECK(t, landed == (i == 0u ? 0u : 8u));
        bench_free(b);
    }

    /* the fetch's M-cycle, the first wait's and the 16 bytes', 2 clocks
     * each, where single speed's block takes 4 + 36 */
    b = bench_new();
    b->gb->cgb.double_speed = 1u;
    run_to(b, 145u, 1u);
    arm(b, 0x040u, 0x000u, 0x00u);
    GBT_CHECK(t, gb_step(b->gb) == 2u + 34u);
    bench_free(b);
}

int main(void)
{
    static const gbt_case cases[] = {
        {"each HBlank copies a block", test_block_each_hblank},
        {"the block starts 2 dots into mode 0", test_block_dot},
        {"VBlank copies no block", test_no_block_in_vblank},
        {"HDMA5 armed in mode 0 starts a block", test_armed_in_mode_0},
        {"the LCD turned off starts a block", test_lcd_off},
        {"an AGB's LCD turned off late", test_agb_lcd_off_late},
        {"a halted CPU copies no block until it wakes", test_halt},
        {"a dispatch reads what HALT last saw", test_dispatch_after_halt},
        {"a stopped CPU copies no block until it wakes", test_stop},
        {"a byte is lost while the PPU holds the bus", test_ppu_holds_the_bus},
        {"a long transfer loses bytes on each line", test_long_transfer},
        {"an OAM DMA skips a block's steps", test_oam_dma},
    };

    return gbt_run(cases, GBT_COUNT(cases));
}
