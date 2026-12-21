/*
 * ppu_rom.c - synthetic window and object ROMs. See ppu_rom.h. SM83
 * opcodes from Pan Docs ("CPU Instruction Set"); memory map and registers
 * from Pan Docs.
 *
 * Every window ROM shares one setup: wait for VBlank, turn the LCD off, write
 * three tiles (two two-colour patterns and a column marker), fill the
 * background map ($9800) with tile 1 and every 4th column with tile 3,
 * the window map ($9C00) with tile 2 and every 8th column with tile 3,
 * then BGP = $E4, SCY = 0, WY, WX = 7, IE = STAT, STAT's mode 2
 * interrupt, LCDC, EI and HALT forever. HRAM $FF80 counts frames modulo
 * 168 and $FF81 counts the wraps; both are updated as line 0 starts.
 *
 * Two handlers:
 * - sweep: as line 0 starts, WX = $FF80 and SCX = $FF81 & 7, so 1,344
 *   frames cover WX 0-167 against SCX % 8 0-7; on every line, after
 *   `delay` NOPs, LCDC.0 is cleared for 6 NOPs (the window's pixels turn
 *   colour 0 where it is drawn).
 * - write: as line 0 starts, WX is set by `wx_mode`; on every line, after
 *   15 - (LY & 15) NOPs, so each line lands one M-cycle later than the
 *   one before, `reg` = v1, `gap` NOPs, then `reg` = v2 if v2 >= 0.
 *
 * The object ROMs (below the window ROMs) add 40 objects to the same
 * picture, in four groups of ten on lines 8-15, 40-47, 72-79 and 104-111
 * (twice as many lines with 8x16 objects), each object with its own tile
 * (1-3) and attributes (palette, flips, behind the background). A VBlank
 * handler counts the frames as above, writes SCX, and sets the X of
 * group g's object k to frame + k * step[g], steps 0, 1, 8 and 15, so the
 * frames sweep every X against SCX 0-7: ten objects at one X, ten
 * overlapping, ten spread, some left of the screen, some past its right
 * edge. The STAT handler writes a register at the write handler's sliding
 * delay, so where the write lands in the line shows each object's cost in
 * dots. The "objects-lcdc1-*" ROMs clear LCDC.1 and set it again: the
 * object fetch aborted by the clear, and the clear landing one clock
 * earlier during a fetch or at pixel 0 (docs/research/phase-4.md, D8;
 * docs/HACKS.md, H1). The sliding delay lands in the middle of the line;
 * the "-e<n>" ones instead run the two writes at the STAT vector itself
 * after n NOPs, with HL = $FF40 kept by the main loop, so they land as
 * mode 3 starts, where SCX % 8 (0-7 over the frames) moves pixel 0 against
 * them. The "objects-lcdc2", "-lcdc3", "-lcdc4" and "-lcdc6" ROMs toggle
 * one of the fetcher's LCDC bits and set it back (docs/research/
 * phase-12.md, D6). The palette ROMs
 * ("palette-*", "objects-bgp", "objects-obp0", "objects-obp1") write
 * BGP, OBP0 or OBP1 mid-line: the DMG palette write conflict (rung 5's
 * fourth part).
 *
 * The "cgb-" and "ds-" variants run a ROM in CGB mode, the second in
 * double speed (below, cgb_roms and ds_roms).
 */
#include "ppu_rom.h"

#include "rom.h"

#include <stdlib.h>
#include <string.h>

#define V1_LY    0x1FFu /* v1: write LY's value */
#define V1_FRAME 0x2FFu /* v1: write the frame counter $FF80 */

typedef enum wx_mode {
    WX_FRAME, /* WX = frame counter, SCX = wraps & 7 (the sweep's too) */
    WX_166,   /* WX = 166: the window never starts inside a line */
    WX_0,     /* WX = 0, SCX = frame counter & 7 */
    WX_47,    /* WX = 47 */
    WX_SCX0   /* WX = frame counter, SCX = 0 */
} wx_mode;

typedef struct window_rom {
    const char *name;
    unsigned sweep_delay; /* > 0: the sweep handler, with this delay */
    uint8_t reg;          /* write handler: the register written */
    unsigned v1;          /* first value, or V1_LY or V1_FRAME */
    int v2;               /* second value, or -1 for none */
    unsigned gap;         /* NOPs between the two writes */
    uint8_t lcdc;         /* LCDC as the LCD is turned on */
    uint8_t wy;
    wx_mode wx;
} window_rom;

#define WINDOW_ROM_COUNT 27u

