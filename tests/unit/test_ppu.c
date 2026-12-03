/*
 * The DMG PPU's functional raster (docs/ROADMAP.md, phase 4, rung 1;
 * docs/research/phase-4.md, M1-M6, M12, D1): line and frame timing with a
 * fixed-length mode 3, the PPU registers, the VBlank and STAT interrupt
 * requests, and the picture: background, window, objects and their
 * priorities.
 *
 * The exact dots of every mode edge belong to rungs 3 to 5 (STAT timing,
 * LCD on, variable mode 3), so the timing checks here sample each mode well
 * inside it and never on an edge. The picture is checked on the second
 * frame after the LCD is turned on: the first one is the panel's to hide
 * (M9, rung 4).
 *
 * Video memory and registers are written through the bus with the LCD off
 * (Pan Docs, "Accessing VRAM and OAM": everything is accessible then), so
 * the tests stay valid when rung 2 locks VRAM and OAM.
 */
#include "core.h"
#include "gbt.h"

#include <stdlib.h>
#include <string.h>

#define ROM_SIZE 0x8000u

#define LCDC 0x40u
#define STAT 0x41u
#define SCY  0x42u
#define SCX  0x43u
#define LY   0x44u
#define LYC  0x45u
#define BGP  0x47u
#define OBP0 0x48u
#define OBP1 0x49u
#define WY   0x4Au
#define WX   0x4Bu
#define IF   0x0Fu

#define IF_VBLANK 0x01u
#define IF_STAT   0x02u

/* LCDC bits (Pan Docs, "LCDC"). */
#define LCD_ON     0x80u
#define WIN_MAP    0x40u /* window map at $9C00 */
#define WIN_ON     0x20u
#define TILES_8000 0x10u /* unsigned tile numbers from $8000 */
#define BG_MAP     0x08u /* background map at $9C00 */
#define OBJ_TALL   0x04u /* 8x16 objects */
#define OBJ_ON     0x02u
#define BG_ON      0x01u

/* Identity palette: shade index = colour number. */
#define IDENTITY 0xE4u

typedef struct bench {
    void *memory;
    gb_core_t *gb;
    uint8_t rom[ROM_SIZE];
    gb_pixel screen[GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT];
    unsigned vblanks;
} bench;

static void on_vblank(void *user)
{
    bench *b = user;

    b->vblanks++;
}

/* A ROM that loops on JR -2 at $0100, with the LCD as the boot ROM left
 * it. */
static bench *bench_new(void)
{
    bench *b = calloc(1, sizeof *b);
    gb_callbacks cb;

    if (b == NULL)
        abort();
    b->rom[0x0100] = 0x18u; /* JR -2 */
    b->rom[0x0101] = 0xFEu;
    b->memory = malloc(gb_core_size());
    if (b->memory == NULL
        || gb_init(b->memory, gb_core_size(), GB_MODEL_DMG_B, &b->gb) != GB_OK
        || gb_load_rom(b->gb, b->rom, sizeof b->rom) != GB_OK)
        abort();
    memset(&cb, 0, sizeof cb);
    cb.user = b;
    cb.vblank = on_vblank;
    gb_set_callbacks(b->gb, &cb);
    gb_set_framebuffer(b->gb, b->screen);
    gb_reset(b->gb);
    return b;
}

static void bench_free(bench *b)
{
    free(b->memory);
    free(b);
}

static void wr(bench *b, uint8_t reg, uint8_t value)
{
    gb_cpu_cycle_write(&b->gb->cpu, (uint16_t)(0xFF00u | reg), value);
}

static uint8_t peek(const bench *b, uint8_t reg)
{
    return gb_bus_read(b->gb, (uint16_t)(0xFF00u | reg));
}

static void poke(bench *b, uint16_t addr, uint8_t value)
{
    gb_bus_write(b->gb, addr, value);
}

/* Advances the system by whole M-cycles. */
static void idle(bench *b, unsigned m_cycles)
{
    while (m_cycles-- > 0u)
        gb_cpu_cycle_no_access(&b->gb->cpu);
}

static uint8_t mode(const bench *b)
{
    return (uint8_t)(peek(b, STAT) & 3u);
}

/* LCD off, with every register the picture tests use at a known value and
 * VRAM and OAM cleared, so each test only writes what it draws. */
static void lcd_off_and_clear(bench *b)
{
    unsigned addr;

    wr(b, LCDC, 0x00u);
    for (addr = 0x8000u; addr < 0xA000u; addr++)
        poke(b, (uint16_t)addr, 0x00u);
    for (addr = 0xFE00u; addr < 0xFEA0u; addr++)
        poke(b, (uint16_t)addr, 0x00u);
    wr(b, SCY, 0x00u);
    wr(b, SCX, 0x00u);
    wr(b, WY, 0x00u);
    wr(b, WX, 0x00u);
    wr(b, BGP, IDENTITY);
    wr(b, OBP0, IDENTITY);
    wr(b, OBP1, IDENTITY);
}

/* Turns the LCD on with lcdc and lets two frames end: the second one is
 * judged. */
