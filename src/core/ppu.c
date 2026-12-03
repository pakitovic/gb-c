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
 * with the fetcher and the FIFOs that make mode 3's length vary (M5).
 *
 * Rung 3 places every edge of LY, STAT, the LY comparator and the STAT
 * interrupt line at SameBoy's dot for a DMG (GB_display_run,
 * display.c:1757-1860 and 2088-2240, measured dot by dot at commit
 * ea667ad7; phase-4.md, M1, M2). Dot 0 of a line is where SameBoy's line
 * starts, the dot from which a CPU access sees its first event, so on a
 * visible line LY changes at dot 3 and STAT reads mode 2 from dot 4 to
 * dot 83: SameBoy's own note says STAT's mode bits are "late" by 4
 * T-cycles against the 80-dot mode 2 of Pan Docs (display.c:1529). The
 * first line after turning the LCD on is placed the same way (DOT_LCD_ON);
 * where the LCDC write lands inside its M-cycle is rung 4's.
 */
#include "core.h"

#include <string.h>

#define LINE_DOTS    456u /* GB_CLOCKS_PER_LINE */
#define VISIBLE_LINES 144u
#define FRAME_LINES  154u /* GB_LINES_PER_FRAME */
#define MODE2_DOTS   80u
#define MODE3_DOTS   172u

/* The dots of a visible line (display.c:1757-1860, 2088-2140). */
#define DOT_LY        3u  /* LY changes; the mode 2 interrupt, but line 0 */
#define DOT_MODE2     4u  /* STAT reads mode 2; the scan starts */
#define DOT_MODE3     (DOT_MODE2 + MODE2_DOTS)
#define MODE3_END     (DOT_MODE3 + MODE3_DOTS)
#define DOT_MODE0_IRQ (MODE3_END + 1u) /* the mode 0 interrupt */
#define DOT_NEXT_OAM  (LINE_DOTS - 2u) /* the mode 2 condition, line 143 not */

/* The first line after the LCD is turned on starts 6 dots in, scans no
 * OAM, so STAT reads mode 0 until mode 3, which starts 2 dots later than
 * on other lines (SameBoy GB_display_run, display.c:1663-1712, measured
 * from the LCDC write at commit ea667ad7; phase-4.md, M9). The write's own
 * place inside its M-cycle is rung 4's. */
#define DOT_LCD_ON        6u
#define DOT_FIRST_OAM_W   (DOT_MODE3)
#define DOT_FIRST_MODE3   (DOT_MODE3 + 2u)
#define FIRST_MODE3_END   (DOT_FIRST_MODE3 + MODE3_DOTS)

/* The dots of lines 144-153 (display.c:2144-2238). */
#define DOT_VBLANK_LY     2u
#define DOT_VBLANK_CMP    4u
#define DOT_VBLANK        5u  /* line 144: mode 1, the VBlank interrupt */
#define DOT_153_LY_0      6u  /* line 153: LY reads 0 */
#define DOT_153_CMP_GAP   8u
#define DOT_153_CMP_0     12u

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

/* gb_ppu.irq_mode: the mode the STAT interrupt logic sees, SameBoy's
 * mode_for_interrupt; NONE in modes 3 and during most of mode 2. */
#define PPU_IRQ_MODE0 0u
#define PPU_IRQ_MODE1 1u
#define PPU_IRQ_MODE2 2u
#define PPU_IRQ_NONE  3u

/* --- STAT interrupt line (M1, M2) ----------------------------------------- */

/* STAT requests an interrupt on the rising edge of one line, the OR of the
 * selected conditions (Pan Docs, "INT $48 - STAT interrupt"; docboy
 * Ppu::update_stat_irq), evaluated as SameBoy's GB_STAT_update() does on
 * a DMG (display.c:523-560):
 *   - the comparator sets STAT bit 2 and the LYC half of the line when it
 *     sees LY == LYC; while it sees no value, bit 2 reads 0 and the LYC
 *     half keeps its level, so a gap never makes a new request;
 *   - the mode half is the select bit of irq_mode, which is not STAT's
 *     mode: the mode 2 condition only lasts until the scan starts (docboy
 *     raise_stat_irq), and modes 0 and 2 are seen one dot apart from STAT.
 * With the LCD off nothing is evaluated, so STAT bit 2 keeps its value
 * (Mooneye stat_lyc_onoff). */