static const window_rom roms[WINDOW_ROM_COUNT] = {
    /* LCDC.0 cleared for 6 NOPs on every line, WX 0-167 x SCX 0-7. */
    {"window-sweep-8", 8u, 0, 0, 0, 0, 0xF1u, 16u, WX_FRAME},
    {"window-sweep-9", 9u, 0, 0, 0, 0, 0xF1u, 16u, WX_FRAME},
    {"window-sweep-10", 10u, 0, 0, 0, 0, 0xF1u, 16u, WX_FRAME},
    {"window-sweep-11", 11u, 0, 0, 0, 0, 0xF1u, 16u, WX_FRAME},
    /* LCDC.5 cleared then set (the one-pixel push, late starts), and set
     * then cleared (the fetcher sent back to the background). */
    {"window-lcdc5-1", 0, 0x40u, 0xD1u, 0xF1, 6u, 0xF1u, 16u, WX_FRAME},
    {"window-lcdc5-2", 0, 0x40u, 0xD1u, 0xF1, 1u, 0xF1u, 16u, WX_FRAME},
    {"window-lcdc5-3", 0, 0x40u, 0xF1u, 0xD1, 3u, 0xD1u, 16u, WX_FRAME},
    {"window-lcdc5-4", 0, 0x40u, 0xF1u, 0xD1, 9u, 0xD1u, 16u, WX_FRAME},
    {"window-lcdc5-5", 0, 0x40u, 0xF1u, 0xD1, 0u, 0xD1u, 16u, WX_FRAME},
    {"window-lcdc5-6", 0, 0x40u, 0xF1u, 0xD1, 20u, 0xD1u, 16u, WX_FRAME},
    /* WX written inside the line. */
    {"window-wx-1", 0, 0x4Bu, 0x30u, 0x60, 5u, 0xF1u, 16u, WX_FRAME},
    {"window-wx-2", 0, 0x4Bu, 0x00u, 0x50, 2u, 0xF1u, 16u, WX_FRAME},
    {"window-wx-3", 0, 0x4Bu, 0xA6u, -1, 0u, 0xF1u, 16u, WX_FRAME},
    {"window-wx-4", 0, 0x4Bu, V1_LY, -1, 0u, 0xF1u, 16u, WX_FRAME},
    /* WY = LY written inside the line (the scheduled WY check). */
    {"window-wy-1", 0, 0x4Au, V1_LY, -1, 0u, 0xF1u, 200u, WX_47},
    {"window-wy-2", 0, 0x4Au, V1_LY, 0x00, 3u, 0xF1u, 200u, WX_47},
    {"window-wy-3", 0, 0x4Au, V1_LY, -1, 0u, 0xF1u, 200u, WX_FRAME},
    /* WX moved to a start position, then to 166 (the WX write conflict). */
    {"window-wx-conflict-1", 0, 0x4Bu, V1_FRAME, 0xA6, 4u, 0xF1u, 16u, WX_166},
    {"window-wx-conflict-2", 0, 0x4Bu, V1_FRAME, 0xA6, 1u, 0xF1u, 16u, WX_166},
    /* WX = 0 against every SCX % 8. */
    {"window-wx0-1", 0, 0x40u, 0xF1u, 0xD1, 3u, 0xD1u, 16u, WX_0},
    {"window-wx0-2", 0, 0x40u, 0xF1u, 0xD1, 0u, 0xD1u, 16u, WX_0},
    {"window-wx0-3", 0, 0x4Au, V1_LY, -1, 0u, 0xF1u, 200u, WX_0},
    /* BGP changed mid-line on DMG: 2 clocks before the M-cycle, through
     * one clock of old | new (rung 5's fourth part; $1B | $E4 = $FF). No
     * window, so the lines can be batched; SCX = frame & 7 moves each
     * pixel against the M-cycle. Then the same with the window. */
    {"palette-bgp-1", 0, 0x47u, 0x1Bu, 0xE4, 3u, 0xD1u, 200u, WX_0},
    {"palette-bgp-2", 0, 0x47u, 0x1Bu, 0xE4, 0u, 0xD1u, 200u, WX_0},
    {"palette-bgp-window", 0, 0x47u, 0x1Bu, 0xE4, 2u, 0xF1u, 16u, WX_FRAME},
    /* WX 0-167 with SCX = 0 and only OBP1 written mid-line, which CGB
     * mode ignores: its "cgb-" variant judges the CGB's window starts
     * alone (docs/research/phase-15.md, step 4; review of PR #264, S1). */
    {"window-wx-static", 0, 0x49u, 0xE4u, -1, 0u, 0xF1u, 16u, WX_SCX0},
    /* WX = 0 against every SCX % 8 with only OBP1 written: the "cgb-"
     * variant judges the CGB's window comparator at WX = 0 on a picture
     * nothing is written under (docs/research/phase-15.md, step 6; review
     * of PR #269, B1). */
    {"window-wx0-static", 0, 0x49u, 0xE4u, -1, 0u, 0xF1u, 16u, WX_0},
};

/* An object ROM: the STAT handler writes `reg` = v1, `gap` NOPs, then
 * v2; LCDC as the LCD is turned on; WY; WX fixed, or the frame counter
 * when wx_frame; pre > 0, the writes at the STAT vector after `pre`
 * NOPs instead of the sliding delay (LCDC only: HL = $FF40). */
typedef struct object_rom {
    const char *name;
    uint8_t reg;
    uint8_t v1, v2;
    unsigned gap;
    uint8_t lcdc;
    uint8_t wy, wx;
    int wx_frame;
    unsigned pre;
    int probe;
} object_rom;

#define OBJECT_ROM_COUNT 37u