static void draw(bench *b, uint8_t lcdc)
{
    wr(b, LCDC, (uint8_t)(LCD_ON | lcdc));
    gb_run_frame(b->gb);
    gb_run_frame(b->gb);
}

static gb_pixel pixel(const bench *b, unsigned x, unsigned y)
{
    return b->screen[y * GB_SCREEN_WIDTH + x];
}

/* Writes one 8x8 tile of 2 bits per pixel at addr whose every row is the
 * eight colours of row (Pan Docs, "Tile Data": bit 7 is the leftmost pixel,
 * the first byte holds the low bits). */
static void tile_row_pattern(bench *b, uint16_t addr, const uint8_t row[8])
{
    unsigned y, x;

    for (y = 0; y < 8u; y++) {
        uint8_t lo = 0u, hi = 0u;

        for (x = 0; x < 8u; x++) {
            lo = (uint8_t)(lo | ((row[x] & 1u) << (7u - x)));
            hi = (uint8_t)(hi | (((row[x] >> 1) & 1u) << (7u - x)));
        }
        poke(b, (uint16_t)(addr + 2u * y), lo);
        poke(b, (uint16_t)(addr + 2u * y + 1u), hi);
    }
}

/* A tile filled with one colour. */
static void tile_solid(bench *b, uint16_t addr, uint8_t colour)
{
    const uint8_t row[8] = {colour, colour, colour, colour,
                            colour, colour, colour, colour};

    tile_row_pattern(b, addr, row);
}

static void object(bench *b, unsigned index, uint8_t y, uint8_t x,
                   uint8_t tile, uint8_t attributes)
{
    uint16_t addr = (uint16_t)(0xFE00u + 4u * index);

    poke(b, addr, y);
    poke(b, (uint16_t)(addr + 1u), x);
    poke(b, (uint16_t)(addr + 2u), tile);
    poke(b, (uint16_t)(addr + 3u), attributes);
}

/* --- Registers ----------------------------------------------------------- */

/* The PPU registers the CPU can write read back; STAT bit 7 reads 1 and
 * its bits 2-0 are the PPU's, not the CPU's (Pan Docs, "LCD Status
 * Registers"). */
static void test_registers_read_back(gbt_ctx *t)
{
    static const uint8_t regs[] = {SCY, SCX, LYC, BGP, OBP0, OBP1, WY, WX};
    bench *b = bench_new();
    size_t i;

    for (i = 0; i < sizeof regs; i++) {
        wr(b, regs[i], (uint8_t)(0x5Au + i));
        GBT_CHECK(t, peek(b, regs[i]) == (uint8_t)(0x5Au + i));
    }
    wr(b, LCDC, 0x00u);
    wr(b, STAT, 0xFFu);
    GBT_CHECK(t, peek(b, STAT) == 0xF8u); /* LCD off: mode 0; LYC=$5C */
    wr(b, STAT, 0x00u);
    GBT_CHECK(t, peek(b, STAT) == 0x80u);
    wr(b, LCDC, 0x5Au);
    GBT_CHECK(t, peek(b, LCDC) == 0x5Au);
    bench_free(b);
}

/* --- Timing (M1, M3; fixed-length mode 3) -------------------------------- */

/* 154 lines of 456 dots; LY counts them. Each visible line goes through
 * mode 2, mode 3 and mode 0; lines 144-153 are mode 1 (Pan Docs, "PPU
 * modes"). Sampled inside each mode, never on an edge. */
static void test_line_and_frame_timing(gbt_ctx *t)
{
    bench *b = bench_new();
    unsigned line;

    wr(b, LCDC, 0x00u);
    GBT_CHECK(t, peek(b, LY) == 0u && mode(b) == 0u);
    wr(b, LCDC, LCD_ON);      /* the PPU is at dot 4 of line 0 after it */
    idle(b, 113u);            /* dot 456: line 1, dot 0 */
    GBT_CHECK(t, peek(b, LY) == 1u);
    idle(b, 10u);             /* dot 40 */
    GBT_CHECK(t, mode(b) == 2u);
    idle(b, 30u);             /* dot 160 */
    GBT_CHECK(t, mode(b) == 3u);
    idle(b, 48u);             /* dot 352 */
    GBT_CHECK(t, mode(b) == 0u);
    idle(b, 26u);             /* line 2, dot 0 */
    GBT_CHECK(t, peek(b, LY) == 2u);
    for (line = 2u; line < 144u; line++)
        idle(b, 114u);
    idle(b, 10u);             /* line 144, dot 40 */
    GBT_CHECK(t, peek(b, LY) == 144u && mode(b) == 1u);
    idle(b, 104u + 8u * 114u + 10u); /* line 153, dot 40 */
    GBT_CHECK(t, mode(b) == 1u);
    idle(b, 114u);            /* line 0 of the next frame, dot 40 */
    GBT_CHECK(t, peek(b, LY) == 0u && mode(b) == 2u);
    bench_free(b);
}

