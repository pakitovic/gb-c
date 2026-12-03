/*
 * ppu.c - the DMG PPU (docs/research/phase-4.md, M1-M6, M9, M12, D1).
 *
 * A state machine advanced in blocks (D1): the bus hands it the clocks of
 * each M-cycle, and it jumps from event to event inside the line instead
 * of being called once per dot. One dot is one clock on DMG (Pan Docs,
 * "Rendering overview"). A frame is 154 lines of 456 dots; lines 0-143 go
 * through mode 2 (OAM scan, 80 dots), mode 3 (drawing) and mode 0 (HBlank),
 * and lines 144-153 are mode 1 (VBlank) (Pan Docs, "PPU modes").
 *
 * Rung 1 of the phase 4 ladder (docs/ROADMAP.md) is a functional raster
 * with a FIXED-LENGTH MODE 3: 172 dots, the shortest the hardware has (Pan
 * Docs, "Mode 3 length"), and the whole line drawn when mode 3 ends, with
 * the registers as they are at that dot (maintainer's choice, 2026-12-03).
 * The mode 2 scan, the tile addressing and the pixel mixing below are the
 * hardware's; only draw_line()'s loop is a stand-in, which rung 5 replaces
 * with the fetcher and the FIFOs that make mode 3's length vary (M5). The
 * exact dots of the mode, LY and STAT edges are rung 3's and rung 4's.
 */
#include "core.h"

#define LINE_DOTS    456u /* GB_CLOCKS_PER_LINE */
#define VISIBLE_LINES 144u
#define FRAME_LINES  154u /* GB_LINES_PER_FRAME */
#define MODE2_DOTS   80u
#define MODE3_DOTS   172u
#define MODE3_END    (MODE2_DOTS + MODE3_DOTS)

_Static_assert(LINE_DOTS == GB_CLOCKS_PER_LINE, "a line is 456 dots");
_Static_assert(FRAME_LINES == GB_LINES_PER_FRAME, "a frame is 154 lines");
_Static_assert(MODE3_END < LINE_DOTS, "mode 0 follows mode 3 on every line");

/* LCDC bits (Pan Docs, "LCDC"). */
#define LCDC_ON        0x80u
#define LCDC_WIN_MAP   0x40u
#define LCDC_WIN_ON    0x20u
#define LCDC_TILES_8000 0x10u
#define LCDC_BG_MAP    0x08u
#define LCDC_OBJ_TALL  0x04u
#define LCDC_OBJ_ON    0x02u
#define LCDC_BG_ON     0x01u

/* STAT: bits 6-3 select the interrupt conditions, bit 2 reads LYC == LY,
 * bits 1-0 the mode (Pan Docs, "LCD Status Registers"). */
#define STAT_SELECT 0x78u
#define STAT_LYC    0x40u
#define STAT_MODE2  0x20u
#define STAT_MODE1  0x10u
#define STAT_MODE0  0x08u

/* Object attributes, OAM byte 3 (Pan Docs, "OAM"). */
#define OBJ_BEHIND_BG 0x80u
#define OBJ_Y_FLIP    0x40u
#define OBJ_X_FLIP    0x20u
#define OBJ_OBP1      0x10u

#define IF_VBLANK 0x01u
#define IF_STAT   0x02u

/* --- STAT interrupt line (M2) --------------------------------------------- */

static uint8_t lyc_match(const gb_ppu *p)
{
    return p->ly == p->lyc;
}

/* STAT requests an interrupt on the rising edge of one line, the OR of the
 * selected conditions (Pan Docs, "INT $48 - STAT interrupt"; docboy
 * Ppu::update_stat_irq). With the LCD off the line is left as it was, as
 * SameBoy's GB_STAT_update() does. */