static const object_rom object_roms[OBJECT_ROM_COUNT] = {
    /* LCDC.0 cleared mid-line (its write lands as rung 5's first part
     * placed it): where it lands against the objects' fetches, and the
     * objects behind the background shown while it is clear. */
    {"objects-lcdc0-1", 0x40u, 0x92u, 0x93u, 0u, 0x93u, 200u, 0u, 0, 0u, 0},
    {"objects-lcdc0-2", 0x40u, 0x92u, 0x93u, 3u, 0x93u, 200u, 0u, 0, 0u, 0},
    {"objects-lcdc0-3", 0x40u, 0x92u, 0x93u, 9u, 0x93u, 200u, 0u, 0, 0u, 0},
    /* SCY changed mid-line: the background row the fetcher reads. */
    {"objects-scy", 0x42u, 0x03u, 0x00u, 4u, 0x93u, 200u, 0u, 0, 0u, 0},
    /* 8x16 objects. */
    {"objects-tall", 0x40u, 0x96u, 0x97u, 3u, 0x97u, 200u, 0u, 0, 0u, 0},
    /* With the window: at a fixed WX, and at WX = frame. */
    {"objects-window-1", 0x40u, 0xF2u, 0xF3u, 3u, 0xF3u, 0u, 47u, 0, 0u, 0},
    {"objects-window-2", 0x40u, 0xF2u, 0xF3u, 3u, 0xF3u, 0u, 0u, 1, 0u, 0},
    /* The window turned on, or WX moved onto the pixel about to leave,
     * while an object is being fetched: the window is only checked when a
     * dot starts outside a fetch (display.c:1952), so it starts after the
     * object. */
    {"objects-window-lcdc5", 0x40u, 0xF3u, 0xD3u, 1u, 0xD3u, 0u, 0u, 1, 0u, 0},
    {"objects-window-wx", 0x4Bu, 47u, 200u, 0u, 0xF3u, 0u, 200u, 0, 0u, 0},
    /* The palettes changed mid-line on DMG (rung 5's fourth part): BGP,
     * also seen through the objects behind the background, OBP0 (set up
     * as $E4) and OBP1 ($1B), each through one clock of old | new. */
    {"objects-bgp", 0x47u, 0x1Bu, 0xE4u, 2u, 0x93u, 200u, 0u, 0, 0u, 0},
    {"objects-obp0", 0x48u, 0x1Bu, 0xE4u, 2u, 0x93u, 200u, 0u, 0, 0u, 0},
    {"objects-obp1", 0x49u, 0xE4u, 0x1Bu, 2u, 0x93u, 200u, 0u, 0, 0u, 0},
    /* The same with LCDC.0 clear throughout: on a CGB in CGB mode the
     * objects come out on top of every background pixel, which is still
     * drawn (Pan Docs, "LCDC.0"; docs/research/phase-15.md, step 4). */
    {"objects-obp1-lcdc0", 0x49u, 0xE4u, 0x1Bu, 2u, 0x92u, 200u, 0u, 0, 0u, 0},
    /* LCDC.1 cleared mid-line, then set again: where the clear lands
     * against an object fetch (D8; HACKS.md, H1), late in mode 3 with
     * the sliding delay, and as mode 3 starts at the vector. */
    {"objects-lcdc1-1", 0x40u, 0x91u, 0x93u, 0u, 0x93u, 200u, 0u, 0, 0u, 0},
    {"objects-lcdc1-2", 0x40u, 0x91u, 0x93u, 3u, 0x93u, 200u, 0u, 0, 0u, 0},
    {"objects-lcdc1-3", 0x40u, 0x91u, 0x93u, 9u, 0x93u, 200u, 0u, 0, 0u, 0},
    {"objects-lcdc1-e14", 0x40u, 0x91u, 0x93u, 1u, 0x93u, 200u, 0u, 0, 14u, 0},
    {"objects-lcdc1-e15", 0x40u, 0x91u, 0x93u, 1u, 0x93u, 200u, 0u, 0, 15u, 0},
    {"objects-lcdc1-e16", 0x40u, 0x91u, 0x93u, 1u, 0x93u, 200u, 0u, 0, 16u, 0},
    {"objects-lcdc1-e17", 0x40u, 0x91u, 0x93u, 1u, 0x93u, 200u, 0u, 0, 17u, 0},
    {"objects-lcdc1-e18", 0x40u, 0x91u, 0x93u, 1u, 0x93u, 200u, 0u, 0, 18u, 0},
    {"objects-lcdc1-e19", 0x40u, 0x91u, 0x93u, 1u, 0x93u, 200u, 0u, 0, 19u, 0},
    {"objects-lcdc1-e20", 0x40u, 0x91u, 0x93u, 1u, 0x93u, 200u, 0u, 0, 20u, 0},
    {"objects-lcdc1-p21", 0x40u, 0x91u, 0x93u, 1u, 0x93u, 200u, 0u, 0, 21u, 1},
    {"objects-lcdc1-p22", 0x40u, 0x91u, 0x93u, 1u, 0x93u, 200u, 0u, 0, 22u, 1},
    {"objects-lcdc1-p23", 0x40u, 0x91u, 0x93u, 1u, 0x93u, 200u, 0u, 0, 23u, 1},
    {"objects-lcdc1-p24", 0x40u, 0x91u, 0x93u, 1u, 0x93u, 200u, 0u, 0, 24u, 1},
    {"objects-lcdc1-p25", 0x40u, 0x91u, 0x93u, 1u, 0x93u, 200u, 0u, 0, 25u, 1},
    {"objects-lcdc1-p26", 0x40u, 0x91u, 0x93u, 1u, 0x93u, 200u, 0u, 0, 26u, 1},
    {"objects-lcdc1-p27", 0x40u, 0x91u, 0x93u, 1u, 0x93u, 200u, 0u, 0, 27u, 1},
    {"objects-lcdc1-p28", 0x40u, 0x91u, 0x93u, 1u, 0x93u, 200u, 0u, 0, 28u, 1},
    {"objects-lcdc1-p29", 0x40u, 0x91u, 0x93u, 1u, 0x93u, 200u, 0u, 0, 29u, 1},
    {"objects-lcdc1-p30", 0x40u, 0x91u, 0x93u, 1u, 0x93u, 200u, 0u, 0, 30u, 1},
    /* The fetcher's LCDC bits toggled mid-line and set back, one ROM per
     * bit (docs/research/phase-12.md, D6): where each write lands on the
     * DMG-B, 1 clock before its M-cycle as SameBoy's. LCDC.2 over 8x16
     * objects; LCDC.3 and LCDC.6 over the two maps, which hold different
     * tiles, LCDC.6 with the window on; LCDC.4 with tiles 1-3 of the
     * $9000 tile data filled too (video_setup). */
    {"objects-lcdc2", 0x40u, 0x93u, 0x97u, 2u, 0x97u, 200u, 0u, 0, 0u, 0},
    {"objects-lcdc3", 0x40u, 0x9Bu, 0x93u, 2u, 0x93u, 200u, 0u, 0, 0u, 0},
    {"objects-lcdc4", 0x40u, 0x83u, 0x93u, 2u, 0x93u, 200u, 0u, 0, 0u, 0},
    {"objects-lcdc6", 0x40u, 0xB3u, 0xF3u, 2u, 0xF3u, 0u, 47u, 0, 0u, 0},
};

/* --- A minimal assembler -------------------------------------------------- */

typedef struct as {
    uint8_t *rom;
    unsigned pc;
    int cgb; /* a "cgb-" variant: CGB mode, palettes, attributes */
    int ds;  /* a "ds-" variant: the same in double speed */
} as;

static void db(as *a, uint8_t byte)
{
    a->rom[a->pc++] = byte;
}

static void db2(as *a, uint8_t b0, uint8_t b1)
{
    db(a, b0);
    db(a, b1);
}