/* Entering line 144 requests the VBlank interrupt and calls the vblank
 * callback, once per frame (Pan Docs, "INT $40"; gb.h). gb_run_frame()
 * returns there, so with the LCD on two calls are one frame apart. */
static void test_vblank(gbt_ctx *t)
{
    bench *b = bench_new();
    uint64_t first, apart;

    wr(b, LCDC, 0x00u);
    wr(b, LCDC, LCD_ON);
    wr(b, IF, 0x00u);
    gb_run_frame(b->gb);
    first = gb_clock_count(b->gb);
    GBT_CHECK(t, b->vblanks == 1u);
    GBT_CHECK(t, peek(b, LY) == 144u);
    GBT_CHECK(t, (peek(b, IF) & IF_VBLANK) != 0u);
    wr(b, IF, 0x00u);
    gb_run_frame(b->gb);
    apart = gb_clock_count(b->gb) - first; /* JR's 12 clocks of slack */
    GBT_CHECK(t, b->vblanks == 2u);
    GBT_CHECK(t, apart > GB_CLOCKS_PER_FRAME - 12u
                     && apart < GB_CLOCKS_PER_FRAME + 12u);
    GBT_CHECK(t, (peek(b, IF) & IF_VBLANK) != 0u);
    bench_free(b);
}

/* With the LCD off LY reads 0, STAT reads mode 0 and no VBlank is
 * requested (Pan Docs, "LCDC.7"; SameBoy GB_lcd_off), and gb_run_frame()
 * ends a frame's clocks after the last VBlank, as SameBoy's artificial
 * VBlank does (cycles_since_vblank_callback, display.c:1595; gb.h). What
 * the frontend sees at that point is the LCD off/on rung's (M12, rung 4). */
static void test_lcd_off(gbt_ctx *t)
{
    bench *b = bench_new();
    uint64_t vblank;

    gb_run_frame(b->gb);
    vblank = gb_clock_count(b->gb);
    wr(b, LCDC, 0x00u);
    wr(b, IF, 0x00u);
    GBT_CHECK(t, peek(b, LY) == 0u && mode(b) == 0u);
    gb_run_frame(b->gb);
    GBT_CHECK(t, gb_clock_count(b->gb) - vblank >= GB_CLOCKS_PER_FRAME - 12u);
    GBT_CHECK(t, gb_clock_count(b->gb) - vblank < GB_CLOCKS_PER_FRAME + 12u);
    GBT_CHECK(t, peek(b, LY) == 0u && mode(b) == 0u);
    GBT_CHECK(t, (peek(b, IF) & IF_VBLANK) == 0u);
    bench_free(b);
}

/* STAT requests an interrupt when LY reaches LYC with STAT bit 6 set, and
 * STAT bit 2 reads the match (Pan Docs, "LCD Status Registers", "INT
 * $48"). */
static void test_lyc_interrupt(gbt_ctx *t)
{
    bench *b = bench_new();

    wr(b, LCDC, 0x00u);
    wr(b, LYC, 5u);
    wr(b, STAT, 0x40u);
    wr(b, LCDC, LCD_ON);
    wr(b, IF, 0x00u);
    idle(b, 4u * 114u + 20u); /* line 4, dot 80 */
    GBT_CHECK(t, peek(b, LY) == 4u);
    GBT_CHECK(t, (peek(b, IF) & IF_STAT) == 0u);
    GBT_CHECK(t, (peek(b, STAT) & 0x04u) == 0u);
    idle(b, 114u);            /* line 5, dot 80 */
    GBT_CHECK(t, peek(b, LY) == 5u);
    GBT_CHECK(t, (peek(b, IF) & IF_STAT) != 0u);
    GBT_CHECK(t, (peek(b, STAT) & 0x04u) != 0u);
    bench_free(b);
}

/* The mode 0, mode 1 and mode 2 conditions request the STAT interrupt when
 * the PPU enters that mode with the condition's STAT bit set (Pan Docs,
 * "INT $48"). */
static void test_mode_interrupts(gbt_ctx *t)
{
    bench *b = bench_new();

    wr(b, LCDC, 0x00u);
    wr(b, LYC, 200u);         /* never matches */
    wr(b, STAT, 0x08u);       /* mode 0 */
    wr(b, LCDC, LCD_ON);
    idle(b, 114u + 20u);      /* line 1, dot 80: mode 3 */
    wr(b, IF, 0x00u);
    idle(b, 30u);             /* dot 204: mode 3 */
    GBT_CHECK(t, (peek(b, IF) & IF_STAT) == 0u);
    idle(b, 40u);             /* dot 364: mode 0 */
    GBT_CHECK(t, (peek(b, IF) & IF_STAT) != 0u);

    wr(b, STAT, 0x20u);       /* mode 2 */
    wr(b, IF, 0x00u);
    idle(b, 21u);             /* line 2, dot 40 */
    GBT_CHECK(t, (peek(b, IF) & IF_STAT) != 0u);

    wr(b, STAT, 0x10u);       /* mode 1 */
    wr(b, IF, 0x00u);
    idle(b, 112u);            /* line 3, dot 40 */
    GBT_CHECK(t, (peek(b, IF) & IF_STAT) == 0u);
    idle(b, 141u * 114u);     /* line 144, dot 40 */
    GBT_CHECK(t, (peek(b, IF) & IF_STAT) != 0u);
    bench_free(b);
}

