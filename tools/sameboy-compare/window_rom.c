/*
 * window_rom.c - synthetic window ROMs. See window_rom.h. SM83 opcodes from
 * Pan Docs ("CPU Instruction Set"); memory map and registers from Pan Docs.
 *
 * Every ROM shares one setup: wait for VBlank, turn the LCD off, write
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
 */
#include "window_rom.h"

#include "rom.h"

#include <string.h>

#define V1_LY 0x1FFu    /* v1: write LY's value */
#define V1_FRAME 0x2FFu /* v1: write the frame counter $FF80 */

typedef enum wx_mode {
    WX_FRAME, /* WX = frame counter, SCX = wraps & 7 (the sweep's too) */
    WX_166,   /* WX = 166: the window never starts inside a line */
    WX_0,     /* WX = 0, SCX = frame counter & 7 */
    WX_47     /* WX = 47 */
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

static const window_rom roms[GBSC_WINDOW_ROM_COUNT] = {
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
    {"window-wx-conflict-1", 0, 0x4Bu, V1_FRAME, 0xA6, 4u, 0xF1u, 16u,
     WX_166},
    {"window-wx-conflict-2", 0, 0x4Bu, V1_FRAME, 0xA6, 1u, 0xF1u, 16u,
     WX_166},
    /* WX = 0 against every SCX % 8. */
    {"window-wx0-1", 0, 0x40u, 0xF1u, 0xD1, 3u, 0xD1u, 16u, WX_0},
    {"window-wx0-2", 0, 0x40u, 0xF1u, 0xD1, 0u, 0xD1u, 16u, WX_0},
    {"window-wx0-3", 0, 0x4Au, V1_LY, -1, 0u, 0xF1u, 200u, WX_0},
};

/* --- A minimal assembler -------------------------------------------------- */

typedef struct as {
    uint8_t *rom;
    unsigned pc;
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
    db(a, 0x7Du);          /* LD A,L */
    db2(a, 0xE6u, mask);   /* AND mask */
    db2(a, 0x3Eu, tile);   /* LD A,tile (flags kept) */
    skip = jr_forward(a, 0x20u);
    db2(a, 0x3Eu, 0x03u);  /* LD A,3 */
    jr_here(a, skip);
    db(a, 0x22u);          /* LD (HL+),A */
    db(a, 0x0Bu);          /* DEC BC */
    db(a, 0x78u);          /* LD A,B */
    db(a, 0xB1u);          /* OR C */
    jr_back(a, 0x20u, loop);
}

static void setup(as *a, const window_rom *r)
{
    static const uint8_t tile1_lo[2] = {0x0Fu, 0x33u};
    static const uint8_t tile2_lo[2] = {0xF0u, 0x3Cu};
    static const uint8_t tile2_hi[2] = {0x99u, 0xC3u};
    unsigned wait, row, loop;

    wait = a->pc;
    db2(a, 0xF0u, 0x44u); /* LDH A,(LY) */
    db2(a, 0xFEu, 144u);  /* CP 144 */
    jr_back(a, 0x20u, wait);
    ldh_write(a, 0x40u, 0x00u); /* LCD off */
    db(a, 0x21u);               /* LD HL,$8010 */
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
    fill_map(a, 0x98u, 3u, 1u);
    fill_map(a, 0x9Cu, 7u, 2u);
    ldh_write(a, 0x47u, 0xE4u); /* BGP */
    ldh_write(a, 0x42u, 0x00u); /* SCY */
    ldh_write(a, 0x4Au, r->wy);
    ldh_write(a, 0x4Bu, 7u);
    db(a, 0xAFu);         /* XOR A */
    db2(a, 0xE0u, 0x80u); /* LDH ($FF80),A */
    db2(a, 0xE0u, 0x81u); /* LDH ($FF81),A */
    ldh_write(a, 0x41u, 0x20u); /* STAT: mode 2 interrupt */
    ldh_write(a, 0xFFu, 0x02u); /* IE: STAT */
    db(a, 0xAFu);
    db2(a, 0xE0u, 0x0Fu); /* IF = 0 */
    ldh_write(a, 0x40u, r->lcdc);
    db(a, 0xFBu); /* EI */
    loop = a->pc;
    db2(a, 0x76u, 0x00u); /* HALT; NOP */
    jr_back(a, 0x18u, loop);
}

/* As line 0 starts: $FF80 + 1, wrapping at 168 into $FF81 + 1 (& 7),
 * which is also written to SCX; leaves A = $FF80 written back. */
static void count_frame(as *a)
{
    unsigned nowrap;

    db2(a, 0xF0u, 0x80u); /* LDH A,($FF80) */
    db(a, 0x3Cu);         /* INC A */
    db2(a, 0xFEu, 168u);  /* CP 168 */
    nowrap = jr_forward(a, 0x20u);
    db2(a, 0xF0u, 0x81u); /* LDH A,($FF81) */
    db(a, 0x3Cu);
    db2(a, 0xE6u, 7u);    /* AND 7 */
    db2(a, 0xE0u, 0x81u);
    db2(a, 0xE0u, 0x43u); /* SCX */
    db(a, 0xAFu);
    jr_here(a, nowrap);
    db2(a, 0xE0u, 0x80u); /* LDH ($FF80),A */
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

static void write_handler(as *a, const window_rom *r)
{
    unsigned not_zero, add_at, hi_at, slide;

    db(a, 0xF5u);         /* PUSH AF */
    db(a, 0xE5u);         /* PUSH HL */
    db2(a, 0xF0u, 0x44u); /* LDH A,(LY) */
    db(a, 0xB7u);         /* OR A */
    not_zero = jr_forward(a, 0x20u);
    count_frame(a);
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
    }
    if (r->reg == 0x4Au)
        ldh_write(a, 0x4Au, r->wy); /* WY back to its value each frame */
    jr_here(a, not_zero);
    /* JP slide + 15 - (LY & 15): one M-cycle later on each line. */
    db2(a, 0xF0u, 0x44u); /* LDH A,(LY) */
    db2(a, 0xE6u, 0x0Fu); /* AND 15 */
    db(a, 0x2Fu);         /* CPL */
    db2(a, 0xE6u, 0x0Fu); /* AND 15 */
    db2(a, 0xC6u, 0x00u); /* ADD A,low(slide) */
    add_at = a->pc - 1u;
    db(a, 0x6Fu);         /* LD L,A */
    db2(a, 0x3Eu, 0x00u); /* LD A,high(slide) */
    hi_at = a->pc - 1u;
    db2(a, 0xCEu, 0x00u); /* ADC A,0 */
    db(a, 0x67u);         /* LD H,A */
    db(a, 0xE9u);         /* JP HL */
    slide = a->pc;
    a->rom[add_at] = (uint8_t)(slide & 0xFFu);
    a->rom[hi_at] = (uint8_t)(slide >> 8);
    nops(a, 15u);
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

const char *gbsc_window_rom_name(unsigned i)
{
    return i < GBSC_WINDOW_ROM_COUNT ? roms[i].name : NULL;
}

int gbsc_make_window_rom(uint8_t *rom, const char *name)
{
    const window_rom *r = NULL;
    unsigned i, handler;
    as a;

    for (i = 0; i < GBSC_WINDOW_ROM_COUNT; i++)
        if (strcmp(roms[i].name, name) == 0)
            r = &roms[i];
    if (r == NULL)
        return -1;
    memset(rom, 0x00, GBSC_ROM_SIZE);
    a.rom = rom;
    /* The sweep handler follows the main loop, the write handler sits at
     * $0400. */
    a.pc = 0x0150u;
    setup(&a, r);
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
    gbsc_rom_finish(rom, "GB-C WINDOW");
    return 0;
}