static void nops(as *a, unsigned n)
{
    while (n-- > 0u)
        db(a, 0x00u);
}

/* LD A,value; LDH (reg),A */
static void ldh_write(as *a, uint8_t reg, uint8_t value)
{
    db2(a, 0x3Eu, value);
    db2(a, 0xE0u, reg);
}

/* KEY1 = 1 and STOP: the speed switch (Pan Docs, "FF4D - KEY1/SPD"). */
static void speed_switch(as *a)
{
    ldh_write(a, 0x4Du, 0x01u);
    db2(a, 0x10u, 0x00u); /* STOP */
}

/* JR op,target with target already emitted. */
static void jr_back(as *a, uint8_t op, unsigned target)
{
    db2(a, op, (uint8_t)(target - (a->pc + 2u)));
}

/* JR op,<later>: returns the offset byte to patch with jr_here(). */
static unsigned jr_forward(as *a, uint8_t op)
{
    db2(a, op, 0x00u);
    return a->pc - 1u;
}

static void jr_here(as *a, unsigned at)
{
    a->rom[at] = (uint8_t)(a->pc - (at + 1u));
}

/* JP target */
static void jp(as *a, unsigned target)
{
    db(a, 0xC3u);
    db2(a, (uint8_t)(target & 0xFFu), (uint8_t)(target >> 8));
}

/* LD HL,addr; LD BC,$0400; then 1,024 bytes of tile, every (mask + 1)th
 * column the marker tile 3. */
static void fill_map(as *a, uint8_t addr_hi, uint8_t mask, uint8_t tile)
{
    unsigned loop, skip;

    db(a, 0x21u); /* LD HL,addr */
    db2(a, 0x00u, addr_hi);
    db(a, 0x01u); /* LD BC,$0400 */
    db2(a, 0x00u, 0x04u);
    loop = a->pc;
    db(a, 0x7Du);        /* LD A,L */
    db2(a, 0xE6u, mask); /* AND mask */
    db2(a, 0x3Eu, tile); /* LD A,tile (flags kept) */
    skip = jr_forward(a, 0x20u);
    db2(a, 0x3Eu, 0x03u); /* LD A,3 */
    jr_here(a, skip);
    db(a, 0x22u); /* LD (HL+),A */
    db(a, 0x0Bu); /* DEC BC */
    db(a, 0x78u); /* LD A,B */
    db(a, 0xB1u); /* OR C */
    jr_back(a, 0x20u, loop);
}

/* Waits for VBlank, turns the LCD off, writes the tiles, both maps and
 * the registers, and clears the frame counters. With tiles_9000, tiles
 * 1-3 of the $9000 tile data, which LCDC.4 clear selects for the
 * background and the window, get the same rows with their two bit planes
 * swapped, so a fetch that reads one plane from each area shows. */
static void video_setup(as *a, uint8_t wy, int tiles_9000)
{
    static const uint8_t tile1_lo[2] = {0x0Fu, 0x33u};
    static const uint8_t tile2_lo[2] = {0xF0u, 0x3Cu};
    static const uint8_t tile2_hi[2] = {0x99u, 0xC3u};
    unsigned wait, row;

    wait = a->pc;
    db2(a, 0xF0u, 0x44u); /* LDH A,(LY) */
    db2(a, 0xFEu, 144u);  /* CP 144 */
    jr_back(a, 0x20u, wait);
    ldh_write(a, 0x40u, 0x00u); /* LCD off */
    if (a->ds)
        speed_switch(a);
    db(a, 0x21u); /* LD HL,$8010 */
    db2(a, 0x10u, 0x80u);
    for (row = 0; row < 8u; row++) {
        db2(a, 0x3Eu, tile1_lo[row & 1u]);
        db(a, 0x22u);
        db2(a, 0x3Eu, 0x55u);
        db(a, 0x22u);
    }
    for (row = 0; row < 8u; row++) {
        db2(a, 0x3Eu, tile2_lo[row & 1u]);
        db(a, 0x22u);
        db2(a, 0x3Eu, tile2_hi[row & 1u]);
        db(a, 0x22u);
    }
    for (row = 0; row < 8u; row++) {
        db2(a, 0x3Eu, 0x81u);
        db(a, 0x22u);
        db2(a, 0x3Eu, 0x18u);
        db(a, 0x22u);
    }
    if (tiles_9000) {
        db(a, 0x21u); /* LD HL,$9010 */
        db2(a, 0x10u, 0x90u);
        for (row = 0; row < 8u; row++) {
            db2(a, 0x3Eu, 0x55u);
            db(a, 0x22u);
            db2(a, 0x3Eu, tile1_lo[row & 1u]);
            db(a, 0x22u);
        }
        for (row = 0; row < 8u; row++) {
            db2(a, 0x3Eu, tile2_hi[row & 1u]);
            db(a, 0x22u);
            db2(a, 0x3Eu, tile2_lo[row & 1u]);
            db(a, 0x22u);
        }
        for (row = 0; row < 8u; row++) {
            db2(a, 0x3Eu, 0x18u);
            db(a, 0x22u);
            db2(a, 0x3Eu, 0x81u);
            db(a, 0x22u);
        }
    }
    fill_map(a, 0x98u, 3u, 1u);
    fill_map(a, 0x9Cu, 7u, 2u);
    ldh_write(a, 0x47u, 0xE4u); /* BGP */
    ldh_write(a, 0x42u, 0x00u); /* SCY */
    ldh_write(a, 0x4Au, wy);
    ldh_write(a, 0x4Bu, 7u);
    db(a, 0xAFu);         /* XOR A */
    db2(a, 0xE0u, 0x80u); /* LDH ($FF80),A */
    db2(a, 0xE0u, 0x81u); /* LDH ($FF81),A */
}

/* STAT's mode 2 interrupt, IE = ie, IF = 0, LCDC = lcdc, then EI and
 * HALT forever. */