static void stat_update(gb_core_t *gb)
{
    gb_ppu *p = &gb->ppu;
    uint8_t line;

    if (!(p->lcdc & LCDC_ON))
        return;
    line = (uint8_t)(((p->stat & STAT_LYC) && lyc_match(p))
                     || ((p->stat & STAT_MODE0) && p->mode == 0u)
                     || ((p->stat & STAT_MODE1) && p->mode == 1u)
                     || ((p->stat & STAT_MODE2) && p->mode == 2u));
    if (line && !p->stat_line)
        gb->iflag = (uint8_t)(gb->iflag | IF_STAT);
    p->stat_line = line;
}

/* --- Mode 2: OAM scan (M4) ------------------------------------------------- */

static uint8_t object_height(const gb_ppu *p)
{
    return (p->lcdc & LCDC_OBJ_TALL) ? 16u : 8u;
}

/* Scans the OAM entries the PPU has read by dot: one entry every 2 dots,
 * selected when LY + 16 falls in [Y, Y + height), at most 10, in OAM
 * order, X not considered (Pan Docs, "OAM", "Selection priority").
 * scan_index is the entry read next, so the 8-byte OAM row the scan is
 * reading is scan_index / 2: the OAM corruption bug needs it (phase 4b,
 * docs/research/phase-4b-notes.md). */
static void scan_oam(gb_core_t *gb, unsigned dot)
{
    gb_ppu *p = &gb->ppu;
    unsigned top = p->ly + 16u;

    while (p->scan_index < 40u && 2u * p->scan_index + 2u <= dot) {
        unsigned y = gb->oam[4u * p->scan_index];

        if (p->object_count < 10u && top >= y
            && top < y + object_height(p))
            p->objects[p->object_count++] = p->scan_index;
        p->scan_index++;
    }
}

/* --- Pixels (M5, M12) ------------------------------------------------------ */

/* Colour number (0-3) of pixel x (0 leftmost) of row y of the tile whose
 * data starts at addr in VRAM: two bytes per row, low bits first, bit 7
 * leftmost (Pan Docs, "Tile Data"). */
static uint8_t tile_pixel(const gb_core_t *gb, uint16_t addr, unsigned y,
                          unsigned x)
{
    unsigned row = (addr - 0x8000u + 2u * y) & 0x1FFFu;
    unsigned bit = 7u - x;

    return (uint8_t)(((gb->vram[row] >> bit) & 1u)
                     | (((gb->vram[row + 1u] >> bit) & 1u) << 1));
}

/* Colour of (x, y) of the 256x256 background or window plane whose map
 * starts at $9800 or $9C00. LCDC.4 set: unsigned tile numbers from $8000;
 * clear: signed ones from $9000 (Pan Docs, "Tile Maps", "LCDC.4"). */
static uint8_t plane_pixel(const gb_core_t *gb, unsigned map_9c00,
                           unsigned x, unsigned y)
{
    unsigned map = (map_9c00 ? 0x1C00u : 0x1800u) + (y / 8u) * 32u + x / 8u;
    unsigned tile = gb->vram[map];
    uint16_t addr;

    if (gb->ppu.lcdc & LCDC_TILES_8000)
        addr = (uint16_t)(0x8000u + tile * 16u);
    else
        addr = (uint16_t)(0x8800u + (tile ^ 0x80u) * 16u);
    return tile_pixel(gb, addr, y % 8u, x % 8u);
}

static uint8_t shade(uint8_t palette, uint8_t colour)
{
    return (uint8_t)((palette >> (2u * colour)) & 3u);
}

