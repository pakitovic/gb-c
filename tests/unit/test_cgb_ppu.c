/*
 * The CGB's picture in CGB mode (docs/research/phase-15.md, step 4: M5's
 * ports, M6; ROADMAP, phase 15 gate, "Unit tests for each register and
 * predicate, each citing its source").
 *
 * Each case starts a CGB-E from the boot ROM's handoff on a cartridge
 * whose CGB flag is $80, writes VRAM, OAM and the palettes with the LCD
 * off, then runs the PPU dot by dot through line 8 and reads the pixels
 * it leaves in the framebuffer, 15-bit colours. Each expected value cites
 * Pan Docs ("CGB Registers", "BG Map Attributes", "OAM", "LCDC.0") or
 * SameBoy (Core/display.c and Core/memory.c at commit ea667ad7).
 */
#include "core.h"

#include <stdlib.h>
#include <string.h>

#include "gbt.h"

#define ROM_SIZE 0x8000u

#define LCDC 0xFF40u
#define SCX  0xFF43u
#define VBK  0xFF4Fu
#define BCPS 0xFF68u
#define BCPD 0xFF69u
#define OCPS 0xFF6Au
#define OCPD 0xFF6Bu

/* LCDC bits (Pan Docs, "LCDC"). */
#define LCD_ON     0x80u
#define TILES_8000 0x10u
#define OBJ_ON     0x02u
#define BG_ON      0x01u

/* Attribute bits, of a map entry and of an object (Pan Docs). */
#define A_BANK1    0x08u
#define A_X_FLIP   0x20u
#define A_Y_FLIP   0x40u
#define A_PRIORITY 0x80u
#define A_OBP1     0x10u

typedef struct bench {
    gb_core_t *gb;
    uint8_t rom[ROM_SIZE];
    gb_pixel screen[GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT];
} bench;

static bench *bench_model(gb_model model, uint8_t flag)
{
    bench *b = calloc(1, sizeof *b);
    void *memory = malloc(gb_core_size());

    if (b == NULL || memory == NULL)
        abort();
    b->rom[0x0100u] = 0x18u; /* JR -2 */
    b->rom[0x0101u] = 0xFEu;
    b->rom[0x0143u] = flag;
    if (gb_init(memory, gb_core_size(), model, &b->gb) != GB_OK
        || gb_load_rom(b->gb, b->rom, sizeof b->rom) != GB_OK)
        abort();
    gb_set_framebuffer(b->gb, b->screen);
    gb_reset(b->gb);
    return b;
}