static void start(as *a, uint8_t ie, uint8_t lcdc)
{
    unsigned loop;

    ldh_write(a, 0x41u, 0x20u); /* STAT: mode 2 interrupt */
    ldh_write(a, 0xFFu, ie);
    db(a, 0xAFu);
    db2(a, 0xE0u, 0x0Fu); /* IF = 0 */
    ldh_write(a, 0x40u, lcdc);
    db(a, 0xFBu); /* EI */
    loop = a->pc;
    db2(a, 0x76u, 0x00u); /* HALT; NOP */
    jr_back(a, 0x18u, loop);
}

/* --- CGB variants --------------------------------------------------------- */

/* Each "cgb-" ROM is the ROM it names with its header's CGB flag $80, so
 * the boot ROM hands over in CGB mode (Pan Docs, "The Cartridge Header",
 * $0143), and with the CGB's picture filled in as the LCD is off: the 64
 * bytes of each palette memory through BCPS/BCPD and OCPS/OCPD with
 * auto-increment, three tiles of VRAM bank 1 that differ from bank 0's
 * and whose rows differ from each other (so a Y flip shows), and both
 * background maps' attributes in bank 1, cycling palette, bank, X and Y
 * flip and priority in rhythms of their own (Pan Docs, "CGB Registers",
 * "VRAM Banks", "BG Map Attributes"). Objects take palette k % 8 and bank
 * 1 every fourth one; OBP1's bit stays set on odd ones, which CGB mode
 * ignores (Pan Docs, "OAM", byte 3). */
#define CGB_TABLES   0x3000u /* palettes: 64 BG bytes, then 64 OBJ bytes */
#define CGB_TILES    0x3080u /* 48 bytes: tiles 1-3 of bank 1 */
#define CGB_ATTRS    0x3100u /* 256 attribute bytes, 256-aligned */
#define CGB_BANK1    0x08u
#define CGB_PRIORITY 0x80u

static void cgb_tables(uint8_t *rom)
{
    unsigned i;

    for (i = 0; i < 64u; i++) {
        unsigned p = i >> 3, c = (i >> 1) & 3u;
        unsigned colour = ((p * 7u + c * 11u + 3u) & 31u)
                          | (((p * 13u + c * 5u + 9u) & 31u) << 5)
                          | (((p * 3u + c * 9u + 17u) & 31u) << 10);
        unsigned obj = colour ^ 0x5294u; /* every channel moved */

        rom[CGB_TABLES + i] = (uint8_t)((i & 1u) ? colour >> 8 : colour);
        rom[CGB_TABLES + 64u + i] = (uint8_t)((i & 1u) ? obj >> 8 : obj);
    }
    for (i = 0; i < 48u; i++)
        rom[CGB_TILES + i] = (uint8_t)((i * 0x3Bu + 0x17u) ^ (i << 3));
    for (i = 0; i < 256u; i++)
        rom[CGB_ATTRS + i] =
            (uint8_t)((i & 7u) | (i % 3u == 1u ? CGB_BANK1 : 0u)
                      | (i % 5u >= 3u ? 0x20u : 0u)
                      | ((i >> 5) & 1u ? 0x40u : 0u)
                      | (i % 7u == 0u ? CGB_PRIORITY : 0u));
}

/* LD HL,src; LD B,n; then n times A = (HL+), LDH (port),A. */
static void copy_to_port(as *a, unsigned src, uint8_t n, uint8_t port)
{
    unsigned loop;

    db(a, 0x21u);
    db2(a, (uint8_t)(src & 0xFFu), (uint8_t)(src >> 8));
    db2(a, 0x06u, n);
    loop = a->pc;
    db(a, 0x2Au); /* LD A,(HL+) */
    db2(a, 0xE0u, port);
    db(a, 0x05u); /* DEC B */
    jr_back(a, 0x20u, loop);
}

/* With the LCD off: both palette memories, then VBK = 1, tiles 1-3 and
 * the attributes of both maps ($9800-$9FFF, the 256-byte table over and
 * over), VBK = 0. */
static void cgb_setup(as *a)
{
    unsigned loop;

    if (!a->cgb)
        return;
    cgb_tables(a->rom);
    ldh_write(a, 0x68u, 0x80u); /* BCPS: index 0, auto-increment */
    copy_to_port(a, CGB_TABLES, 64u, 0x69u);
    ldh_write(a, 0x6Au, 0x80u); /* OCPS */
    copy_to_port(a, CGB_TABLES + 64u, 64u, 0x6Bu);
    ldh_write(a, 0x4Fu, 0x01u); /* VBK = 1 */
    db(a, 0x11u);               /* LD DE,tiles */
    db2(a, (uint8_t)(CGB_TILES & 0xFFu), (uint8_t)(CGB_TILES >> 8));
    db(a, 0x21u); /* LD HL,$8010 */
    db2(a, 0x10u, 0x80u);
    db2(a, 0x06u, 48u); /* LD B,48 */
    loop = a->pc;
    db(a, 0x1Au); /* LD A,(DE) */
    db(a, 0x13u); /* INC DE */
    db(a, 0x22u); /* LD (HL+),A */
    db(a, 0x05u); /* DEC B */
    jr_back(a, 0x20u, loop);
    db(a, 0x11u); /* LD DE,attributes */
    db2(a, 0x00u, (uint8_t)(CGB_ATTRS >> 8));
    db(a, 0x21u); /* LD HL,$9800 */
    db2(a, 0x00u, 0x98u);
    db(a, 0x01u); /* LD BC,$0800 */
    db2(a, 0x00u, 0x08u);
    loop = a->pc;
    db(a, 0x1Au); /* LD A,(DE) */
    db(a, 0x1Cu); /* INC E: the table wraps */
    db(a, 0x22u); /* LD (HL+),A */
    db(a, 0x0Bu); /* DEC BC */
    db(a, 0x78u); /* LD A,B */
    db(a, 0xB1u); /* OR C */
    jr_back(a, 0x20u, loop);
    ldh_write(a, 0x4Fu, 0x00u); /* VBK = 0 */
}