/* One drawn line: the stand-in for rung 5's fetcher (see the top). */
static void draw_line(gb_core_t *gb)
{
    gb_ppu *p = &gb->ppu;
    uint8_t bg[GB_SCREEN_WIDTH];
    uint8_t obj[GB_SCREEN_WIDTH]; /* colour, 0 = none */
    uint8_t obj_attr[GB_SCREEN_WIDTH];
    uint8_t order[10];
    unsigned i, j, x;
    int window_x = 0; /* screen x of the window's column 0 */
    int window = 0;

    /* Window (Pan Docs, "Window"): from screen x WX - 7 on, once WY has
     * matched LY in this frame; its line counter advances only on lines
     * where it is drawn. WX >= 166 draws nothing on DMG in this model;
     * WX 0 and 166's quirks are rung 5's (M5). */
    if ((p->lcdc & LCDC_WIN_ON) && p->wy_triggered && p->wx < 166u) {
        window = 1;
        window_x = (int)p->wx - 7;
        p->window_line++;
    }

    for (x = 0; x < GB_SCREEN_WIDTH; x++) {
        if (window && (int)x >= window_x)
            bg[x] = plane_pixel(gb, p->lcdc & LCDC_WIN_MAP,
                                (unsigned)((int)x - window_x), p->window_line);
        else
            bg[x] = plane_pixel(gb, p->lcdc & LCDC_BG_MAP,
                                (x + p->scx) & 0xFFu, (p->ly + p->scy) & 0xFFu);
        obj[x] = 0u;
        obj_attr[x] = 0u;
    }

    /* Objects in drawing priority: smaller X first, then OAM order; an
     * object only fills pixels still transparent, so the first opaque
     * pixel wins (Pan Docs, "Drawing priority"). Insertion sort, stable,
     * over the OAM-ordered selection. */
    for (i = 0; i < p->object_count; i++) {
        uint8_t index = p->objects[i];
        uint8_t ox = gb->oam[4u * index + 1u];

        for (j = i; j > 0u && gb->oam[4u * order[j - 1u] + 1u] > ox; j--)
            order[j] = order[j - 1u];
        order[j] = index;
    }
    for (i = 0; i < p->object_count; i++) {
        const uint8_t *e = &gb->oam[4u * order[i]];
        unsigned height = object_height(p);
        unsigned row = p->ly + 16u - e[0];
        unsigned tile = height == 16u ? (e[2] & 0xFEu) : e[2];
        unsigned col;

        if (e[3] & OBJ_Y_FLIP)
            row = height - 1u - row;
        for (col = 0; col < 8u; col++) {
            int sx = (int)e[1] - 8 + (int)col;
            uint8_t c;

            if (sx < 0 || sx >= (int)GB_SCREEN_WIDTH || obj[sx] != 0u)
                continue;
            c = tile_pixel(gb, (uint16_t)(0x8000u + tile * 16u), row,
                           (e[3] & OBJ_X_FLIP) ? 7u - col : col);
            obj[sx] = c;
            obj_attr[sx] = e[3];
        }
    }

    if (gb->framebuffer == NULL)
        return;
    for (x = 0; x < GB_SCREEN_WIDTH; x++) {
        /* LCDC.0 clear on DMG: background and window are colour 0, and
         * objects always show (Pan Docs, "LCDC.0"; SameBoy
         * render_pixel_if_possible). */
        uint8_t colour = (p->lcdc & LCDC_BG_ON) ? bg[x] : 0u;
        gb_pixel out = shade(p->bgp, colour);

        if (obj[x] != 0u && (p->lcdc & LCDC_OBJ_ON)
            && !((obj_attr[x] & OBJ_BEHIND_BG) && colour != 0u))
            out = shade((obj_attr[x] & OBJ_OBP1) ? p->obp1 : p->obp0, obj[x]);
        gb->framebuffer[p->ly * GB_SCREEN_WIDTH + x] = out;
    }
}

/* --- Line and frame timing (M1, M3) --------------------------------------- */

/* WY is compared with LY once per line, as the line starts; once matched,
 * the window may start on every later line of the frame (Pan Docs,
 * "Window"; SameBoy wy_check). */
static void start_line(gb_core_t *gb)
{
    gb_ppu *p = &gb->ppu;

    p->ly = p->line;
    if (p->line < VISIBLE_LINES) {
        p->mode = 2u;
        p->scan_index = 0u;
        p->object_count = 0u;
        if ((p->lcdc & LCDC_WIN_ON) && p->wy == p->ly)
            p->wy_triggered = 1u;
    } else if (p->line == VISIBLE_LINES) {
        /* VBlank: IF bit 0 and mode 1 together (Pan Docs, "INT $40"). */
        p->mode = 1u;
        gb->iflag = (uint8_t)(gb->iflag | IF_VBLANK);
        p->frame_ended = 1u;
        p->clocks_since_vblank = 0u;
        if (gb->callbacks.vblank != NULL)
            gb->callbacks.vblank(gb->callbacks.user);
    }
    stat_update(gb);
}