/* --- Background (M5, M12) ----------------------------------------------- */

/* The background map at $9800 with unsigned tile numbers from $8000: map
 * entry n of a row is tile column n, and BGP maps each colour to the shade
 * written to the framebuffer (Pan Docs, "Tile Maps", "Palettes"). */
static void test_background(gbt_ctx *t)
{
    static const uint8_t ramp[8] = {0, 1, 2, 3, 3, 2, 1, 0};
    bench *b = bench_new();

    lcd_off_and_clear(b);
    tile_row_pattern(b, 0x8010u, ramp);  /* tile 1 */
    tile_solid(b, 0x8020u, 3u);          /* tile 2 */
    poke(b, 0x9800u, 0x01u);             /* row 0, column 0 */
    poke(b, 0x9800u + 32u + 2u, 0x02u);  /* row 1, column 2 */
    wr(b, BGP, 0x1Bu);                   /* colours 0-3 -> shades 3-0 */
    draw(b, TILES_8000 | BG_ON);

    GBT_CHECK(t, pixel(b, 0, 0) == 3u);
    GBT_CHECK(t, pixel(b, 1, 7) == 2u);
    GBT_CHECK(t, pixel(b, 3, 3) == 0u);
    GBT_CHECK(t, pixel(b, 8, 0) == 3u);  /* tile 0, colour 0 */
    GBT_CHECK(t, pixel(b, 16, 8) == 0u); /* tile 2 */
    GBT_CHECK(t, pixel(b, 23, 15) == 0u);
    GBT_CHECK(t, pixel(b, 24, 15) == 3u);
    bench_free(b);
}

/* SCX and SCY scroll the 256x256 background, wrapping around (Pan Docs,
 * "Scrolling"). */
static void test_background_scroll(gbt_ctx *t)
{
    bench *b = bench_new();

    lcd_off_and_clear(b);
    tile_solid(b, 0x8010u, 3u);
    poke(b, 0x9800u + 32u * 31u + 31u, 0x01u); /* bottom-right corner */
    wr(b, SCX, 252u);
    wr(b, SCY, 250u);
    draw(b, TILES_8000 | BG_ON);

    GBT_CHECK(t, pixel(b, 0, 0) == 3u);  /* map (252, 250) */
    GBT_CHECK(t, pixel(b, 3, 5) == 3u);  /* map (255, 255) */
    GBT_CHECK(t, pixel(b, 4, 0) == 0u);  /* map (0, 250) */
    GBT_CHECK(t, pixel(b, 0, 6) == 0u);  /* map (252, 0) */
    bench_free(b);
}

/* LCDC.4 clear: tile numbers are signed, from $9000; LCDC.3 set: the map
 * at $9C00 (Pan Docs, "LCDC.4", "LCDC.3"). */
static void test_background_addressing(gbt_ctx *t)
{
    bench *b = bench_new();

    lcd_off_and_clear(b);
    tile_solid(b, 0x8800u, 1u);          /* tile $80 in $8800 mode */
    tile_solid(b, 0x9000u, 2u);          /* tile $00 in $8800 mode */
    tile_solid(b, 0x8000u, 3u);          /* tile $00 in $8000 mode */
    poke(b, 0x9C00u, 0x80u);
    draw(b, BG_MAP | BG_ON);

    GBT_CHECK(t, pixel(b, 0, 0) == 1u);
    GBT_CHECK(t, pixel(b, 8, 0) == 2u);
    bench_free(b);
}

/* LCDC.0 clear on DMG: background and window are blank, colour 0 through
 * BGP (Pan Docs, "LCDC.0"; SameBoy render_pixel_if_possible). */
static void test_background_off(gbt_ctx *t)
{
    bench *b = bench_new();

    lcd_off_and_clear(b);
    tile_solid(b, 0x8000u, 3u);
    wr(b, BGP, 0xE6u);                   /* colour 0 -> shade 2 */
    draw(b, TILES_8000);

    GBT_CHECK(t, pixel(b, 0, 0) == 2u);
    GBT_CHECK(t, pixel(b, 159, 143) == 2u);
    bench_free(b);
}

/* --- Window (M5) ---------------------------------------------------------- */

/* The window starts at screen x = WX - 7 on lines from WY on, drawn from
 * its own map (LCDC.6) from its first row and column; its line counter
 * only advances on lines where it was drawn (Pan Docs, "Window"). */