static void setup(as *a, const window_rom *r)
{
    video_setup(a, r->wy, 0);
    cgb_setup(a);
    start(a, 0x02u, r->lcdc); /* IE: STAT */
}

/* As line 0 starts: $FF80 + 1, wrapping at 168 into $FF81 + 1 (& 7),
 * which is also written to SCX unless scx0 (SCX stays 0); leaves A =
 * $FF80 written back. */
static void count_frame_scx(as *a, int scx0)
{
    unsigned nowrap;

    db2(a, 0xF0u, 0x80u); /* LDH A,($FF80) */
    db(a, 0x3Cu);         /* INC A */
    db2(a, 0xFEu, 168u);  /* CP 168 */
    nowrap = jr_forward(a, 0x20u);
    db2(a, 0xF0u, 0x81u); /* LDH A,($FF81) */
    db(a, 0x3Cu);
    db2(a, 0xE6u, 7u); /* AND 7 */
    db2(a, 0xE0u, 0x81u);
    if (!scx0)
        db2(a, 0xE0u, 0x43u); /* SCX */
    db(a, 0xAFu);
    jr_here(a, nowrap);
    db2(a, 0xE0u, 0x80u); /* LDH ($FF80),A */
}

static void count_frame(as *a)
{
    count_frame_scx(a, 0);
}

static void sweep_handler(as *a, const window_rom *r)
{
    unsigned not_zero;

    db(a, 0xF5u);         /* PUSH AF */
    db2(a, 0xF0u, 0x44u); /* LDH A,(LY) */
    db(a, 0xB7u);         /* OR A */
    not_zero = jr_forward(a, 0x20u);
    count_frame(a);
    db2(a, 0xE0u, 0x4Bu); /* WX = frame counter */
    jr_here(a, not_zero);
    nops(a, r->sweep_delay);
    ldh_write(a, 0x40u, 0xF0u);
    nops(a, 6u);
    ldh_write(a, 0x40u, 0xF1u);
    db(a, 0xF1u); /* POP AF */
    db(a, 0xD9u); /* RETI */
}

static void slide(as *a);

static void write_handler(as *a, const window_rom *r)
{
    unsigned not_zero;

    db(a, 0xF5u);         /* PUSH AF */
    db(a, 0xE5u);         /* PUSH HL */
    db2(a, 0xF0u, 0x44u); /* LDH A,(LY) */
    db(a, 0xB7u);         /* OR A */
    not_zero = jr_forward(a, 0x20u);
    count_frame_scx(a, r->wx == WX_SCX0);
    switch (r->wx) {
    case WX_FRAME:
        db2(a, 0xE0u, 0x4Bu);
        break;
    case WX_166:
        ldh_write(a, 0x4Bu, 166u);
        break;
    case WX_0:
        ldh_write(a, 0x4Bu, 0u);
        db2(a, 0xF0u, 0x80u);
        db2(a, 0xE6u, 7u);
        db2(a, 0xE0u, 0x43u);
        break;
    case WX_47:
        ldh_write(a, 0x4Bu, 47u);
        break;
    case WX_SCX0:
        db2(a, 0xE0u, 0x4Bu);
        break;
    }
    if (r->reg == 0x4Au)
        ldh_write(a, 0x4Au, r->wy); /* WY back to its value each frame */
    jr_here(a, not_zero);
    slide(a);
    if (r->v1 == V1_LY) {
        db2(a, 0xF0u, 0x44u);
        db2(a, 0xE0u, r->reg);
    } else if (r->v1 == V1_FRAME) {
        db2(a, 0xF0u, 0x80u);
        db2(a, 0xE0u, r->reg);
    } else {
        ldh_write(a, r->reg, (uint8_t)r->v1);
    }
    nops(a, r->gap);
    if (r->v2 >= 0)
        ldh_write(a, r->reg, (uint8_t)r->v2);
    db(a, 0xE1u); /* POP HL */
    db(a, 0xF1u); /* POP AF */
    db(a, 0xD9u); /* RETI */
}

/* JP slide + 15 - (LY & 15), then the 15 NOPs of the slide: what follows
 * runs one M-cycle later on each line. Uses A and HL. In double speed an
 * M-cycle is 2 dots, so the slide is 31 - (LY & 31) NOPs after 12 more:
 * the write still lands inside mode 3, over 64 dots of it. */
static void slide(as *a)
{
    unsigned add_at, hi_at, target;
    uint8_t mask = a->ds ? 0x1Fu : 0x0Fu;

    nops(a, a->ds ? 12u : 0u);
    db2(a, 0xF0u, 0x44u); /* LDH A,(LY) */
    db2(a, 0xE6u, mask);  /* AND 15 */
    db(a, 0x2Fu);         /* CPL */
    db2(a, 0xE6u, mask);  /* AND 15 */
    db2(a, 0xC6u, 0x00u); /* ADD A,low(slide) */
    add_at = a->pc - 1u;
    db(a, 0x6Fu);         /* LD L,A */
    db2(a, 0x3Eu, 0x00u); /* LD A,high(slide) */
    hi_at = a->pc - 1u;
    db2(a, 0xCEu, 0x00u); /* ADC A,0 */
    db(a, 0x67u);         /* LD H,A */
    db(a, 0xE9u);         /* JP HL */
    target = a->pc;
    a->rom[add_at] = (uint8_t)(target & 0xFFu);
    a->rom[hi_at] = (uint8_t)(target >> 8);
    nops(a, mask);
}

/* --- Object ROMs ---------------------------------------------------------- */

/* Group g of ten objects: its first line and the X step between its
 * objects. */
static const uint8_t group_line[4] = {8u, 40u, 72u, 104u};
static const uint8_t group_step[4] = {0u, 1u, 8u, 15u};

/* Object k's tile and attributes, k = 0-9 in its group: palette, X and Y
 * flips and the background priority in four different rhythms. */
static uint8_t object_tile(unsigned k)
{
    return (uint8_t)(1u + k % 3u);
}