static void start_frame(gb_ppu *p)
{
    p->line = 0u;
    p->dot = 0u;
    p->wy_triggered = 0u;
    p->window_line = 0xFFu; /* the first drawn line makes it 0 */
}

/* The dot of the next event of the current line. */
static unsigned next_event(const gb_ppu *p)
{
    if (p->line >= VISIBLE_LINES)
        return LINE_DOTS;
    if (p->dot < MODE2_DOTS)
        return MODE2_DOTS;
    if (p->dot < MODE3_END)
        return MODE3_END;
    return LINE_DOTS;
}

static void event(gb_core_t *gb)
{
    gb_ppu *p = &gb->ppu;

    if (p->dot == MODE2_DOTS && p->line < VISIBLE_LINES) {
        p->mode = 3u;
        stat_update(gb);
    } else if (p->dot == MODE3_END && p->line < VISIBLE_LINES) {
        draw_line(gb);
        p->mode = 0u;
        stat_update(gb);
    } else if (p->dot == LINE_DOTS) {
        p->dot = 0u;
        if (++p->line == FRAME_LINES)
            start_frame(p);
        start_line(gb);
    }
}

void gb_ppu_advance(gb_core_t *gb, unsigned clocks)
{
    gb_ppu *p = &gb->ppu;

    p->clocks_since_vblank += clocks;
    if (!(p->lcdc & LCDC_ON)) {
        /* No VBlank with the LCD off: a frame ends when one frame's
         * clocks have passed since the last one, as SameBoy's artificial
         * VBlank does (cycles_since_vblank_callback, display.c:1595). */
        if (p->clocks_since_vblank >= GB_CLOCKS_PER_FRAME) {
            p->clocks_since_vblank -= GB_CLOCKS_PER_FRAME;
            p->frame_ended = 1u;
        }
        return;
    }
    while (clocks > 0u) {
        unsigned target = next_event(p);
        unsigned step = target - p->dot;

        if (step > clocks)
            step = clocks;
        p->dot = (uint16_t)(p->dot + step);
        clocks -= step;
        if (p->mode == 2u)
            scan_oam(gb, p->dot);
        if (p->dot == target)
            event(gb);
    }
}

/* --- CPU access to VRAM and OAM (M7) -------------------------------------- */

/* The scan reads entry 37 by this dot of mode 2 (2 dots per entry). */
#define SCAN_ENTRY_37_READ (2u * 38u)

/* The PPU locks the CPU out of the memory it reads: OAM while it scans it
 * and while it fetches objects, VRAM while it fetches tiles (Pan Docs,
 * "Accessing VRAM and OAM"). The locks are not STAT's mode: SameBoy keeps
 * a read and a write lock per memory and moves them around the mode edges
 * on DMG (GB_display_run, display.c:1767-1834 and 2091-2107):
 *   - OAM reads lock one dot before mode 2, on lines that scan OAM;
 *   - mode 2 locks OAM writes until the scan has read entry 37, when they
 *     unlock and VRAM reads lock, 4 dots before mode 3;
 *   - mode 3 locks both memories, and both unlock as STAT reads mode 0.
 * With the LCD off nothing is locked (M9). The first line after the LCD
 * is turned on locks differently (display.c:1674-1712): rung 4's. */