static void test_window(gbt_ctx *t)
{
    static const uint8_t stripes[8] = {1, 1, 1, 1, 2, 2, 2, 2};
    bench *b = bench_new();

    lcd_off_and_clear(b);
    tile_solid(b, 0x8010u, 3u);
    tile_row_pattern(b, 0x8020u, stripes);
    poke(b, 0x9C00u, 0x02u);             /* window map, row 0 col 0 */
    poke(b, 0x9C00u + 32u, 0x01u);       /* window map, row 1 col 0 */
    wr(b, WY, 10u);
    wr(b, WX, 27u);                      /* screen x 20 */
    draw(b, WIN_MAP | WIN_ON | TILES_8000 | BG_ON);

    GBT_CHECK(t, pixel(b, 20, 9) == 0u);  /* above WY: background */
    GBT_CHECK(t, pixel(b, 19, 10) == 0u); /* left of WX: background */
    GBT_CHECK(t, pixel(b, 20, 10) == 1u);
    GBT_CHECK(t, pixel(b, 24, 17) == 2u);
    GBT_CHECK(t, pixel(b, 20, 18) == 3u); /* window row 8: tile 1 */
    GBT_CHECK(t, pixel(b, 28, 10) == 0u); /* window column 1: tile 0 */
    bench_free(b);
}

/* With LCDC.5 cleared for some lines the window's line counter does not
 * move on them, so the window resumes where it left off (Pan Docs,
 * "Window": "the window keeps an internal line counter"). Driven
 * line by line: LCDC is written during mode 0 of line 11, and set again in
 * mode 0 of line 15. */
static void test_window_line_counter(gbt_ctx *t)
{
    static const uint8_t lcdc = LCD_ON | WIN_MAP | WIN_ON | TILES_8000 | BG_ON;
    bench *b = bench_new();
    unsigned row;

    lcd_off_and_clear(b);
    for (row = 0; row < 8u; row++) {     /* tile 1: row r has colour r & 3 */
        poke(b, (uint16_t)(0x8010u + 2u * row),
             (uint8_t)((row & 1u) ? 0xFFu : 0x00u));
        poke(b, (uint16_t)(0x8011u + 2u * row),
             (uint8_t)((row & 2u) ? 0xFFu : 0x00u));
    }
    poke(b, 0x9C00u, 0x01u);
    wr(b, WY, 10u);
    wr(b, WX, 7u);
    wr(b, LCDC, lcdc);
    gb_run_frame(b->gb);                 /* now at line 144 */
    idle(b, 10u * 114u + 11u * 114u + 80u); /* line 11, dot ~320 */
    wr(b, LCDC, (uint8_t)(lcdc & ~WIN_ON));
    idle(b, 4u * 114u);                  /* line 15, dot ~324 */
    wr(b, LCDC, lcdc);
    gb_run_frame(b->gb);

    GBT_CHECK(t, pixel(b, 0, 10) == 0u);  /* window rows 0, 1 */
    GBT_CHECK(t, pixel(b, 0, 11) == 1u);
    GBT_CHECK(t, pixel(b, 0, 12) == 0u);  /* background on lines 12-15 */
    GBT_CHECK(t, pixel(b, 0, 16) == 2u);  /* window row 2 */
    GBT_CHECK(t, pixel(b, 0, 17) == 3u);  /* window row 3 */
    bench_free(b);
}

/* --- Objects (M4, M5) ------------------------------------------------------ */

/* An object at OAM (Y, X) covers screen (X - 8, Y - 16); colour 0 is
 * transparent; attribute bit 4 selects OBP1, bits 5 and 6 flip it (Pan
 * Docs, "OAM"). */
static void test_objects(gbt_ctx *t)
{
    static const uint8_t ramp[8] = {0, 1, 2, 3, 3, 3, 3, 3};
    bench *b = bench_new();

    lcd_off_and_clear(b);
    tile_row_pattern(b, 0x8010u, ramp);
    poke(b, 0x8010u, 0x00u);             /* row 0 transparent */
    poke(b, 0x8011u, 0x00u);
    wr(b, BGP, 0x00u);                   /* background: shade 0 */
    wr(b, OBP1, 0x9Cu);                  /* colours 1, 2, 3 -> 3, 1, 2 */
    object(b, 0, 16u + 20u, 8u + 30u, 0x01u, 0x00u);
    object(b, 1, 16u + 40u, 8u + 30u, 0x01u, 0x10u | 0x20u); /* OBP1, X flip */
    object(b, 2, 16u + 60u, 8u + 30u, 0x01u, 0x40u);         /* Y flip */
    draw(b, TILES_8000 | OBJ_ON | BG_ON);

    GBT_CHECK(t, pixel(b, 33, 20) == 0u);  /* row 0: transparent */
    GBT_CHECK(t, pixel(b, 30, 21) == 0u);  /* colour 0: transparent */
    GBT_CHECK(t, pixel(b, 31, 21) == 1u);
    GBT_CHECK(t, pixel(b, 33, 21) == 3u);
    GBT_CHECK(t, pixel(b, 29, 21) == 0u);  /* left of the object */
    GBT_CHECK(t, pixel(b, 38, 21) == 0u);  /* right of it */
    GBT_CHECK(t, pixel(b, 37, 41) == 0u);  /* flipped: colour 0 */
    GBT_CHECK(t, pixel(b, 36, 41) == 3u);  /* flipped: colour 1, OBP1 */
    GBT_CHECK(t, pixel(b, 30, 41) == 2u);  /* flipped: colour 3, OBP1 */
    GBT_CHECK(t, pixel(b, 33, 67) == 0u);  /* Y flip: row 0 at the bottom */
    GBT_CHECK(t, pixel(b, 33, 60) == 3u);
    bench_free(b);
}