static uint8_t object_attributes(const as *a, unsigned k)
{
    unsigned cgb = a->cgb ? (k & 7u) | (k % 4u == 3u ? CGB_BANK1 : 0u) : 0u;

    return (uint8_t)(((k & 1u) ? 0x10u : 0u) | ((k & 2u) ? 0x20u : 0u)
                     | ((k & 4u) ? 0x40u : 0u) | (k % 3u == 0u ? 0x80u : 0u)
                     | cgb);
}

/* The window ROMs' setup, with OBP0 = $E4, OBP1 = $1B, WX and the 40
 * objects at X = 0, and IE = VBlank and STAT. */
static void object_setup(as *a, const object_rom *r)
{
    unsigned g, k;

    /* A ROM that toggles LCDC.4 fills the tile data the clear bit selects. */
    video_setup(a, r->wy, r->reg == 0x40u && ((r->v1 ^ r->v2) & 0x10u) != 0u);
    cgb_setup(a);
    ldh_write(a, 0x48u, 0xE4u);
    ldh_write(a, 0x49u, 0x1Bu);
    ldh_write(a, 0x4Bu, r->wx);
    db(a, 0x21u); /* LD HL,$FE00 */
    db2(a, 0x00u, 0xFEu);
    for (g = 0; g < 4u; g++)
        for (k = 0; k < 10u; k++) {
            db2(a, 0x36u, (uint8_t)(16u + group_line[g])); /* LD (HL),n */
            db(a, 0x2Cu);                                  /* INC L */
            db2(a, 0x36u, 0x00u);
            db(a, 0x2Cu);
            db2(a, 0x36u, object_tile(k));
            db(a, 0x2Cu);
            db2(a, 0x36u, object_attributes(a, k));
            db(a, 0x2Cu);
        }
    if (r->pre > 0u) {
        db(a, 0x21u); /* LD HL,$FF40, kept for the early handler */
        db2(a, 0x40u, 0xFFu);
    }
    start(a, 0x03u, r->lcdc); /* IE: VBlank and STAT */
}

/* VBlank: count the frame, write SCX (count_frame), WX = frame if asked,
 * then X = frame + k * step for each group's object k. */
static void object_vblank_handler(as *a, const object_rom *r)
{
    unsigned g, k;

    db(a, 0xF5u); /* PUSH AF */
    db(a, 0xC5u); /* PUSH BC */
    db(a, 0xE5u); /* PUSH HL */
    count_frame(a);
    if (r->wx_frame)
        db2(a, 0xE0u, 0x4Bu); /* WX = frame counter */
    db(a, 0x21u);             /* LD HL,$FE01 */
    db2(a, 0x01u, 0xFEu);
    for (g = 0; g < 4u; g++) {
        db2(a, 0xF0u, 0x80u); /* LDH A,($FF80) */
        for (k = 0; k < 10u; k++) {
            db(a, 0x77u);                 /* LD (HL),A */
            db2(a, 0xC6u, group_step[g]); /* ADD A,step */
            db(a, 0x47u);                 /* LD B,A */
            db(a, 0x7Du);                 /* LD A,L */
            db2(a, 0xC6u, 4u);            /* ADD A,4 */
            db(a, 0x6Fu);                 /* LD L,A */
            db(a, 0x78u);                 /* LD A,B */
        }
    }
    db(a, 0xE1u); /* POP HL */
    db(a, 0xC1u); /* POP BC */
    db(a, 0xF1u); /* POP AF */
    db(a, 0xD9u); /* RETI */
}

/* STAT, mode 2 of every line: `reg` = v1 at the sliding delay, `gap`
 * NOPs, `reg` = v2. */
static void object_stat_handler(as *a, const object_rom *r)
{
    db(a, 0xF5u); /* PUSH AF */
    db(a, 0xE5u); /* PUSH HL */
    slide(a);
    ldh_write(a, r->reg, r->v1);
    nops(a, r->gap);
    ldh_write(a, r->reg, r->v2);
    db(a, 0xE1u); /* POP HL */
    db(a, 0xF1u); /* POP AF */
    db(a, 0xD9u); /* RETI */
}

static void make_object_rom(as *a, const object_rom *r)
{
    unsigned vblank, stat;

    a->pc = 0x0150u;
    object_setup(a, r);
    vblank = 0x0800u; /* past the setup, which fills OAM byte by byte */
    if (a->pc > vblank)
        abort();
    a->pc = vblank;
    object_vblank_handler(a, r);
    stat = a->pc;
    object_stat_handler(a, r);
    a->pc = 0x0040u; /* VBlank interrupt vector */
    jp(a, vblank);
    a->pc = 0x0048u; /* STAT interrupt vector */
    if (r->pre > 0u) {
        nops(a, r->pre);
        db2(a, 0x36u, r->v1); /* LD (HL),v1 */
        nops(a, r->gap);
        db2(a, 0x36u, r->v2); /* LD (HL),v2 */
        if (r->probe) {
            /* BGP = $1B for 2 NOPs: where it lands shows how long the
             * line's mode 3 has run so far. */
            db2(a, 0x3Eu, 0x1Bu); /* LD A,$1B */
            db2(a, 0xE0u, 0x47u); /* LDH (BGP),A */
            nops(a, 2u);
            db2(a, 0x3Eu, 0xE4u); /* LD A,$E4 */
            db2(a, 0xE0u, 0x47u); /* LDH (BGP),A */
        }
        db(a, 0xD9u); /* RETI */
        return;
    }
    jp(a, stat);
}

/* The CGB variants (cgb_setup): "cgb-" and the ROM each one builds. */
static const char *const cgb_roms[] = {
    "cgb-objects-lcdc0-1",    "cgb-objects-lcdc0-2",
    "cgb-objects-lcdc0-3",    "cgb-objects-tall",
    "cgb-objects-scy",        "cgb-objects-window-1",
    "cgb-objects-window-2",   "cgb-objects-lcdc1-1",
    "cgb-objects-lcdc1-2",    "cgb-objects-lcdc1-3",
    "cgb-objects-lcdc3",      "cgb-objects-obp1",
    "cgb-objects-obp1-lcdc0", "cgb-window-sweep-8",
    "cgb-window-lcdc5-1",     "cgb-window-wx-1",
    "cgb-window-wx0-1",       "cgb-window-wx-conflict-1",
    "cgb-window-wx-static",   "cgb-window-wx0-static",
};