unsigned gb_ppu_locks(const gb_core_t *gb)
{
    const gb_ppu *p = &gb->ppu;

    if (!(p->lcdc & LCDC_ON))
        return 0u;
    if (p->mode == 3u)
        return GB_LOCK_OAM_READ | GB_LOCK_OAM_WRITE | GB_LOCK_VRAM_READ
               | GB_LOCK_VRAM_WRITE;
    if (p->mode == 2u)
        return p->dot < SCAN_ENTRY_37_READ
                   ? GB_LOCK_OAM_READ | GB_LOCK_OAM_WRITE
                   : GB_LOCK_OAM_READ | GB_LOCK_VRAM_READ;
    if (p->dot == LINE_DOTS - 1u
        && (p->line < VISIBLE_LINES - 1u || p->line == FRAME_LINES - 1u))
        return GB_LOCK_OAM_READ;
    return 0u;
}

/* --- Registers and lifecycle ----------------------------------------------- */

/* The post-boot state of the registers the DMG boot ROM leaves (Pan Docs,
 * "Power Up Sequence"; tests/sameboy-compare/post-boot-dmg-*.txt): LCDC
 * $91, BGP $FC, the rest 0, except OBP0 and OBP1, which the boot ROM does
 * not write and SameBoy powers on at $FF ("not deterministic, but ... the
 * most common", gb.c:1781-1783; phase-4.md, D9). The PPU's position at
 * $0100 is D9's (the boot ROM change of D11); until then it starts at the
 * first dot of a frame. */
void gb_ppu_reset(gb_core_t *gb)
{
    gb_ppu *p = &gb->ppu;

    p->lcdc = 0x91u;
    p->stat = 0x00u;
    p->scy = 0x00u;
    p->scx = 0x00u;
    p->lyc = 0x00u;
    p->bgp = 0xFCu;
    p->obp0 = 0xFFu;
    p->obp1 = 0xFFu;
    p->wy = 0x00u;
    p->wx = 0x00u;
    p->stat_line = 0u;
    p->frame_ended = 0u;
    p->clocks_since_vblank = 0u;
    start_frame(p);
    start_line(gb);
}

uint8_t gb_ppu_read(const gb_core_t *gb, uint8_t reg)
{
    const gb_ppu *p = &gb->ppu;

    switch (reg) {
    case 0x40: return p->lcdc;
    case 0x41: /* bit 7 reads 1 */
        return (uint8_t)(0x80u | p->stat | (lyc_match(p) << 2) | p->mode);
    case 0x42: return p->scy;
    case 0x43: return p->scx;
    case 0x44: return p->ly;
    case 0x45: return p->lyc;
    case 0x47: return p->bgp;
    case 0x48: return p->obp0;
    case 0x49: return p->obp1;
    case 0x4A: return p->wy;
    case 0x4B: return p->wx;
    default: return 0xFFu;
    }
}

/* LCDC.7 is a power switch (M9): off, LY reads 0 and STAT mode 0; on, the
 * PPU restarts from the first dot of a frame. The first line's own timing
 * and the hidden first frame are rung 4's. */
static void write_lcdc(gb_core_t *gb, uint8_t value)
{
    gb_ppu *p = &gb->ppu;
    uint8_t was_on = p->lcdc & LCDC_ON;

    p->lcdc = value;
    if (was_on && !(value & LCDC_ON)) {
        start_frame(p);
        p->ly = 0u;
        p->mode = 0u;
    } else if (!was_on && (value & LCDC_ON)) {
        start_frame(p);
        start_line(gb);
    }
}

void gb_ppu_write(gb_core_t *gb, uint8_t reg, uint8_t value)
{
    gb_ppu *p = &gb->ppu;

    switch (reg) {
    case 0x40: write_lcdc(gb, value); break;
    case 0x41:
        p->stat = (uint8_t)(value & STAT_SELECT);
        stat_update(gb);
        break;
    case 0x42: p->scy = value; break;
    case 0x43: p->scx = value; break;
    case 0x45:
        p->lyc = value;
        stat_update(gb);
        break;
    case 0x47: p->bgp = value; break;
    case 0x48: p->obp0 = value; break;
    case 0x49: p->obp1 = value; break;
    case 0x4A: p->wy = value; break;
    case 0x4B: p->wx = value; break;
    default: break; /* LY is read-only; DMA ($FF46) is rung 6's */
    }
}