/* With LCDC.1 clear no object is drawn (Pan Docs, "LCDC.1"). */
static void test_objects_off(gbt_ctx *t)
{
    bench *b = bench_new();

    lcd_off_and_clear(b);
    tile_solid(b, 0x8010u, 3u);
    object(b, 0, 16u, 8u, 0x01u, 0x00u);
    draw(b, TILES_8000 | BG_ON);

    GBT_CHECK(t, pixel(b, 0, 0) == 0u);
    bench_free(b);
}

/* Attribute bit 7: the object is drawn behind background colours 1-3, in
 * front of colour 0; with LCDC.0 clear the background is colour 0 and the
 * object shows (Pan Docs, "OAM", byte 3; SameBoy render_pixel_if_possible).
 */
static void test_object_behind_background(gbt_ctx *t)
{
    static const uint8_t half[8] = {0, 0, 0, 0, 1, 1, 1, 1};
    bench *b = bench_new();

    lcd_off_and_clear(b);
    tile_row_pattern(b, 0x8000u, half);  /* background tile 0 */
    tile_solid(b, 0x8010u, 3u);
    object(b, 0, 16u, 8u, 0x01u, 0x80u);
    draw(b, TILES_8000 | OBJ_ON | BG_ON);
    GBT_CHECK(t, pixel(b, 0, 0) == 3u);  /* over colour 0 */
    GBT_CHECK(t, pixel(b, 4, 0) == 1u);  /* behind colour 1 */

    wr(b, LCDC, 0x00u);
    draw(b, TILES_8000 | OBJ_ON);
    GBT_CHECK(t, pixel(b, 4, 0) == 3u);
    bench_free(b);
}

/* Where objects overlap, the one with the smaller X wins, and on equal X
 * the one earlier in OAM; a transparent pixel of the winner shows the
 * next one (Pan Docs, "Drawing priority"). */
static void test_object_priority(gbt_ctx *t)
{
    static const uint8_t left_half[8] = {0, 0, 0, 0, 2, 2, 2, 2};
    bench *b = bench_new();

    lcd_off_and_clear(b);
    tile_solid(b, 0x8010u, 1u);
    tile_solid(b, 0x8020u, 2u);
    tile_row_pattern(b, 0x8030u, left_half);
    /* Line 0: object 0 at x 4, object 1 at x 0 -> object 1 wins on x 4-7. */
    object(b, 0, 16u, 8u + 4u, 0x01u, 0x00u);
    object(b, 1, 16u, 8u + 0u, 0x02u, 0x00u);
    /* Line 8: same X, OAM order wins. */
    object(b, 2, 16u + 8u, 8u, 0x02u, 0x00u);
    object(b, 3, 16u + 8u, 8u, 0x01u, 0x00u);
    /* Line 16: the winner's transparent pixels show the other object. */
    object(b, 4, 16u + 16u, 8u, 0x03u, 0x00u);
    object(b, 5, 16u + 16u, 8u + 2u, 0x01u, 0x00u);
    draw(b, TILES_8000 | OBJ_ON | BG_ON);

    GBT_CHECK(t, pixel(b, 5, 0) == 2u);
    GBT_CHECK(t, pixel(b, 10, 0) == 1u);
    GBT_CHECK(t, pixel(b, 3, 8) == 2u);
    GBT_CHECK(t, pixel(b, 1, 16) == 0u);  /* both transparent */
    GBT_CHECK(t, pixel(b, 2, 16) == 1u);  /* object 5 through object 4 */
    GBT_CHECK(t, pixel(b, 5, 16) == 2u);  /* object 4 */
    bench_free(b);
}

/* At most 10 objects per line, the first 10 in OAM order whose rows cover
 * the line, X not considered: an off-screen object still takes a slot
 * (Pan Docs, "Selection priority"). */
static void test_ten_objects_per_line(gbt_ctx *t)
{
    bench *b = bench_new();
    unsigned i;

    lcd_off_and_clear(b);
    tile_solid(b, 0x8010u, 3u);
    object(b, 0, 16u, 0u, 0x01u, 0x00u); /* X = 0: hidden, but selected */
    for (i = 1; i < 12u; i++)
        object(b, i, 16u, (uint8_t)(8u + 8u * i), 0x01u, 0x00u);
    draw(b, TILES_8000 | OBJ_ON | BG_ON);

    GBT_CHECK(t, pixel(b, 8u * 9u, 0) == 3u);   /* object 9 */
    GBT_CHECK(t, pixel(b, 8u * 10u, 0) == 0u);  /* object 10: 11th */
    GBT_CHECK(t, pixel(b, 8u * 11u, 0) == 0u);
    bench_free(b);
}

/* 8x16 objects (LCDC.2): the tile number's bit 0 is ignored, the top half
 * is the even tile, and a Y flip swaps the halves (Pan Docs, "OAM", byte
 * 2). */