#define CGB_ROM_COUNT (sizeof cgb_roms / sizeof cgb_roms[0])

/* The double speed variants: each is the ROM it names as its "cgb-"
 * variant would be, with KEY1 = 1 and STOP as soon as the LCD
 * is off, so everything after runs in double speed (Pan Docs, "FF4D -
 * KEY1/SPD"; docs/research/phase-15.md, step 13). An M-cycle is 2 dots
 * there, so the sliding delay has 32 steps (slide). Left out: the ROMs
 * that write BGP or OBP0, which CGB mode ignores, and those that differ
 * from another only in a delay of the DMG's LCDC.1 cases. */
static const char *const ds_roms[] = {
    "ds-window-sweep-8",       "ds-window-sweep-9",
    "ds-window-lcdc5-1",       "ds-window-lcdc5-2",
    "ds-window-lcdc5-3",       "ds-window-lcdc5-4",
    "ds-window-lcdc5-5",       "ds-window-lcdc5-6",
    "ds-window-wx-1",          "ds-window-wx-2",
    "ds-window-wx-3",          "ds-window-wx-4",
    "ds-window-wy-1",          "ds-window-wy-2",
    "ds-window-wy-3",          "ds-window-wx-conflict-1",
    "ds-window-wx-conflict-2", "ds-window-wx0-1",
    "ds-window-wx0-2",         "ds-window-wx0-3",
    "ds-window-wx-static",     "ds-window-wx0-static",
    "ds-objects-lcdc0-1",      "ds-objects-lcdc0-2",
    "ds-objects-lcdc0-3",      "ds-objects-scy",
    "ds-objects-tall",         "ds-objects-window-1",
    "ds-objects-window-2",     "ds-objects-window-lcdc5",
    "ds-objects-window-wx",    "ds-objects-obp1",
    "ds-objects-lcdc1-1",      "ds-objects-lcdc1-2",
    "ds-objects-lcdc1-3",      "ds-objects-lcdc1-e14",
    "ds-objects-lcdc1-e17",    "ds-objects-lcdc1-p21",
    "ds-objects-lcdc1-p25",    "ds-objects-lcdc2",
    "ds-objects-lcdc3",        "ds-objects-lcdc4",
    "ds-objects-lcdc6",
};

#define DS_ROM_COUNT (sizeof ds_roms / sizeof ds_roms[0])
_Static_assert(WINDOW_ROM_COUNT + OBJECT_ROM_COUNT + CGB_ROM_COUNT
                       + DS_ROM_COUNT
                   == GBSC_PPU_ROM_COUNT,
               "GBSC_PPU_ROM_COUNT counts every ROM");

const char *gbsc_ppu_rom_name(unsigned i)
{
    if (i < WINDOW_ROM_COUNT)
        return roms[i].name;
    i -= WINDOW_ROM_COUNT;
    if (i < OBJECT_ROM_COUNT)
        return object_roms[i].name;
    i -= OBJECT_ROM_COUNT;
    if (i < CGB_ROM_COUNT)
        return cgb_roms[i];
    i -= CGB_ROM_COUNT;
    return i < DS_ROM_COUNT ? ds_roms[i] : NULL;
}

static int make_rom(uint8_t *rom, const char *name, int cgb, int ds);

int gbsc_make_ppu_rom(uint8_t *rom, const char *name)
{
    unsigned i;

    for (i = 0; i < CGB_ROM_COUNT; i++)
        if (strcmp(cgb_roms[i], name) == 0)
            return make_rom(rom, name + 4, 1, 0);
    for (i = 0; i < DS_ROM_COUNT; i++)
        if (strcmp(ds_roms[i], name) == 0)
            return make_rom(rom, name + 3, 1, 1);
    return make_rom(rom, name, 0, 0);
}

/* Sets the header's CGB flag (a "cgb-" variant), then its title and
 * checksums. */
static void finish(uint8_t *rom, int cgb, const char *title)
{
    if (cgb)
        rom[0x0143] = 0x80u;
    gbsc_rom_finish(rom, title);
}

static int make_rom(uint8_t *rom, const char *name, int cgb, int ds)
{
    const window_rom *r = NULL;
    unsigned i, handler;
    as a;

    for (i = 0; i < WINDOW_ROM_COUNT; i++)
        if (strcmp(roms[i].name, name) == 0)
            r = &roms[i];
    memset(rom, 0x00, GBSC_ROM_SIZE);
    a.rom = rom;
    a.cgb = cgb;
    a.ds = ds;
    for (i = 0; r == NULL && i < OBJECT_ROM_COUNT; i++)
        if (strcmp(object_roms[i].name, name) == 0) {
            make_object_rom(&a, &object_roms[i]);
            a.pc = 0x0100u; /* entry point: NOP; JP $0150 */
            db(&a, 0x00u);
            jp(&a, 0x0150u);
            finish(rom, cgb, "GB-C OBJECTS");
            return 0;
        }
    if (r == NULL)
        return -1;
    /* The sweep handler follows the main loop, the write handler sits at
     * $0400. */
    a.pc = 0x0150u;
    setup(&a, r);
    if (a.pc > 0x0400u)
        abort();
    handler = r->sweep_delay > 0u ? a.pc : 0x0400u;
    a.pc = handler;
    if (r->sweep_delay > 0u)
        sweep_handler(&a, r);
    else
        write_handler(&a, r);
    a.pc = 0x0048u; /* STAT interrupt vector */
    jp(&a, handler);
    a.pc = 0x0100u; /* entry point: NOP; JP $0150 */
    db(&a, 0x00u);
    jp(&a, 0x0150u);
    finish(rom, cgb, "GB-C WINDOW");
    return 0;
}
