/*
 * The DMG PPU's functional raster (docs/ROADMAP.md, phase 4, rung 1;
 * docs/research/phase-4.md, M1-M6, M12, D1): line and frame timing, the
 * PPU registers, the VBlank and STAT interrupt
 * requests, and the picture: background, window, objects and their
 * priorities.
 *
 * The first tests sample each mode well inside it; the exact dots of the
 * edges, SameBoy's, have their own section (rung 3), and the variable
 * mode 3 its own (rung 5). Timing tests leave SCX, the window and the
 * objects out, so mode 3 lasts its shortest, 172 dots. The picture is
 * checked on the second frame after the LCD is turned on: the first one is
 * the panel's to hide (M9, rung 4).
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
 * it, on `model`; NULL if the core refuses the model. */
static bench *bench_new_model(gb_model model)
{
    bench *b = calloc(1, sizeof *b);
    gb_callbacks cb;

    if (b == NULL)
        abort();
    b->rom[0x0100] = 0x18u; /* JR -2 */
    b->rom[0x0101] = 0xFEu;
    b->memory = malloc(gb_core_size());
    if (b->memory == NULL
        || gb_init(b->memory, gb_core_size(), model, &b->gb) != GB_OK) {
        free(b->memory);
        free(b);
        return NULL;
    }
    if (gb_load_rom(b->gb, b->rom, sizeof b->rom) != GB_OK)
        abort();
    memset(&cb, 0, sizeof cb);
    cb.user = b;
    cb.vblank = on_vblank;
    gb_set_callbacks(b->gb, &cb);
    gb_set_framebuffer(b->gb, b->screen);
    gb_reset(b->gb);
    return b;
}

static bench *bench_new(void)
{
    bench *b = bench_new_model(GB_MODEL_DMG_B);

    if (b == NULL)
        abort();
    return b;
}

static void bench_free(bench *b)
{
    free(b->memory);
    free(b);
}

/* The bus hands the PPU each M-cycle's clocks when the next access starts
 * (bus.c), so the helpers below catch it up after their M-cycles: the
 * checks that follow see the whole system at the end of the M-cycle. */