static void test_tall_objects(gbt_ctx *t)
{
    bench *b = bench_new();

    lcd_off_and_clear(b);
    tile_solid(b, 0x8020u, 1u);          /* tile 2 */
    tile_solid(b, 0x8030u, 2u);          /* tile 3 */
    object(b, 0, 16u, 8u, 0x03u, 0x00u);
    object(b, 1, 16u, 8u + 16u, 0x02u, 0x40u);
    draw(b, TILES_8000 | OBJ_TALL | OBJ_ON | BG_ON);

    GBT_CHECK(t, pixel(b, 0, 0) == 1u);
    GBT_CHECK(t, pixel(b, 0, 15) == 2u);
    GBT_CHECK(t, pixel(b, 0, 16) == 0u);
    GBT_CHECK(t, pixel(b, 16, 0) == 2u);
    GBT_CHECK(t, pixel(b, 16, 15) == 1u);
    bench_free(b);
}

/* --- CPU access to VRAM and OAM (M7, rung 2) ------------------------------ */

/* Puts the PPU at dot `dot` of line `line`, the LCD turned on from off and
 * advanced one clock at a time, so the position never depends on where
 * turning the LCD on starts it (rung 4). Line 0 after turning the LCD on is
 * special (M9), so the tests use later lines. */
static void at(bench *b, unsigned line, unsigned dot)
{
    poke(b, 0xFF40u, 0x00u);
    poke(b, 0xFF40u, LCD_ON);
    while (b->gb->ppu.line != line || b->gb->ppu.dot != dot)
        gb_ppu_advance(b->gb, 1u);
}

/* Whether the CPU can read and write one byte at addr where the PPU is:
 * the byte written is read back, and a blocked read is $FF (Pan Docs,
 * "Accessing VRAM and OAM"). The accesses take no time, so both land on
 * the same dot, and the byte is restored behind the PPU's back. */
static int readable(bench *b, uint16_t addr)
{
    uint8_t *cell = addr < 0xA000u ? &b->gb->vram[addr - 0x8000u]
                                   : &b->gb->oam[addr - 0xFE00u];
    uint8_t saved = *cell;
    int ok;

    *cell = 0x5Au;
    ok = gb_bus_read(b->gb, addr) == 0x5Au;
    *cell = saved;
    return ok;
}

static int writable(bench *b, uint16_t addr)
{
    uint8_t *cell = addr < 0xA000u ? &b->gb->vram[addr - 0x8000u]
                                   : &b->gb->oam[addr - 0xFE00u];
    uint8_t saved = *cell;
    int ok;

    *cell = 0x00u;
    gb_bus_write(b->gb, addr, 0xA5u);
    ok = *cell == 0xA5u;
    *cell = saved;
    return ok;
}

/* Mode 2 locks OAM, mode 3 locks OAM and VRAM; blocked reads return $FF
 * and blocked writes are dropped; modes 0 and 1 and the LCD off leave both
 * free (Pan Docs, "Accessing VRAM and OAM"; SameBoy read_vram,
 * write_vram, read_high_memory, write_high_memory, memory.c). Sampled
 * inside each mode; the edges are the next test's. */
static void test_access_by_mode(gbt_ctx *t)
{
    static const uint16_t vram[] = {0x8000u, 0x9FFFu};
    static const uint16_t oam[] = {0xFE00u, 0xFE9Fu};
    static const struct {
        unsigned line, dot;
        int vram_free, oam_free;
    } when[] = {
        {1u, 40u, 1, 0},   /* mode 2 */
        {1u, 160u, 0, 0},  /* mode 3 */
        {1u, 360u, 1, 1},  /* mode 0 */
        {150u, 200u, 1, 1}, /* mode 1 */
    };
    bench *b = bench_new();
    size_t w, i;

    for (w = 0; w < GBT_COUNT(when); w++) {
        at(b, when[w].line, when[w].dot);
        for (i = 0; i < 2u; i++) {
            GBT_CHECK(t, readable(b, vram[i]) == when[w].vram_free);
            GBT_CHECK(t, writable(b, vram[i]) == when[w].vram_free);
            GBT_CHECK(t, readable(b, oam[i]) == when[w].oam_free);
            GBT_CHECK(t, writable(b, oam[i]) == when[w].oam_free);
        }
        if (!when[w].vram_free)
            GBT_CHECK(t, gb_bus_read(b->gb, 0x8000u) == 0xFFu);
        if (!when[w].oam_free)
            GBT_CHECK(t, gb_bus_read(b->gb, 0xFE00u) == 0xFFu);
    }
    at(b, 1u, 160u);
    poke(b, 0xFF40u, 0x00u); /* LCD off */
    GBT_CHECK(t, readable(b, 0x8000u) && writable(b, 0x8000u));
    GBT_CHECK(t, readable(b, 0xFE00u) && writable(b, 0xFE00u));
    bench_free(b);
}