static void stat_update(gb_core_t *gb)
{
    gb_ppu *p = &gb->ppu;
    uint8_t line;

    if (!(p->lcdc & LCDC_ON))
        return;
    if (p->ly_cmp_valid)
        p->lyc_line = (uint8_t)(p->ly_cmp == p->lyc);
    p->lyc_flag = (uint8_t)(p->ly_cmp_valid && p->lyc_line);
    line = (uint8_t)(((p->stat & STAT_LYC) && p->lyc_line)
                     || ((p->stat & STAT_MODE0)
                         && p->irq_mode == PPU_IRQ_MODE0)
                     || ((p->stat & STAT_MODE1)
                         && p->irq_mode == PPU_IRQ_MODE1)
                     || ((p->stat & STAT_MODE2)
                         && p->irq_mode == PPU_IRQ_MODE2));
    if (line && !p->stat_line)
        gb->iflag = (uint8_t)(gb->iflag | IF_STAT);
    p->stat_line = line;
}

/* The comparator sees value, or no value (valid = 0). */
static void compare_ly(gb_core_t *gb, uint8_t value, uint8_t valid)
{
    gb->ppu.ly_cmp = value;
    gb->ppu.ly_cmp_valid = valid;
    stat_update(gb);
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
 * reading is scan_index / 2: the OAM corruption bug needs it (phase 5,
 * docs/research/phase-5-notes.md). */
static void scan_oam(gb_core_t *gb, unsigned dot)
{
    gb_ppu *p = &gb->ppu;
    unsigned top = p->ly + 16u;

    while (p->scan_index < 40u
           && DOT_MODE2 + 2u * p->scan_index + 2u <= dot) {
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

/* A frame boundary for the frontend (gb.h): the vblank callback, and
 * gb_run_frame() returns. A frame the panel does not show is handed over
 * blank, shade 0, as SameBoy fills its screen with white when the LCD is
 * off or was just turned on (GB_display_vblank, display.c:221-247). */
static void end_frame(gb_core_t *gb, int blank)
{
    gb_ppu *p = &gb->ppu;

    if (blank && gb->framebuffer != NULL)
        memset(gb->framebuffer, 0,
               (size_t)GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT
                   * sizeof gb->framebuffer[0]);
    p->frame_ended = 1u;
    p->clocks_since_vblank = 0u;
    if (gb->callbacks.vblank != NULL)
        gb->callbacks.vblank(gb->callbacks.user);
}

/* --- Line and frame timing (M1, M3) --------------------------------------- */

/* The dots at which something happens on each kind of line, in order; the
 * last one ends the line. */
static const uint16_t visible_events[] = {
    DOT_LY, DOT_MODE2, DOT_MODE3, MODE3_END, DOT_MODE0_IRQ, DOT_NEXT_OAM,
    LINE_DOTS};
static const uint16_t first_line_events[] = {
    DOT_FIRST_MODE3, FIRST_MODE3_END, FIRST_MODE3_END + 1u, DOT_NEXT_OAM,
    LINE_DOTS};
static const uint16_t vblank_events[] = {
    DOT_VBLANK_LY, DOT_VBLANK_CMP, DOT_VBLANK, LINE_DOTS};
static const uint16_t last_line_events[] = {
    DOT_VBLANK_LY, DOT_153_LY_0, DOT_153_CMP_GAP, DOT_153_CMP_0, LINE_DOTS};

/* The dot of the next event of the current line. */
static unsigned next_event(const gb_ppu *p)
{
    const uint16_t *e = p->first_line ? first_line_events
                        : p->line < VISIBLE_LINES ? visible_events
                        : p->line < FRAME_LINES - 1u ? vblank_events
                                                      : last_line_events;

    while (*e <= p->dot)
        e++;
    return *e;
}

static void start_frame(gb_ppu *p)
{
    p->line = 0u;
    p->wy_triggered = 0u;
    p->window_line = 0xFFu; /* the first drawn line makes it 0 */
}

/* Dot 0 of a line. On lines 144-153 the comparator loses its value at
 * once (display.c:2144-2147, 2214-2219); on a visible line nothing is
 * seen before LY changes. */
static void start_line(gb_core_t *gb)
{
    gb_ppu *p = &gb->ppu;

    p->dot = 0u;
    p->first_line = 0u;
    if (++p->line == FRAME_LINES)
        start_frame(p);
    if (p->line >= VISIBLE_LINES)
        compare_ly(gb, 0u, 0u);
}

/* A visible line (display.c:1757-1836, 2088-2140). */
static void visible_event(gb_core_t *gb)
{
    gb_ppu *p = &gb->ppu;

    switch (p->dot) {
    case DOT_LY:
        /* LY changes one dot before STAT reads mode 2, and the mode 2
         * condition rises with it, "1 T-cycle before STAT actually
         * changes, except on line 0" (display.c:1773-1787). The
         * comparator has no value until the next dot, but on line 0,
         * whose LY was already 0 on line 153. Coming from VBlank, STAT
         * reads mode 0 for this dot. */
        p->ly = p->line;
        p->mode = 0u;
        if (p->line != 0u) {
            p->irq_mode = PPU_IRQ_MODE2;
            p->ly_cmp_valid = 0u;
        }
        stat_update(gb);
        break;
    case DOT_MODE2:
        /* The scan starts; the mode 2 condition is seen once more and
         * then dropped for the rest of the scan (display.c:1790-1800). */
        p->mode = 2u;
        p->scan_index = 0u;
        p->object_count = 0u;
        if ((p->lcdc & LCDC_WIN_ON) && p->wy == p->line)
            p->wy_triggered = 1u;
        p->irq_mode = PPU_IRQ_MODE2;
        compare_ly(gb, p->line, 1u);
        p->irq_mode = PPU_IRQ_NONE;
        stat_update(gb);
        break;
    case DOT_MODE3:
        p->mode = 3u;
        stat_update(gb);
        break;
    case MODE3_END:
        /* STAT reads mode 0 a dot before the mode 0 condition rises
         * (display.c:2088-2108). */
        draw_line(gb);
        p->mode = 0u;
        break;
    case DOT_MODE0_IRQ:
        p->irq_mode = PPU_IRQ_MODE0;
        stat_update(gb);
        break;
    case DOT_NEXT_OAM:
        /* The next line's mode 2 condition is set here but only seen
         * when something evaluates the line, a STAT or LYC write until
         * LY changes; line 143 is followed by VBlank (display.c:2134). */
        if (p->line != VISIBLE_LINES - 1u)
            p->irq_mode = PPU_IRQ_MODE2;
        break;
    default:
        start_line(gb);
        break;
    }
}

/* The first line after turning the LCD on (see DOT_LCD_ON). */
static void first_line_event(gb_core_t *gb)
{
    gb_ppu *p = &gb->ppu;

    switch (p->dot) {
    case DOT_FIRST_MODE3:
        p->mode = 3u;
        stat_update(gb);
        break;
    case FIRST_MODE3_END:
        draw_line(gb);
        p->mode = 0u;
        break;
    case FIRST_MODE3_END + 1u:
        p->irq_mode = PPU_IRQ_MODE0;
        stat_update(gb);
        break;
    case DOT_NEXT_OAM:
        p->irq_mode = PPU_IRQ_MODE2;
        break;
    default:
        start_line(gb);
        break;
    }
}

/* Lines 144-153 (display.c:2144-2238). */
static void vblank_event(gb_core_t *gb)
{
    gb_ppu *p = &gb->ppu;

    switch (p->dot) {
    case DOT_VBLANK_LY: /* line 153 too */
        p->ly = p->line;
        /* Entering line 144, the mode 2 select bit requests the STAT
         * interrupt if the line is low, as the OAM scan would
         * (display.c:2149-2151; Mooneye vblank_stat_intr-GS). */
        if (p->line == VISIBLE_LINES && !p->stat_line
            && (p->stat & STAT_MODE2))
            gb->iflag = (uint8_t)(gb->iflag | IF_STAT);
        break;
    case DOT_VBLANK_CMP:
        compare_ly(gb, p->line, 1u);
        break;
    case DOT_VBLANK:
        if (p->line != VISIBLE_LINES)
            break;
        /* VBlank: IF bit 0 and mode 1 together (Pan Docs, "INT $40"),
         * and the mode 2 select bit again (display.c:2162-2172). */
        p->mode = 1u;
        gb->iflag = (uint8_t)(gb->iflag | IF_VBLANK);
        if (!p->stat_line && (p->stat & STAT_MODE2))
            gb->iflag = (uint8_t)(gb->iflag | IF_STAT);
        p->irq_mode = PPU_IRQ_MODE1;
        stat_update(gb);
        end_frame(gb, p->frame_hidden);
        p->frame_hidden = 0u;
        break;
    case DOT_153_LY_0:
        /* Line 153: LY reads 0 while the comparator sees 153 for two
         * dots, then nothing, then 0 (Pan Docs, "Line 153";
         * display.c:2214-2238). */
        p->ly = 0u;
        compare_ly(gb, p->line, 1u);
        break;
    case DOT_153_CMP_GAP:
        compare_ly(gb, 0u, 0u);
        break;
    case DOT_153_CMP_0:
        compare_ly(gb, 0u, 1u);
        break;
    default:
        start_line(gb);
        break;
    }
}

void gb_ppu_advance(gb_core_t *gb, unsigned clocks)
{
    gb_ppu *p = &gb->ppu;

    p->clocks_since_vblank += clocks;
    if (!(p->lcdc & LCDC_ON)) {
        /* No VBlank with the LCD off: a blank frame ends when one frame's
         * clocks have passed since the last one, as SameBoy's artificial
         * VBlank does (cycles_since_vblank_callback, display.c:1595,
         * 1648-1655). */
        if (p->clocks_since_vblank >= GB_CLOCKS_PER_FRAME) {
            uint32_t late = p->clocks_since_vblank - GB_CLOCKS_PER_FRAME;

            end_frame(gb, 1);
            p->clocks_since_vblank = late;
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
        if (p->dot != target)
            continue;
        if (p->first_line)
            first_line_event(gb);
        else if (p->line < VISIBLE_LINES)
            visible_event(gb);
        else
            vblank_event(gb);
    }
}

/* --- CPU access to VRAM and OAM (M7) -------------------------------------- */

/* The scan reads entry 37 by this dot of mode 2 (2 dots per entry). */
#define SCAN_ENTRY_37_READ (DOT_MODE2 + 2u * 38u)

/* The PPU locks the CPU out of the memory it reads: OAM while it scans it
 * and while it fetches objects, VRAM while it fetches tiles (Pan Docs,
 * "Accessing VRAM and OAM"). The locks are not STAT's mode: SameBoy keeps
 * a read and a write lock per memory and moves them around the mode edges
 * on DMG (GB_display_run, display.c:1767-1834 and 2091-2107):
 *   - OAM reads lock one dot before mode 2, as LY changes, on lines that
 *     scan OAM;
 *   - mode 2 locks OAM writes until the scan has read entry 37, when they
 *     unlock and VRAM reads lock, 4 dots before mode 3;
 *   - mode 3 locks both memories, and both unlock as STAT reads mode 0.
 * With the LCD off nothing is locked (M9). The first line after the LCD
 * is turned on scans no OAM and only locks OAM writes for the 2 dots
 * before its mode 3 (display.c:1682-1700). */
unsigned gb_ppu_locks(const gb_core_t *gb)
{
    const gb_ppu *p = &gb->ppu;

    if (!(p->lcdc & LCDC_ON))
        return 0u;
    if (p->first_line && p->mode != 3u)
        return p->dot >= DOT_FIRST_OAM_W && p->dot < DOT_FIRST_MODE3
                   ? GB_LOCK_OAM_WRITE : 0u;
    if (p->mode == 3u)
        return GB_LOCK_OAM_READ | GB_LOCK_OAM_WRITE | GB_LOCK_VRAM_READ
               | GB_LOCK_VRAM_WRITE;
    if (p->mode == 2u)
        return p->dot < SCAN_ENTRY_37_READ
                   ? GB_LOCK_OAM_READ | GB_LOCK_OAM_WRITE
                   : GB_LOCK_OAM_READ | GB_LOCK_VRAM_READ;
    if (p->line < VISIBLE_LINES && p->dot == DOT_LY)
        return GB_LOCK_OAM_READ;
    return 0u;
}

/* --- Registers and lifecycle ----------------------------------------------- */

/* The post-boot state of the registers the DMG boot ROM leaves (Pan Docs,
 * "Power Up Sequence"; tests/sameboy-compare/post-boot-dmg-*.txt): LCDC
 * $91, BGP $FC, the rest 0, except OBP0 and OBP1, which the boot ROM does
 * not write and SameBoy powers on at $FF ("not deterministic, but ... the
 * most common", gb.c:1781-1783; phase-4.md, D9).
 *
 * The position is SameBoy's at the $0100 opcode fetch after the official
 * DMG boot ROM, measured at commit ea667ad7: line 153, 53 dots before line
 * 0 starts, so dot 403, past the dots where LY turns 0 and the comparator
 * sees 0 (phase-4.md, D9: the position, needed by rung 3's timing tests
 * because it sets the dot at which every CPU M-cycle starts). It is guarded
 * by test_boot_handoff: gb-c running the boot ROM itself, which
 * sameboy-compare checks against SameBoy from $0000, reaches $0100 at
 * exactly this position. The boot ROM leaves STAT's selects
 * clear, so the interrupt line is low, and LYC = 0 matches. */
#define POST_BOOT_LINE (FRAME_LINES - 1u)
#define POST_BOOT_DOT  (LINE_DOTS - 53u)

/* At power-on every register is 0, so the LCD is off, but OBP0 and OBP1,
 * $FF as after the boot ROM; SameBoy clears its whole state
 * (GB_reset_internal, gb.c:1716) and sets those two (gb.c:1781-1783).
 * With the LCD off the PPU sits at line 0, dot 0, as GB_lcd_off() leaves
 * it, until the boot ROM turns it on (M9, M11). */
static void power_on(gb_ppu *p)
{
    memset(p, 0, sizeof *p);
    p->obp0 = 0xFFu;
    p->obp1 = 0xFFu;
    p->ly_cmp_valid = 1u;
    p->irq_mode = PPU_IRQ_NONE;
    p->window_line = 0xFFu;
}

void gb_ppu_reset(gb_core_t *gb, int power_on_state)
{
    gb_ppu *p = &gb->ppu;

    if (power_on_state) {
        power_on(p);
        return;
    }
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
    p->frame_ended = 0u;
    p->clocks_since_vblank = 0u;
    p->first_line = 0u;
    p->frame_hidden = 0u;
    p->line = POST_BOOT_LINE;
    p->dot = POST_BOOT_DOT;
    p->ly = 0u;
    p->mode = 1u;
    p->irq_mode = PPU_IRQ_MODE1;
    p->ly_cmp = 0u;
    p->ly_cmp_valid = 1u;
    p->stat_line = 0u;
    p->wy_triggered = 0u;
    p->window_line = 0xFFu;
    stat_update(gb);
}

uint8_t gb_ppu_read(const gb_core_t *gb, uint8_t reg)
{
    const gb_ppu *p = &gb->ppu;

    switch (reg) {
    case 0x40: return p->lcdc;
    case 0x41: /* bit 7 reads 1 */
        return (uint8_t)(0x80u | p->stat | (p->lyc_flag << 2) | p->mode);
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

/* LCDC.7 is a power switch (M9; SameBoy GB_lcd_off, display.c:562-592):
 * off, LY reads 0 and STAT mode 0, and the comparator is left seeing 0
 * but not evaluated, so STAT bit 2 keeps its value until the LCD is on
 * again (Mooneye stat_lyc_onoff). On, the PPU restarts on line 0, on its
 * special first line (DOT_LCD_ON), and the comparator is evaluated at
 * once (display.c:1663-1680). The frame it starts is not shown (M9;
 * frame_skip_state, memory.c:1530-1535), and if more than 10 lines' clocks
 * have passed since the last frame boundary, one ends here first, so
 * frames never come further apart than one LCD frame ("Trigger a vblank
 * here so we don't exceed LCDC_PERIOD", memory.c:1519-1524). */
static void write_lcdc(gb_core_t *gb, uint8_t value)
{
    gb_ppu *p = &gb->ppu;
    uint8_t was_on = p->lcdc & LCDC_ON;

    p->lcdc = value;
    if (was_on == (value & LCDC_ON))
        return;
    start_frame(p);
    p->dot = 0u;
    p->ly = 0u;
    p->mode = 0u;
    p->ly_cmp = 0u;
    p->ly_cmp_valid = 1u;
    if (value & LCDC_ON) {
        if (p->clocks_since_vblank > 10u * LINE_DOTS)
            end_frame(gb, 1);
        p->frame_hidden = 1u;
        p->dot = DOT_LCD_ON;
        p->first_line = 1u;
        p->irq_mode = PPU_IRQ_NONE;
        stat_update(gb);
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