static bench *bench_new(void)
{
    return bench_model(GB_MODEL_CGB_E, 0x80u);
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

/* Colour c of palette p, as the cases write it: every one different. */
static gb_pixel bg_colour(unsigned p, unsigned c)
{
    return (gb_pixel)(0x0421u * (p * 4u + c + 1u));
}

static gb_pixel obj_colour(unsigned p, unsigned c)
{
    return (gb_pixel)(0x4000u | (p * 4u + c + 1u));
}

/* LCD off, both VRAM banks and OAM cleared, SCX 0, and both palette
 * memories filled with bg_colour() and obj_colour() through the ports. */
static void lcd_off_and_clear(bench *b)
{
    unsigned addr, bank, i;

    wr(b, LCDC, 0x00u);
    for (bank = 0; bank < 2u; bank++) {
        wr(b, VBK, (uint8_t)bank);
        for (addr = 0x8000u; addr < 0xA000u; addr++)
            wr(b, (uint16_t)addr, 0x00u);
    }
    wr(b, VBK, 0x00u);
    for (addr = 0xFE00u; addr < 0xFEA0u; addr++)
        wr(b, (uint16_t)addr, 0x00u);
    wr(b, SCX, 0x00u);
    wr(b, BCPS, 0x80u);
    wr(b, OCPS, 0x80u);
    for (i = 0; i < 32u; i++) {
        gb_pixel bg = bg_colour(i / 4u, i % 4u);
        gb_pixel obj = obj_colour(i / 4u, i % 4u);

        wr(b, BCPD, (uint8_t)(bg & 0xFFu));
        wr(b, BCPD, (uint8_t)(bg >> 8));
        wr(b, OCPD, (uint8_t)(obj & 0xFFu));
        wr(b, OCPD, (uint8_t)(obj >> 8));
    }
}

/* Tile `tile` ($8000 + 16 * tile) of VRAM bank `bank`: every row `lo`,
 * `hi`, but row 0, `lo0`, `hi0`. */
static void tile(bench *b, unsigned bank, unsigned tile, uint8_t lo0,
                 uint8_t hi0, uint8_t lo, uint8_t hi)
{
    unsigned row;
    uint16_t addr = (uint16_t)(0x8000u + 16u * tile);

    wr(b, VBK, (uint8_t)bank);
    for (row = 0; row < 8u; row++) {
        wr(b, (uint16_t)(addr + 2u * row), row == 0u ? lo0 : lo);
        wr(b, (uint16_t)(addr + 2u * row + 1u), row == 0u ? hi0 : hi);
    }
    wr(b, VBK, 0x00u);
}

/* Map row 1 (lines 8-15), column `col`: tile number and attributes. */
static void map_entry(bench *b, unsigned col, uint8_t number, uint8_t attr)
{
    wr(b, VBK, 0x00u);
    wr(b, (uint16_t)(0x9820u + col), number);
    wr(b, VBK, 0x01u);
    wr(b, (uint16_t)(0x9820u + col), attr);
    wr(b, VBK, 0x00u);
}

/* Object `i` on lines 8-15 at screen x = x - 8. */
static void object(bench *b, unsigned i, uint8_t x, uint8_t number,
                   uint8_t attr)
{
    uint16_t addr = (uint16_t)(0xFE00u + 4u * i);

    wr(b, addr, 16u + 8u);
    wr(b, (uint16_t)(addr + 1u), x);
    wr(b, (uint16_t)(addr + 2u), number);
    wr(b, (uint16_t)(addr + 3u), attr);
}

static unsigned mode(const bench *b)
{
    return rd(b, 0xFF41u) & 3u;
}

/* LCD on with LCDC = LCD_ON | lcdc, line 8 drawn; returns the dot mode 3
 * ended on. */
static unsigned draw_line_8(bench *b, uint8_t lcdc)
{
    wr(b, LCDC, (uint8_t)(LCD_ON | lcdc));
    while (b->gb->ppu.line != 8u || b->gb->ppu.dot != 88u)
        gb_ppu_advance(b->gb, GB_TICKS_PER_CLOCK);
    while (mode(b) == 3u)
        gb_ppu_advance(b->gb, GB_TICKS_PER_CLOCK);
    return b->gb->ppu.dot;
}

static gb_pixel px(const bench *b, unsigned x)
{
    return b->screen[8u * GB_SCREEN_WIDTH + x];
}

/* The index registers keep bits 5-0 and bit 7, bit 6 reads 1; a data
 * port's write stores at the index, which moves on only with bit 7 set,
 * wrapping from 63 to 0 with bit 7 kept; reading does not move it (Pan
 * Docs, "LCD Color Palettes (CGB only)"; memory.c:1680-1695). */
static void test_palette_ports(gbt_ctx *t)
{
    bench *b = bench_new();
    unsigned i;

    wr(b, BCPS, 0x05u);
    GBT_CHECK(t, rd(b, BCPS) == 0x45u);
    wr(b, BCPD, 0x12u);
    wr(b, BCPD, 0x34u);
    GBT_CHECK(t, rd(b, BCPS) == 0x45u);
    GBT_CHECK(t, b->gb->ppu.bg_palettes[5] == 0x34u);
    GBT_CHECK(t, rd(b, BCPD) == 0x34u && rd(b, BCPS) == 0x45u);
    wr(b, BCPS, 0xBEu);
    wr(b, BCPD, 0x56u);
    wr(b, BCPD, 0x78u);
    GBT_CHECK(t, rd(b, BCPS) == 0xC0u); /* wrapped to 0, bit 7 kept */
    GBT_CHECK(t, b->gb->ppu.bg_palettes[62] == 0x56u);
    GBT_CHECK(t, b->gb->ppu.bg_palettes[63] == 0x78u);
    wr(b, BCPS, 0xFFu); /* bit 6 written too: the carry leaves bit 7 */
    wr(b, BCPD, 0x9Au);
    GBT_CHECK(t, rd(b, BCPS) == 0xC0u);
    GBT_CHECK(t, b->gb->ppu.bg_palettes[63] == 0x9Au);
    wr(b, OCPS, 0x80u);
    for (i = 0; i < 64u; i++)
        wr(b, OCPD, (uint8_t)(i ^ 0xA5u));
    GBT_CHECK(t, rd(b, OCPS) == 0xC0u);
    for (i = 0; i < 64u; i++)
        GBT_CHECK(t, b->gb->ppu.obj_palettes[i] == (uint8_t)(i ^ 0xA5u));
    wr(b, OCPS, 0x07u);
    GBT_CHECK(t, rd(b, OCPD) == (uint8_t)(7u ^ 0xA5u));
    bench_free(b);
}

/* In compatibility mode, once the boot ROM is unmapped, the data ports
 * read $FF and drop writes (memory.c:701-702, 1674-1678); a DMG has no
 * such registers. */
static void test_palette_ports_dead(gbt_ctx *t)
{
    bench *b = bench_model(GB_MODEL_CGB_E, 0x00u);
    uint8_t before = b->gb->ppu.bg_palettes[0];

    wr(b, BCPS, 0x80u);
    wr(b, BCPD, (uint8_t)~before);
    GBT_CHECK(t, b->gb->ppu.bg_palettes[0] == before);
    GBT_CHECK(t, rd(b, BCPD) == 0xFFu && rd(b, OCPD) == 0xFFu);
    bench_free(b);
    b = bench_model(GB_MODEL_DMG_B, 0x80u);
    GBT_CHECK(t, rd(b, BCPD) == 0xFFu && rd(b, OCPD) == 0xFFu);
    bench_free(b);
}

/* A map entry's attributes, in VRAM bank 1 at the same address: bits 2-0
 * the palette, bit 3 the tile's bank, bit 5 X flip, bit 6 Y flip (Pan
 * Docs, "BG Map Attributes"; display.c:1132-1150, fetcher). Tile 1 is
 * colour 1 in bank 0 and colour 2 in bank 1; tile 2's row 0 has its left
 * pixel colour 3 and the rest colour 0, its other rows all colour 1. */
static void test_bg_attributes(gbt_ctx *t)
{
    bench *b = bench_new();
    unsigned pass;

    lcd_off_and_clear(b);
    tile(b, 0u, 1u, 0xFFu, 0x00u, 0xFFu, 0x00u);
    tile(b, 1u, 1u, 0x00u, 0xFFu, 0x00u, 0xFFu);
    tile(b, 0u, 2u, 0x80u, 0x80u, 0xFFu, 0x00u);
    map_entry(b, 0u, 1u, 3u);
    map_entry(b, 1u, 1u, (uint8_t)(5u | A_BANK1));
    map_entry(b, 2u, 2u, 6u);
    map_entry(b, 3u, 2u, (uint8_t)(6u | A_X_FLIP));
    map_entry(b, 4u, 2u, (uint8_t)(7u | A_Y_FLIP));
    for (pass = 0; pass < 2u; pass++) {
        /* An object of tile 0, transparent, keeps the line out of the
         * batch: its pixels come from the fetcher, not plane_pixel(). */
        object(b, 0u, 160u, 0u, 0u);
        if (pass == 0u)
            wr(b, 0xFE00u, 0u); /* Y = 0: on no line */
        draw_line_8(b, TILES_8000 | OBJ_ON | BG_ON);
        GBT_CHECK(t, px(b, 0u) == bg_colour(3u, 1u));
        GBT_CHECK(t, px(b, 8u) == bg_colour(5u, 2u));
        GBT_CHECK(t, px(b, 16u) == bg_colour(6u, 3u));
        GBT_CHECK(t, px(b, 17u) == bg_colour(6u, 0u));
        GBT_CHECK(t, px(b, 24u) == bg_colour(6u, 0u));
        GBT_CHECK(t, px(b, 31u) == bg_colour(6u, 3u));
        GBT_CHECK(t, px(b, 32u) == bg_colour(7u, 1u)); /* row 7 of tile 2 */
        GBT_CHECK(t, px(b, 40u) == bg_colour(0u, 0u));
    }
    bench_free(b);
}

/* In CGB mode an object's bits 2-0 pick one of eight palettes and bit 3
 * its tile's bank; the DMG palette bit (4) is ignored (Pan Docs, "OAM",
 * byte 3; display.c:2008-2018, fifo_overlay_object_row). */
static void test_object_palette_and_bank(gbt_ctx *t)
{
    bench *b = bench_new();

    lcd_off_and_clear(b);
    tile(b, 0u, 1u, 0xFFu, 0x00u, 0xFFu, 0x00u); /* colour 1 */
    tile(b, 1u, 1u, 0xFFu, 0xFFu, 0xFFu, 0xFFu); /* colour 3 */
    object(b, 0u, 8u + 16u, 1u, 6u);
    object(b, 1u, 8u + 32u, 1u, (uint8_t)(2u | A_BANK1 | A_OBP1));
    draw_line_8(b, TILES_8000 | OBJ_ON | BG_ON);
    GBT_CHECK(t, px(b, 15u) == bg_colour(0u, 0u));
    GBT_CHECK(t, px(b, 16u) == obj_colour(6u, 1u));
    GBT_CHECK(t, px(b, 32u) == obj_colour(2u, 3u));
    bench_free(b);
}

/* With LCDC.0 set, a background pixel of colour 1-3 is on top when its
 * map entry's bit 7 or the object's bit 7 asks for it; colour 0 never is.
 * With LCDC.0 clear, in CGB mode, objects are always on top and the
 * background is still drawn (Pan Docs, "LCDC.0" and "BG-to-OBJ Priority
 * in CGB Mode"; display.c:740-760, render_pixel_if_possible). */
static void test_priorities(gbt_ctx *t)
{
    bench *b = bench_new();

    lcd_off_and_clear(b);
    tile(b, 0u, 1u, 0xFFu, 0x00u, 0xFFu, 0x00u);      /* colour 1 */
    tile(b, 0u, 2u, 0x00u, 0xFFu, 0x00u, 0xFFu);      /* colour 2 */
    map_entry(b, 1u, 1u, (uint8_t)(1u | A_PRIORITY)); /* x 8-15 */
    map_entry(b, 2u, 0u, (uint8_t)(1u | A_PRIORITY)); /* colour 0 */
    map_entry(b, 3u, 1u, 1u);                         /* x 24-31 */
    map_entry(b, 4u, 1u, 1u);                         /* x 32-39 */
    map_entry(b, 5u, 1u, (uint8_t)(1u | A_PRIORITY)); /* no object */
    object(b, 0u, 8u + 8u, 2u, 3u);
    object(b, 1u, 8u + 16u, 2u, 3u);
    object(b, 2u, 8u + 24u, 2u, (uint8_t)(3u | A_PRIORITY));
    object(b, 3u, 8u + 32u, 2u, 3u);
    draw_line_8(b, TILES_8000 | OBJ_ON | BG_ON);
    GBT_CHECK(t, px(b, 8u) == bg_colour(1u, 1u));   /* the tile's bit 7 */
    GBT_CHECK(t, px(b, 16u) == obj_colour(3u, 2u)); /* over colour 0 */
    GBT_CHECK(t, px(b, 24u) == bg_colour(1u, 1u));  /* the object's bit 7 */
    GBT_CHECK(t, px(b, 32u) == obj_colour(3u, 2u)); /* neither */
    draw_line_8(b, TILES_8000 | OBJ_ON);
    GBT_CHECK(t, px(b, 8u) == obj_colour(3u, 2u));
    GBT_CHECK(t, px(b, 24u) == obj_colour(3u, 2u));
    GBT_CHECK(t, px(b, 40u) == bg_colour(1u, 1u)); /* still drawn */
    bench_free(b);
}

/* Overlapping objects: in CGB mode the lower OAM index is on top
 * whatever the X; with OPRI's bit 0 set, as the boot ROM leaves it in
 * compatibility mode, the lower X is, as on a DMG (Pan Docs, "Object
 * Priority Mode"; display.c:125-145, 2021). Object 0 at x 12-19 and
 * object 1 at x 8-15 overlap at x 12-15. */
static void test_object_order(gbt_ctx *t)
{
    bench *b = bench_new();

    lcd_off_and_clear(b);
    tile(b, 0u, 1u, 0xFFu, 0xFFu, 0xFFu, 0xFFu); /* colour 3 */
    object(b, 0u, 8u + 12u, 1u, 1u);
    object(b, 1u, 8u + 8u, 1u, 2u);
    draw_line_8(b, TILES_8000 | OBJ_ON | BG_ON);
    GBT_CHECK(t, px(b, 8u) == obj_colour(2u, 3u));
    GBT_CHECK(t, px(b, 12u) == obj_colour(1u, 3u));
    GBT_CHECK(t, px(b, 19u) == obj_colour(1u, 3u));
    b->gb->cgb.priority_by_x = 1u;
    draw_line_8(b, TILES_8000 | OBJ_ON | BG_ON);
    GBT_CHECK(t, px(b, 12u) == obj_colour(2u, 3u));
    GBT_CHECK(t, px(b, 15u) == obj_colour(2u, 3u));
    GBT_CHECK(t, px(b, 16u) == obj_colour(1u, 3u));
    bench_free(b);
}

/* The CGB fetches the line's objects whether LCDC.1 is set or not, so
 * they cost mode 3 the same dots; only their pixels are left out. A DMG
 * skips the fetch (display.c:662, 1953: the LCDC.1 test is
 * `!GB_is_cgb(gb)`'s; Pan Docs, "Mode 3 length"). */
static void test_objects_cost_with_lcdc1_clear(gbt_ctx *t)
{
    static const gb_model models[] = {GB_MODEL_CGB_E, GB_MODEL_DMG_B};
    unsigned m;

    for (m = 0; m < 2u; m++) {
        bench *b = bench_model(models[m], 0x80u);
        unsigned on, off, x;

        lcd_off_and_clear(b);
        tile(b, 0u, 1u, 0xFFu, 0xFFu, 0xFFu, 0xFFu);
        for (x = 0; x < 5u; x++)
            object(b, x, (uint8_t)(8u + 20u * x + 3u), 1u, 1u);
        on = draw_line_8(b, TILES_8000 | OBJ_ON | BG_ON);
        off = draw_line_8(b, TILES_8000 | BG_ON);
        GBT_CHECK(t, on > 256u);
        GBT_CHECK(t, m == 0u ? off == on : off == 256u);
        if (m == 0u)
            GBT_CHECK(t, px(b, 3u) == bg_colour(0u, 0u));
        bench_free(b);
    }
}

/* Compatibility mode (flag $00, no boot ROM: palette set $00, D19):
 * the background's colour goes through BGP into palette 0, so colour 1
 * through BGP $1B is entry 2; LCDC.0 clear makes the background colour
 * 0, through BGP entry 3, not the CGB mode's master priority; and OAM
 * bit 3 picks no bank, since VRAM bank 1 is CGB mode's (display.c:
 * 718-725, render_pixel_if_possible; :1121, get_object_line_address,
 * cgb_mode). VBK is dead here, so VRAM is written directly. From the
 * review of PR #264, B1. */
static void test_compatibility_mode(gbt_ctx *t)
{
    bench *b = bench_model(GB_MODEL_CGB_E, 0x00u);
    const gb_ppu *p = &b->gb->ppu;
    unsigned addr;

    wr(b, LCDC, 0x00u);
    for (addr = 0x8000u; addr < 0xA000u; addr++)
        wr(b, (uint16_t)addr, 0x00u);
    for (addr = 0xFE00u; addr < 0xFEA0u; addr++)
        wr(b, (uint16_t)addr, 0x00u);
    b->gb->vram[0x2000u + 16u] = 0xFFu; /* bank 1, tile 1: colour 3 */
    b->gb->vram[0x2000u + 17u] = 0xFFu;
    tile(b, 0u, 1u, 0xFFu, 0x00u, 0xFFu, 0x00u); /* bank 0: colour 1 */
    b->gb->vram[0x1820u] = 1u;
    object(b, 0u, 8u + 16u, 1u, A_BANK1);
    wr(b, 0xFF47u, 0x1Bu); /* BGP: colour 1 is entry 2, colour 0 entry 3 */
    wr(b, 0xFF48u, 0xE4u);
    draw_line_8(b, TILES_8000 | OBJ_ON | BG_ON);
    GBT_CHECK(t, px(b, 0u)
                     == (gb_pixel)(p->bg_palettes[4] | p->bg_palettes[5] << 8));
    GBT_CHECK(t,
              px(b, 16u)
                  == (gb_pixel)(p->obj_palettes[2] | p->obj_palettes[3] << 8));
    draw_line_8(b, TILES_8000 | OBJ_ON);
    GBT_CHECK(t, px(b, 0u)
                     == (gb_pixel)(p->bg_palettes[6] | p->bg_palettes[7] << 8));
    bench_free(b);
}

/* With the LCD off a CGB's frame is white, $7FFF, where a DMG's is
 * GB_PIXEL_LCD_OFF (SameBoy display.c:221-229, GB_display_vblank; the
 * maintainer's decision, docs/research/phase-15.md, step 4, Q1). */
static void test_lcd_off_frame_is_white(gbt_ctx *t)
{
    bench *b = bench_new();
    unsigned i;
    int ok = 1;

    wr(b, LCDC, 0x00u);
    gb_run_frame(b->gb);
    gb_run_frame(b->gb);
    for (i = 0; i < GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT; i++)
        ok &= b->screen[i] == 0x7FFFu;
    GBT_CHECK(t, ok);
    bench_free(b);
}

int main(void)
{
    static const gbt_case cases[] = {
        {"palette_ports", test_palette_ports},
        {"palette_ports_dead", test_palette_ports_dead},
        {"bg_attributes", test_bg_attributes},
        {"object_palette_and_bank", test_object_palette_and_bank},
        {"priorities", test_priorities},
        {"object_order", test_object_order},
        {"objects_cost_with_lcdc1_clear", test_objects_cost_with_lcdc1_clear},
        {"lcd_off_frame_is_white", test_lcd_off_frame_is_white},
        {"compatibility_mode", test_compatibility_mode},
    };

    return gbt_run(cases, GBT_COUNT(cases));
}