/* The locks do not follow STAT's mode exactly. SameBoy keeps separate
 * read and write locks for each memory and moves them around the mode
 * edges on DMG (display.c:1767-1834, GB_display_run): OAM reads lock one
 * dot before mode 2; in the last 4 dots of mode 2, after the scan reads
 * entry 37, OAM writes unlock and VRAM reads lock; mode 3 locks
 * everything; and both unlock as STAT reads mode 0 (display.c:2091-2107).
 * A read is blocked by either OAM lock (read_high_memory, memory.c:548 and
 * 560). Lines 1 and 2 and the frame's last line, whose next line is 0. */
static void test_access_edges(gbt_ctx *t)
{
    bench *b = bench_new();

    at(b, 1u, 454u);
    GBT_CHECK(t, readable(b, 0xFE00u) && writable(b, 0xFE00u));
    at(b, 1u, 455u); /* OAM read lock, one dot before mode 2 */
    GBT_CHECK(t, mode(b) == 0u);
    GBT_CHECK(t, !readable(b, 0xFE00u) && writable(b, 0xFE00u));
    GBT_CHECK(t, readable(b, 0x8000u) && writable(b, 0x8000u));
    at(b, 2u, 0u);   /* mode 2 */
    GBT_CHECK(t, !readable(b, 0xFE00u) && !writable(b, 0xFE00u));
    at(b, 2u, 75u);
    GBT_CHECK(t, !writable(b, 0xFE00u));
    GBT_CHECK(t, readable(b, 0x8000u) && writable(b, 0x8000u));
    at(b, 2u, 76u);  /* entry 37 read: VRAM read lock, OAM write free */
    GBT_CHECK(t, mode(b) == 2u);
    GBT_CHECK(t, !readable(b, 0xFE00u) && writable(b, 0xFE00u));
    GBT_CHECK(t, !readable(b, 0x8000u) && writable(b, 0x8000u));
    at(b, 2u, 80u);  /* mode 3 */
    GBT_CHECK(t, !writable(b, 0xFE00u) && !writable(b, 0x8000u));
    at(b, 2u, 251u); /* last dot of the fixed-length mode 3 */
    GBT_CHECK(t, !readable(b, 0x8000u) && !readable(b, 0xFE00u));
    at(b, 2u, 252u); /* mode 0 */
    GBT_CHECK(t, mode(b) == 0u);
    GBT_CHECK(t, readable(b, 0x8000u) && writable(b, 0x8000u));
    GBT_CHECK(t, readable(b, 0xFE00u) && writable(b, 0xFE00u));
    at(b, 143u, 455u); /* VBlank follows: no lock */
    GBT_CHECK(t, readable(b, 0xFE00u));
    at(b, 153u, 455u); /* line 0 follows */
    GBT_CHECK(t, !readable(b, 0xFE00u) && writable(b, 0xFE00u));
    bench_free(b);
}

/* $FEA0-$FEFF on DMG reads $00 while OAM is free and $FF while it is
 * locked, and ignores writes (Pan Docs, "FEA0-FEFF range"; SameBoy
 * GB_read_oam, memory.c:502, for DMG-B). Its OAM corruption is phase
 * 4b's. */
static void test_unusable_oam_range(gbt_ctx *t)
{
    bench *b = bench_new();

    at(b, 1u, 360u); /* mode 0 */
    poke(b, 0xFEA0u, 0x12u);
    GBT_CHECK(t, gb_bus_read(b->gb, 0xFEA0u) == 0x00u);
    GBT_CHECK(t, gb_bus_read(b->gb, 0xFEFFu) == 0x00u);
    at(b, 2u, 40u);  /* mode 2 */
    GBT_CHECK(t, gb_bus_read(b->gb, 0xFEA0u) == 0xFFu);
    at(b, 2u, 160u); /* mode 3 */
    GBT_CHECK(t, gb_bus_read(b->gb, 0xFEFFu) == 0xFFu);
    poke(b, 0xFF40u, 0x00u);
    GBT_CHECK(t, gb_bus_read(b->gb, 0xFEC0u) == 0x00u);
    bench_free(b);
}

int main(void)
{
    static const gbt_case cases[] = {
        {"registers read back", test_registers_read_back},
        {"line and frame timing", test_line_and_frame_timing},
        {"vblank", test_vblank},
        {"LCD off", test_lcd_off},
        {"LYC interrupt", test_lyc_interrupt},
        {"mode interrupts", test_mode_interrupts},
        {"background", test_background},
        {"background scroll", test_background_scroll},
        {"background addressing", test_background_addressing},
        {"background off", test_background_off},
        {"window", test_window},
        {"window line counter", test_window_line_counter},
        {"objects", test_objects},
        {"objects off", test_objects_off},
        {"object behind background", test_object_behind_background},
        {"object priority", test_object_priority},
        {"ten objects per line", test_ten_objects_per_line},
        {"tall objects", test_tall_objects},
        {"access by mode", test_access_by_mode},
        {"access edges", test_access_edges},
        {"unusable OAM range", test_unusable_oam_range},
    };

    return gbt_run(cases, GBT_COUNT(cases));
}