static void wr(bench *b, uint8_t reg, uint8_t value)
{
    gb_cpu_cycle_write(&b->gb->cpu, (uint16_t)(0xFF00u | reg), value);
    gb_bus_sync(b->gb);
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
    gb_bus_sync(b->gb);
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

static void object(bench *b, unsigned index, uint8_t y, uint8_t x, uint8_t tile,
                   uint8_t attributes)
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

/* --- Timing (M1, M3) ------------------------------------------------------ */

/* 154 lines of 456 dots; LY counts them. Each visible line goes through
 * mode 2, mode 3 and mode 0; lines 144-153 are mode 1 (Pan Docs, "PPU
 * modes"). Sampled inside each mode, never on an edge. */
static void test_line_and_frame_timing(gbt_ctx *t)
{
    bench *b = bench_new();
    unsigned line;

    wr(b, LCDC, 0x00u);
    GBT_CHECK(t, peek(b, LY) == 0u && mode(b) == 0u);
    wr(b, LCDC, LCD_ON); /* the PPU is at dot 4 of line 0 after it */
    idle(b, 113u);       /* dot 456: line 1, dot 0 */
    GBT_CHECK(t, peek(b, LY) == 1u);
    idle(b, 10u); /* dot 40 */
    GBT_CHECK(t, mode(b) == 2u);
    idle(b, 30u); /* dot 160 */
    GBT_CHECK(t, mode(b) == 3u);
    idle(b, 48u); /* dot 352 */
    GBT_CHECK(t, mode(b) == 0u);
    idle(b, 26u); /* line 2, dot 0 */
    GBT_CHECK(t, peek(b, LY) == 2u);
    for (line = 2u; line < 144u; line++)
        idle(b, 114u);
    idle(b, 10u); /* line 144, dot 40 */
    GBT_CHECK(t, peek(b, LY) == 144u && mode(b) == 1u);
    idle(b, 104u + 8u * 114u + 10u); /* line 153, dot 40 */
    GBT_CHECK(t, mode(b) == 1u);
    idle(b, 114u); /* line 0 of the next frame, dot 40 */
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
 * the frontend sees there is test_lcd_off_frame_is_blank's. */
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
    idle(b, 114u); /* line 5, dot 80 */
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
    wr(b, LYC, 200u);   /* never matches */
    wr(b, STAT, 0x08u); /* mode 0 */
    wr(b, LCDC, LCD_ON);
    idle(b, 114u + 20u); /* line 1, dot 80: mode 3 */
    wr(b, IF, 0x00u);
    idle(b, 30u); /* dot 204: mode 3 */
    GBT_CHECK(t, (peek(b, IF) & IF_STAT) == 0u);
    idle(b, 40u); /* dot 364: mode 0 */
    GBT_CHECK(t, (peek(b, IF) & IF_STAT) != 0u);

    wr(b, STAT, 0x20u); /* mode 2 */
    wr(b, IF, 0x00u);
    idle(b, 21u); /* line 2, dot 40 */
    GBT_CHECK(t, (peek(b, IF) & IF_STAT) != 0u);

    wr(b, STAT, 0x10u); /* mode 1 */
    wr(b, IF, 0x00u);
    idle(b, 112u); /* line 3, dot 40 */
    GBT_CHECK(t, (peek(b, IF) & IF_STAT) == 0u);
    idle(b, 141u * 114u); /* line 144, dot 40 */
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
    tile_row_pattern(b, 0x8010u, ramp); /* tile 1 */
    tile_solid(b, 0x8020u, 3u);         /* tile 2 */
    poke(b, 0x9800u, 0x01u);            /* row 0, column 0 */
    poke(b, 0x9800u + 32u + 2u, 0x02u); /* row 1, column 2 */
    wr(b, BGP, 0x1Bu);                  /* colours 0-3 -> shades 3-0 */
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

    GBT_CHECK(t, pixel(b, 0, 0) == 3u); /* map (252, 250) */
    GBT_CHECK(t, pixel(b, 3, 5) == 3u); /* map (255, 255) */
    GBT_CHECK(t, pixel(b, 4, 0) == 0u); /* map (0, 250) */
    GBT_CHECK(t, pixel(b, 0, 6) == 0u); /* map (252, 0) */
    bench_free(b);
}

/* LCDC.4 clear: tile numbers are signed, from $9000; LCDC.3 set: the map
 * at $9C00 (Pan Docs, "LCDC.4", "LCDC.3"). */
static void test_background_addressing(gbt_ctx *t)
{
    bench *b = bench_new();

    lcd_off_and_clear(b);
    tile_solid(b, 0x8800u, 1u); /* tile $80 in $8800 mode */
    tile_solid(b, 0x9000u, 2u); /* tile $00 in $8800 mode */
    tile_solid(b, 0x8000u, 3u); /* tile $00 in $8000 mode */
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
    wr(b, BGP, 0xE6u); /* colour 0 -> shade 2 */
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
    poke(b, 0x9C00u, 0x02u);       /* window map, row 0 col 0 */
    poke(b, 0x9C00u + 32u, 0x01u); /* window map, row 1 col 0 */
    wr(b, WY, 10u);
    wr(b, WX, 27u); /* screen x 20 */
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
    for (row = 0; row < 8u; row++) { /* tile 1: row r has colour r & 3 */
        poke(b, (uint16_t)(0x8010u + 2u * row),
             (uint8_t)((row & 1u) ? 0xFFu : 0x00u));
        poke(b, (uint16_t)(0x8011u + 2u * row),
             (uint8_t)((row & 2u) ? 0xFFu : 0x00u));
    }
    poke(b, 0x9C00u, 0x01u);
    wr(b, WY, 10u);
    wr(b, WX, 7u);
    wr(b, LCDC, lcdc);
    gb_run_frame(b->gb);                    /* now at line 144 */
    idle(b, 10u * 114u + 11u * 114u + 80u); /* line 11, dot ~320 */
    wr(b, LCDC, (uint8_t)(lcdc & ~WIN_ON));
    idle(b, 4u * 114u); /* line 15, dot ~324 */
    wr(b, LCDC, lcdc);
    gb_run_frame(b->gb);

    GBT_CHECK(t, pixel(b, 0, 10) == 0u); /* window rows 0, 1 */
    GBT_CHECK(t, pixel(b, 0, 11) == 1u);
    GBT_CHECK(t, pixel(b, 0, 12) == 0u); /* background on lines 12-15 */
    GBT_CHECK(t, pixel(b, 0, 16) == 2u); /* window row 2 */
    GBT_CHECK(t, pixel(b, 0, 17) == 3u); /* window row 3 */
    bench_free(b);
}

/* --- Objects (M4, M5) ----------------------------------------------------- */

/* An object at OAM (Y, X) covers screen (X - 8, Y - 16); colour 0 is
 * transparent; attribute bit 4 selects OBP1, bits 5 and 6 flip it (Pan
 * Docs, "OAM"). */
static void test_objects(gbt_ctx *t)
{
    static const uint8_t ramp[8] = {0, 1, 2, 3, 3, 3, 3, 3};
    bench *b = bench_new();

    lcd_off_and_clear(b);
    tile_row_pattern(b, 0x8010u, ramp);
    poke(b, 0x8010u, 0x00u); /* row 0 transparent */
    poke(b, 0x8011u, 0x00u);
    wr(b, BGP, 0x00u);  /* background: shade 0 */
    wr(b, OBP1, 0x9Cu); /* colours 1, 2, 3 -> 3, 1, 2 */
    object(b, 0, 16u + 20u, 8u + 30u, 0x01u, 0x00u);
    object(b, 1, 16u + 40u, 8u + 30u, 0x01u, 0x10u | 0x20u); /* OBP1, X flip */
    object(b, 2, 16u + 60u, 8u + 30u, 0x01u, 0x40u);         /* Y flip */
    draw(b, TILES_8000 | OBJ_ON | BG_ON);

    GBT_CHECK(t, pixel(b, 33, 20) == 0u); /* row 0: transparent */
    GBT_CHECK(t, pixel(b, 30, 21) == 0u); /* colour 0: transparent */
    GBT_CHECK(t, pixel(b, 31, 21) == 1u);
    GBT_CHECK(t, pixel(b, 33, 21) == 3u);
    GBT_CHECK(t, pixel(b, 29, 21) == 0u); /* left of the object */
    GBT_CHECK(t, pixel(b, 38, 21) == 0u); /* right of it */
    GBT_CHECK(t, pixel(b, 37, 41) == 0u); /* flipped: colour 0 */
    GBT_CHECK(t, pixel(b, 36, 41) == 3u); /* flipped: colour 1, OBP1 */
    GBT_CHECK(t, pixel(b, 30, 41) == 2u); /* flipped: colour 3, OBP1 */
    GBT_CHECK(t, pixel(b, 33, 67) == 0u); /* Y flip: row 0 at the bottom */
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
    tile_row_pattern(b, 0x8000u, half); /* background tile 0 */
    tile_solid(b, 0x8010u, 3u);
    object(b, 0, 16u, 8u, 0x01u, 0x80u);
    draw(b, TILES_8000 | OBJ_ON | BG_ON);
    GBT_CHECK(t, pixel(b, 0, 0) == 3u); /* over colour 0 */
    GBT_CHECK(t, pixel(b, 4, 0) == 1u); /* behind colour 1 */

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
    GBT_CHECK(t, pixel(b, 1, 16) == 0u); /* both transparent */
    GBT_CHECK(t, pixel(b, 2, 16) == 1u); /* object 5 through object 4 */
    GBT_CHECK(t, pixel(b, 5, 16) == 2u); /* object 4 */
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

    GBT_CHECK(t, pixel(b, 8u * 9u, 0) == 3u);  /* object 9 */
    GBT_CHECK(t, pixel(b, 8u * 10u, 0) == 0u); /* object 10: 11th */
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
    tile_solid(b, 0x8020u, 1u); /* tile 2 */
    tile_solid(b, 0x8030u, 2u); /* tile 3 */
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
        gb_ppu_advance(b->gb, GB_TICKS_PER_CLOCK);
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
        {1u, 40u, 1, 0},    /* mode 2 */
        {1u, 160u, 0, 0},   /* mode 3 */
        {1u, 360u, 1, 1},   /* mode 0 */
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
 * edges on DMG (display.c:1767-1834, GB_display_run): OAM reads lock as LY
 * changes, one dot before mode 2; in the last 4 dots of mode 2, after the
 * scan reads entry 37, OAM writes unlock and VRAM reads lock; mode 3 locks
 * everything; and both unlock as STAT reads mode 0 (display.c:2091-2107).
 * A read is blocked by either OAM lock (read_high_memory, memory.c:548 and
 * 560). Dots are rung 3's: LY changes at dot 3, mode 2 is dots 4-83, mode
 * 3 dots 84-255 (ppu.c). Lines 1 and 2, VBlank, and line 0 after VBlank. */
static void test_access_edges(gbt_ctx *t)
{
    bench *b = bench_new();

    at(b, 1u, 2u);
    GBT_CHECK(t, readable(b, 0xFE00u) && writable(b, 0xFE00u));
    at(b, 1u, 3u); /* OAM read lock, one dot before mode 2 */
    GBT_CHECK(t, mode(b) == 0u);
    GBT_CHECK(t, !readable(b, 0xFE00u) && writable(b, 0xFE00u));
    GBT_CHECK(t, readable(b, 0x8000u) && writable(b, 0x8000u));
    at(b, 2u, 4u); /* mode 2 */
    GBT_CHECK(t, mode(b) == 2u);
    GBT_CHECK(t, !readable(b, 0xFE00u) && !writable(b, 0xFE00u));
    at(b, 2u, 79u);
    GBT_CHECK(t, !writable(b, 0xFE00u));
    GBT_CHECK(t, readable(b, 0x8000u) && writable(b, 0x8000u));
    at(b, 2u, 80u); /* entry 37 read: VRAM read lock, OAM write free */
    GBT_CHECK(t, mode(b) == 2u);
    GBT_CHECK(t, !readable(b, 0xFE00u) && writable(b, 0xFE00u));
    GBT_CHECK(t, !readable(b, 0x8000u) && writable(b, 0x8000u));
    at(b, 2u, 84u); /* mode 3 */
    GBT_CHECK(t, mode(b) == 3u);
    GBT_CHECK(t, !writable(b, 0xFE00u) && !writable(b, 0x8000u));
    at(b, 2u, 255u); /* last dot of the shortest mode 3 */
    GBT_CHECK(t, !readable(b, 0x8000u) && !readable(b, 0xFE00u));
    at(b, 2u, 256u); /* mode 0 */
    GBT_CHECK(t, mode(b) == 0u);
    GBT_CHECK(t, readable(b, 0x8000u) && writable(b, 0x8000u));
    GBT_CHECK(t, readable(b, 0xFE00u) && writable(b, 0xFE00u));
    at(b, 144u, 3u); /* VBlank: no lock */
    GBT_CHECK(t, readable(b, 0xFE00u));
    at(b, 0u, 3u); /* line 0 after VBlank locks as any other line */
    GBT_CHECK(t, !readable(b, 0xFE00u) && writable(b, 0xFE00u));
    bench_free(b);
}

/* The first line after turning the LCD on scans no OAM: STAT reads mode 0
 * and nothing is locked until 2 dots before its mode 3, when OAM writes
 * lock, which also blocks DMG OAM reads; mode 3 starts 2 dots later than
 * on other lines (SameBoy GB_display_run, display.c:1663-1712, measured at
 * ea667ad7; M9). */
static void test_access_first_line(gbt_ctx *t)
{
    bench *b = bench_new();

    at(b, 0u, 83u); /* at() turns the LCD on: this is its first line */
    GBT_CHECK(t, mode(b) == 0u);
    GBT_CHECK(t, readable(b, 0xFE00u) && writable(b, 0xFE00u));
    at(b, 0u, 84u);
    GBT_CHECK(t, mode(b) == 0u);
    /* a DMG OAM read is blocked by either lock (memory.c:548-560) */
    GBT_CHECK(t, !readable(b, 0xFE00u) && !writable(b, 0xFE00u));
    GBT_CHECK(t, readable(b, 0x8000u) && writable(b, 0x8000u));
    at(b, 0u, 86u);
    GBT_CHECK(t, mode(b) == 3u);
    GBT_CHECK(t, !readable(b, 0x8000u) && !writable(b, 0xFE00u));
    at(b, 0u, 258u);
    GBT_CHECK(t, mode(b) == 0u && readable(b, 0xFE00u));
    bench_free(b);
}

/* --- STAT, LY and LYC edges (M1, M2, M8, rung 3) -------------------------- */

/* The dots below are SameBoy's for a DMG (GB_display_run, display.c:
 * 1757-1860 and 2088-2240), measured dot by dot at ea667ad7: dot 0 is the
 * first dot at which a CPU access sees the line's first event. */

static uint8_t ly(const bench *b)
{
    return peek(b, LY);
}

static int lyc_bit(const bench *b)
{
    return (peek(b, STAT) & 0x04u) != 0u;
}

/* Whether the PPU raises IF bit `bit` on exactly that dot. */
static int raised_at(bench *b, unsigned line, unsigned dot, uint8_t bit)
{
    unsigned prev_line = dot > 0u ? line : (line + 153u) % 154u;
    unsigned prev_dot = dot > 0u ? dot - 1u : 455u;

    at(b, prev_line, prev_dot);
    b->gb->iflag = 0u;
    gb_ppu_advance(b->gb, GB_TICKS_PER_CLOCK);
    return (b->gb->iflag & bit) != 0u;
}

/* LY changes at dot 3 of a visible line, one dot before STAT reads mode 2
 * (dots 4-83); mode 3 is dots 84-255 at its shortest, mode 0
 * from dot 256 ("the STAT register's mode bits are always 'late' by 4
 * T-cycles", display.c:1529). Line 144 shows LY at dot 2 and mode 1 at dot
 * 5. Line 153 shows LY = 153 from dot 2 and 0 from dot 6 (Pan Docs, "Line
 * 153"). Line 0 after VBlank reads mode 0 for its dot 3 (display.c:1781). */
static void test_ly_and_mode_edges(gbt_ctx *t)
{
    bench *b = bench_new();

    at(b, 5u, 2u);
    GBT_CHECK(t, ly(b) == 4u && mode(b) == 0u);
    at(b, 5u, 3u);
    GBT_CHECK(t, ly(b) == 5u && mode(b) == 0u);
    at(b, 5u, 4u);
    GBT_CHECK(t, mode(b) == 2u);
    at(b, 5u, 83u);
    GBT_CHECK(t, mode(b) == 2u);
    at(b, 5u, 84u);
    GBT_CHECK(t, mode(b) == 3u);
    at(b, 5u, 255u);
    GBT_CHECK(t, mode(b) == 3u);
    at(b, 5u, 256u);
    GBT_CHECK(t, mode(b) == 0u);
    at(b, 144u, 1u);
    GBT_CHECK(t, ly(b) == 143u);
    at(b, 144u, 2u);
    GBT_CHECK(t, ly(b) == 144u && mode(b) == 0u);
    at(b, 144u, 4u);
    GBT_CHECK(t, mode(b) == 0u);
    at(b, 144u, 5u);
    GBT_CHECK(t, mode(b) == 1u);
    at(b, 153u, 1u);
    GBT_CHECK(t, ly(b) == 152u);
    at(b, 153u, 2u);
    GBT_CHECK(t, ly(b) == 153u);
    at(b, 153u, 5u);
    GBT_CHECK(t, ly(b) == 153u);
    at(b, 153u, 6u);
    GBT_CHECK(t, ly(b) == 0u && mode(b) == 1u);
    at(b, 0u, 2u);
    GBT_CHECK(t, ly(b) == 0u && mode(b) == 1u);
    at(b, 0u, 3u);
    GBT_CHECK(t, mode(b) == 0u);
    at(b, 0u, 4u);
    GBT_CHECK(t, mode(b) == 2u);
    bench_free(b);
}

/* The comparator is not LY: it sees no value for the dot LY changes on a
 * visible line and for dots 0-3 of lines 144-153, and on line 153 it sees
 * 153 for dots 6-7, nothing for dots 8-11 and 0 from dot 12 on, through
 * line 0 (Pan Docs, "Line 153"; SameBoy ly_for_comparison, display.c:
 * 1776-1795, 2144-2238). STAT bit 2 reads 0 while it sees nothing. */
static void test_lyc_comparator(gbt_ctx *t)
{
    bench *b = bench_new();

    poke(b, 0xFF45u, 5u);
    at(b, 5u, 3u);
    GBT_CHECK(t, ly(b) == 5u && !lyc_bit(b));
    at(b, 5u, 4u);
    GBT_CHECK(t, lyc_bit(b));
    at(b, 6u, 2u);
    GBT_CHECK(t, lyc_bit(b));
    at(b, 6u, 3u);
    GBT_CHECK(t, !lyc_bit(b));

    poke(b, 0xFF45u, 145u);
    at(b, 145u, 3u);
    GBT_CHECK(t, !lyc_bit(b));
    at(b, 145u, 4u);
    GBT_CHECK(t, lyc_bit(b));
    at(b, 146u, 0u);
    GBT_CHECK(t, !lyc_bit(b));

    poke(b, 0xFF45u, 153u);
    at(b, 153u, 5u);
    GBT_CHECK(t, !lyc_bit(b));
    at(b, 153u, 6u);
    GBT_CHECK(t, lyc_bit(b));
    at(b, 153u, 7u);
    GBT_CHECK(t, lyc_bit(b));
    at(b, 153u, 8u);
    GBT_CHECK(t, !lyc_bit(b));

    poke(b, 0xFF45u, 0u);
    at(b, 153u, 11u);
    GBT_CHECK(t, !lyc_bit(b));
    at(b, 153u, 12u);
    GBT_CHECK(t, lyc_bit(b));
    at(b, 0u, 3u);
    GBT_CHECK(t, lyc_bit(b));
    at(b, 0u, 100u);
    GBT_CHECK(t, lyc_bit(b));
    bench_free(b);
}

/* The STAT interrupt's mode conditions are not STAT's mode (SameBoy
 * mode_for_interrupt): the mode 2 request comes with LY at dot 3, but on
 * line 0 with STAT at dot 4 (display.c:1773-1793); the mode 0 request one
 * dot after STAT reads mode 0 (display.c:2091-2108); VBlank and the mode 1
 * request at dot 5 of line 144, where the mode 2 select bit also requests
 * one at dot 2 (display.c:2149-2172; Mooneye vblank_stat_intr-GS). LYC
 * requests when the comparator sees the match. */
static void test_stat_interrupt_edges(gbt_ctx *t)
{
    bench *b = bench_new();

    poke(b, 0xFF45u, 200u); /* never matches */
    poke(b, 0xFF41u, 0x20u);
    GBT_CHECK(t, !raised_at(b, 5u, 2u, IF_STAT));
    GBT_CHECK(t, raised_at(b, 5u, 3u, IF_STAT));
    GBT_CHECK(t, !raised_at(b, 0u, 3u, IF_STAT));
    GBT_CHECK(t, raised_at(b, 0u, 4u, IF_STAT));
    GBT_CHECK(t, raised_at(b, 144u, 2u, IF_STAT));

    poke(b, 0xFF41u, 0x08u);
    GBT_CHECK(t, !raised_at(b, 5u, 256u, IF_STAT));
    GBT_CHECK(t, raised_at(b, 5u, 257u, IF_STAT));

    poke(b, 0xFF41u, 0x10u);
    GBT_CHECK(t, !raised_at(b, 144u, 4u, IF_STAT | IF_VBLANK));
    GBT_CHECK(t, raised_at(b, 144u, 5u, IF_STAT));
    GBT_CHECK(t, raised_at(b, 144u, 5u, IF_VBLANK));

    poke(b, 0xFF41u, 0x40u);
    poke(b, 0xFF45u, 5u);
    GBT_CHECK(t, !raised_at(b, 5u, 3u, IF_STAT));
    GBT_CHECK(t, raised_at(b, 5u, 4u, IF_STAT));
    bench_free(b);
}

/* While the comparator sees no value, the LYC half of the STAT line keeps
 * its level (SameBoy lyc_interrupt_line, display.c:532-543): a match on
 * line 4 followed by LYC = 5 written in line 5's gap makes no new request,
 * as the line never drops. */
static void test_lyc_line_holds_through_gap(gbt_ctx *t)
{
    bench *b = bench_new();

    poke(b, 0xFF41u, 0x40u);
    poke(b, 0xFF45u, 4u);
    at(b, 5u, 3u);
    gb_ppu_write(b->gb, LYC, 5u);
    b->gb->iflag = 0u;
    gb_ppu_advance(b->gb, GB_TICKS_PER_CLOCK);
    GBT_CHECK(t, lyc_bit(b));
    GBT_CHECK(t, (b->gb->iflag & IF_STAT) == 0u);
    bench_free(b);
}

/* The dots of `line` on which the STAT line rises, from dot 3 to dot 6,
 * as a bit mask (bit n for dot n), with STAT's select bits `select` and
 * LYC = `line`. */
static unsigned stat_rises(gb_model model, unsigned line, uint8_t select)
{
    bench *b = bench_new_model(model);
    unsigned dot, mask = 0u;

    if (b == NULL)
        abort();
    poke(b, 0xFF41u, select);
    poke(b, 0xFF45u, (uint8_t)line);
    at(b, line, 2u);
    for (dot = 3u; dot <= 6u; dot++) {
        b->gb->iflag = 0u;
        gb_ppu_advance(b->gb, GB_TICKS_PER_CLOCK);
        if (b->gb->iflag & IF_STAT)
            mask |= 1u << dot;
    }
    bench_free(b);
    return mask;
}

/* On the DMG-C, with the mode 2 select alone and LYC = line, writing the
 * LYC select at `dot` of `line` requests the match: the mode 2 condition
 * has dropped. */
static void lyc_select_requests(gbt_ctx *t, unsigned line, unsigned dot)
{
    bench *b = bench_new_model(GB_MODEL_DMG_C);

    if (b == NULL)
        abort();
    poke(b, 0xFF41u, 0x20u);
    poke(b, 0xFF45u, (uint8_t)line);
    at(b, line, dot);
    b->gb->iflag = 0u;
    gb_ppu_write(b->gb, 0x41u, 0x40u);
    GBT_CHECK(t, (b->gb->iflag & IF_STAT) != 0u);
    bench_free(b);
}

/* The DMG-C's comparator sees a visible line's LY 2 dots after the mode 2
 * condition rises, not 1, and the mode 2 condition holds until it does,
 * so the STAT line does not drop between the two (gbmicrotest
 * lyc1_int_if_edge_a-_d against oam_int_if_edge_a-_d; nubo gpu/stat.rs,
 * LYC_COMPARE_DOT; vibeEmu ppu.rs, oam_irq_lead;
 * docs/research/dmg-revisions.md, 10). The DMG-B keeps SameBoy's gap of
 * 1 (display.c:1774-1798). */
static void test_dmg_c_lyc_gap(gbt_ctx *t)
{
    bench *b = bench_new_model(GB_MODEL_DMG_C);

    if (b == NULL)
        abort();
    poke(b, 0xFF45u, 5u);
    at(b, 5u, 4u);
    GBT_CHECK(t, ly(b) == 5u && mode(b) == 2u && !lyc_bit(b));
    at(b, 5u, 5u);
    GBT_CHECK(t, lyc_bit(b));
    bench_free(b);

    GBT_CHECK(t, stat_rises(GB_MODEL_DMG_C, 5u, 0x40u) == 1u << 5);
    GBT_CHECK(t, stat_rises(GB_MODEL_DMG_B, 5u, 0x40u) == 1u << 4);
    GBT_CHECK(t, stat_rises(GB_MODEL_DMG_C, 5u, 0x20u) == 1u << 3);
    GBT_CHECK(t, stat_rises(GB_MODEL_DMG_C, 5u, 0x60u) == 1u << 3);
    GBT_CHECK(t, stat_rises(GB_MODEL_DMG_B, 5u, 0x60u) == 1u << 3);
    /* Line 0 requests mode 2 with STAT, at dot 4, on both. */
    GBT_CHECK(t, stat_rises(GB_MODEL_DMG_C, 0u, 0x20u) == 1u << 4);

    /* The line drops as the comparator sees the line: a LYC select
     * written after that requests the match. On line 0 it drops a dot
     * earlier, as the DMG-B's does, since the comparator already holds
     * 0: written at dot 5, the select requests. */
    lyc_select_requests(t, 5u, 7u);
    lyc_select_requests(t, 0u, 5u);
}

/* A CPU write to STAT on DMG behaves as $FF for one clock, so with no
 * select bit written it still requests the interrupt while a condition
 * holds: in mode 0 or on a LYC match, not in mode 3 (Pan Docs, "Spurious
 * STAT interrupts"; SameBoy GB_CONFLICT_STAT_DMG, sm83_cpu.c:131-145;
 * phase-4.md, D8). */
static void test_stat_write_glitch(gbt_ctx *t)
{
    bench *b = bench_new();

    poke(b, 0xFF41u, 0x00u);
    poke(b, 0xFF45u, 200u);
    at(b, 5u, 300u);
    b->gb->iflag = 0u;
    wr(b, STAT, 0x00u);
    GBT_CHECK(t, (b->gb->iflag & IF_STAT) != 0u);
    GBT_CHECK(t, (peek(b, STAT) & 0x78u) == 0u);
    at(b, 5u, 150u);
    b->gb->iflag = 0u;
    wr(b, STAT, 0x00u);
    GBT_CHECK(t, (b->gb->iflag & IF_STAT) == 0u);
    poke(b, 0xFF45u, 5u);
    at(b, 5u, 150u);
    b->gb->iflag = 0u;
    wr(b, STAT, 0x00u);
    GBT_CHECK(t, (b->gb->iflag & IF_STAT) != 0u);
    bench_free(b);
}

/* A CPU write to IF lands one clock into its M-cycle, so it overwrites a
 * request the PPU raises in that clock and not one raised later (SameBoy
 * GB_CONFLICT_WRITE_CPU, sm83_cpu.c:126-130; phase-4.md, D8). The mode 2
 * request comes at dot 3. */
static void test_if_write_one_clock_in(gbt_ctx *t)
{
    bench *b = bench_new();

    poke(b, 0xFF45u, 200u);
    poke(b, 0xFF41u, 0x20u);
    at(b, 5u, 2u); /* the M-cycle covers dots 3-6 */
    wr(b, IF, 0x00u);
    GBT_CHECK(t, (b->gb->iflag & IF_STAT) == 0u);
    at(b, 5u, 1u); /* the write lands on dot 2, before it */
    wr(b, IF, 0x00u);
    GBT_CHECK(t, (b->gb->iflag & IF_STAT) != 0u);
    bench_free(b);
}

/* The PCL push of interrupt dispatch, with the M-cycle covering dots
 * 3-6 of line 5 when at(b, 5, 2) (as above); returns the request taken. */
static uint8_t dispatch_push(bench *b, uint16_t addr, uint8_t value,
                             uint8_t enabled)
{
    uint8_t taken =
        gb_cpu_cycle_dispatch_push(&b->gb->cpu, addr, value, enabled);

    gb_bus_sync(b->gb);
    return taken;
}

/* Dispatch clears the IF bit it takes 2 clocks into the PCL push's
 * M-cycle (SameBoy GB_cpu_run, sm83_cpu.c:1689-1693; phase-4.md, the
 * CPU/IF change): a second mode 2 request (dot 3) raised in its first 2
 * clocks is lost, one raised in its last 2 is kept. */
static void test_dispatch_clears_if_two_clocks_in(gbt_ctx *t)
{
    static const unsigned dots[4] = {2u, 1u, 0u, 455u};
    unsigned clock;
    bench *b = bench_new();

    poke(b, 0xFF45u, 200u);
    poke(b, 0xFF41u, 0x20u);
    for (clock = 0; clock < 4u; clock++) {
        at(b, clock < 3u ? 5u : 4u, dots[clock]);
        b->gb->iflag = IF_STAT;
        GBT_CHECK(t, dispatch_push(b, 0xD000u, 0x12u, IF_STAT) == IF_STAT);
        GBT_CHECK(t, ((b->gb->iflag & IF_STAT) != 0u) == (clock >= 2u));
    }
    bench_free(b);
}

/* IF is sampled as the push lands, as the M-cycle starts: a request of
 * higher priority raised in the M-cycle does not redirect the dispatch
 * and stays pending, one raised before it does (SameBoy GB_cpu_run,
 * sm83_cpu.c:1674-1682). Timer = bit 2. */
static void test_dispatch_samples_if_as_the_push_lands(gbt_ctx *t)
{
    bench *b = bench_new();

    poke(b, 0xFF45u, 200u);
    poke(b, 0xFF41u, 0x20u);
    at(b, 5u, 2u);
    b->gb->iflag = 0x04u;
    GBT_CHECK(t, dispatch_push(b, 0xD000u, 0x12u, 0x06u) == 0x04u);
    GBT_CHECK(t, b->gb->iflag == IF_STAT);
    at(b, 5u, 2u);
    b->gb->iflag = 0x04u;
    gb_ppu_advance(
        b->gb, GB_TICKS_PER_CLOCK); /* the request comes before the M-cycle */
    GBT_CHECK(t, dispatch_push(b, 0xD000u, 0x12u, 0x06u) == IF_STAT);
    GBT_CHECK(t, b->gb->iflag == 0x04u);
    GBT_CHECK(t, b->gb->wram[0x1000u] == 0x12u);
    bench_free(b);
}

/* A PCL push onto IF (SP = $FF10 after the PCH push): the request is
 * taken from IF before the push, its bit cleared in the pushed value, and
 * the push lands as the M-cycle starts, so a request raised in its first
 * clock survives, where a CPU write to IF one clock in overwrites it
 * (SameBoy cycle_write_if, sm83_cpu.c:96-111; maintainer's decision). */
static void test_dispatch_push_onto_if(gbt_ctx *t)
{
    bench *b = bench_new();

    poke(b, 0xFF45u, 200u);
    poke(b, 0xFF41u, 0x20u);
    at(b, 4u, 100u);
    b->gb->iflag = 0x04u;
    GBT_CHECK(t, dispatch_push(b, 0xFF0Fu, 0x0Du, 0x1Eu) == 0x04u);
    GBT_CHECK(t, b->gb->iflag == 0x09u);
    at(b, 5u, 2u);
    b->gb->iflag = 0x04u;
    GBT_CHECK(t, dispatch_push(b, 0xFF0Fu, 0x00u, 0x04u) == 0x04u);
    GBT_CHECK(t, b->gb->iflag == IF_STAT);
    bench_free(b);
}

/* gb_reset() leaves the PPU where SameBoy's is at the $0100 opcode fetch
 * after the DMG boot ROM, measured at ea667ad7: line 153, 53 dots before
 * line 0, LY = 0 and LYC = 0 matching, mode 1 (phase-4.md, D9). */
static void test_post_boot_position(gbt_ctx *t)
{
    bench *b = bench_new();

    GBT_CHECK(t, b->gb->ppu.line == 153u && b->gb->ppu.dot == 403u);
    GBT_CHECK(t, ly(b) == 0u && peek(b, STAT) == 0x85u);
    gb_ppu_advance(b->gb, 52u * GB_TICKS_PER_CLOCK);
    GBT_CHECK(t, b->gb->ppu.line == 153u);
    gb_ppu_advance(b->gb, GB_TICKS_PER_CLOCK);
    GBT_CHECK(t, b->gb->ppu.line == 0u && b->gb->ppu.dot == 0u);
    bench_free(b);
}

/* A dot runs on the first of its two ticks, however a stretch is cut
 * (gb_ppu_advance; SameBoy GB_SLEEP, timing.h:25-32). */
static void test_dots_of_split_ticks(gbt_ctx *t)
{
    static const uint8_t cuts[] = {1u, 1u, 1u, 2u, 1u, 4u, 0u, 3u, 1u, 3u, 3u};
    bench *b = bench_new();
    unsigned ticks = 0u, i;
    uint16_t dot;

    at(b, 5u, 200u);
    dot = b->gb->ppu.dot;
    for (i = 0; i < sizeof cuts; i++) {
        gb_ppu_advance(b->gb, cuts[i]);
        ticks += cuts[i];
        GBT_CHECK(t, b->gb->ppu.dot == dot + (ticks + 1u) / 2u);
        GBT_CHECK(t, b->gb->ppu.half_dot == (ticks & 1u));
    }
    bench_free(b);
}

/* $FEA0-$FEFF on DMG reads $00 while OAM is free and $FF while it is
 * locked, and ignores writes (Pan Docs, "FEA0-FEFF range"; SameBoy
 * GB_read_oam, memory.c:502, for DMG-B). Its OAM corruption is phase
 * 5's. */
static void test_unusable_oam_range(gbt_ctx *t)
{
    bench *b = bench_new();

    at(b, 1u, 360u); /* mode 0 */
    poke(b, 0xFEA0u, 0x12u);
    GBT_CHECK(t, gb_bus_read(b->gb, 0xFEA0u) == 0x00u);
    GBT_CHECK(t, gb_bus_read(b->gb, 0xFEFFu) == 0x00u);
    at(b, 2u, 40u); /* mode 2 */
    GBT_CHECK(t, gb_bus_read(b->gb, 0xFEA0u) == 0xFFu);
    at(b, 2u, 160u); /* mode 3 */
    GBT_CHECK(t, gb_bus_read(b->gb, 0xFEFFu) == 0xFFu);
    poke(b, 0xFF40u, 0x00u);
    GBT_CHECK(t, gb_bus_read(b->gb, 0xFEC0u) == 0x00u);
    bench_free(b);
}

/* --- LCD off and on (M9, rung 4) ------------------------------------------ */

/* A DMG CPU write to LCDC reaches the LCD one clock before its M-cycle
 * starts: SameBoy applies the previous M-cycle's clocks but 2, writes the
 * old value with the new BG enable bit, applies one more clock and writes
 * the new value (GB_CONFLICT_DMG_LCDC, sm83_cpu.c:218-243; "these interact
 * directly with the LCD"). The write below follows one idle M-cycle, so
 * the LCD turns on 1 clock before the write's M-cycle, starts its first
 * line at dot 6 (DOT_LCD_ON) and has run 5 dots more when it ends.
 * LY reads 1 from dot 3 of line 1, 453 dots after the write: still 0 after
 * 111 more M-cycles, 1 after 112 (Mooneye lcdon_timing-GS, whose reads land
 * 4 * cycles + 8 clocks after its write's M-cycle starts: LY reads 0 at its
 * cycle 110 and 1 at cycle 111). */
static void test_lcdc_on_lands_before_its_m_cycle(gbt_ctx *t)
{
    bench *b = bench_new();

    wr(b, LCDC, 0x00u);
    gb_cpu_cycle_no_access(&b->gb->cpu);
    gb_cpu_cycle_write(&b->gb->cpu, 0xFF40u, LCD_ON);
    gb_bus_sync(b->gb);
    GBT_CHECK(t, b->gb->ppu.line == 0u && b->gb->ppu.dot == 11u);
    idle(b, 111u);
    GBT_CHECK(t, ly(b) == 0u);
    idle(b, 1u);
    GBT_CHECK(t, ly(b) == 1u);
    bench_free(b);
}

/* Turning the LCD off lands at the same clock, so an event of the M-cycle's
 * last clock before the write never happens: VBlank, due at dot 5 of line
 * 144, is not requested when the write's M-cycle starts on that dot (same
 * source). */
static void test_lcdc_off_lands_before_its_m_cycle(gbt_ctx *t)
{
    bench *b = bench_new();

    at(b, 144u, 1u);
    b->gb->iflag = 0u;
    gb_cpu_cycle_no_access(&b->gb->cpu); /* dots 1-4 */
    gb_cpu_cycle_write(&b->gb->cpu, 0xFF40u, 0x00u);
    gb_bus_sync(b->gb);
    GBT_CHECK(t, (b->gb->iflag & IF_VBLANK) == 0u);
    GBT_CHECK(t, ly(b) == 0u && mode(b) == 0u);
    at(b, 144u, 2u);
    b->gb->iflag = 0u;
    gb_cpu_cycle_no_access(&b->gb->cpu); /* dots 2-5 */
    gb_cpu_cycle_write(&b->gb->cpu, 0xFF40u, 0x00u);
    gb_bus_sync(b->gb);
    GBT_CHECK(t, (b->gb->iflag & IF_VBLANK) != 0u);
    bench_free(b);
}

/* With the LCD off the panel shows nothing: at each frame boundary, a
 * frame's clocks after the last one, the frontend gets a blank frame of
 * GB_PIXEL_LCD_OFF and the vblank callback, as SameBoy's artificial VBlank
 * fills the screen with its palette's entry 4, the LCD-off colour, and
 * calls its vblank callback (GB_display_vblank, display.c:221-247,
 * GB_VBLANK_TYPE_LCD_OFF; docs/research/phase-9.md, D29). */
static void test_lcd_off_frame_is_blank(gbt_ctx *t)
{
    bench *b = bench_new();
    unsigned vblanks;

    gb_run_frame(b->gb);
    wr(b, LCDC, 0x00u);
    memset(b->screen, 3, sizeof b->screen);
    vblanks = b->vblanks;
    gb_run_frame(b->gb);
    GBT_CHECK(t, b->vblanks == vblanks + 1u);
    GBT_CHECK(t, pixel(b, 0, 0) == GB_PIXEL_LCD_OFF
                     && pixel(b, 159, 143) == GB_PIXEL_LCD_OFF);
    bench_free(b);
}

/* The first frame after the LCD is turned on is not shown: SameBoy fills
 * it with its palette's entry 4, the LCD-off colour, at its VBlank on a
 * DMG (frame_skip_state GB_FRAMESKIP_LCD_TURNED_ON, display.c:223-247 and
 * 2183-2195; phase-4.md, M9; phase-9.md, D29), and the next frame is
 * drawn. */
static void test_first_frame_after_lcd_on_is_blank(gbt_ctx *t)
{
    bench *b = bench_new();

    lcd_off_and_clear(b);
    tile_solid(b, 0x8000u, 3u); /* every map entry is tile 0 */
    wr(b, LCDC, (uint8_t)(LCD_ON | TILES_8000 | BG_ON));
    gb_run_frame(b->gb);
    GBT_CHECK(t, pixel(b, 0, 0) == GB_PIXEL_LCD_OFF
                     && pixel(b, 159, 143) == GB_PIXEL_LCD_OFF);
    gb_run_frame(b->gb);
    GBT_CHECK(t, pixel(b, 0, 0) == 3u && pixel(b, 159, 143) == 3u);
    bench_free(b);
}

/* Turning the LCD on more than 10 lines' clocks after the last frame
 * boundary ends a frame there and then, so frames never come further
 * apart than one LCD frame (SameBoy's LCDC write, memory.c:1514-1524:
 * "Trigger a vblank here so we don't exceed LCDC_PERIOD"); sooner than
 * that, nothing happens. The frame is blank with the LCD-off value:
 * SameBoy pushes it before LCDC holds the new value, so its
 * GB_display_vblank still sees the LCD off (display.c:223-247; D29). */
static void test_lcd_on_ends_a_long_frame(gbt_ctx *t)
{
    bench *b = bench_new();
    unsigned vblanks;

    gb_run_frame(b->gb);
    wr(b, LCDC, 0x00u);
    vblanks = b->vblanks;
    idle(b, 5u * 114u); /* 5 lines since the VBlank */
    wr(b, LCDC, LCD_ON);
    GBT_CHECK(t, b->vblanks == vblanks);
    wr(b, LCDC, 0x00u);
    idle(b, 6u * 114u); /* 11 lines */
    memset(b->screen, 3, sizeof b->screen);
    wr(b, LCDC, LCD_ON);
    GBT_CHECK(t, b->vblanks == vblanks + 1u);
    GBT_CHECK(t, pixel(b, 0, 0) == GB_PIXEL_LCD_OFF
                     && pixel(b, 159, 143) == GB_PIXEL_LCD_OFF);
    bench_free(b);
}

/* --- Mode 3: background fetcher and FIFO (M5, rung 5) --------------------- */

/* Mode 3 is not a constant: it ends when the 160th pixel leaves the FIFO.
 * With no window and no object it lasts 172 dots plus SCX % 8, one dot per
 * pixel of the first tile thrown away (Pan Docs, "Mode 3 length"; SameBoy
 * mode3_batching_length, display.c:1492-1493: 167 + SCX % 8 from the start
 * of the fetch, 5 dots after STAT reads mode 3), so STAT, the locks and the
 * mode 0 request all move with it, on the first line after turning the LCD
 * on too, whose mode 3 starts 2 dots later (M9). The coarse bits of SCX do
 * not count. */
static void test_mode3_scx_penalty(gbt_ctx *t)
{
    bench *b = bench_new();
    unsigned s;

    poke(b, 0xFF41u, 0x08u);
    for (s = 0; s < 8u; s++) {
        poke(b, 0xFF43u, (uint8_t)(0xA8u | s));
        at(b, 5u, 255u + s);
        GBT_CHECK(t, mode(b) == 3u);
        GBT_CHECK(t, (gb_ppu_locks(b->gb) & GB_LOCK_VRAM_READ) != 0u);
        at(b, 5u, 256u + s);
        GBT_CHECK(t, mode(b) == 0u);
        GBT_CHECK(t, gb_ppu_locks(b->gb) == 0u);
        GBT_CHECK(t, !raised_at(b, 5u, 256u + s, IF_STAT));
        GBT_CHECK(t, raised_at(b, 5u, 257u + s, IF_STAT));
        at(b, 0u, 257u + s);
        GBT_CHECK(t, mode(b) == 3u);
        at(b, 0u, 258u + s);
        GBT_CHECK(t, mode(b) == 0u);
    }
    bench_free(b);
}

/* Puts the PPU at dot `dot` of line `line` with LCDC = LCD_ON | lcdc, as
 * at() does. */
static void draw_at(bench *b, uint8_t lcdc, unsigned line, unsigned dot)
{
    poke(b, 0xFF40u, 0x00u);
    poke(b, 0xFF40u, (uint8_t)(LCD_ON | lcdc));
    while (b->gb->ppu.line != line || b->gb->ppu.dot != dot)
        gb_ppu_advance(b->gb, GB_TICKS_PER_CLOCK);
}

/* The fetcher reads SCX when it fetches each tile's map entry, not once per
 * line: 8 dots per tile, the map entry for screen tile k (k >= 1) read as
 * the pixel at x = 8k - 8 leaves the FIFO, at dot 89 + 8k (SameBoy
 * advance_fetcher_state_machine, GB_FETCHER_GET_TILE_T1, display.c:
 * 918-948; the first pixel leaves at dot 97 with SCX % 8 = 0). Map columns
 * 0-15 hold a colour 1 tile and 16-31 a colour 2 one; SCX turns from 0 to
 * 128 after dot 128, so tiles 0-4 come from columns 0-4 and tiles 5-15
 * from columns 21-31; tiles 16-19 wrap around to columns 0-3. */
static void test_fetcher_reads_scx_per_tile(gbt_ctx *t)
{
    bench *b = bench_new();
    unsigned x;
    int ok = 1;

    lcd_off_and_clear(b);
    tile_solid(b, 0x8010u, 1u);
    tile_solid(b, 0x8020u, 2u);
    for (x = 0; x < 32u; x++)
        poke(b, (uint16_t)(0x9800u + 32u + x), x < 16u ? 0x01u : 0x02u);
    draw_at(b, TILES_8000 | BG_ON, 8u, 128u);
    gb_ppu_write(b->gb, SCX, 128u);
    while (b->gb->ppu.line != 9u)
        gb_ppu_advance(b->gb, GB_TICKS_PER_CLOCK);
    for (x = 0; x < GB_SCREEN_WIDTH; x++)
        ok &= pixel(b, x, 8u) == (x < 40u || x >= 128u ? 1u : 2u);
    GBT_CHECK(t, ok);
    bench_free(b);
}

/* The palette is applied as each pixel leaves the FIFO (Pan Docs, "Pixel
 * FIFO"; SameBoy render_pixel_if_possible, display.c:743-748): pixel x
 * leaves at dot 97 + x with SCX % 8 = 0, so BGP written by the PPU's own
 * clock after dot 136 changes pixels 40 on. The CPU's write lands with its
 * own timing and OR phase (M8, D8), which this test leaves out. */
static void test_palette_read_per_pixel(gbt_ctx *t)
{
    bench *b = bench_new();
    unsigned x;
    int ok = 1;

    lcd_off_and_clear(b);
    tile_solid(b, 0x8000u, 1u); /* every map entry is tile 0 */
    draw_at(b, TILES_8000 | BG_ON, 8u, 136u);
    gb_ppu_write(b->gb, BGP, 0xE8u); /* colour 1 -> shade 2 */
    while (b->gb->ppu.line != 9u)
        gb_ppu_advance(b->gb, GB_TICKS_PER_CLOCK);
    for (x = 0; x < GB_SCREEN_WIDTH; x++)
        ok &= pixel(b, x, 8u) == (x < 40u ? 1u : 2u);
    GBT_CHECK(t, ok);
    bench_free(b);
}

/* A line of colour 1 whose BGP turns from before to after once the PPU
 * has run `dot` of line 8, on a core of the given model: columns 0 and 1,
 * as column 0 + 16 * column 1. With SCX % 8 = 0 pixel 0 leaves at dot 97
 * and pixel 1 at dot 98. FP_PIPELINE puts a transparent object at the
 * line's right end (tile 1, at X = 160), so the line runs dot by dot
 * instead of batched; FP_LOAD saves and loads a state right before the
 * write, over garbage in the capture. */
#define FP_PIPELINE 1u
#define FP_LOAD     2u

static unsigned first_pixels(gb_model model, uint8_t before, uint8_t after,
                             unsigned dot, unsigned flags)
{
    bench *b = bench_new();
    unsigned out = 0xFFu;

    if (gb_init(b->memory, gb_core_size(), model, &b->gb) == GB_OK) {
        gb_load_rom(b->gb, b->rom, sizeof b->rom);
        gb_set_framebuffer(b->gb, b->screen);
        gb_reset(b->gb);
        lcd_off_and_clear(b);
        tile_solid(b, 0x8000u, 1u); /* every map entry is tile 0 */
        if (flags & FP_PIPELINE)
            object(b, 0u, 24u, 160u, 1u, 0x00u);
        wr(b, BGP, before);
        draw_at(b, TILES_8000 | BG_ON | OBJ_ON, 8u, dot);
        if (flags & FP_LOAD) {
            size_t size = gb_state_size(b->gb);
            uint8_t *state = malloc(size);

            if (state == NULL || gb_save_state(b->gb, state, size) != GB_OK)
                abort();
            b->gb->ppu.first_px = 0xA5u;
            b->gb->ppu.first_px_colour = 0u;
            if (gb_load_state(b->gb, state, size) != GB_OK)
                abort();
            free(state);
        }
        gb_ppu_write(b->gb, BGP, after);
        while (b->gb->ppu.line != 9u)
            gb_ppu_advance(b->gb, GB_TICKS_PER_CLOCK);
        out = (unsigned)pixel(b, 0u, 8u) + 16u * (unsigned)pixel(b, 1u, 8u);
    }
    bench_free(b);
    return out;
}

/* The first pixel of a line shows the bitwise AND of its shade on the dot
 * it leaves and on the next dot (docs/research/phase-12.md, M7, D19): a
 * DMG-B photograph (Mealybug m3_lcdc_bg_en_change_dmg_b.png) and a DMG-C
 * (AGE m3-bg-bgp-dmgC.png) show column 0 light where SameBoy
 * (render_pixel_if_possible, display.c:743-748) draws the first dot's
 * shade. BGP changes colour 1's shade right after pixel 0's dot, 97:
 * dark then light, and light then dark, both leave column 0 light, and
 * column 1 takes the new shade. One dot later column 0 is past its second
 * dot and keeps its shade. Shades 1 and 2 give 0, the AND the rule states;
 * no hardware reference tells it from "the lighter shade wins" (M7's
 * gap). Every DMG revision takes the rule, on a batched line, whose dots
 * the write replays, and on one drawn dot by dot. */
static void test_first_pixel_ands_two_dots(gbt_ctx *t)
{
    static const gb_model models[] = {GB_MODEL_DMG_B, GB_MODEL_DMG_0,
                                      GB_MODEL_DMG_C};
    unsigned i, f;

    for (i = 0; i < GBT_COUNT(models); i++) {
        gb_model m = models[i];

        for (f = 0u; f <= FP_PIPELINE; f++) {
            GBT_CHECK(t, first_pixels(m, 0x0Cu, 0x00u, 97u, f) == 0x00u);
            GBT_CHECK(t, first_pixels(m, 0x00u, 0x0Cu, 97u, f) == 0x30u);
            GBT_CHECK(t, first_pixels(m, 0x0Cu, 0x00u, 98u, f) == 0x33u);
            GBT_CHECK(t, first_pixels(m, 0x04u, 0x08u, 97u, f) == 0x20u);
            GBT_CHECK(t, first_pixels(m, 0x0Cu, 0x04u, 97u, f) == 0x11u);
        }
    }
}

/* The MGB does not take the rule: no reference taken on one shows it and
 * its oracle is SameBoy, which draws the first dot's shade (phase-12.md,
 * D4, D19). */
static void test_first_pixel_not_on_the_mgb(gbt_ctx *t)
{
    unsigned px = first_pixels(GB_MODEL_MGB, 0x0Cu, 0x00u, 97u, FP_PIPELINE);

    GBT_CHECK(t, px == 0x03u);
}

/* Column 0's capture is the panel's, like the framebuffer, and a state
 * leaves it out (ppu.h; state.c). On a line drawn dot by dot, a load
 * between pixel 0's two dots drops the second one, so column 0 keeps the
 * first dot's shade; a load at any other dot changes nothing, whatever
 * the core held before it. A batched line is drawn again from its first
 * dot by the write that ends the batch, the capture with it. */
static void test_first_pixel_is_not_in_a_state(gbt_ctx *t)
{
    const gb_model m = GB_MODEL_DMG_B;
    const unsigned f = FP_PIPELINE | FP_LOAD;

    GBT_CHECK(t, first_pixels(m, 0x0Cu, 0x00u, 97u, f) == 0x03u);
    GBT_CHECK(t, first_pixels(m, 0x0Cu, 0x00u, 96u, f) == 0x00u);
    GBT_CHECK(t, first_pixels(m, 0x0Cu, 0x00u, 98u, f) == 0x33u);
    GBT_CHECK(t, first_pixels(m, 0x0Cu, 0x00u, 97u, FP_LOAD) == 0x00u);
}

/* SCX % 8 is compared with the FIFO's discard counter at every pixel it
 * throws away, not latched (SameBoy render_pixel_if_possible, display.c:
 * 686-702): the first tile's pixels are dropped until the counter's low
 * bits equal SCX's. SCX = 3, then 5 written after dot 90, when the counter
 * has dropped 2 pixels and not yet reached 3: it runs on to 5, so the line
 * starts at map x = 5 and mode 3 ends 5 dots late, at dot 261, as if SCX
 * had been 5 all along. */
static void test_fine_scroll_compared_per_pixel(gbt_ctx *t)
{
    static const uint8_t ramp[8] = {0, 1, 2, 3, 0, 1, 2, 3};
    bench *b = bench_new();

    lcd_off_and_clear(b);
    tile_row_pattern(b, 0x8000u, ramp); /* every map entry is tile 0 */
    poke(b, 0xFF43u, 3u);
    draw_at(b, TILES_8000 | BG_ON, 8u, 90u);
    gb_ppu_write(b->gb, SCX, 5u);
    while (b->gb->ppu.dot != 260u)
        gb_ppu_advance(b->gb, GB_TICKS_PER_CLOCK);
    GBT_CHECK(t, mode(b) == 3u);
    gb_ppu_advance(b->gb, GB_TICKS_PER_CLOCK);
    GBT_CHECK(t, mode(b) == 0u);
    GBT_CHECK(t, pixel(b, 0u, 8u) == 1u && pixel(b, 2u, 8u) == 3u);
    bench_free(b);
}

/* A CPU write reaches the PPU at the clock SameBoy's dmg_conflict_map
 * gives each register (sm83_cpu.c:56-68, 113-330; phase-4.md, M8, D8):
 * SCX 2 clocks before its M-cycle starts (GB_CONFLICT_SCX_DMG_AND_CGB_
 * DOUBLE), SCY 1 clock before (GB_CONFLICT_READ_NEW), WY as it starts
 * (GB_CONFLICT_READ_OLD). The M-cycle before the write leaves its 4 clocks
 * owed to the PPU (bus.c), so the PPU has run 2, 3 or 4 of them when the
 * register changes. */
static void test_scroll_writes_land_early(gbt_ctx *t)
{
    static const struct {
        uint8_t reg;
        unsigned clocks;
    } cases[] = {{SCX, 2u}, {SCY, 3u}, {WY, 4u}};
    bench *b = bench_new();
    unsigned i;

    for (i = 0; i < 3u; i++) {
        unsigned dot;

        at(b, 5u, 120u);
        dot = b->gb->ppu.dot;
        gb_cpu_cycle_no_access(&b->gb->cpu);
        gb_cpu_cycle_write(&b->gb->cpu, (uint16_t)(0xFF00u | cases[i].reg),
                           0x5Au);
        GBT_CHECK(t, b->gb->ppu.dot == dot + cases[i].clocks);
        GBT_CHECK(t, peek(b, cases[i].reg) == 0x5Au);
        gb_bus_sync(b->gb);
    }
    bench_free(b);
}

/* A DMG LCDC write lands 1 clock before its M-cycle, but its BG enable
 * bit 2 clocks before: SameBoy writes the old value with the new bit 0
 * one clock earlier (GB_CONFLICT_DMG_LCDC, sm83_cpu.c:218-243; "these
 * interact directly with the LCD"). The pixel leaving on that clock is
 * already drawn with the background on. The write's M-cycle follows one
 * that leaves dots 137-140 owed, the dots pixels 40-43 leave on, so pixels
 * 40 and 41 are blank and 42 on show the background. */
static void test_lcdc_bg_enable_lands_two_clocks_early(gbt_ctx *t)
{
    bench *b = bench_new();
    unsigned x;
    int ok = 1;

    lcd_off_and_clear(b);
    tile_solid(b, 0x8000u, 1u); /* every map entry is tile 0 */
    draw_at(b, TILES_8000, 8u, 136u);
    gb_cpu_cycle_no_access(&b->gb->cpu);
    gb_cpu_cycle_write(&b->gb->cpu, 0xFF40u,
                       (uint8_t)(LCD_ON | TILES_8000 | BG_ON));
    while (b->gb->ppu.line != 9u)
        gb_ppu_advance(b->gb, GB_TICKS_PER_CLOCK);
    for (x = 0; x < GB_SCREEN_WIDTH; x++)
        ok &= pixel(b, x, 8u) == (x < 42u ? 0u : 1u);
    GBT_CHECK(t, ok);
    bench_free(b);
}

/* Only setting the BG enable bit lands early: SameBoy's earlier write is
 * the old value OR the new bit 0 (GB_CONFLICT_DMG_LCDC, sm83_cpu.c:237),
 * so a bit 0 being cleared keeps its old value for that clock and lands
 * with the rest of LCDC, 1 clock before the M-cycle. With dots 137-140
 * owed, as above, pixels 40-42 still show the background and 43 on are
 * blank. */
static void test_lcdc_bg_disable_lands_one_clock_early(gbt_ctx *t)
{
    bench *b = bench_new();
    unsigned x;
    int ok = 1;

    lcd_off_and_clear(b);
    tile_solid(b, 0x8000u, 1u); /* every map entry is tile 0 */
    draw_at(b, TILES_8000 | BG_ON, 8u, 136u);
    gb_cpu_cycle_no_access(&b->gb->cpu);
    gb_cpu_cycle_write(&b->gb->cpu, 0xFF40u, (uint8_t)(LCD_ON | TILES_8000));
    while (b->gb->ppu.line != 9u)
        gb_ppu_advance(b->gb, GB_TICKS_PER_CLOCK);
    for (x = 0; x < GB_SCREEN_WIDTH; x++)
        ok &= pixel(b, x, 8u) == (x < 43u ? 1u : 0u);
    GBT_CHECK(t, ok);
    bench_free(b);
}

/* --- The DMG-C's landing (docs/research/phase-12.md, M5, D13) ----------
 *
 * The DMG-C differs from the DMG-B in which bits of LCDC the first of its
 * two steps carries, and in SCY (dmg-revisions.md, 1 and 2: photographs of
 * the blob revision, Mealybug's *_dmg_blob.png): LCDC.2, .3, .4 and .6 and
 * SCY reach the fetcher 2 clocks before the M-cycle, where SCX lands on both
 * models, instead of 1; and setting LCDC.0 is not carried by the first
 * step, so it is seen 1 clock before the M-cycle instead of 2.
 *
 * Each test draws the same picture on both models with one register write
 * whose M-cycle follows one that leaves dots dot + 1 to dot + 4 owed, for
 * every dot of a sweep across mode 3, and compares lines 8 and 9. A write
 * seen one clock earlier on the DMG-C draws, at dot, what the DMG-B draws
 * at dot - 1; one seen a clock later, what the DMG-B draws at dot + 1. The
 * sweep must also meet a dot where the two models differ at the same dot,
 * so the bit is seen by the picture at all. */

#define SWEEP_FIRST 84u
#define SWEEP_LAST  260u
#define SWEEP_LINES (2u * GB_SCREEN_WIDTH)

/* A scene where each bit D13 moves shows on lines 8 and 9: the maps'
 * row 1, which those lines fetch with SCY = 0 (the window's too, from
 * WY = 0), holds tile 1 in map $9800 and tile 0 in $9C00, and their other
 * rows the other tile, so SCY = 8 fetches another tile; tiles 0 and 1
 * have other colours in each tile data area; the window covers x = 80 on;
 * one object whose line 8 is the lower tile of an 8x16 object, and a row
 * of objects starting on line 8 whose odd tile number shows the other
 * tile as 8x16. */
static void landing_scene(bench *b)
{
    unsigned i;

    lcd_off_and_clear(b);
    tile_solid(b, 0x8000u, 1u); /* tile 0, $8000 addressing */
    tile_solid(b, 0x8010u, 3u); /* tile 1 */
    tile_solid(b, 0x8020u, 2u); /* tile 2 */
    tile_solid(b, 0x8030u, 1u); /* tile 3 */
    tile_solid(b, 0x9000u, 2u); /* tile 0, $8800 addressing */
    tile_solid(b, 0x9010u, 0u); /* tile 1, $8800 addressing */
    for (i = 0; i < 0x400u; i++) {
        uint8_t row1 = i >= 32u && i < 64u;

        poke(b, (uint16_t)(0x9800u + i), row1 ? 0x01u : 0x00u);
        poke(b, (uint16_t)(0x9C00u + i), row1 ? 0x00u : 0x01u);
    }
    wr(b, WX, 87u);
    object(b, 0u, 16u, 48u, 2u, 0x00u);
    for (i = 1; i < 6u; i++)
        object(b, i, 24u, (uint8_t)(56u + 16u * i), 3u, 0x00u);
}

/* Draws landing_scene() on `model` with LCDC = LCD_ON | lcdc and SCY = scy
 * before the write, writes value to reg in the M-cycle after the one that
 * leaves dot + 1 to dot + 4 of line 8 owed, and copies lines 8 and 9. */
static int landing_lines(gb_model model, uint8_t lcdc, uint8_t scy, uint8_t reg,
                         uint8_t value, unsigned dot, gb_pixel out[SWEEP_LINES])
{
    bench *b = bench_new_model(model);

    if (b == NULL)
        return 0;
    landing_scene(b);
    wr(b, SCY, scy);
    draw_at(b, lcdc, 8u, dot);
    gb_cpu_cycle_no_access(&b->gb->cpu);
    gb_cpu_cycle_write(&b->gb->cpu, (uint16_t)(0xFF00u | reg), value);
    while (b->gb->ppu.line != 10u)
        gb_ppu_advance(b->gb, GB_TICKS_PER_CLOCK);
    memcpy(out, &b->screen[8u * GB_SCREEN_WIDTH], SWEEP_LINES * sizeof *out);
    bench_free(b);
    return 1;
}

/* Whether, over the sweep, `model` at dot draws what the DMG-B draws at
 * dot + shift, and the two differ at the same dot somewhere (or nowhere,
 * when shift is 0). */
static void check_landing_on(gbt_ctx *t, gb_model model, uint8_t lcdc,
                             uint8_t scy, uint8_t reg, uint8_t value, int shift)
{
    static gb_pixel dmg_b[SWEEP_LAST + 2u][SWEEP_LINES];
    gb_pixel dmg_c[SWEEP_LINES];
    unsigned dot;
    int same = 1, apart = 0, ran = 1;

    for (dot = SWEEP_FIRST - 1u; dot <= SWEEP_LAST + 1u; dot++)
        ran &= landing_lines(GB_MODEL_DMG_B, lcdc, scy, reg, value, dot,
                             dmg_b[dot]);
    for (dot = SWEEP_FIRST; dot <= SWEEP_LAST; dot++) {
        unsigned other = (unsigned)((int)dot + shift);

        ran &= landing_lines(model, lcdc, scy, reg, value, dot, dmg_c);
        same &= !memcmp(dmg_c, dmg_b[other], sizeof dmg_c);
        apart |= memcmp(dmg_c, dmg_b[dot], sizeof dmg_c) != 0;
    }
    GBT_CHECK(t, ran);
    GBT_CHECK(t, same);
    GBT_CHECK(t, shift != 0 ? apart : !apart);
}

static void check_landing(gbt_ctx *t, uint8_t lcdc, uint8_t scy, uint8_t reg,
                          uint8_t value, int shift)
{
    check_landing_on(t, GB_MODEL_DMG_C, lcdc, scy, reg, value, shift);
}

#define SCENE (TILES_8000 | BG_ON | OBJ_ON | WIN_ON)

/* LCDC.2, .3, .4 and .6, each set and cleared, are seen 1 clock earlier
 * on the DMG-C. */
static void test_dmg_c_fetcher_bits_land_a_clock_earlier(gbt_ctx *t)
{
    static const uint8_t bits[] = {OBJ_TALL, BG_MAP, TILES_8000, WIN_MAP};
    unsigned i;

    for (i = 0; i < 4u; i++) {
        uint8_t with = (uint8_t)(LCD_ON | SCENE | bits[i]);
        uint8_t without = (uint8_t)((LCD_ON | SCENE) & ~bits[i]);

        check_landing(t, (uint8_t)(with & ~LCD_ON), 0u, LCDC, without, -1);
        check_landing(t, (uint8_t)(without & ~LCD_ON), 0u, LCDC, with, -1);
    }
}

/* SCY lands with SCX on the DMG-C, 2 clocks before the M-cycle. */
static void test_dmg_c_scy_lands_with_scx(gbt_ctx *t)
{
    check_landing(t, SCENE, 0u, SCY, 8u, -1);
    check_landing(t, SCENE, 8u, SCY, 0u, -1);
}

/* Line 8 of a background whose tiles are a ramp of the four colours,
 * and whose map columns 16 to 31 hold its mirror, after `value` is written
 * to SCX in the M-cycle that follows the one leaving dot + 1 to dot + 4
 * owed: both the fine scroll and the map column show in the picture. */
static void scx_line(gb_model model, uint8_t value, unsigned dot,
                     gb_pixel out[GB_SCREEN_WIDTH])
{
    static const uint8_t ramp[8] = {0, 1, 2, 3, 0, 1, 2, 3};
    static const uint8_t mirror[8] = {3, 2, 1, 0, 3, 2, 1, 0};
    bench *b = bench_new_model(model);
    unsigned i;

    if (b == NULL)
        abort();
    lcd_off_and_clear(b);
    tile_row_pattern(b, 0x8000u, ramp);
    tile_row_pattern(b, 0x8010u, mirror);
    for (i = 0; i < 0x400u; i++)
        poke(b, (uint16_t)(0x9800u + i), (i & 16u) ? 0x01u : 0x00u);
    draw_at(b, TILES_8000 | BG_ON, 8u, dot);
    gb_cpu_cycle_no_access(&b->gb->cpu);
    gb_cpu_cycle_write(&b->gb->cpu, 0xFF43u, value);
    while (b->gb->ppu.line != 9u)
        gb_ppu_advance(b->gb, GB_TICKS_PER_CLOCK);
    memcpy(out, &b->screen[8u * GB_SCREEN_WIDTH],
           GB_SCREEN_WIDTH * sizeof *out);
    bench_free(b);
}

/* Whether, over the sweep, the DMG-C at dot draws what the DMG-B draws
 * at dot + shift, and the two differ at the same dot somewhere (or
 * nowhere, when shift is 0). */
static int scx_lands(uint8_t value, unsigned shift)
{
    gb_pixel dmg_b[GB_SCREEN_WIDTH], later[GB_SCREEN_WIDTH];
    gb_pixel dmg_c[GB_SCREEN_WIDTH];
    unsigned dot;
    int same = 1, apart = 0;

    for (dot = SWEEP_FIRST; dot <= SWEEP_LAST; dot++) {
        scx_line(GB_MODEL_DMG_B, value, dot, dmg_b);
        scx_line(GB_MODEL_DMG_B, value, dot + shift, later);
        scx_line(GB_MODEL_DMG_C, value, dot, dmg_c);
        same &= !memcmp(dmg_c, later, sizeof dmg_c);
        apart |= memcmp(dmg_c, dmg_b, sizeof dmg_c) != 0;
    }
    return same && (shift != 0u ? apart : !apart);
}

/* SCX lands in two steps on the DMG-C: bits 3 to 7 with the DMG-B's, 2
 * clocks before the M-cycle, and bits 0 to 2 a clock later (Gambatte
 * scx_during_m3/scx_0761c0/scx_during_m3_2 and _3, DMG-CPU-08;
 * docs/research/dmg-revisions.md, 8). A write that changes the map column
 * alone is seen where the DMG-B sees it, one that changes the fine scroll
 * alone a clock later, and the DMG-B's own writes differ from a dot to
 * the next in both, so neither check is empty. */
static void test_dmg_c_scx_fine_bits_land_a_clock_later(gbt_ctx *t)
{
    GBT_CHECK(t, scx_lands(0x80u, 0u));
    GBT_CHECK(t, scx_lands(0x08u, 0u));
    GBT_CHECK(t, scx_lands(0x03u, 1u));
    GBT_CHECK(t, scx_lands(0x07u, 1u));
    GBT_CHECK(t, !scx_lands(0x80u, 1u));
    GBT_CHECK(t, !scx_lands(0x03u, 0u));
}

/* Setting LCDC.0 is seen 1 clock later on the DMG-C, with the rest of
 * LCDC; clearing it lands alike on both models. */
static void test_dmg_c_bg_enable_lands_with_lcdc(gbt_ctx *t)
{
    check_landing(t, SCENE & ~BG_ON, 0u, LCDC, LCD_ON | SCENE, 1);
    check_landing(t, SCENE, 0u, LCDC, (uint8_t)((LCD_ON | SCENE) & ~BG_ON), 0);
}

/* LCDC.1 and .5 and BGP land alike on both models. The window's
 * cases put the background on the other map, so that leaving the window
 * shows. */
static void test_dmg_c_other_bits_land_alike(gbt_ctx *t)
{
    const uint8_t on = LCD_ON | SCENE | BG_MAP;

    check_landing(t, SCENE, 0u, LCDC, (uint8_t)((LCD_ON | SCENE) & ~OBJ_ON), 0);
    check_landing(t, SCENE & ~OBJ_ON, 0u, LCDC, LCD_ON | SCENE, 0);
    check_landing(t, SCENE | BG_MAP, 0u, LCDC, (uint8_t)(on & ~WIN_ON), 0);
    check_landing(t, (SCENE | BG_MAP) & ~WIN_ON, 0u, LCDC, on, 0);
    check_landing(t, SCENE, 0u, BGP, 0x1Bu, 0);
}

/* --- The SGB's landing (docs/research/phase-13.md, M3, a and b) ---------
 *
 * SameBoy's sgb_conflict_map (sm83_cpu.c:70-82, "Todo: Verify on an
 * SGB1"; the oracle of the SGB and the SGB2, D19). A palette lands whole 1
 * clock before the M-cycle (GB_CONFLICT_READ_NEW), where the DMG-B's first
 * step, the old value OR the new one, comes 2 clocks before: a value that
 * only sets bits is seen a clock later on the SGB. The window's colour 1
 * shows it here, from x = 80 on. LCDC's value lands 1 clock before the
 * M-cycle, after one instant of it 2 clocks before that leaves the old
 * value for that clock (GB_CONFLICT_SGB_LCDC, sm83_cpu.c:248-259): no bit
 * is carried by a first step, so a set bit 0 is seen a clock later than
 * on the DMG-B, and every other bit alike. A cleared bit 0 is not swept:
 * it lands alike but at pixel 0, which the DMG-B holds for a dot more
 * (phase-12.md, D19) and the SGB does not. The sweeps are the DMG-C's,
 * above. */
static const gb_model sgb_models[] = {GB_MODEL_SGB_NTSC, GB_MODEL_SGB_PAL,
                                      GB_MODEL_SGB2};

static void test_sgb_palette_lands_whole_a_clock_later(gbt_ctx *t)
{
    unsigned m;

    for (m = 0; m < 3u; m++)
        check_landing_on(t, sgb_models[m], SCENE | WIN_MAP, 0u, BGP,
                         IDENTITY | 0x08u, 1);
}

static void test_sgb_lcdc_has_no_first_step(gbt_ctx *t)
{
    static const uint8_t bits[] = {OBJ_TALL, BG_MAP, TILES_8000, WIN_MAP};
    const uint8_t on = LCD_ON | SCENE;
    unsigned m, i;

    for (m = 0; m < 3u; m++) {
        gb_model model = sgb_models[m];

        for (i = 0; i < 4u; i++) {
            uint8_t with = (uint8_t)(on | bits[i]);
            uint8_t without = (uint8_t)(on & ~bits[i]);

            check_landing_on(t, model, (uint8_t)(with & ~LCD_ON), 0u, LCDC,
                             without, 0);
            check_landing_on(t, model, (uint8_t)(without & ~LCD_ON), 0u, LCDC,
                             with, 0);
        }
        check_landing_on(t, model, SCENE & ~BG_ON, 0u, LCDC, on, 1);
        check_landing_on(t, model, SCENE, 0u, SCX, 3u, 0);
        check_landing_on(t, model, SCENE, 0u, SCY, 8u, 0);
    }
}

/* The SGB's LCDC write puts the old value back for a clock, but an LCD
 * that write turns off is not on again for it: a PPU just turned on does
 * nothing in its first clock (SameBoy display.c:1660-1662), so STAT's bit
 * 2 keeps the value it had, as with any LCD off (Mooneye stat_lyc_onoff
 * on the SGB), and the LCD is off a clock sooner than on the DMG-B. */
static void test_sgb_lcd_off_keeps_the_lyc_flag(gbt_ctx *t)
{
    unsigned m;

    for (m = 0; m < 3u; m++) {
        bench *b = bench_new_model(sgb_models[m]);

        if (b == NULL) {
            GBT_CHECK(t, 0);
            continue;
        }
        wr(b, LYC, 5u);
        at(b, 5u, 200u);
        GBT_CHECK(t, (peek(b, STAT) & 0x04u) != 0u);
        gb_cpu_cycle_no_access(&b->gb->cpu);
        gb_cpu_cycle_write(&b->gb->cpu, 0xFF00u | LCDC, 0x00u);
        gb_bus_sync(b->gb);
        GBT_CHECK(t, peek(b, LY) == 0u);
        GBT_CHECK(t, (peek(b, STAT) & 0x07u) == 0x04u);
        bench_free(b);
    }
}

/* --- LCDC.5 and the window's late start (phase-12.md, D25) --------------
 *
 * Mealybug m3_lcdc_win_en_change_multiple_wx turns the window off and on
 * inside mode 3 with WX moving, and has a photograph of each revision.
 * Clearing LCDC.5 reaches the PPU with LCDC's first step, 2 clocks before
 * the M-cycle, where SameBoy's DMG lands it with the rest, 1 clock before:
 * the DMG-B's photograph (m3_lcdc_win_en_change_multiple_wx_dmg_b.png)
 * shows the window leaving a pixel earlier than SameBoy draws it, and the
 * blob's shows the same. Setting it lands with the rest. The MGB keeps
 * SameBoy's landing: no MGB reference shows the case. */

/* Draws landing_scene() with LCDC = LCD_ON | lcdc from line 8 on, after
 * a line 7 with the window on, so that WY has matched, and writes value
 * to LCDC: from the CPU, in the M-cycle after the one that leaves dots
 * dot + 1 to dot + 4 of line 8 owed, or straight into the PPU once dot
 * `dot` has run. Copies lines 8 and 9. */
static int window_lines(gb_model model, int from_cpu, uint8_t lcdc,
                        uint8_t value, unsigned dot, gb_pixel out[SWEEP_LINES])
{
    bench *b = bench_new_model(model);

    if (b == NULL)
        return 0;
    landing_scene(b);
    draw_at(b, lcdc | WIN_ON, 7u, 300u);
    gb_ppu_write(b->gb, LCDC, (uint8_t)(LCD_ON | lcdc));
    while (b->gb->ppu.line != 8u || b->gb->ppu.dot != dot)
        gb_ppu_advance(b->gb, GB_TICKS_PER_CLOCK);
    if (from_cpu) {
        gb_cpu_cycle_no_access(&b->gb->cpu);
        gb_cpu_cycle_write(&b->gb->cpu, 0xFF00u | LCDC, value);
    } else {
        gb_ppu_write(b->gb, LCDC, value);
    }
    while (b->gb->ppu.line != 10u)
        gb_ppu_advance(b->gb, GB_TICKS_PER_CLOCK);
    memcpy(out, &b->screen[8u * GB_SCREEN_WIDTH], SWEEP_LINES * sizeof *out);
    bench_free(b);
    return 1;
}

/* Whether, over the sweep, the CPU's write draws what the value put in
 * the PPU `clocks` clocks before the write's M-cycle draws, and one clock
 * either way draws something else somewhere. */
static void check_lcdc_lands(gbt_ctx *t, gb_model model, uint8_t lcdc,
                             uint8_t value, unsigned clocks)
{
    gb_pixel cpu[SWEEP_LINES], at[SWEEP_LINES], near[SWEEP_LINES];
    unsigned dot;
    int same = 1, earlier = 0, later = 0, ran = 1;

    for (dot = SWEEP_FIRST; dot <= SWEEP_LAST; dot++) {
        unsigned lands = dot + 4u - clocks;

        ran &= window_lines(model, 1, lcdc, value, dot, cpu);
        ran &= window_lines(model, 0, lcdc, value, lands, at);
        same &= !memcmp(cpu, at, sizeof cpu);
        ran &= window_lines(model, 0, lcdc, value, lands - 1u, near);
        earlier |= memcmp(cpu, near, sizeof cpu) != 0;
        ran &= window_lines(model, 0, lcdc, value, lands + 1u, near);
        later |= memcmp(cpu, near, sizeof cpu) != 0;
    }
    GBT_CHECK(t, ran);
    GBT_CHECK(t, same);
    GBT_CHECK(t, earlier && later);
}

/* Clearing LCDC.5 lands 2 clocks before the M-cycle on the DMG-0, the
 * DMG-B and the DMG-C, and setting it 1 clock before. */
static void test_window_enable_clear_lands_with_the_first_step(gbt_ctx *t)
{
    static const gb_model models[] = {GB_MODEL_DMG_0, GB_MODEL_DMG_B,
                                      GB_MODEL_DMG_C};
    const uint8_t on = LCD_ON | SCENE | BG_MAP;
    const uint8_t off = (uint8_t)(on & ~WIN_ON);
    unsigned i;

    for (i = 0; i < 3u; i++) {
        check_lcdc_lands(t, models[i], on & ~LCD_ON, off, 2u);
        check_lcdc_lands(t, models[i], off & ~LCD_ON, on, 1u);
    }
}

/* On the MGB clearing LCDC.5 lands with the rest of LCDC, as SameBoy's
 * (GB_CONFLICT_DMG_LCDC, sm83_cpu.c:216-245). */
static void test_window_enable_clear_on_the_mgb(gbt_ctx *t)
{
    const uint8_t on = LCD_ON | SCENE | BG_MAP;

    check_lcdc_lands(t, GB_MODEL_MGB, on & ~LCD_ON, (uint8_t)(on & ~WIN_ON),
                     1u);
}

/* A DMG palette write lands 2 clocks before its M-cycle, and for its
 * first clock the PPU sees the OR of the old and the new value: SameBoy
 * applies the previous M-cycle's clocks but 2, writes old | new, applies
 * one more clock and writes the new value (GB_CONFLICT_PALETTE_DMG,
 * sm83_cpu.c:195-203; docboy last_bgp, citing Mealybug m3_bgp_change;
 * phase-4.md, M5, D8). With dots 137-140 owed, as above, pixels 40 and 41
 * leave with the old BGP (colour 1 -> shade 1), 42 with the OR (shade 3)
 * and 43 on with the new one (shade 2). */
static void test_bgp_write_lands_early_through_the_or(gbt_ctx *t)
{
    bench *b = bench_new();
    unsigned x;
    int ok = 1;

    lcd_off_and_clear(b);
    tile_solid(b, 0x8000u, 1u); /* every map entry is tile 0 */
    draw_at(b, TILES_8000 | BG_ON, 8u, 136u);
    gb_cpu_cycle_no_access(&b->gb->cpu);
    gb_cpu_cycle_write(&b->gb->cpu, 0xFF47u, 0xE8u);
    GBT_CHECK(t, peek(b, BGP) == 0xE8u);
    while (b->gb->ppu.line != 9u)
        gb_ppu_advance(b->gb, GB_TICKS_PER_CLOCK);
    for (x = 0; x < GB_SCREEN_WIDTH; x++)
        ok &= pixel(b, x, 8u) == (x < 42u ? 1u : x == 42u ? 3u : 2u);
    GBT_CHECK(t, ok);
    bench_free(b);
}

/* OBP0 and OBP1 land the same way (the same SameBoy case for the three
 * registers, dmg_conflict_map, sm83_cpu.c:62-64). An object of colour 1
 * covers pixels 36-43; its attributes pick OBP0, OBP1, or put it behind
 * the background, whose colour 1 then shows through BGP. Writing the
 * palette those pixels use, at the same dot, gives the same object pixels
 * each time: old shade 1, one pixel of the OR (shade 3), then the new
 * shade 2. The write's M-cycle follows one that leaves dots 142-145 owed,
 * after the object's fetch, so the OR pixel falls within the object (a
 * pixel waiting for the fetch would leave no pixel on the OR's dot). */
static void test_object_palette_writes_land_like_bgp(gbt_ctx *t)
{
    static const struct {
        uint8_t attributes;
        uint16_t reg;
    } cases[] = {{0x80u, 0xFF47u}, {0x00u, 0xFF48u}, {0x10u, 0xFF49u}};
    gb_pixel line[3][GB_SCREEN_WIDTH];
    unsigned i, x, or_x = 0u, ors = 0u;
    int ok = 1;

    for (i = 0; i < 3u; i++) {
        bench *b = bench_new();

        lcd_off_and_clear(b);
        tile_solid(b, 0x8000u, 1u); /* background: every entry tile 0 */
        tile_solid(b, 0x8010u, 1u);
        object(b, 0u, 16u + 8u, 8u + 36u, 1u, cases[i].attributes);
        draw_at(b, TILES_8000 | OBJ_ON | BG_ON, 8u, 141u);
        gb_cpu_cycle_no_access(&b->gb->cpu);
        gb_cpu_cycle_write(&b->gb->cpu, cases[i].reg, 0xE8u);
        while (b->gb->ppu.line != 9u)
            gb_ppu_advance(b->gb, GB_TICKS_PER_CLOCK);
        for (x = 0; x < GB_SCREEN_WIDTH; x++)
            line[i][x] = pixel(b, x, 8u);
        bench_free(b);
    }
    for (x = 0; x < GB_SCREEN_WIDTH; x++)
        if (line[0][x] == 3u) {
            or_x = x;
            ors++;
        }
    GBT_CHECK(t, ors == 1u && or_x >= 36u && or_x < 44u);
    for (x = 36u; x < 44u; x++)
        ok &= line[0][x] == (x < or_x ? 1u : x == or_x ? 3u : 2u);
    for (x = 36u; x < 44u; x++)
        ok &= line[1][x] == line[0][x] && line[2][x] == line[0][x];
    GBT_CHECK(t, ok);
}

/* --- The window in the fetcher (M5) --------------------------------------- */

/* Window tests: the background is tile 0, colour 1 everywhere; the window
 * map ($9C00) is tile 1, colour 3, but its column 1 is tile 2, colour 2,
 * and WY = 4, so the window may start on line 8. lcdc's other bits are
 * WIN_MAP | TILES_8000 | BG_ON. */
#define WIN_LCDC (WIN_MAP | TILES_8000 | BG_ON)

static void window_setup(bench *b, uint8_t wx)
{
    unsigned i;

    lcd_off_and_clear(b);
    tile_solid(b, 0x8000u, 1u);
    tile_solid(b, 0x8010u, 3u);
    tile_solid(b, 0x8020u, 2u);
    for (i = 0; i < 0x400u; i++)
        poke(b, (uint16_t)(0x9C00u + i), (i & 31u) == 1u ? 0x02u : 0x01u);
    poke(b, 0xFF4Au, 4u);
    poke(b, 0xFF4Bu, wx);
}

/* Runs the PPU to the end of the current line's mode 3 and returns the dot
 * at which STAT reads mode 0. */
static unsigned run_mode3(bench *b)
{
    while (mode(b) == 3u)
        gb_ppu_advance(b->gb, GB_TICKS_PER_CLOCK);
    return b->gb->ppu.dot;
}

/* The window starts when WX is 7 more than the pixel about to leave: the
 * FIFO is emptied and the fetcher starts over on the window map, so the
 * line waits for one fetch, 6 dots (Pan Docs, "Mode 3 length": "+6 dots
 * ... window"; SameBoy display.c:1910-1927). WX = 87 shows it from x = 80,
 * column 0 first, then column 1; mode 0 comes at dot 262, not 256. */
static void test_window_costs_a_fetch(gbt_ctx *t)
{
    bench *b = bench_new();

    window_setup(b, 87u);
    draw_at(b, WIN_ON | WIN_LCDC, 8u, 88u);
    GBT_CHECK(t, run_mode3(b) == 262u);
    GBT_CHECK(t, pixel(b, 79u, 8u) == 1u);
    GBT_CHECK(t, pixel(b, 80u, 8u) == 3u && pixel(b, 87u, 8u) == 3u);
    GBT_CHECK(t, pixel(b, 88u, 8u) == 2u);
    bench_free(b);
}

/* WX = 0 starts the window while the first tile's pixels are thrown away
 * (SameBoy display.c:1885-1895): with SCX % 8 = 0 as x = -7 is about to
 * leave, so the window's first 7 pixels are dropped and mode 3 is 6 dots
 * longer; with SCX % 8 != 0 at once, one dot later (display.c:1915-1918),
 * and the window's pixels are then dropped through the SCX count: mode 3
 * is 7 dots longer than with no window. */
static void test_window_at_wx_0(gbt_ctx *t)
{
    bench *b = bench_new();
    unsigned s;

    window_setup(b, 0u);
    for (s = 0; s < 8u; s++) {
        poke(b, 0xFF43u, (uint8_t)s);
        draw_at(b, WIN_ON | WIN_LCDC, 8u, 88u);
        GBT_CHECK(t, run_mode3(b) == 256u + s + (s != 0u ? 7u : 6u));
    }
    bench_free(b);
}

/* WX = 166 never starts the window inside a line, but as mode 3 ends with
 * WY matched and LCDC.5 set the next line starts on the window, at its
 * column 1 (SameBoy display.c:2080-2083, DMG): with WY = 8, line 8 is all
 * background and line 9 shows window column 1 from x = 0, then column 2
 * (tile 1), with no window start, so no extra dots. */
static void test_window_at_wx_166(gbt_ctx *t)
{
    bench *b = bench_new();
    unsigned x;
    int ok = 1;

    window_setup(b, 166u);
    poke(b, 0xFF4Au, 8u);
    draw_at(b, WIN_ON | WIN_LCDC, 8u, 88u);
    GBT_CHECK(t, run_mode3(b) == 256u);
    for (x = 0; x < GB_SCREEN_WIDTH; x++)
        ok &= pixel(b, x, 8u) == 1u;
    GBT_CHECK(t, ok);
    while (b->gb->ppu.line != 9u || b->gb->ppu.dot != 88u)
        gb_ppu_advance(b->gb, GB_TICKS_PER_CLOCK);
    GBT_CHECK(t, run_mode3(b) == 256u);
    GBT_CHECK(t, pixel(b, 0u, 9u) == 2u && pixel(b, 7u, 9u) == 2u);
    GBT_CHECK(t, pixel(b, 8u, 9u) == 3u);
    bench_free(b);
}

/* On the DMG-C a WX = 166 match leaves a request whatever LCDC.5 holds,
 * and the next line's fetch reads the bit as it starts: Gambatte's
 * DMG-CPU-08 pictures (window/on_screen/wxA6_wy01_weoff_ly02 and its
 * siblings; docs/research/dmg-revisions.md, 9). Line 8 matches WY and
 * WX = 166, and LCDC.5 is cleared at dot `clear`: 200, before the match,
 * or 280, in HBlank. `reenable` sets it again at dot 300, in HBlank;
 * `save` saves and loads a state at dot 280, with the request waiting.
 * Row 2 of the window's tile is colour 0. Returns 1 when line 9 starts on
 * the window, at its column 1, 2 when it shows the window's row 2 there,
 * 0 when it is the background's, -1 otherwise, and through *counter the
 * window's line counter. */
static int wx_166_carried(gb_model model, unsigned clear, int reenable,
                          int save, unsigned *counter)
{
    bench *b = bench_new_model(model);
    int window, loaded = 1;

    if (b == NULL)
        abort();
    window_setup(b, 166u);
    poke(b, 0x8025u, 0x00u);
    poke(b, 0xFF4Au, 8u);
    draw_at(b, WIN_ON | WIN_LCDC, 8u, 200u);
    if (clear == 200u)
        gb_ppu_write(b->gb, LCDC, (uint8_t)(LCD_ON | WIN_LCDC));
    while (b->gb->ppu.dot != 280u)
        gb_ppu_advance(b->gb, GB_TICKS_PER_CLOCK);
    gb_ppu_write(b->gb, LCDC, (uint8_t)(LCD_ON | WIN_LCDC));
    if (save) {
        size_t size = gb_state_size(b->gb);
        uint8_t *state = malloc(size);

        if (state == NULL || gb_save_state(b->gb, state, size) != GB_OK)
            abort();
        b->gb->ppu.wx_triggered = 0u;
        loaded = gb_load_state(b->gb, state, size) == GB_OK;
        free(state);
    }
    while (b->gb->ppu.dot != 300u)
        gb_ppu_advance(b->gb, GB_TICKS_PER_CLOCK);
    if (reenable)
        gb_ppu_write(b->gb, LCDC, (uint8_t)(LCD_ON | WIN_ON | WIN_LCDC));
    while (b->gb->ppu.line != 9u || b->gb->ppu.dot != 200u)
        gb_ppu_advance(b->gb, GB_TICKS_PER_CLOCK);
    /* Too late for the request: the fetch has started. */
    gb_ppu_write(b->gb, LCDC, (uint8_t)(LCD_ON | WIN_ON | WIN_LCDC));
    *counter = b->gb->ppu.window_y;
    run_mode3(b);
    window = pixel(b, 8u, 9u) != 3u   ? 0
             : pixel(b, 0u, 9u) == 2u ? 1
             : pixel(b, 0u, 9u) == 0u ? 2
                                      : -1;
    if (!loaded || (window == 0 && pixel(b, 0u, 9u) != 1u))
        window = -1;
    bench_free(b);
    return window;
}

/* The request outlives LCDC.5 being clear at the match, and LCDC.5 set
 * while it waits clocks the counter once, before the fetch's own advance:
 * line 9 shows the window's row 1, where SameBoy's DMG, which reads
 * LCDC.5 as mode 3 ends (display.c:2077-2087), shows the background.
 * With LCDC.5 still clear as the fetch starts the request is lost, and
 * the counter keeps $FF. The request is state the core saves. */
static void test_dmg_c_wx_166_request(gbt_ctx *t)
{
    unsigned counter;

    GBT_CHECK(t, wx_166_carried(GB_MODEL_DMG_C, 200u, 1, 0, &counter) == 1);
    GBT_CHECK(t, counter == 1u);
    GBT_CHECK(t, wx_166_carried(GB_MODEL_DMG_C, 200u, 1, 1, &counter) == 1);
    GBT_CHECK(t, counter == 1u);
    GBT_CHECK(t, wx_166_carried(GB_MODEL_DMG_C, 200u, 0, 0, &counter) == 0);
    GBT_CHECK(t, counter == 0xFFu);
    GBT_CHECK(t, wx_166_carried(GB_MODEL_DMG_B, 200u, 1, 0, &counter) == 0);
    GBT_CHECK(t, counter == 0xFFu);
}

/* LCDC.5 set at the match, then cleared and set again in HBlank: the
 * match clocks the counter with the window not yet started (SameBoy
 * display.c:1874-1878), the request outlives the clear, the set clocks
 * it and the fetch advances it, so the DMG-C's line 9 shows the window's
 * row 2 (Gambatte plotPixel(), PPU::setLcdc() and M3Start::f0(),
 * libgambatte/src/video/ppu.cpp). The DMG-B started the line on the
 * window as mode 3 ended and shows row 1; cleared and left clear, the
 * DMG-C's request is lost. */
static void test_dmg_c_wx_166_request_after_the_match(gbt_ctx *t)
{
    unsigned counter;

    GBT_CHECK(t, wx_166_carried(GB_MODEL_DMG_C, 280u, 1, 0, &counter) == 2);
    GBT_CHECK(t, counter == 2u);
    GBT_CHECK(t, wx_166_carried(GB_MODEL_DMG_B, 280u, 1, 0, &counter) == 1);
    GBT_CHECK(t, counter == 1u);
    GBT_CHECK(t, wx_166_carried(GB_MODEL_DMG_C, 280u, 0, 0, &counter) == 0);
    GBT_CHECK(t, counter == 0u);
}

/* With LCDC.5 set all along the request changes nothing: the DMG-C's
 * line 9 is the DMG-B's, the window from column 1 on its row 1. */
static void test_dmg_c_wx_166_steady(gbt_ctx *t)
{
    static const gb_model models[] = {GB_MODEL_DMG_B, GB_MODEL_DMG_C};
    unsigned i;

    for (i = 0; i < GBT_COUNT(models); i++) {
        bench *b = bench_new_model(models[i]);

        if (b == NULL)
            abort();
        window_setup(b, 166u);
        poke(b, 0xFF4Au, 8u);
        draw_at(b, WIN_ON | WIN_LCDC, 9u, 200u);
        GBT_CHECK(t, b->gb->ppu.wx_triggered == 1u);
        GBT_CHECK(t, b->gb->ppu.window_y == 1u);
        GBT_CHECK(t, run_mode3(b) == 256u);
        GBT_CHECK(t, pixel(b, 0u, 9u) == 2u && pixel(b, 8u, 9u) == 3u);
        bench_free(b);
    }
}

/* A request that crosses VBlank starts line 0 on the window's row 0,
 * though LCDC.5, cleared and set in VBlank, clocked the counter in
 * between: the counter starts over as the frame does (vibeEmu ppu.rs,
 * win_line_counter at LY = 0; Gambatte wxA6_weoff_at_xposA6, whose
 * handler runs once in VBlank, on line 144's mode 2 interrupt). */
static void test_dmg_c_wx_166_request_crosses_vblank(gbt_ctx *t)
{
    bench *b = bench_new_model(GB_MODEL_DMG_C);

    if (b == NULL)
        abort();
    window_setup(b, 166u);
    poke(b, 0xFF4Au, 8u);
    draw_at(b, WIN_ON | WIN_LCDC, 144u, 100u);
    GBT_CHECK(t, b->gb->ppu.wx_triggered == PPU_WX_REQUESTED);
    /* Only LCDC.5 turning from 0 to 1 clocks the counter. */
    gb_ppu_write(b->gb, LCDC, (uint8_t)(LCD_ON | WIN_ON | WIN_LCDC));
    gb_ppu_write(b->gb, LCDC, (uint8_t)(LCD_ON | WIN_LCDC));
    GBT_CHECK(t, b->gb->ppu.window_y == 0xFFu);
    gb_ppu_write(b->gb, LCDC, (uint8_t)(LCD_ON | WIN_ON | WIN_LCDC));
    GBT_CHECK(t, b->gb->ppu.window_y == 0u);
    while (b->gb->ppu.line != 0u || b->gb->ppu.dot != 200u)
        gb_ppu_advance(b->gb, GB_TICKS_PER_CLOCK);
    GBT_CHECK(t, b->gb->ppu.wx_triggered == 1u);
    GBT_CHECK(t, b->gb->ppu.window_y == 0u);
    run_mode3(b);
    GBT_CHECK(t, pixel(b, 0u, 0u) == 2u && pixel(b, 8u, 0u) == 3u);
    /* Turning the LCD off drops a request. */
    while (b->gb->ppu.line != 8u || b->gb->ppu.dot != 300u)
        gb_ppu_advance(b->gb, GB_TICKS_PER_CLOCK);
    GBT_CHECK(t, b->gb->ppu.wx_triggered == PPU_WX_REQUESTED);
    gb_ppu_write(b->gb, LCDC, 0x00u);
    GBT_CHECK(t, b->gb->ppu.wx_triggered == 0u);
    /* A state holds no other value than the three. */
    {
        size_t size = gb_state_size(b->gb);
        uint8_t *state = malloc(size);

        if (state == NULL)
            abort();
        b->gb->ppu.wx_triggered = PPU_WX_REQUESTED + 1u;
        GBT_CHECK(t, gb_save_state(b->gb, state, size) == GB_OK);
        GBT_CHECK(t, gb_load_state(b->gb, state, size) != GB_OK);
        /* Nor a request inside mode 3, where the fetch has read it. */
        draw_at(b, WIN_ON | WIN_LCDC, 20u, 120u);
        b->gb->ppu.wx_triggered = PPU_WX_REQUESTED;
        GBT_CHECK(t, gb_save_state(b->gb, state, size) == GB_OK);
        GBT_CHECK(t, gb_load_state(b->gb, state, size) != GB_OK);
        free(state);
    }
    bench_free(b);
}

/* LCDC.5 cleared while the window is drawn sends the fetcher back to the
 * background as it reads its next map entry (SameBoy display.c:922-925).
 * With WX = 7 the window starts as pixel 0 is about to leave, at dot 97,
 * and tile k (k >= 1) has its map entry read at dot 95 + 8k: cleared at
 * dot 150, tiles 0-6 are the window's and tile 7 on the background's. */
static void test_window_off_mid_line(gbt_ctx *t)
{
    bench *b = bench_new();
    unsigned x;
    int ok = 1;

    window_setup(b, 7u);
    draw_at(b, WIN_ON | WIN_LCDC, 8u, 150u);
    gb_ppu_write(b->gb, LCDC, (uint8_t)(LCD_ON | WIN_LCDC));
    GBT_CHECK(t, run_mode3(b) == 262u);
    for (x = 0; x < GB_SCREEN_WIDTH; x++)
        ok &= pixel(b, x, 8u)
              == (x < 8u    ? 3u
                  : x < 16u ? 2u
                  : x < 56u ? 3u
                            : 1u);
    GBT_CHECK(t, ok);
    bench_free(b);
}

/* On a DMG, once WY has matched, a push with LCDC.5 clear at the pixel
 * where WX would start the window pushes one colour 0 pixel instead, and
 * the row follows on the next dot (SameBoy display.c:1081-1099, its issue
 * 278). Pushes happen as pixel 8k is about to leave, so WX = 87 makes
 * pixel 80 colour 0 and shifts the rest of the line one pixel right, its
 * last pixel lost: with a background of alternating colours 1 and 2,
 * x = 81 shows colour 1. The fetcher is two dots ahead of the FIFO, so
 * the next row is ready in time and mode 3 is no longer. */
static void test_window_off_inserts_a_pixel(gbt_ctx *t)
{
    static const uint8_t stripes[8] = {1, 2, 1, 2, 1, 2, 1, 2};
    bench *b = bench_new();
    unsigned x;
    int ok = 1;

    window_setup(b, 87u);
    tile_row_pattern(b, 0x8000u, stripes);
    draw_at(b, WIN_ON | WIN_LCDC, 7u, 300u); /* WY matched on line 4 */
    gb_ppu_write(b->gb, LCDC, (uint8_t)(LCD_ON | WIN_LCDC));
    while (b->gb->ppu.line != 8u || b->gb->ppu.dot != 88u)
        gb_ppu_advance(b->gb, GB_TICKS_PER_CLOCK);
    GBT_CHECK(t, run_mode3(b) == 256u);
    for (x = 0; x < GB_SCREEN_WIDTH; x++)
        ok &= pixel(b, x, 8u)
              == (x == 80u                 ? 0u
                  : (x < 80u) == !(x & 1u) ? 1u
                                           : 2u);
    GBT_CHECK(t, ok);
    bench_free(b);
}

/* A WY write schedules a WY check at the next dot that is 1 modulo 4
 * (SameBoy wy_check_scheduled, display.c:1534-1559): WY = LY written at
 * dot 120 of line 8 is seen at dot 121, written at dot 121 at dot 125.
 * The window may then start on the same line: with WX = 47, at x = 40. */
static void test_wy_write_checks_four_dots_later(gbt_ctx *t)
{
    bench *b = bench_new();

    window_setup(b, 47u);
    poke(b, 0xFF4Au, 200u);
    draw_at(b, WIN_ON | WIN_LCDC, 8u, 120u);
    gb_ppu_write(b->gb, WY, 8u);
    GBT_CHECK(t, !b->gb->ppu.wy_triggered);
    gb_ppu_advance(b->gb, GB_TICKS_PER_CLOCK);
    GBT_CHECK(t, b->gb->ppu.wy_triggered);
    GBT_CHECK(t, run_mode3(b) == 262u);
    GBT_CHECK(t, pixel(b, 39u, 8u) == 1u && pixel(b, 40u, 8u) == 3u);

    poke(b, 0xFF4Au, 200u);
    draw_at(b, WIN_ON | WIN_LCDC, 8u, 121u);
    gb_ppu_write(b->gb, WY, 8u);
    gb_ppu_advance(b->gb, 3u * GB_TICKS_PER_CLOCK);
    GBT_CHECK(t, !b->gb->ppu.wy_triggered);
    gb_ppu_advance(b->gb, GB_TICKS_PER_CLOCK);
    GBT_CHECK(t, b->gb->ppu.wy_triggered);
    bench_free(b);
}

/* The first line after turning the LCD on has no OAM scan, so no WY
 * check there; WY = 0 still starts the window on line 1, which the check
 * as line 1's OAM scan starts (WY == 1) would not. Two checks see it: the
 * one the LCD-on write schedules (display.c:1534-1559), during line 0,
 * and the one as line 1 starts, against the line the comparator still
 * sees, 0 (display.c:1760-1761). The test turns red only with both
 * removed. */
static void test_wy_0_after_lcd_on(gbt_ctx *t)
{
    bench *b = bench_new();

    window_setup(b, 87u);
    poke(b, 0xFF4Au, 0u);
    draw_at(b, WIN_ON | WIN_LCDC, 1u, 88u);
    GBT_CHECK(t, run_mode3(b) == 262u);
    bench_free(b);
}

/* With WY matched, LCDC.5 set after the pixel at which WX would have
 * started the window: a DMG still starts it when WX is 6 more than the
 * pixel about to leave, and the screen loses a column ("LCD-PPU horizontal
 * desync", SameBoy display.c:1900-1909); the last column repeats the one
 * before (display.c:2051-2062). LCDC.5 set at dot 137, pixel 41 about to
 * leave at dot 138, WX = 47: window pixel n lands at x = 40 + n, so with a
 * window of alternating colours 3 and 2, x = 158 is 3 and x = 159 repeats
 * it. */
static void test_window_late_start_desyncs(gbt_ctx *t)
{
    static const uint8_t stripes[8] = {3, 2, 3, 2, 3, 2, 3, 2};
    bench *b = bench_new();

    window_setup(b, 47u);
    tile_row_pattern(b, 0x8010u, stripes);
    tile_row_pattern(b, 0x8020u, stripes);
    draw_at(b, WIN_ON | WIN_LCDC, 7u, 300u);
    gb_ppu_write(b->gb, LCDC, (uint8_t)(LCD_ON | WIN_LCDC));
    while (b->gb->ppu.line != 8u || b->gb->ppu.dot != 137u)
        gb_ppu_advance(b->gb, GB_TICKS_PER_CLOCK);
    gb_ppu_write(b->gb, LCDC, (uint8_t)(LCD_ON | WIN_ON | WIN_LCDC));
    GBT_CHECK(t, run_mode3(b) == 262u);
    GBT_CHECK(t, pixel(b, 39u, 8u) == 1u);
    GBT_CHECK(t, pixel(b, 40u, 8u) == 3u && pixel(b, 41u, 8u) == 2u);
    GBT_CHECK(t, pixel(b, 158u, 8u) == 3u && pixel(b, 159u, 8u) == 3u);
    bench_free(b);
}

/* The DMG-C starts the window late as the DMG-B does, when WX is 6 more
 * than the pixel about to leave, but its screen loses no column: the
 * blob's photograph of m3_lcdc_win_en_change_multiple_wx shows the lines
 * that start late one pixel right of the DMG-B's (SameBoy keeps the
 * column on its MGB too, display.c:1904). As
 * test_window_late_start_desyncs, but window pixel n lands at x = 41 + n,
 * after the colour 0 pixel pushed at x = 40 while LCDC.5 was clear
 * (test_window_off_inserts_a_pixel), which the DMG-B's lost column
 * hides. */
static void late_start_keeps_the_column(gbt_ctx *t, gb_model model)
{
    static const uint8_t stripes[8] = {3, 2, 3, 2, 3, 2, 3, 2};
    bench *b = bench_new_model(model);

    window_setup(b, 47u);
    tile_row_pattern(b, 0x8010u, stripes);
    tile_row_pattern(b, 0x8020u, stripes);
    draw_at(b, WIN_ON | WIN_LCDC, 7u, 300u);
    gb_ppu_write(b->gb, LCDC, (uint8_t)(LCD_ON | WIN_LCDC));
    while (b->gb->ppu.line != 8u || b->gb->ppu.dot != 137u)
        gb_ppu_advance(b->gb, GB_TICKS_PER_CLOCK);
    gb_ppu_write(b->gb, LCDC, (uint8_t)(LCD_ON | WIN_ON | WIN_LCDC));
    GBT_CHECK(t, run_mode3(b) == 262u);
    GBT_CHECK(t, pixel(b, 39u, 8u) == 1u && pixel(b, 40u, 8u) == 0u);
    GBT_CHECK(t, pixel(b, 41u, 8u) == 3u && pixel(b, 42u, 8u) == 2u);
    GBT_CHECK(t, pixel(b, 158u, 8u) == 2u && pixel(b, 159u, 8u) == 3u);
    bench_free(b);
}

static void test_dmg_c_window_late_start_keeps_the_column(gbt_ctx *t)
{
    late_start_keeps_the_column(t, GB_MODEL_DMG_C);
}

/* So do the SGB and the SGB2, which have no LCD to fall out of step
 * (SameBoy display.c:1904, `!GB_is_sgb(gb)`; phase-13.md, M3, e). */
static void test_sgb_window_late_start_keeps_the_column(gbt_ctx *t)
{
    late_start_keeps_the_column(t, GB_MODEL_SGB_NTSC);
    late_start_keeps_the_column(t, GB_MODEL_SGB_PAL);
    late_start_keeps_the_column(t, GB_MODEL_SGB2);
}

/* For one clock after a WX write lands, WX being 6 more than the pixel
 * about to leave does not start the window (GB_CONFLICT_WX_DMG,
 * wx_just_changed, sm83_cpu.c:263-269): WX = 47 written as dot 137 ends
 * is not seen at 6 more as pixel 41 is about to leave, nor at 7 more
 * after, so line 8 stays background. */
static void test_wx_write_does_not_start_at_6_more(gbt_ctx *t)
{
    bench *b = bench_new();
    unsigned x;
    int ok = 1;

    window_setup(b, 200u);
    draw_at(b, WIN_ON | WIN_LCDC, 8u, 137u);
    gb_cpu_cycle_write(&b->gb->cpu, 0xFF4Bu, 47u);
    gb_bus_sync(b->gb);
    GBT_CHECK(t, run_mode3(b) == 256u);
    for (x = 0; x < GB_SCREEN_WIDTH; x++)
        ok &= pixel(b, x, 8u) == 1u;
    GBT_CHECK(t, ok);
    bench_free(b);
}

/* Right after a window start, a pixel thrown away at x_pos & 7 = 6 also
 * matches SCX % 8 = 7 (SameBoy display.c:694, "Why does this happen?").
 * With WX = 0 and SCX = 7, LCDC.5 set at dot 94 starts the window with
 * x_pos at -10. After the 6-dot fetch the window's first pixel, at -10,
 * jumps to -8 instead of going on to -9, so mode 0 comes at dot 269, one
 * dot before the 270 it would take through -9. */
static void test_window_start_scx_7_quirk(gbt_ctx *t)
{
    bench *b = bench_new();

    window_setup(b, 0u);
    poke(b, 0xFF43u, 7u);
    draw_at(b, WIN_ON | WIN_LCDC, 7u, 300u);
    gb_ppu_write(b->gb, LCDC, (uint8_t)(LCD_ON | WIN_LCDC));
    while (b->gb->ppu.line != 8u || b->gb->ppu.dot != 94u)
        gb_ppu_advance(b->gb, GB_TICKS_PER_CLOCK);
    gb_ppu_write(b->gb, LCDC, (uint8_t)(LCD_ON | WIN_ON | WIN_LCDC));
    GBT_CHECK(t, run_mode3(b) == 269u);
    bench_free(b);
}

/* gb_reset() without a boot ROM leaves no window fetch behind, as
 * SameBoy's GB_reset() clears its whole PPU state (gb.c:1716). Not seen
 * in the picture or the timing (the first pixel thrown away on the next
 * line drawn clears the flag before the SCX 7 quirk could read it), so
 * the state is checked. */
static void test_reset_clears_the_window_fetch(gbt_ctx *t)
{
    bench *b = bench_new();

    window_setup(b, 7u);
    draw_at(b, WIN_ON | WIN_LCDC, 8u, 98u);
    GBT_CHECK(t, b->gb->ppu.window_fetching);
    gb_reset(b->gb);
    GBT_CHECK(t, !b->gb->ppu.window_fetching);
    GBT_CHECK(t, b->gb->ppu.window_tile_x == 0u);
    bench_free(b);
}

/* --- Objects in mode 3 (M5, rung 5) --------------------------------------- */

/* Objects on line 8, three bytes each in objects: X, tile, attributes;
 * their Y covers lines 8-15. Background tile 0 is colour 1, object tiles
 * 1 and 2 colours 3 and 2; LCDC = LCD_ON | TILES_8000 | BG_ON | lcdc.
 * Returns the dot at which line 8's STAT reads mode 0. */
static unsigned objects_line_8(bench *b, const uint8_t *objects, unsigned count,
                               uint8_t scx, uint8_t lcdc)
{
    unsigned i;

    lcd_off_and_clear(b);
    tile_solid(b, 0x8000u, 1u);
    tile_solid(b, 0x8010u, 3u);
    tile_solid(b, 0x8020u, 2u);
    for (i = 0; i < count; i++)
        object(b, i, 16u + 8u, objects[3u * i], objects[3u * i + 1u],
               objects[3u * i + 2u]);
    poke(b, 0xFF43u, scx);
    draw_at(b, (uint8_t)(TILES_8000 | BG_ON | lcdc), 8u, 88u);
    return run_mode3(b);
}

/* An object is fetched when its X is 8 more than the pixel about to leave
 * (x_for_object_match, display.c:1508-1513): the background fetcher first
 * runs on until it has its next row, the wait, then the object costs 6
 * dots: one more step, the tile and attributes from OAM, the low and the
 * high byte (display.c:1942-2026; Pan Docs, "OBJ penalty algorithm").
 * With SCX = 0, an object at X = 8n waits for a whole fetch, 5 dots, so it
 * costs 11; at X = 8n + 1 to 8n + 4, 10 to 7; from 8n + 5, only 6. X = 0
 * is fetched while the first tile is thrown away, X = 166 and 167 at the
 * last pixels, and X >= 168 never. Every value was measured clock by
 * clock on SameBoy ea667ad7 (DMG-B), as STAT's mode 3 length on line 8. */
static void test_object_fetch_cost(gbt_ctx *t)
{
    static const uint8_t xs[] = {0,  1,  2,  3,   4,   5,   6,   7,   8,  9,
                                 13, 16, 40, 160, 161, 166, 167, 168, 255};
    static const uint8_t costs[] = {11, 10, 9,  8,  7,  6, 6, 6, 11, 10,
                                    6,  11, 11, 11, 10, 6, 6, 0, 0};
    bench *b = bench_new();
    unsigned i;

    for (i = 0; i < sizeof xs; i++) {
        uint8_t o[1][3];

        o[0][0] = xs[i];
        o[0][1] = 1u;
        o[0][2] = 0u;
        GBT_CHECK(t, objects_line_8(b, &o[0][0], 1u, 0u, OBJ_ON)
                         == 256u + costs[i]);
    }
    bench_free(b);
}

/* The wait depends on where the background fetcher is, so on SCX % 8 too:
 * the pixels thrown away shift the fetches against the object's X
 * (SameBoy ea667ad7, measured as above; mode 0 at dot 256 + SCX % 8 +
 * the object's cost). */
static void test_object_fetch_cost_with_scx(gbt_ctx *t)
{
    static const uint8_t cases[][3] = {
        /* X, SCX, cost */
        {0, 3, 11},  {8, 3, 8},   {9, 3, 7},  {12, 5, 10}, {13, 7, 7},
        {16, 7, 6},  {40, 1, 10}, {41, 2, 8}, {42, 3, 6},  {43, 4, 6},
        {44, 5, 10}, {45, 6, 8},  {46, 7, 6}};
    bench *b = bench_new();
    unsigned i;

    for (i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        uint8_t o[1][3];

        o[0][0] = cases[i][0];
        o[0][1] = 1u;
        o[0][2] = 0u;
        GBT_CHECK(t, objects_line_8(b, &o[0][0], 1u, cases[i][1], OBJ_ON)
                         == 256u + cases[i][1] + cases[i][2]);
    }
    bench_free(b);
}

/* Objects at the same X are fetched one after the other: the first waits
 * for the background fetcher, the others find its row ready and cost 6
 * each (display.c:1952-2026). Ten objects spread over the line cost what
 * each costs where it is; an eleventh is not selected (M4). With LCDC.1
 * clear a DMG skips the fetches (display.c:1943-1944). */
static void test_objects_fetched_in_turn(gbt_ctx *t)
{
    static const uint8_t two[2][3] = {{40, 1, 0}, {40, 2, 0}};
    static const uint8_t spread[11][3] = {{8, 1, 0},   {20, 2, 0},  {33, 1, 0},
                                          {47, 2, 0},  {60, 1, 0},  {74, 2, 0},
                                          {89, 1, 0},  {100, 2, 0}, {120, 1, 0},
                                          {150, 2, 0}, {12, 1, 0}};
    uint8_t ten[10][3];
    bench *b = bench_new();
    unsigned i;

    for (i = 0; i < 10u; i++) {
        ten[i][0] = 40u;
        ten[i][1] = (uint8_t)(1u + (i & 1u));
        ten[i][2] = 0u;
    }
    GBT_CHECK(t, objects_line_8(b, &two[0][0], 2u, 0u, OBJ_ON) == 256u + 17u);
    GBT_CHECK(t, objects_line_8(b, &ten[0][0], 10u, 0u, OBJ_ON) == 256u + 65u);
    GBT_CHECK(t,
              objects_line_8(b, &spread[0][0], 11u, 0u, OBJ_ON) == 256u + 84u);
    GBT_CHECK(t, objects_line_8(b, &spread[0][0], 11u, 0u, 0u) == 256u);
    bench_free(b);
}

/* An object where the window starts waits for the window's first fetch:
 * the window empties the BG FIFO and restarts the fetcher (6 dots), and
 * the object waits until the fetcher has its row and the FIFO is not
 * empty (display.c:1956). WX = 47 starts the window at x = 40: an object
 * there costs 11 more than the window alone, at x = 41 10, at x = 39 and
 * 38, fetched before the window starts, 6 (SameBoy ea667ad7, measured as
 * above). */
static void test_object_at_window_start(gbt_ctx *t)
{
    static const uint8_t xs[] = {48, 49, 47, 46};
    static const unsigned costs[] = {11, 10, 6, 6};
    bench *b = bench_new();
    unsigned i;

    for (i = 0; i < sizeof xs; i++) {
        uint8_t o[1][3];
        unsigned k;

        o[0][0] = xs[i];
        o[0][1] = 1u;
        o[0][2] = 0u;
        lcd_off_and_clear(b);
        for (k = 0; k < 0x400u; k++)
            poke(b, (uint16_t)(0x9C00u + k), 0x02u);
        tile_solid(b, 0x8000u, 1u);
        tile_solid(b, 0x8010u, 3u);
        tile_solid(b, 0x8020u, 2u);
        object(b, 0, 16u + 8u, o[0][0], o[0][1], o[0][2]);
        wr(b, WX, 47u);
        draw_at(b, WIN_MAP | WIN_ON | TILES_8000 | OBJ_ON | BG_ON, 8u, 88u);
        GBT_CHECK(t, run_mode3(b) == 256u + 6u + costs[i]);
    }
    bench_free(b);
}

/* The OBJ FIFO: an object's pixel only fills an entry still transparent,
 * so the object fetched first, the one with the smaller X and on equal X
 * the earlier in OAM, wins (fifo_overlay_object_row, display.c:125-145);
 * an object left of the screen shows only its pixels from x = 0. */
static void test_object_fifo_priority(gbt_ctx *t)
{
    static const uint8_t left[3][3] = {{44, 2, 0}, {40, 1, 0}, {42, 1, 0}};
    static const uint8_t edge[1][3] = {{3, 2, 0}};
    bench *b = bench_new();

    objects_line_8(b, &left[0][0], 3u, 0u, OBJ_ON);
    gb_run_frame(b->gb);
    gb_run_frame(b->gb);
    GBT_CHECK(t, pixel(b, 31u, 8u) == 1u);
    GBT_CHECK(t, pixel(b, 32u, 8u) == 3u && pixel(b, 39u, 8u) == 3u);
    GBT_CHECK(t, pixel(b, 40u, 8u) == 3u && pixel(b, 41u, 8u) == 3u);
    GBT_CHECK(t, pixel(b, 42u, 8u) == 2u && pixel(b, 43u, 8u) == 2u);
    GBT_CHECK(t, pixel(b, 44u, 8u) == 1u);

    objects_line_8(b, &edge[0][0], 1u, 0u, OBJ_ON);
    gb_run_frame(b->gb);
    gb_run_frame(b->gb);
    GBT_CHECK(t, pixel(b, 0u, 8u) == 2u && pixel(b, 2u, 8u) == 2u);
    GBT_CHECK(t, pixel(b, 3u, 8u) == 1u);
    bench_free(b);
}

/* The scan reads each selected object's Y and X as it selects it; the
 * fetch reads its tile and attributes from OAM when it runs (SameBoy
 * add_object_from_index, display.c:611-651, and display.c:1976-1977).
 * OAM changed behind the CPU's back after the scan (as OAM DMA can, rung
 * 6) moves the tile, not the object. */
static void test_object_position_read_by_the_scan(gbt_ctx *t)
{
    static const uint8_t one[1][3] = {{40, 1, 0}};
    bench *b = bench_new();

    objects_line_8(b, &one[0][0], 1u, 0u, OBJ_ON);
    gb_run_frame(b->gb);
    while (b->gb->ppu.line != 8u || b->gb->ppu.dot != 88u)
        gb_ppu_advance(b->gb, GB_TICKS_PER_CLOCK);
    b->gb->oam[1] = 80u; /* X */
    b->gb->oam[2] = 2u;  /* tile */
    GBT_CHECK(t, run_mode3(b) == 256u + 11u);
    GBT_CHECK(t, pixel(b, 32u, 8u) == 2u && pixel(b, 72u, 8u) == 1u);
    bench_free(b);
}

/* Turning the LCD on starts a line that scans no OAM, with no object
 * selected (display.c:1688-1689): the objects of the line drawn before
 * the LCD was switched off cost nothing on it. */
static void test_lcd_on_selects_no_object(gbt_ctx *t)
{
    static const uint8_t one[1][3] = {{40, 1, 0}};
    bench *b = bench_new();

    objects_line_8(b, &one[0][0], 1u, 0u, OBJ_ON);
    while (b->gb->ppu.line != 9u || b->gb->ppu.dot != 88u)
        gb_ppu_advance(b->gb, GB_TICKS_PER_CLOCK);
    GBT_CHECK(t, b->gb->ppu.object_count == 1u);
    poke(b, 0xFF40u, 0x00u);
    poke(b, 0xFF40u, (uint8_t)(LCD_ON | TILES_8000 | OBJ_ON | BG_ON));
    while (mode(b) != 3u)
        gb_ppu_advance(b->gb, GB_TICKS_PER_CLOCK);
    GBT_CHECK(t, run_mode3(b) == 258u);
    bench_free(b);
}

/* Draws line 8 with SCX = scx into row 8 of the screen, and returns the
 * dot at which STAT reads mode 0. With per_dot, a write that changes
 * nothing (BGP with its own value) lands as the fetch starts, so the
 * line runs through the pipeline dot by dot instead of SameBoy's batch. */
static unsigned draw_line_8(bench *b, uint8_t lcdc, uint8_t scx, int per_dot)
{
    poke(b, 0xFF43u, scx);
    draw_at(b, (uint8_t)(WIN_ON | OBJ_ON | BG_ON | lcdc), 8u, 89u);
    if (per_dot)
        gb_ppu_write(b->gb, BGP, b->gb->ppu.bgp);
    while (mode(b) == 3u)
        gb_ppu_advance(b->gb, GB_TICKS_PER_CLOCK);
    return b->gb->ppu.dot;
}

/* Batched mode 3 (performance only, SameBoy mode3_batching_length,
 * display.c:1471-1505) must give the pipeline's picture and timing: the
 * same row and the same mode 0 dot for every SCX % 8, SCX's coarse bits
 * wrapping around the map, SCY's fine and coarse bits, both maps and both
 * tile data areas, with a background of distinct tiles. Lines the window
 * can reach and lines with an object are not batched (next tests). */
static void test_batched_mode3(gbt_ctx *t)
{
    static const uint8_t lcdcs[4] = {TILES_8000, 0u, TILES_8000 | BG_MAP,
                                     BG_MAP};
    static const uint8_t scys[3] = {0u, 3u, 0xF5u};
    bench *b = bench_new();
    gb_pixel row[GB_SCREEN_WIDTH];
    unsigned i, l, y, scx;
    int ok = 1;

    lcd_off_and_clear(b);
    for (i = 0; i < 0x1800u; i++) /* tile data, no 256-byte period */
        poke(b, (uint16_t)(0x8000u + i), (uint8_t)(i * 37u + (i >> 8) * 101u));
    for (i = 0; i < 0x800u; i++) /* both maps: varied tile numbers */
        poke(b, (uint16_t)(0x9800u + i), (uint8_t)(i * 7u + (i >> 5)));
    wr(b, WY, 200u);
    wr(b, WX, 120u);
    wr(b, BGP, 0x1Bu);
    for (l = 0; l < 4u; l++)
        for (y = 0; y < 3u; y++)
            for (scx = 0; scx < 256u; scx += 37u) {
                unsigned end;

                poke(b, 0xFF42u, scys[y]);
                end = draw_line_8(b, lcdcs[l], (uint8_t)scx, 0);
                memcpy(row, &b->screen[8u * GB_SCREEN_WIDTH], sizeof row);
                ok &= draw_line_8(b, lcdcs[l], (uint8_t)scx, 1) == end;
                ok &= end == 256u + (scx & 7u);
                ok &= memcmp(row, &b->screen[8u * GB_SCREEN_WIDTH], sizeof row)
                      == 0;
            }
    GBT_CHECK(t, ok);
    bench_free(b);
}

/* Draws line 8 to the dot after the fetch starts and returns whether its
 * mode 3 is batched. */
static int line_8_batched(bench *b)
{
    while (b->gb->ppu.line != 8u || b->gb->ppu.dot != 90u)
        gb_ppu_advance(b->gb, GB_TICKS_PER_CLOCK);
    return b->gb->ppu.batched != 0u;
}

/* The window can reach a line, which is then drawn dot by dot, when the
 * fetcher is on the window already (WX = 166 as the last line ended), WY
 * has matched with LCDC.5 set, or with LCDC.5 clear and WX < 167 (the
 * one-colour-0-pixel push), or a WY check is pending (SameBoy
 * mode3_batching_length, display.c:1471-1505, its window conditions). */
static void test_window_lines_not_batched(gbt_ctx *t)
{
    bench *b = bench_new();

    window_setup(b, 87u); /* WY = 4 */
    draw_at(b, WIN_ON | WIN_LCDC, 7u, 300u);
    GBT_CHECK(t, !line_8_batched(b));

    draw_at(b, WIN_ON | WIN_LCDC, 7u, 300u);
    gb_ppu_write(b->gb, LCDC, (uint8_t)(LCD_ON | WIN_LCDC));
    poke(b, 0xFF4Bu, 166u);
    GBT_CHECK(t, !line_8_batched(b));

    poke(b, 0xFF4Bu, 167u);
    draw_at(b, WIN_ON | WIN_LCDC, 7u, 300u);
    gb_ppu_write(b->gb, LCDC, (uint8_t)(LCD_ON | WIN_LCDC));
    GBT_CHECK(t, b->gb->ppu.wy_triggered);
    GBT_CHECK(t, line_8_batched(b));

    /* WX = 166 as line 7 ends puts line 8 on the window, LCDC.5 since
     * cleared and WX moved out of reach: only that keeps it unbatched. */
    poke(b, 0xFF4Bu, 166u);
    draw_at(b, WIN_ON | WIN_LCDC, 7u, 300u);
    GBT_CHECK(t, b->gb->ppu.wx_triggered);
    gb_ppu_write(b->gb, LCDC, (uint8_t)(LCD_ON | WIN_LCDC));
    poke(b, 0xFF4Bu, 200u);
    GBT_CHECK(t, !line_8_batched(b));

    poke(b, 0xFF4Au, 200u);
    draw_at(b, WIN_ON | WIN_LCDC, 8u, 85u);
    GBT_CHECK(t, line_8_batched(b));
    draw_at(b, WIN_ON | WIN_LCDC, 8u, 85u);
    poke(b, 0xFF4Au, 255u);
    GBT_CHECK(t, b->gb->ppu.wy_check_in != 0u);
    GBT_CHECK(t, !line_8_batched(b));
    bench_free(b);
}

/* A line with an object selected is drawn dot by dot, LCDC.1 set or not,
 * as SameBoy leaves it out of its exact batch (mode3_batching_length,
 * display.c:1492-1505). */
static void test_object_lines_not_batched(gbt_ctx *t)
{
    bench *b = bench_new();

    lcd_off_and_clear(b);
    wr(b, WY, 200u);
    draw_at(b, BG_ON, 7u, 300u);
    GBT_CHECK(t, line_8_batched(b));
    poke(b, 0xFF40u, 0x00u);
    object(b, 0u, 16u + 6u, 200u, 0u, 0x00u); /* off screen, selected */
    draw_at(b, BG_ON, 7u, 300u);
    GBT_CHECK(t, !line_8_batched(b));
    draw_at(b, OBJ_ON | BG_ON, 7u, 300u);
    GBT_CHECK(t, !line_8_batched(b));
    bench_free(b);
}

/* --- OAM DMA against the PPU (rung 7; phase-4.md, M10) ---------------------
 *
 * These tests freeze a transfer where they want it: they set the DMA's
 * state and advance the PPU directly, so no DMA step runs; the last one
 * goes through the CPU's M-cycles, where the bus runs both. */

/* A transfer frozen with `dest` the next OAM byte it writes and `src` the
 * next address it reads (dma.c). */
static void dma_freeze(bench *b, uint8_t dest, uint16_t src)
{
    b->gb->dma.dest = dest;
    b->gb->dma.src = src;
    b->gb->dma.phase = 0u;
    b->gb->dma_owed = 0u;
}

static void dma_idle(bench *b)
{
    b->gb->dma.dest = 0xA1u;
}

/* While a byte is being copied, the PPU reads from OAM the word the DMA
 * is writing, (dest & ~1) | (addr & 1), so the object fetched in mode 3
 * takes its tile and attributes from that word; on the transfer's last
 * step, dest $A0, it reads its own (SameBoy oam_read, display.c:595-609,
 * read at display.c:1975-1977). Ashiepaws strikethrough draws its line
 * this way. */
static void test_object_reads_the_dma_word(gbt_ctx *t)
{
    static const uint8_t one[1][3] = {{40, 1, 0}};
    bench *b = bench_new();

    objects_line_8(b, &one[0][0], 1u, 0u, OBJ_ON);
    b->gb->oam[0x10] = 2u; /* the DMA's word: tile 2, no attributes */
    b->gb->oam[0x11] = 0x00u;
    gb_run_frame(b->gb);
    while (b->gb->ppu.line != 8u || b->gb->ppu.dot != 88u)
        gb_ppu_advance(b->gb, GB_TICKS_PER_CLOCK);
    dma_freeze(b, 0x11u, 0xC011u);
    run_mode3(b);
    GBT_CHECK(t, pixel(b, 32u, 8u) == 2u && pixel(b, 39u, 8u) == 2u);
    dma_idle(b);
    while (b->gb->ppu.line != 9u || b->gb->ppu.dot != 88u)
        gb_ppu_advance(b->gb, GB_TICKS_PER_CLOCK);
    dma_freeze(b, 0xA0u, 0xC0A0u);
    run_mode3(b);
    GBT_CHECK(t, pixel(b, 32u, 9u) == 3u);
    dma_idle(b);
    bench_free(b);
}

/* Object 39 is on lines 8-15 but not 7; every other object is off
 * screen. Returns with line 7 scanned and drawn, so the scan last read
 * object 39's Y and X. */
static void scan_setup(bench *b, unsigned index)
{
    lcd_off_and_clear(b);
    tile_solid(b, 0x8010u, 3u);
    object(b, index, 16u + 8u, 40u, 1u, 0x00u);
    draw_at(b, TILES_8000 | OBJ_ON | BG_ON, 7u, 300u);
}

/* With a transfer active and the CPU running, the scan does not update
 * the Y and X it last read from OAM, and compares those with every entry:
 * here object 39's, read at the end of line 7, so on line 8 entries 0-9
 * are all selected at its X (SameBoy add_object_from_index, display.c:
 * 611-651). Pan Docs ("OAM DMA Transfer") says no object is selected;
 * the dossier records the disagreement (M10). */
static void test_scan_holds_its_buses_during_dma(gbt_ctx *t)
{
    bench *b = bench_new();
    unsigned k, seen = 0u;

    scan_setup(b, 39u);
    dma_freeze(b, 0x50u, 0xC050u);
    while (b->gb->ppu.line != 8u || b->gb->ppu.dot != 88u)
        gb_ppu_advance(b->gb, GB_TICKS_PER_CLOCK);
    GBT_CHECK(t, b->gb->ppu.object_count == 10u);
    for (k = 0; k < b->gb->ppu.object_count; k++) {
        GBT_CHECK(t, b->gb->ppu.object_x[k] == 40u);
        seen |= 1u << b->gb->ppu.object_index[k];
    }
    GBT_CHECK(t, seen == 0x3FFu);
    dma_idle(b);
    while (b->gb->ppu.line != 9u || b->gb->ppu.dot != 88u)
        gb_ppu_advance(b->gb, GB_TICKS_PER_CLOCK);
    GBT_CHECK(t, b->gb->ppu.object_count == 1u
                     && b->gb->ppu.object_index[0] == 39u);
    bench_free(b);
}

/* With the CPU halted, the transfer is frozen and, on DMG, the scan selects
 * no object at all (SameBoy add_object_from_index, display.c:621-628:
 * "unit specific behavior", emulated as no object; maintainer's decision,
 * 2026-12-04). The frozen destination is object 20's word, which the
 * scan reads for every entry (oam_read) and which is on line 8, so only
 * that rule keeps the ten entries out. */
static void test_halted_dma_selects_no_object(gbt_ctx *t)
{
    bench *b = bench_new();

    scan_setup(b, 20u);
    dma_freeze(b, 0x50u, 0xC050u);
    b->gb->cpu.halted = 1u;
    while (b->gb->ppu.line != 8u || b->gb->ppu.dot != 88u)
        gb_ppu_advance(b->gb, GB_TICKS_PER_CLOCK);
    GBT_CHECK(t, b->gb->ppu.object_count == 0u);
    dma_idle(b);
    while (b->gb->ppu.line != 9u || b->gb->ppu.dot != 88u)
        gb_ppu_advance(b->gb, GB_TICKS_PER_CLOCK);
    GBT_CHECK(t, b->gb->ppu.object_count == 1u
                     && b->gb->ppu.object_index[0] == 20u);
    b->gb->cpu.halted = 0u;
    bench_free(b);
}

/* The CGB-D's scan selects nothing while a halted CPU freezes the
 * transfer, as a DMG's (SameBoy add_object_from_index, display.c:621-629:
 * "CGB-0 to CGB-D: Halted DMA blocks Mode 2"; phase-15.md, step 16). */
static void test_cgb_d_halted_dma_selects_no_object(gbt_ctx *t)
{
    bench *b = bench_new_model(GB_MODEL_CGB_D);

    scan_setup(b, 20u);
    dma_freeze(b, 0x50u, 0xC050u);
    b->gb->cpu.halted = 1u;
    while (b->gb->ppu.line != 8u || b->gb->ppu.dot != 88u)
        gb_ppu_advance(b->gb, GB_TICKS_PER_CLOCK);
    GBT_CHECK(t, b->gb->ppu.object_count == 0u);
    b->gb->cpu.halted = 0u;
    dma_idle(b);
    bench_free(b);
}

/* The CGB-E's scan selects objects while a halted CPU freezes the transfer,
 * from the words oam_read() gives: the frozen destination's, object 20's
 * Y and X, read for every entry, so entries 0-9 are all selected at its X
 * (SameBoy add_object_from_index, display.c:621-629: the CGB-0 to D, and
 * the DMG, select none; docs/research/phase-15.md, step 9). */
static void test_cgb_halted_dma_selects_objects(gbt_ctx *t)
{
    bench *b = bench_new_model(GB_MODEL_CGB_E);
    unsigned k, seen = 0u;

    scan_setup(b, 20u);
    dma_freeze(b, 0x50u, 0xC050u);
    b->gb->cpu.halted = 1u;
    while (b->gb->ppu.line != 8u || b->gb->ppu.dot != 88u)
        gb_ppu_advance(b->gb, GB_TICKS_PER_CLOCK);
    GBT_CHECK(t, b->gb->ppu.object_count == 10u);
    for (k = 0; k < b->gb->ppu.object_count; k++) {
        GBT_CHECK(t, b->gb->ppu.object_x[k] == 40u);
        seen |= 1u << b->gb->ppu.object_index[k];
    }
    GBT_CHECK(t, seen == 0x3FFu);
    b->gb->cpu.halted = 0u;
    dma_idle(b);
    bench_free(b);
}

/* A CGB's scan reads each entry as its 2 dots start, a DMG's as they end
 * (SameBoy, display.c:1807-1815: add_object_from_index before the 2-dot
 * sleep on a CGB, after it on a DMG), so an OAM DMA that ends during the
 * scan meets each entry 2 dots earlier on a CGB. With mode 2 starting at
 * dot 4, dot 14 has read entries 0-5 on a CGB and 0-4 on a DMG. */
static void test_cgb_scan_reads_entries_early(gbt_ctx *t)
{
    static const gb_model models[] = {GB_MODEL_DMG_B, GB_MODEL_CGB_E};
    unsigned m;

    for (m = 0; m < 2u; m++) {
        bench *b = bench_new_model(models[m]);

        scan_setup(b, 20u);
        while (b->gb->ppu.line != 8u || b->gb->ppu.dot != 14u)
            gb_ppu_advance(b->gb, GB_TICKS_PER_CLOCK);
        GBT_CHECK(t, b->gb->ppu.scan_index == (m == 0u ? 5u : 6u));
        bench_free(b);
    }
}

/* During the scan with a transfer active, STAT reads mode 0, and mode 2
 * again once it ends (SameBoy GB_STAT_update, display.c:526-528, and
 * GB_dma_run, memory.c:1889-1892). */
static void test_stat_reads_mode_0_in_the_scan_during_dma(gbt_ctx *t)
{
    bench *b = bench_new();

    lcd_off_and_clear(b);
    draw_at(b, BG_ON, 8u, 40u);
    GBT_CHECK(t, mode(b) == 2u);
    dma_freeze(b, 0x50u, 0xC050u);
    GBT_CHECK(t, mode(b) == 0u);
    dma_idle(b);
    GBT_CHECK(t, mode(b) == 2u);
    dma_freeze(b, 0x50u, 0xC050u);
    while (mode(b) != 3u)
        gb_ppu_advance(b->gb, GB_TICKS_PER_CLOCK);
    GBT_CHECK(t, b->gb->ppu.line == 8u); /* mode 3 still reads 3 */
    dma_idle(b);
    bench_free(b);
}

/* On DMG, while the DMA copies from VRAM, every VRAM read of the PPU in
 * mode 3 goes to its own address ORed with the address the DMA has just
 * read, src - 1, and that byte is also what the DMA writes to OAM
 * (SameBoy vram_read, display.c:819-860, DMG branch). Here the DMA has
 * just read $8400: the map entry is read from $9C20 + x (tile 0) and the
 * tile's row from $8400, a tile of colour 2, not $8000, colour 1. The
 * last read, that row's high byte, $FF, lands at OAM $0F (dest - 1). */
static void test_vram_reads_cross_a_dma_from_vram(gbt_ctx *t)
{
    bench *b = bench_new();
    unsigned x;
    int ok = 1;

    lcd_off_and_clear(b);
    tile_solid(b, 0x8000u, 1u);
    tile_solid(b, 0x8400u, 2u);
    draw_at(b, TILES_8000 | BG_ON, 8u, 40u);
    dma_freeze(b, 0x10u, 0x8401u);
    b->gb->oam[0x0F] = 0x5Au;
    while (mode(b) != 3u)
        gb_ppu_advance(b->gb, GB_TICKS_PER_CLOCK);
    run_mode3(b);
    for (x = 0; x < GB_SCREEN_WIDTH; x++)
        ok &= pixel(b, x, 8u) == 2u;
    GBT_CHECK(t, ok);
    GBT_CHECK(t, b->gb->oam[0x0F] == 0xFFu);
    dma_idle(b);
    bench_free(b);
}

/* On a CGB, while the DMA copies from VRAM, the PPU's first VRAM read in
 * mode 3 keeps its bank (bit 13) and ANDs the rest with the address the
 * DMA has just read, src - 1, and holds that address for its later reads
 * until the DMA's next copy; with the DMA between two steps of its
 * M-cycle (phase 2), each read goes to the DMA's address instead and
 * holds nothing. The byte the DMA writes to OAM comes from the CPU's
 * bank, VBK (SameBoy vram_read, display.c:834-857, CGB branch;
 * docs/research/phase-15.md, step 9). Here the DMA has just read $8400:
 * the first read, the map entry at $9800, gives $1800 & $0400 = $0000. */
static void test_cgb_vram_reads_cross_a_dma_from_vram(gbt_ctx *t)
{
    bench *b = bench_new_model(GB_MODEL_CGB_E);

    lcd_off_and_clear(b);
    b->gb->vram[0x0000] = 0xA5u;
    b->gb->vram[0x2000] = 0x3Cu;
    b->gb->vram[0x0400] = 0x96u;
    b->gb->vram[0x2400] = 0x69u;
    b->gb->cgb.vram_bank = 1u;
    draw_at(b, TILES_8000 | BG_ON, 8u, 40u);
    dma_freeze(b, 0x10u, 0x8401u);
    while (mode(b) != 3u)
        gb_ppu_advance(b->gb, GB_TICKS_PER_CLOCK);
    run_mode3(b);
    GBT_CHECK(t, b->gb->dma.ppu_clash == 1u);
    GBT_CHECK(t, b->gb->dma.ppu_clash_addr == 0x0000u);
    GBT_CHECK(t, b->gb->oam[0x0F] == 0x3Cu); /* VBK's bank */

    dma_idle(b);
    draw_at(b, TILES_8000 | BG_ON, 9u, 40u);
    dma_freeze(b, 0x10u, 0x8401u);
    b->gb->dma.ppu_clash = 0u;
    b->gb->dma.phase = 2u;
    while (mode(b) != 3u)
        gb_ppu_advance(b->gb, GB_TICKS_PER_CLOCK);
    run_mode3(b);
    GBT_CHECK(t, b->gb->dma.ppu_clash == 0u);
    GBT_CHECK(t, b->gb->oam[0x0F] == 0x69u);
    dma_idle(b);
    b->gb->cgb.vram_bank = 0u;
    bench_free(b);
}

/* The same with the CPU halted, the transfer frozen: the DMA's address is
 * src itself, the two are ANDed whatever the DMA's phase, nothing is held
 * (dma_ppu_vram_conflict needs a running CPU), and the byte goes to
 * oam[dest] (vram_read, display.c:834-857). Bank 0 holds $A5/$A6 at
 * $0000/$0001 and bank 1 $3C/$3D; $0400 and $0401, which only an OR or
 * the DMA's address alone would reach from the map at $1800, hold $96
 * and $69 in both. */
static void test_cgb_halted_vram_reads_cross_a_dma(gbt_ctx *t)
{
    bench *b = bench_new_model(GB_MODEL_CGB_E);
    uint8_t got;

    lcd_off_and_clear(b);
    b->gb->vram[0x0000] = 0xA5u;
    b->gb->vram[0x0001] = 0xA6u;
    b->gb->vram[0x2000] = 0x3Cu;
    b->gb->vram[0x2001] = 0x3Du;
    b->gb->vram[0x0400] = b->gb->vram[0x2400] = 0x96u;
    b->gb->vram[0x0401] = b->gb->vram[0x2401] = 0x69u;
    b->gb->cgb.vram_bank = 1u;
    draw_at(b, TILES_8000 | BG_ON, 8u, 40u);
    dma_freeze(b, 0x10u, 0x8401u);
    b->gb->dma.phase = 2u;
    b->gb->oam[0x0F] = 0xEEu;
    b->gb->oam[0x10] = 0xEEu;
    b->gb->cpu.halted = 1u;
    while (mode(b) != 3u)
        gb_ppu_advance(b->gb, GB_TICKS_PER_CLOCK);
    run_mode3(b);
    b->gb->cpu.halted = 0u;
    got = b->gb->oam[0x10];
    GBT_CHECK(t, b->gb->dma.ppu_clash == 0u);
    GBT_CHECK(t, b->gb->oam[0x0F] == 0xEEu);
    GBT_CHECK(t, got == 0x3Cu || got == 0x3Du); /* ANDed, VBK's bank */
    dma_idle(b);
    b->gb->cgb.vram_bank = 0u;
    bench_free(b);
}

/* A held clash keeps the PPU's own bank: the attribute read, in bank 1,
 * reads $2400 and the tile index, in bank 0, $0400 (vram_read, display.c:
 * 838-841). Attributes $69 pick palette 1, $96 would pick palette 6;
 * palette p's colour c is p * 4 + c + 1. */
static void test_cgb_held_clash_keeps_the_ppu_bank(gbt_ctx *t)
{
    bench *b = bench_new_model(GB_MODEL_CGB_E);
    unsigned i, x;
    int ok = 1;

    lcd_off_and_clear(b);
    b->gb->vram[0x0400] = 0x96u;
    b->gb->vram[0x2400] = 0x69u;
    for (i = 0; i < 32u; i++) {
        b->gb->ppu.bg_palettes[2u * i] = (uint8_t)(i + 1u);
        b->gb->ppu.bg_palettes[2u * i + 1u] = 0x00u;
    }
    draw_at(b, TILES_8000 | BG_ON, 8u, 40u);
    dma_freeze(b, 0x10u, 0x8401u);
    b->gb->dma.ppu_clash = 1u;
    b->gb->dma.ppu_clash_addr = 0x0400u;
    while (mode(b) != 3u)
        gb_ppu_advance(b->gb, GB_TICKS_PER_CLOCK);
    run_mode3(b);
    for (x = 8u; x < GB_SCREEN_WIDTH; x++)
        ok &= pixel(b, x, 8u) >= 5u && pixel(b, x, 8u) <= 8u;
    GBT_CHECK(t, ok);
    dma_idle(b);
    bench_free(b);
}

/* A CGB's VRAM read on the dot after mode 3 (SameBoy read_vram,
 * memory.c:307-336, display_state 22): an address with bit 12 set reads
 * the fetcher's last map entry, one without its last tile data address
 * in the CPU's bank, unless that has bit 12 set, when the CGB-E gives the
 * bus's last byte and latches the new one. Any other dot, double speed,
 * or a DMG, reads the address. */
static void test_cgb_vram_read_after_mode_3(gbt_ctx *t)
{
    bench *b = bench_new_model(GB_MODEL_CGB_E);
    gb_ppu *p = &b->gb->ppu;

    lcd_off_and_clear(b);
    b->gb->vram[0x1900] = 0x11u;
    b->gb->vram[0x0123] = 0x22u;
    b->gb->vram[0x2123] = 0x55u;
    b->gb->vram[0x0050] = 0x33u;
    b->gb->vram[0x1050] = 0x44u;
    p->mode = 0u;
    p->dot = 200u;
    p->hblank_dot = 200u;
    p->index_addr = 0x1900u;
    p->data_addr = 0x0123u;
    GBT_CHECK(t, gb_ppu_vram_bus_read(b->gb, 0x9050u) == 0x11u);
    GBT_CHECK(t, gb_ppu_vram_bus_read(b->gb, 0x8050u) == 0x22u);
    b->gb->cgb.vram_bank = 1u;
    GBT_CHECK(t, gb_ppu_vram_bus_read(b->gb, 0x8050u) == 0x55u);
    b->gb->cgb.vram_bank = 0u;
    p->data_addr = 0x1123u;
    p->vram_bus = 0x77u;
    GBT_CHECK(t, gb_ppu_vram_bus_read(b->gb, 0x8050u) == 0x77u);
    GBT_CHECK(t, p->vram_bus == 0x33u);
    GBT_CHECK(t, gb_ppu_vram_bus_read(b->gb, 0x9050u) == 0x11u);
    p->dot = 201u;
    GBT_CHECK(t, gb_ppu_vram_bus_read(b->gb, 0x9050u) == 0x44u);
    GBT_CHECK(t, p->vram_bus == 0x44u);
    /* nor in double speed (memory.c:316, `else if (!gb->cgb_double_speed)`) */
    p->dot = 200u;
    b->gb->cgb.double_speed = 1u;
    GBT_CHECK(t, gb_ppu_vram_bus_read(b->gb, 0x9050u) == 0x44u);
    GBT_CHECK(t, gb_ppu_vram_bus_read(b->gb, 0x8050u) == 0x33u);
    b->gb->cgb.double_speed = 0u;
    bench_free(b);

    /* A CGB-C and older read $00 at an address with bit 12 set when the
     * last tile data address has it clear (memory.c:318-320, `model <=
     * GB_MODEL_CGB_C`), and the map entry when it has it set. */
    b = bench_new_model(GB_MODEL_CGB_C);
    p = &b->gb->ppu;
    lcd_off_and_clear(b);
    b->gb->vram[0x1900] = 0x11u;
    b->gb->vram[0x1050] = 0x44u;
    p->mode = 0u;
    p->dot = 200u;
    p->hblank_dot = 200u;
    p->index_addr = 0x1900u;
    p->data_addr = 0x0123u;
    GBT_CHECK(t, gb_ppu_vram_bus_read(b->gb, 0x9050u) == 0x00u);
    p->data_addr = 0x1123u;
    GBT_CHECK(t, gb_ppu_vram_bus_read(b->gb, 0x9050u) == 0x11u);
    bench_free(b);

    b = bench_new();
    p = &b->gb->ppu;
    lcd_off_and_clear(b);
    b->gb->vram[0x1050] = 0x44u;
    p->mode = 0u;
    p->dot = 200u;
    p->hblank_dot = 200u;
    p->index_addr = 0x1900u;
    GBT_CHECK(t, gb_ppu_vram_bus_read(b->gb, 0x9050u) == 0x44u);
    bench_free(b);
}

/* No line is batched while a transfer is active (SameBoy
 * mode3_batching_length, display.c:1477). */
static void test_dma_lines_not_batched(gbt_ctx *t)
{
    bench *b = bench_new();

    lcd_off_and_clear(b);
    wr(b, WY, 200u);
    draw_at(b, BG_ON, 7u, 300u);
    GBT_CHECK(t, line_8_batched(b));
    draw_at(b, BG_ON, 7u, 300u);
    dma_freeze(b, 0x50u, 0xC050u);
    GBT_CHECK(t, !line_8_batched(b));
    dma_idle(b);
    bench_free(b);
}

/* M-cycles with no access hand their clocks to the PPU and the DMA in one
 * go; the DMA still runs after the PPU M-cycle by M-cycle, as SameBoy's
 * GB_advance_cycles runs GB_display_run then GB_dma_run for each of them
 * (timing.c:555-558). A transfer three steps from its end as the scan of
 * line 8 starts holds the scan's buses for entries 0-5 (3 M-cycles, 2
 * entries each, the end step included); entry 38 is read after it and
 * selected, entry 0 is not. */
static void test_dma_runs_after_the_ppu_each_m_cycle(gbt_ctx *t)
{
    bench *b = bench_new();
    unsigned i;

    lcd_off_and_clear(b);
    object(b, 0u, 16u + 8u, 40u, 1u, 0x00u);
    object(b, 38u, 16u + 8u, 80u, 1u, 0x00u);
    gb_bus_sync(b->gb);
    draw_at(b, TILES_8000 | OBJ_ON | BG_ON, 8u, 4u);
    for (i = 0; i < 0xA0u; i++)
        poke(b, (uint16_t)(0xC000u + i), b->gb->oam[i]);
    dma_freeze(b, 0x9Eu, 0xC09Eu);
    for (i = 0; i < 20u; i++)
        gb_cpu_cycle_no_access(&b->gb->cpu);
    gb_bus_sync(b->gb);
    GBT_CHECK(t, !gb_dma_active(b->gb));
    GBT_CHECK(t, b->gb->ppu.object_count == 1u
                     && b->gb->ppu.object_index[0] == 38u);
    bench_free(b);
}

/* --- The OAM row the scan is reading (phase 5, M2, D2) -------------------- */

/* The 8-byte OAM row the PPU is reading, which picks the row the OAM
 * corruption bug corrupts (Pan Docs, "OAM Corruption Bug"): SameBoy's
 * accessed_oam_row (display.c:1767-1826, ea667ad7). Measured clock by clock
 * with a local probe that steps SameBoy (GB_MODEL_DMG_B, official boot ROM)
 * one clock at a time from $0100 over two frames, every visible line alike,
 * line 0 included, with dot 4 where STAT reads mode 2 (rung 3):
 *   dots 0-5   $00 (the line starts; the scan has read no entry yet)
 *   dot 6 + 4k $08 + 8k, k = 0-19 (entries 2k and 2k + 1 read: the row
 *              is one ahead of the entries read, $08 after row 0's)
 *   dots 84-   none, $FF (mode 3 onwards)
 * Entry i is read at dot 6 + 2i, so the row changes every 4 dots, after
 * each even entry. The edges below are the probe's. */
static const struct {
    uint16_t dot;
    uint8_t row;
} oam_row_edges[] = {
    {0u, 0x00u},  {6u, 0x08u},
    {10u, 0x10u}, {14u, 0x18u},
    {18u, 0x20u}, {22u, 0x28u},
    {26u, 0x30u}, {30u, 0x38u},
    {34u, 0x40u}, {38u, 0x48u},
    {42u, 0x50u}, {46u, 0x58u},
    {50u, 0x60u}, {54u, 0x68u},
    {58u, 0x70u}, {62u, 0x78u},
    {66u, 0x80u}, {70u, 0x88u},
    {74u, 0x90u}, {78u, 0x98u},
    {82u, 0xA0u}, {84u, GB_OAM_ROW_NONE},
};

static uint8_t measured_oam_row(unsigned dot)
{
    size_t i = GBT_COUNT(oam_row_edges);

    while (oam_row_edges[i - 1u].dot > dot)
        i--;
    return oam_row_edges[i - 1u].row;
}

/* Sweeps every dot of `line` from dot 0, one clock at a time, and checks
 * the row against the measured one, or against none on a line that does
 * not scan OAM. */
static int oam_row_line_matches(bench *b, unsigned line, int visible)
{
    unsigned dot;
    int ok = 1;

    while (b->gb->ppu.line != line || b->gb->ppu.dot != 0u)
        gb_ppu_advance(b->gb, GB_TICKS_PER_CLOCK);
    for (dot = 0; dot < 456u; dot++) {
        uint8_t want = visible ? measured_oam_row(dot) : GB_OAM_ROW_NONE;

        if (gb_ppu_oam_row(b->gb) != want)
            ok = 0;
        gb_ppu_advance(b->gb, GB_TICKS_PER_CLOCK);
    }
    return ok;
}

/* Visible lines 1, 2 and 143, then the VBlank lines, where the scan does
 * not run, and line 0 after VBlank, which scans like any other. */
static void test_oam_row_by_dot(gbt_ctx *t)
{
    bench *b = bench_new();
    unsigned line;

    at(b, 1u, 0u);
    GBT_CHECK(t, oam_row_line_matches(b, 1u, 1));
    GBT_CHECK(t, oam_row_line_matches(b, 2u, 1));
    GBT_CHECK(t, oam_row_line_matches(b, 143u, 1));
    for (line = 144u; line < 154u; line++)
        GBT_CHECK(t, oam_row_line_matches(b, line, 0));
    GBT_CHECK(t, oam_row_line_matches(b, 0u, 1));
    bench_free(b);
}

/* With the LCD off there is no scan (SameBoy GB_lcd_off sets the row to
 * -1, display.c:587), and the first line after turning it on scans no OAM
 * (M9), so it reports no row either (display.c:1663-1712 never sets it);
 * the next line scans as usual. */
static void test_oam_row_lcd_off_and_first_line(gbt_ctx *t)
{
    bench *b = bench_new();
    int ok = 1;

    at(b, 1u, 40u);
    GBT_CHECK(t, gb_ppu_oam_row(b->gb) == 0x48u);
    poke(b, 0xFF40u, 0x00u);
    GBT_CHECK(t, gb_ppu_oam_row(b->gb) == GB_OAM_ROW_NONE);
    poke(b, 0xFF40u, LCD_ON);
    GBT_CHECK(t, b->gb->ppu.first_line);
    while (b->gb->ppu.line == 0u) {
        if (gb_ppu_oam_row(b->gb) != GB_OAM_ROW_NONE)
            ok = 0;
        gb_ppu_advance(b->gb, GB_TICKS_PER_CLOCK);
    }
    GBT_CHECK(t, ok);
    GBT_CHECK(t, oam_row_line_matches(b, 1u, 1));
    bench_free(b);
}

/* An OAM DMA keeps the scan from reading OAM (M10), but not from stepping
 * through the entries: SameBoy sets the row after every entry whatever the
 * DMA does (display.c:1810-1816), so the row runs as on any line. */
static void test_oam_row_runs_during_dma(gbt_ctx *t)
{
    bench *b = bench_new();
    int ok = 1;

    at(b, 8u, 4u);
    dma_freeze(b, 0x50u, 0xC050u);
    while (b->gb->ppu.dot < 84u) {
        if (gb_ppu_oam_row(b->gb) != measured_oam_row(b->gb->ppu.dot))
            ok = 0;
        gb_ppu_advance(b->gb, GB_TICKS_PER_CLOCK);
    }
    GBT_CHECK(t, ok);
    GBT_CHECK(t, gb_ppu_oam_row(b->gb) == GB_OAM_ROW_NONE);
    dma_idle(b);
    bench_free(b);
}

/* --- Debug layer switches (phase 9; docs/research/phase-9.md, D16) ------- */

/* A scene with every layer: the background is colour 1 everywhere, the
 * window colour 2 from screen (80, 72), an object of colour 3 behind the
 * background at (0, 0) and one in front of the window at (100, 100). Line
 * 20 has no object and no window, so it is drawn by the batched path; the
 * object and window lines by the pipeline. BGP and OBP0 are the identity,
 * so a pixel's value is its colour. */
static void layer_scene(bench *b)
{
    lcd_off_and_clear(b);
    tile_solid(b, 0x8000u, 1u); /* tile 0: background */
    tile_solid(b, 0x8010u, 2u); /* tile 1: window */
    tile_solid(b, 0x8020u, 3u); /* tile 2: objects */
    {
        unsigned i;

        for (i = 0; i < 0x400u; i++)
            poke(b, (uint16_t)(0x9C00u + i), 0x01u);
    }
    object(b, 0, 16u, 8u, 0x02u, 0x80u); /* behind the background */
    object(b, 1, 16u + 100u, 8u + 100u, 0x02u, 0x00u);
    wr(b, WY, 72u);
    wr(b, WX, 87u);
}

static void draw_layer_scene(bench *b)
{
    draw(b, WIN_MAP | WIN_ON | TILES_8000 | OBJ_ON | BG_ON);
}

/* Every layer shown: what the PPU draws. */
static void test_layers_all_shown(gbt_ctx *t)
{
    bench *b = bench_new();

    layer_scene(b);
    gb_set_hidden_layers(b->gb, 0u);
    draw_layer_scene(b);
    GBT_CHECK(t, pixel(b, 40, 20) == 1u);   /* background, batched */
    GBT_CHECK(t, pixel(b, 0, 0) == 1u);     /* object behind colour 1 */
    GBT_CHECK(t, pixel(b, 100, 100) == 3u); /* object over the window */
    GBT_CHECK(t, pixel(b, 120, 120) == 2u); /* window */
    GBT_CHECK(t, pixel(b, 40, 120) == 1u);  /* background left of WX */
    bench_free(b);
}

/* Hidden background: its pixels become colour 0 through BGP, as SameBoy's
 * background switch feeds an empty FIFO item (display.c:725-729,
 * 743-748), so the object behind it shows; the window is not touched
 * (debug-layers.md, point 4). On the batched line too. */
static void test_layers_hide_background(gbt_ctx *t)
{
    bench *b = bench_new();

    layer_scene(b);
    wr(b, BGP, 0xE6u); /* colour 0 -> shade 2, so it is not a default */
    gb_set_hidden_layers(b->gb, GB_LAYER_BG);
    draw_layer_scene(b);
    GBT_CHECK(t, pixel(b, 40, 20) == 2u);
    GBT_CHECK(t, pixel(b, 40, 120) == 2u);
    GBT_CHECK(t, pixel(b, 0, 0) == 3u);
    GBT_CHECK(t, pixel(b, 100, 100) == 3u);
    GBT_CHECK(t, pixel(b, 120, 120) == 2u); /* window colour 2 */
    GBT_CHECK(t, pixel(b, 121, 120) == 2u);
    bench_free(b);
}

/* Hidden window: its pixels become colour 0 through BGP, not the
 * background behind it, which the PPU never fetched (debug-layers.md,
 * point 4); the background and the objects are not touched. */
static void test_layers_hide_window(gbt_ctx *t)
{
    bench *b = bench_new();

    layer_scene(b);
    gb_set_hidden_layers(b->gb, GB_LAYER_WINDOW);
    draw_layer_scene(b);
    GBT_CHECK(t, pixel(b, 120, 120) == 0u);
    GBT_CHECK(t, pixel(b, 80, 72) == 0u); /* the window's first pixel */
    GBT_CHECK(t, pixel(b, 79, 72) == 1u); /* the background's last */
    GBT_CHECK(t, pixel(b, 159, 143) == 0u);
    GBT_CHECK(t, pixel(b, 40, 120) == 1u);
    GBT_CHECK(t, pixel(b, 40, 20) == 1u);
    GBT_CHECK(t, pixel(b, 100, 100) == 3u);
    bench_free(b);
}

/* Hidden objects: the object FIFO's pixel is ignored, as with LCDC.1
 * clear (SameBoy objects_disabled, display.c:680). */
static void test_layers_hide_objects(gbt_ctx *t)
{
    bench *b = bench_new();

    layer_scene(b);
    gb_set_hidden_layers(b->gb, GB_LAYER_OBJ);
    draw_layer_scene(b);
    GBT_CHECK(t, pixel(b, 100, 100) == 2u);
    GBT_CHECK(t, pixel(b, 0, 0) == 1u);
    GBT_CHECK(t, pixel(b, 40, 20) == 1u);
    GBT_CHECK(t, pixel(b, 120, 120) == 2u);
    bench_free(b);
}

/* The window flag follows the fetcher, not the line: with LCDC.5 cleared
 * mid-line the fetcher goes back to the background at its next map
 * entry (Pan Docs, "Window"; display.c:931-934), and those pixels are
 * background again, shown with the window hidden. */
static void test_layers_window_off_mid_line(gbt_ctx *t)
{
    static const uint8_t lcdc = LCD_ON | WIN_MAP | WIN_ON | TILES_8000 | BG_ON;
    bench *b = bench_new();
    int window_hidden = 1, background_back = 0;
    unsigned x;

    layer_scene(b);
    wr(b, WY, 0u);
    wr(b, WX, 7u); /* window from screen x 0 */
    gb_set_hidden_layers(b->gb, GB_LAYER_WINDOW);
    wr(b, LCDC, lcdc);
    gb_run_frame(b->gb);
    idle(b, 10u * 114u + 5u * 114u + 41u); /* line 5, dot ~168: mode 3 */
    wr(b, LCDC, (uint8_t)(lcdc & ~WIN_ON));
    gb_run_frame(b->gb);
    for (x = 8u; x < 16u; x++) /* right of the object at (0, 0) */
        window_hidden = window_hidden && pixel(b, x, 5) == 0u;
    background_back = pixel(b, 159, 5) == 1u;
    GBT_CHECK(t, window_hidden);
    GBT_CHECK(t, background_back);
    bench_free(b);
}

/* The flag is the map the row came from, not LCDC.5 when the row enters
 * the FIFO: a window row whose fetch has read its map entry when LCDC.5
 * is cleared is still fetched from the window's tile row (fetch_y reads
 * wx_triggered, which only the next map read clears; SameBoy
 * display.c:931-934) and pushed as window pixels, so with the window
 * hidden none of the line shows the window's colour 2. The write lands
 * on the dot after the map read (fetch step 2, the low byte's address). */
static void test_layers_window_off_mid_fetch(gbt_ctx *t)
{
    static const uint8_t lcdc = LCD_ON | WIN_MAP | WIN_ON | TILES_8000 | BG_ON;
    bench *b = bench_new();
    int no_window = 1;
    unsigned x;

    layer_scene(b);
    wr(b, WY, 0u);
    wr(b, WX, 7u); /* window from screen x 0 */
    gb_set_hidden_layers(b->gb, GB_LAYER_WINDOW);
    wr(b, LCDC, lcdc);
    gb_run_frame(b->gb);
    while (b->gb->ppu.line != 5u || !b->gb->ppu.drawing
           || b->gb->ppu.x_pos < 40u || b->gb->ppu.x_pos >= 160u
           || !b->gb->ppu.wx_triggered || b->gb->ppu.fetch_step != 2u)
        gb_ppu_advance(b->gb, GB_TICKS_PER_CLOCK);
    gb_ppu_write(b->gb, LCDC, (uint8_t)(lcdc & ~WIN_ON));
    gb_run_frame(b->gb);
    for (x = 8u; x < 160u; x++)
        no_window = no_window && pixel(b, x, 5) != 2u;
    GBT_CHECK(t, no_window);
    GBT_CHECK(t, pixel(b, 159, 5) == 1u);
    bench_free(b);
}

/* A new core shows every layer; gb_reset() keeps the mask, as SameBoy's
 * flags survive GB_reset() (D16). */
static void test_layers_kept_by_reset(gbt_ctx *t)
{
    bench *b = bench_new();

    layer_scene(b);
    draw_layer_scene(b);
    GBT_CHECK(t, pixel(b, 120, 120) == 2u); /* gb_init(): all shown */
    gb_set_hidden_layers(b->gb, GB_LAYER_WINDOW);
    gb_reset(b->gb);
    layer_scene(b);
    draw_layer_scene(b);
    GBT_CHECK(t, pixel(b, 120, 120) == 0u);
    gb_set_hidden_layers(b->gb, 0u);
    draw_layer_scene(b);
    GBT_CHECK(t, pixel(b, 120, 120) == 2u);
    bench_free(b);
}

/* The PPU's timing and pipeline state, member by member: its position,
 * modes, interrupt line, FIFOs, fetchers, window and objects. */
static int ppu_state_equal(const gb_ppu *a, const gb_ppu *b)
{
    return a->line == b->line && a->dot == b->dot && a->ly == b->ly
           && a->mode == b->mode && a->irq_mode == b->irq_mode
           && a->stat_line == b->stat_line && a->ly_cmp == b->ly_cmp
           && a->drawing == b->drawing && a->x_pos == b->x_pos
           && a->lcd_x == b->lcd_x && a->fifo_count == b->fifo_count
           && a->fifo_lo == b->fifo_lo && a->fifo_hi == b->fifo_hi
           && a->fifo_window == b->fifo_window && a->fetch_step == b->fetch_step
           && a->obj_fifo_count == b->obj_fifo_count
           && a->obj_step == b->obj_step && a->window_y == b->window_y
           && a->wx_triggered == b->wx_triggered
           && a->window_tile_x == b->window_tile_x
           && a->object_count == b->object_count && a->batched == b->batched
           && a->clocks_since_vblank == b->clocks_since_vblank;
}

/* A hidden layer changes no timing and no emulated state: two cores, one
 * with every layer hidden, run the scene M-cycle by M-cycle for two
 * frames and see the same STAT, LY and IF at every M-cycle, and end with
 * the same PPU state and clock (debug-layers.md, point 1; gate, third
 * criterion). */
static void test_layers_change_no_state(gbt_ctx *t)
{
    bench *shown = bench_new(), *hidden = bench_new();
    unsigned m;
    int same = 1;

    layer_scene(shown);
    layer_scene(hidden);
    gb_set_hidden_layers(hidden->gb,
                         GB_LAYER_BG | GB_LAYER_WINDOW | GB_LAYER_OBJ);
    wr(shown, STAT, 0x78u); /* every STAT source on */
    wr(hidden, STAT, 0x78u);
    wr(shown, LCDC,
       (uint8_t)(LCD_ON | WIN_MAP | WIN_ON | TILES_8000 | OBJ_ON | BG_ON));
    wr(hidden, LCDC,
       (uint8_t)(LCD_ON | WIN_MAP | WIN_ON | TILES_8000 | OBJ_ON | BG_ON));
    for (m = 0; m < 2u * GB_CLOCKS_PER_FRAME / 4u; m++) {
        idle(shown, 1u);
        idle(hidden, 1u);
        same = same && peek(shown, STAT) == peek(hidden, STAT)
               && peek(shown, LY) == peek(hidden, LY)
               && shown->gb->iflag == hidden->gb->iflag;
    }
    GBT_CHECK(t, same);
    GBT_CHECK(t, ppu_state_equal(&shown->gb->ppu, &hidden->gb->ppu));
    GBT_CHECK(t, gb_clock_count(shown->gb) == gb_clock_count(hidden->gb));
    bench_free(shown);
    bench_free(hidden);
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
        {"layers all shown", test_layers_all_shown},
        {"layers hide background", test_layers_hide_background},
        {"layers hide window", test_layers_hide_window},
        {"layers hide objects", test_layers_hide_objects},
        {"layers window off mid-line", test_layers_window_off_mid_line},
        {"layers window off mid-fetch", test_layers_window_off_mid_fetch},
        {"layers kept by reset", test_layers_kept_by_reset},
        {"layers change no state", test_layers_change_no_state},
        {"object priority", test_object_priority},
        {"ten objects per line", test_ten_objects_per_line},
        {"tall objects", test_tall_objects},
        {"access by mode", test_access_by_mode},
        {"access edges", test_access_edges},
        {"access on the first line", test_access_first_line},
        {"unusable OAM range", test_unusable_oam_range},
        {"LY and mode edges", test_ly_and_mode_edges},
        {"LYC comparator", test_lyc_comparator},
        {"STAT interrupt edges", test_stat_interrupt_edges},
        {"LYC line holds through the gap", test_lyc_line_holds_through_gap},
        {"DMG-C LYC gap of 2 dots", test_dmg_c_lyc_gap},
        {"STAT write glitch", test_stat_write_glitch},
        {"IF write one clock in", test_if_write_one_clock_in},
        {"dispatch clears IF two clocks in",
         test_dispatch_clears_if_two_clocks_in},
        {"dispatch samples IF as the push lands",
         test_dispatch_samples_if_as_the_push_lands},
        {"dispatch push onto IF", test_dispatch_push_onto_if},
        {"post-boot position", test_post_boot_position},
        {"LCDC on lands before its M-cycle",
         test_lcdc_on_lands_before_its_m_cycle},
        {"LCDC off lands before its M-cycle",
         test_lcdc_off_lands_before_its_m_cycle},
        {"LCD off frame is blank", test_lcd_off_frame_is_blank},
        {"first frame after LCD on is blank",
         test_first_frame_after_lcd_on_is_blank},
        {"LCD on ends a long frame", test_lcd_on_ends_a_long_frame},
        {"mode 3 SCX penalty", test_mode3_scx_penalty},
        {"fetcher reads SCX per tile", test_fetcher_reads_scx_per_tile},
        {"palette read per pixel", test_palette_read_per_pixel},
        {"first pixel ands two dots", test_first_pixel_ands_two_dots},
        {"first pixel not on the MGB", test_first_pixel_not_on_the_mgb},
        {"first pixel is not in a state", test_first_pixel_is_not_in_a_state},
        {"fine scroll compared per pixel", test_fine_scroll_compared_per_pixel},
        {"scroll writes land early", test_scroll_writes_land_early},
        {"LCDC BG enable lands two clocks early",
         test_lcdc_bg_enable_lands_two_clocks_early},
        {"LCDC BG disable lands one clock early",
         test_lcdc_bg_disable_lands_one_clock_early},
        {"DMG-C fetcher bits land a clock earlier",
         test_dmg_c_fetcher_bits_land_a_clock_earlier},
        {"DMG-C SCY lands with SCX", test_dmg_c_scy_lands_with_scx},
        {"DMG-C SCX fine bits land a clock later",
         test_dmg_c_scx_fine_bits_land_a_clock_later},
        {"DMG-C BG enable lands with LCDC",
         test_dmg_c_bg_enable_lands_with_lcdc},
        {"DMG-C other bits land alike", test_dmg_c_other_bits_land_alike},
        {"LCDC.5 cleared lands with the first step",
         test_window_enable_clear_lands_with_the_first_step},
        {"LCDC.5 cleared on the MGB", test_window_enable_clear_on_the_mgb},
        {"DMG-C late window start keeps the column",
         test_dmg_c_window_late_start_keeps_the_column},
        {"SGB palette lands whole a clock later",
         test_sgb_palette_lands_whole_a_clock_later},
        {"SGB LCDC has no first step", test_sgb_lcdc_has_no_first_step},
        {"SGB LCD off keeps the LYC flag", test_sgb_lcd_off_keeps_the_lyc_flag},
        {"SGB late window start keeps the column",
         test_sgb_window_late_start_keeps_the_column},
        {"BGP write lands early through the OR",
         test_bgp_write_lands_early_through_the_or},
        {"object palette writes land like BGP",
         test_object_palette_writes_land_like_bgp},
        {"window costs a fetch", test_window_costs_a_fetch},
        {"window at WX 0", test_window_at_wx_0},
        {"window at WX 166", test_window_at_wx_166},
        {"DMG-C WX 166 request", test_dmg_c_wx_166_request},
        {"DMG-C WX 166 request after the match",
         test_dmg_c_wx_166_request_after_the_match},
        {"DMG-C WX 166 steady", test_dmg_c_wx_166_steady},
        {"DMG-C WX 166 request crosses VBlank",
         test_dmg_c_wx_166_request_crosses_vblank},
        {"window off mid-line", test_window_off_mid_line},
        {"window off inserts a pixel", test_window_off_inserts_a_pixel},
        {"WY write checks four dots later",
         test_wy_write_checks_four_dots_later},
        {"WY 0 after LCD on", test_wy_0_after_lcd_on},
        {"window late start desyncs", test_window_late_start_desyncs},
        {"WX write does not start at 6 more",
         test_wx_write_does_not_start_at_6_more},
        {"window start SCX 7 quirk", test_window_start_scx_7_quirk},
        {"object fetch cost", test_object_fetch_cost},
        {"object fetch cost with SCX", test_object_fetch_cost_with_scx},
        {"objects fetched in turn", test_objects_fetched_in_turn},
        {"object at the window start", test_object_at_window_start},
        {"object FIFO priority", test_object_fifo_priority},
        {"object position read by the scan",
         test_object_position_read_by_the_scan},
        {"LCD on selects no object", test_lcd_on_selects_no_object},
        {"batched mode 3", test_batched_mode3},
        {"dots of split ticks", test_dots_of_split_ticks},
        {"window lines not batched", test_window_lines_not_batched},
        {"object lines not batched", test_object_lines_not_batched},
        {"reset clears the window fetch", test_reset_clears_the_window_fetch},
        {"object reads the DMA word", test_object_reads_the_dma_word},
        {"scan holds its buses during DMA",
         test_scan_holds_its_buses_during_dma},
        {"halted DMA selects no object", test_halted_dma_selects_no_object},
        {"CGB: halted DMA selects objects",
         test_cgb_halted_dma_selects_objects},
        {"CGB-D: halted DMA selects no object",
         test_cgb_d_halted_dma_selects_no_object},
        {"CGB: the scan reads entries early",
         test_cgb_scan_reads_entries_early},
        {"CGB: VRAM reads cross a DMA from VRAM",
         test_cgb_vram_reads_cross_a_dma_from_vram},
        {"STAT reads mode 0 in the scan during DMA",
         test_stat_reads_mode_0_in_the_scan_during_dma},
        {"VRAM reads cross a DMA from VRAM",
         test_vram_reads_cross_a_dma_from_vram},
        {"CGB VRAM read after mode 3", test_cgb_vram_read_after_mode_3},
        {"CGB halted VRAM reads cross a DMA",
         test_cgb_halted_vram_reads_cross_a_dma},
        {"CGB held clash keeps the PPU's bank",
         test_cgb_held_clash_keeps_the_ppu_bank},
        {"DMA lines not batched", test_dma_lines_not_batched},
        {"DMA runs after the PPU each M-cycle",
         test_dma_runs_after_the_ppu_each_m_cycle},
        {"OAM row by dot", test_oam_row_by_dot},
        {"OAM row with the LCD off and on its first line",
         test_oam_row_lcd_off_and_first_line},
        {"OAM row runs during DMA", test_oam_row_runs_during_dma},
    };

    return gbt_run(cases, GBT_COUNT(cases));
}
