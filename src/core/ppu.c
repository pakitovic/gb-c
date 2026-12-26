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
 * Mode 3 (rung 5, M5) runs dot by dot inside the block: a background
 * fetcher fills the BG FIFO, one pixel leaves it per dot, the first
 * SCX % 8 of them thrown away, and mode 3 ends when the 160th pixel has
 * left, so its length is the pipeline's, never a constant (Pan Docs,
 * "Pixel FIFO", "Mode 3 length"; SameBoy GB_display_run, display.c:
 * 1845-2044). Registers are read when the hardware reads them: SCX and SCY
 * by the fetcher, BGP and LCDC.0 as the pixel leaves. The window is a
 * transition of the same fetcher onto the window map, which empties the
 * FIFO and so costs dots (rung 5, second change). An object pauses the
 * pipeline while its row is fetched into the OBJ FIFO, which leaves one
 * pixel with every background pixel (rung 5, third change).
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

#define LINE_DOTS     456u /* GB_CLOCKS_PER_LINE */
#define VISIBLE_LINES 144u
#define FRAME_LINES   154u /* GB_LINES_PER_FRAME */
#define MODE2_DOTS    80u

/* The dots of a visible line (display.c:1757-1860, 2088-2140). */
#define DOT_LY        3u /* LY changes; the mode 2 interrupt, but line 0 */
#define DOT_MODE2     4u /* STAT reads mode 2; the scan starts */
#define DOT_MODE3     (DOT_MODE2 + MODE2_DOTS)
/* The DMG-C's comparator sees the line a dot after the scan starts, 2
 * dots after the mode 2 condition rises, and that condition holds until
 * it does; not on line 0 (dmg_c_late_lyc; docs/research/dmg-revisions.md,
 * 10). */
#define DOT_DMG_C_LYC (DOT_MODE2 + 1u)

/* The fetch starts 5 dots after STAT reads mode 3 (display.c:1838-1845),
 * with the FIFO holding 8 pixels of junk that are thrown away (display.c:
 * 1848-1851); with nothing else to wait for, the 160th pixel leaves 167 +
 * SCX % 8 dots later (mode3_batching_length, display.c:1492-1493), so
 * STAT reads mode 0 from dot 256 + SCX % 8. */
#define FIFO_DELAY 5u
#define DOT_FIFO   (DOT_MODE3 + FIFO_DELAY)

/* The first line after the LCD is turned on starts 6 dots in, scans no
 * OAM, so STAT reads mode 0 until mode 3, which starts 2 dots later than
 * on other lines (SameBoy GB_display_run, display.c:1663-1712, measured
 * from the LCDC write at commit ea667ad7; phase-4.md, M9). The write's own
 * place inside its M-cycle is rung 4's. A CGB's line starts a dot further
 * in: it skips the dot a DMG waits before anything else (`if
 * (!GB_is_cgb(gb)) GB_SLEEP(gb, display, 23, 1)`, display.c:1660-1662;
 * write_lcdc). */
/* From mode 3's last dot to an HBlank VRAM DMA's block: STAT reads mode
 * 0 a dot later, and the block starts 2 after that (display.c:2100-2117). */
#define HDMA_DOTS       3u
#define DOT_LCD_ON      6u
#define DOT_FIRST_OAM_W (DOT_MODE3)
#define DOT_FIRST_MODE3 (DOT_MODE3 + 2u)
/* display.c:1704-1712 */
#define DOT_FIRST_FIFO  (DOT_FIRST_MODE3 + FIFO_DELAY)

/* The dots of lines 144-153 (display.c:2144-2238). */
#define DOT_VBLANK_LY   2u
#define DOT_VBLANK_CMP  4u
#define DOT_VBLANK      5u /* line 144: mode 1, the VBlank interrupt */
#define DOT_153_LY_0    6u /* line 153: LY reads 0 */
#define DOT_153_CMP_GAP 8u
#define DOT_153_CMP_0   12u

_Static_assert(LINE_DOTS == GB_CLOCKS_PER_LINE, "a line is 456 dots");
_Static_assert(FRAME_LINES == GB_LINES_PER_FRAME, "a frame is 154 lines");
/* Mode 3 ends, at the latest, 167 + 7 dots after the fetch starts with
 * only the background fetched; each window start costs at most 8 more
 * (the FIFO emptied, a fetch of 6 dots, WX = 0's extra dot) and each of
 * the 10 objects at most 11 (a wait of up to 5 dots for the background
 * fetcher, then 6); mode 0 must follow on every line. */
_Static_assert(DOT_FIRST_FIFO + 167u + 7u + 8u + 10u * 11u + 1u < LINE_DOTS,
               "mode 0 follows mode 3 on every line");

/* LCDC bits (Pan Docs, "LCDC"). */
#define LCDC_ON         0x80u
#define LCDC_WIN_MAP    0x40u
#define LCDC_WIN_ON     0x20u
#define LCDC_TILES_8000 0x10u
#define LCDC_BG_MAP     0x08u
#define LCDC_OBJ_TALL   0x04u
#define LCDC_OBJ_ON     0x02u
#define LCDC_BG_ON      0x01u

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
#define OBJ_BANK      0x08u /* CGB mode */
#define OBJ_PALETTE   0x07u /* CGB mode */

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
    /* While the comparator sees no line a CGB-D and E, and any CGB in
     * double speed, keep bit 2; the DMG and the CGB-C's family clear it
     * (display.c:532). */
    if (p->ly_cmp_valid || !(gb_is_cgb_d_up(gb) || gb->cgb.double_speed))
        p->lyc_flag = (uint8_t)(p->ly_cmp_valid && p->lyc_line);
    line =
        (uint8_t)(((p->stat & STAT_LYC) && p->lyc_line)
                  || ((p->stat & STAT_MODE0) && p->irq_mode == PPU_IRQ_MODE0)
                  || ((p->stat & STAT_MODE1) && p->irq_mode == PPU_IRQ_MODE1)
                  || ((p->stat & STAT_MODE2) && p->irq_mode == PPU_IRQ_MODE2));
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

/* --- Mode 2: OAM scan (M4) ------------------------------------------------ */

static uint8_t object_height(const gb_ppu *p)
{
    return (p->lcdc & LCDC_OBJ_TALL) ? 16u : 8u;
}

/* An MGB whose CPU is halted while the OAM DMA copies a byte (dest
 * 1-$9F): HALT stops the transfer's clock inside the copy, and the PPU
 * reads, on both bytes of the word being written, what is stored ORed
 * with the byte the transfer brings, the even byte's two low bits clear.
 * Nothing is written: the copy ends when the CPU wakes. Mooneye
 * madness/mgb_oam_dma_halt_sprites, verified on an MGB, gives both
 * formulas and its picture shows them; the mask is as observed. vibeEmu
 * models it so (mmu.rs, set_dma_halted, at ecee9df); SameBoy's MGB reads
 * the stored word (docs/research/dmg-revisions.md, "The MGB's OAM DMA
 * held by HALT"). Only HALT is asked: an MGB's PPU does not run in STOP
 * mode (gb_ppu_advance). */
static int dma_held(const gb_core_t *gb)
{
    return gb->model == GB_MODEL_MGB && gb->cpu.halted && gb->dma.dest != 0u
           && gb->dma.dest < 0xA0u;
}

static uint8_t dma_held_read(const gb_core_t *gb, unsigned addr)
{
    uint8_t value = gb->oam[(gb->dma.dest & 0xFEu) | (addr & 1u)];

    value |= gb_dma_next_byte(gb);
    return (addr & 1u) ? value : (uint8_t)(value & 0xFCu);
}

/* The PPU's OAM read (SameBoy oam_read, display.c:595-609): while the DMA
 * copies a byte (dest 1-$9F), the PPU reads the word the DMA is writing,
 * (dest & ~1) | (addr & 1), not its own (Pan Docs, "OAM DMA Transfer";
 * docboy's oam.write_request, citing Ashiepaws strikethrough). SameBoy
 * leaves the transfer's first and last M-cycles reading OAM ("TODO: what
 * happens in the last and first M cycles?"). A halted MGB reads that
 * word mixed with the byte the DMA brings (dma_held). */
static uint8_t oam_read(const gb_core_t *gb, unsigned addr)
{
    uint8_t dest = gb->dma.dest;

    if ((gb->ppu.stop_blocked & GB_LOCK_OAM_READ) && gb->cpu.stopped)
        return 0xFFu; /* gb_ppu_stop */

    if (dma_held(gb))
        return dma_held_read(gb, addr);
    if (dest > 0u && dest < 0xA0u)
        return gb->oam[(dest & 0xFEu) | (addr & 1u)];
    return gb->oam[addr];
}

static int cpu_halted(const gb_core_t *gb)
{
    return gb->cpu.halted || gb->cpu.stopped;
}

/* Scans the OAM entries the PPU has read by dot: one entry every 2 dots,
 * selected when LY + 16 falls in [Y, Y + height), at most 10, in OAM
 * order, X not considered (Pan Docs, "OAM", "Selection priority").
 * The scan keeps the Y and X it read, and inserts the object in front of
 * those with an X no greater, so the last one is the next to fetch:
 * smallest X, and on equal X earliest in OAM (SameBoy
 * add_object_from_index, display.c:611-651). scan_index is the entry
 * read next; the OAM row the corruption bug needs is one ahead of the
 * entries read (gb_ppu_oam_row(); phase 5, docs/research/phase-5.md,
 * M2, D2).
 * With an OAM DMA active (M10), as SameBoy does (display.c:613-628):
 *   - with the CPU running, the scan does not read OAM: its Y and X
 *     buses keep what they last read, and every entry is compared with
 *     those, so one object can be selected over and over. Pan Docs ("OAM
 *     DMA Transfer") says no object is selected; the dossier records the
 *     disagreement;
 *   - with the CPU halted, the transfer frozen, the scan reads OAM
 *     through oam_read() but selects nothing. SameBoy calls this unit
 *     specific on DMG (some read $FF, some corrupt) and selects nothing
 *     (maintainer's decision, 2026-12-04). The CGB-E selects as usual,
 *     from the words oam_read() gives; every model before it selects
 *     nothing, the CGB-D since step 16 (display.c:621-629;
 *     docs/research/phase-15.md, "CGB-E alone", step 9), but the MGB,
 *     which selects from the bus HALT holds (dma_held). */
static void scan_oam(gb_core_t *gb, unsigned dot)
{
    gb_ppu *p = &gb->ppu;
    unsigned top = p->ly + 16u;
    int dma = gb_dma_active(gb);
    int halted = cpu_halted(gb);
    int frozen = dma && halted && !gb_is_cgb_e_up(gb) && !dma_held(gb);
    unsigned late = gb_is_cgb(gb) ? 0u : 2u;

    while (p->scan_index < 40u
           && DOT_MODE2 + 2u * p->scan_index + late <= dot) {
        uint8_t y, x;

        if (!dma || halted) {
            p->oam_even = oam_read(gb, 4u * p->scan_index);
            p->oam_odd = oam_read(gb, 4u * p->scan_index + 1u);
        }
        y = p->oam_even;
        x = p->oam_odd;
        if (p->object_count < 10u && !frozen && top >= y
            && top < (unsigned)y + object_height(p)) {
            unsigned j = 0u, k;

            while (j < p->object_count && p->object_x[j] > x)
                j++;
            for (k = p->object_count; k > j; k--) {
                p->object_index[k] = p->object_index[k - 1u];
                p->object_y[k] = p->object_y[k - 1u];
                p->object_x[k] = p->object_x[k - 1u];
            }
            p->object_index[j] = p->scan_index;
            p->object_y[j] = y;
            p->object_x[j] = x;
            p->object_count++;
        }
        p->scan_index++;
    }
}

/* SameBoy's dma_sync (display.c:802-818): before each VRAM or OAM read in
 * mode 3, the DMA runs over the clocks of the bus's stretch (bus.c) that
 * the PPU has run so far, so the read sees it as it is on this dot; the
 * DMA's 2-clock phase decides whether a step is before or after it.
 * The DMA counts the CPU's T-cycles, so the dots run are turned into
 * them, as SameBoy halves its offset in single speed (:808-810).
 * Outside a stretch dma_due, dma_paid and stretch_clock are 0, so a direct
 * gb_ppu_advance() (the unit tests) syncs nothing. */
static void dma_sync(gb_core_t *gb)
{
    uint32_t now = GB_TICKS_TO_T(gb, gb->stretch_clock * GB_TICKS_PER_CLOCK);
    uint32_t to = now < gb->dma_due ? now : gb->dma_due;

    if (to > gb->dma_paid) {
        gb_dma_advance(gb, to - gb->dma_paid);
        gb->dma_paid = to;
    }
}

/* The PPU's VRAM read in mode 3, offset off into VRAM. While the DMA
 * copies from VRAM, the two reads share the VRAM bus, and the byte read
 * there is the one the DMA writes to OAM (SameBoy vram_read, display.c:
 * 819-860; "TODO: what happens in the last and first M cycles?"). The
 * DMA's address is the one it has just read, src - 1 (src itself with
 * the CPU halted, the transfer frozen):
 *   - on a DMG, the PPU's address is ORed with it;
 *   - on a CGB, the PPU's bank (bit 13) is kept and the rest is the
 *     DMA's address alone if the DMA is between two steps of its M-cycle
 *     (phase not 0), else the two ANDed, and that address is then held
 *     for the PPU's reads until the DMA's next copy (dma_ppu_vram_conflict
 *     and its address); the DMA's byte comes from the CPU's bank (VBK).
 *     SameBoy: "Research this when researching odd modes"
 *     (docs/research/phase-15.md, M10, step 9).
 * SameBoy writes oam[$A0] past its OAM on the last step with the CPU
 * halted; gb-c writes nothing there. */
static uint8_t vram_read(gb_core_t *gb, unsigned off)
{
    gb_dma *d = &gb->dma;

    if ((gb->ppu.stop_blocked & GB_LOCK_VRAM_READ) && gb->cpu.stopped)
        return 0xFFu; /* gb_ppu_stop */
    if (d->hdma.busy) {
        /* A VRAM DMA under way has the bus: the PPU reads $00 (SameBoy
         * vram_read, display.c:829-832, on the lines it does not batch),
         * and the transfer loses the byte it writes meanwhile (dma.c,
         * gb_hdma_run). The background's fetcher reads on the second dot
         * of its 2-dot step, and the step holds the bus from its first. */
        d->hdma.ppu_dot = gb_ppu_frame_dot(gb) - 1u;
        return 0x00u;
    }
    dma_sync(gb);
    if (d->dest > 0u && d->dest <= 0xA0u && (d->src & 0xE000u) == 0x8000u) {
        int halted = cpu_halted(gb);
        unsigned back = halted ? 0u : 1u;
        unsigned dest = d->dest - back;
        unsigned last = (unsigned)(d->src - back) & 0x1FFFu;
        unsigned bank = gb->cgb.vram_bank != 0u ? 0x2000u : 0x0000u;

        if (!gb_is_cgb(gb)) {
            off |= last;
            bank = off & 0x2000u;
        } else if (d->ppu_clash) {
            off = (d->ppu_clash_addr & 0x1FFFu) | (off & 0x2000u);
        } else if (d->phase != 0u && !halted) {
            off = (off & 0x2000u) | last;
        } else {
            off &= 0x2000u | last;
            d->ppu_clash_addr = (uint16_t)off;
            d->ppu_clash = (uint8_t)!halted;
        }
        if (dest < 0xA0u)
            gb->oam[dest] = gb->vram[(off & 0x1FFFu) | bank];
    }
    return gb->vram[off];
}

/* A VRAM read of the CPU or the OAM DMA (SameBoy read_vram, memory.c:
 * 307-336): VRAM at addr in the CPU's bank, VBK, the byte read kept as
 * the last on the CPU's VRAM bus. On a CGB in single speed, on the dot
 * after mode 3 (display_state 22, display.c:2100, from where STAT reads
 * mode 0), the address mixes with the fetcher's last ones: an address
 * with bit 12 set reads the fetcher's last map entry; one without, the
 * fetcher's last tile data address, unless that has bit 12 set, when the
 * CGB-E reads the bus's last byte and then latches the new one, where
 * the CGB-D and older read it and latch nothing (:324-329). The CGB-C's
 * family reads $00 in the first case when the fetcher's last tile data
 * address has bit 12 clear (:318-320; docs/research/phase-15.md, M3,
 * steps 9, 16 and 17); double speed reads as usual
 * (:316; step 13, where an OAM DMA from VRAM that reads on that dot shows it,
 * sameboy_frames_ dma-ppu-vram-ds); SameBoy's DMG case (:311-314) is not built.
 */
uint8_t gb_ppu_vram_bus_read(gb_core_t *gb, uint16_t addr)
{
    gb_ppu *p = &gb->ppu;
    unsigned bank = gb->cgb.vram_bank != 0u ? 0x2000u : 0x0000u;
    unsigned off = addr & 0x1FFFu;

    if (gb_is_cgb(gb) && !gb->cgb.double_speed && p->mode == 0u
        && p->hblank_dot != 0u && p->dot == p->hblank_dot) {
        if (off & 0x1000u) {
            if (gb_is_cgb_early(gb) && !(p->data_addr & 0x1000u))
                return 0x00u;
            off = p->index_addr & 0x1FFFu;
        } else if (p->data_addr & 0x1000u) {
            uint8_t last = p->vram_bus;

            if (gb_is_cgb_e_up(gb))
                p->vram_bus = gb->vram[bank + off];
            return last;
        } else {
            off = p->data_addr & 0x1FFFu;
        }
    }
    p->vram_bus = gb->vram[bank + off];
    return p->vram_bus;
}

/* --- Pixels (M5, M12) ----------------------------------------------------- */

/* A CGB's tile attributes, the byte at the map entry's address in VRAM
 * bank 1 (Pan Docs, "BG Map Attributes"): the palette, bits 2-0; the tile
 * data's bank, bit 3; horizontal and vertical flip, bits 5 and 6; the
 * priority over objects, bit 7. A pixel's colour carries the palette in
 * bits 4-2 and the priority in bit 7 to the mixing (mix_cgb). */
#define ATTR_PALETTE  0x07u
#define ATTR_BANK     0x08u
#define ATTR_X_FLIP   0x20u
#define ATTR_Y_FLIP   0x40u
#define ATTR_PRIORITY 0x80u

static uint8_t attr_bits(uint8_t attr)
{
    return (uint8_t)(((attr & ATTR_PALETTE) << 2) | (attr & ATTR_PRIORITY));
}

static uint8_t reverse_bits(uint8_t b)
{
    b = (uint8_t)((b & 0xF0u) >> 4 | (b & 0x0Fu) << 4);
    b = (uint8_t)((b & 0xCCu) >> 2 | (b & 0x33u) << 2);
    return (uint8_t)((b & 0xAAu) >> 1 | (b & 0x55u) << 1);
}

/* The row the line y shows of the tile in `column` (0-31) of the 256x256
 * background or window plane whose map starts at $9800 or $9C00: its low
 * bits in bits 7-0, its high bits in 15-8, leftmost pixel first, and its
 * attr_bits() in 23-16. LCDC.4 set: unsigned tile numbers from $8000;
 * clear: signed ones from $9000 (Pan Docs, "Tile Maps", "LCDC.4"). A
 * tile's row is two bytes, low bits first, bit 7 leftmost (Pan Docs,
 * "Tile Data"); on a CGB its attributes pick the bank and flip it. */
static uint32_t plane_tile(const gb_core_t *gb, unsigned map_9c00,
                           unsigned column, unsigned y, int cgb)
{
    unsigned map = (map_9c00 ? 0x1C00u : 0x1800u) + (y / 8u) * 32u + column;
    unsigned tile = gb->vram[map];
    uint8_t attr = cgb ? gb->vram[0x2000u + map] : 0u;
    unsigned row = (attr & ATTR_Y_FLIP) ? 7u - y % 8u : y % 8u;
    unsigned off;
    uint8_t lo, hi;

    if (gb->ppu.lcdc & LCDC_TILES_8000)
        off = tile * 16u;
    else
        off = 0x800u + (tile ^ 0x80u) * 16u;
    off += 2u * row + ((attr & ATTR_BANK) ? 0x2000u : 0u);
    lo = gb->vram[off];
    hi = gb->vram[off + 1u];
    if (attr & ATTR_X_FLIP) {
        lo = reverse_bits(lo);
        hi = reverse_bits(hi);
    }
    return lo | (uint32_t)hi << 8 | (uint32_t)attr_bits(attr) << 16;
}

static uint8_t shade(uint8_t palette, uint8_t colour)
{
    return (uint8_t)((palette >> (2u * colour)) & 3u);
}

/* --- The window's WY condition (M5) --------------------------------------- */

/* WY is compared with the line the comparator sees (LY's value, or the
 * line when it sees none; a single-speed CGB compares the line itself,
 * display.c:512-515), with LCDC.5 set, and once it matches the
 * window may start on every later line of the frame (Pan Docs, "Window";
 * SameBoy wy_check, display.c:508-521). It is checked as each visible line
 * starts, against the line before, as the OAM scan starts, and at the next
 * fourth dot after a WY or LCDC write (below). The check as a line starts
 * shows after turning the LCD on: the comparator still sees 0 as line 1
 * starts, so WY = 0 starts the window on line 1. */
static void wy_check(gb_core_t *gb)
{
    gb_ppu *p = &gb->ppu;
    int cmp = p->ly_cmp_valid && (!gb_is_cgb(gb) || gb->cgb.double_speed);
    uint8_t line = cmp ? p->ly_cmp : p->line;

    if ((p->lcdc & LCDC_ON) && (p->lcdc & LCDC_WIN_ON) && p->wy == line)
        p->wy_triggered = 1u;
}

/* A WY or LCDC write schedules a WY check at the first later dot that is 1
 * modulo 4: SameBoy runs it once its clock since the LCD was turned on is
 * 3 modulo 4 T-cycles (wy_check_scheduled, wy_check_modulo, display.c:
 * 1534-1559; memory.c:1460, 1560), and that clock is the dot plus 2 modulo
 * 4 on every line, the first one after turning the LCD on included, which
 * starts at dot 6 (DOT_LCD_ON); 456 is a multiple of 4. A single-speed
 * CGB runs it when that clock is 0 modulo 4 (`8 - ((wy_check_modulo + 0)
 * & 7)` against the DMG's `+ 2`, in half clocks, :1542-1550), and its
 * clock is the dot plus 1, its first line starting at dot 7: the dots
 * that are 3 modulo 4. In double speed SameBoy's figure is `+ 6`
 * (:1543), and against a CPU's writes there the check falls on the same
 * dots, 3 modulo 4: each other phase differs from SameBoy on the
 * "ds-window-lcdc5-3" frames (docs/research/phase-15.md, "Step 13 as
 * built"). wy_check_in counts the dots left, 1-4, 0 for none. */
static void schedule_wy_check(gb_core_t *gb)
{
    gb_ppu *p = &gb->ppu;
    unsigned phase = gb_is_cgb(gb) ? 1u : 3u;

    if ((p->lcdc & LCDC_ON) && !p->wy_triggered)
        p->wy_check_in = (uint8_t)(4u - ((p->dot + phase) & 3u));
}

/* The PPU has run `dots` more dots: the scheduled check runs once its dot
 * has come, before what happens at that dot. */
static unsigned run_wy_check(gb_core_t *gb, unsigned dots)
{
    gb_ppu *p = &gb->ppu;

    if (p->wy_check_in == 0u)
        return 0u;
    p->wy_check_in = (uint8_t)(p->wy_check_in - dots);
    if (p->wy_check_in != 0u)
        return 0u;
    wy_check(gb);
    return 1u;
}

/* --- Mode 3: background fetcher and FIFO (M5) ----------------------------- */

/* The fetcher's steps: each VRAM read takes 2 dots, the address set on the
 * first and the byte read on the second ("VRAM reads take 2 T-cycles",
 * SameBoy fetcher_step_t, display.c:862-872). */
enum {
    FETCH_MAP_ADDR,
    FETCH_MAP_READ,
    FETCH_LOW_ADDR,
    FETCH_LOW_READ,
    FETCH_HIGH_ADDR,
    FETCH_HIGH_READ,
    FETCH_PUSH
};

/* The row of the fetched map the line shows: the window's line counter on
 * the window, else LY + SCY, read at this dot, as on a DMG (SameBoy
 * fetcher_y, display.c:819-822). */
static unsigned fetch_y(const gb_ppu *p)
{
    return p->wx_triggered ? p->window_y : (p->line + p->scy) & 0xFFu;
}

/* Address of the row of the fetched tile the line shows: LCDC.4 set,
 * unsigned tile numbers from $8000; clear, signed ones from $9000 (Pan
 * Docs, "Tile Data"). LCDC.4 and the row are read at this dot, as on a
 * DMG (display.c:996-1012); a CGB's vertical flip reverses the rows
 * (:974-976). The bank is added as the byte is read (tile_bank). A
 * CGB-D and E keep the row read with the tile's index (fetch_row); the
 * CGB-C's family reads it again like a DMG (`model > GB_MODEL_CGB_C`,
 * :945-948; Pan Docs, "Scrolling": "All models before the CGB-D read the
 * Y coordinate once for each bitplane"). */
static uint16_t tile_row_addr(const gb_core_t *gb)
{
    const gb_ppu *p = &gb->ppu;
    unsigned base = (p->lcdc & LCDC_TILES_8000)
                        ? p->fetch_tile * 16u
                        : 0x800u + (p->fetch_tile ^ 0x80u) * 16u;
    unsigned row = (gb_is_cgb_d_up(gb) ? p->fetch_row : fetch_y(p)) & 7u;

    if (p->fetch_attr & ATTR_Y_FLIP)
        row ^= 7u;
    return (uint16_t)(base + 2u * row);
}

/* VRAM bank 1's offset when the fetched tile's attributes pick it
 * (display.c:971-973). */
static unsigned tile_bank(const gb_ppu *p)
{
    return (p->fetch_attr & ATTR_BANK) ? 0x2000u : 0u;
}

/* The SGB and the SGB2, whose PPU cases are SameBoy's GB_is_sgb() ones
 * (docs/research/phase-13.md, M3). */
static int is_sgb(const gb_core_t *gb)
{
    return gb->model == GB_MODEL_SGB_NTSC || gb->model == GB_MODEL_SGB_PAL
           || gb->model == GB_MODEL_SGB2;
}

/* The fetched row goes into the FIFO once it is empty, else the fetcher
 * waits. On a DMG, with WY matched but LCDC.5 clear, a push at the pixel
 * where WX would start the window pushes one colour 0 pixel instead and
 * tries again next dot (SameBoy display.c:1081-1099, documented in its
 * issue 278), unless an LCDC write cleared LCDC.5 while the window was
 * being fetched (sm83_cpu.c:241-243; write_lcdc, which sees the clear a
 * clock before SameBoy does but on the MGB). A CGB has no such push
 * (display.c:1086), and its attributes go with the row, X flip
 * reversing it (fifo_push_bg_row, display.c:95-123). */
static void fetcher_push(gb_core_t *gb)
{
    gb_ppu *p = &gb->ppu;

    if (p->fifo_count > 0u)
        return;
    if (p->wy_triggered && !(p->lcdc & LCDC_WIN_ON) && !p->no_insertion_glitch
        && !gb_is_cgb(gb)) {
        uint8_t at = (uint8_t)(p->x_pos + 7u);

        if (at > 167u)
            at = 0u;
        if (p->wx == at) {
            p->fifo_lo = 0u;
            p->fifo_hi = 0u;
            p->fifo_count = 1u;
            p->fifo_window = 0u;
            p->fifo_attr = 0u;
            return;
        }
    }
    p->fifo_lo = p->fetch_lo;
    p->fifo_hi = p->fetch_hi;
    if (p->fetch_attr & ATTR_X_FLIP) {
        p->fifo_lo = reverse_bits(p->fifo_lo);
        p->fifo_hi = reverse_bits(p->fifo_hi);
    }
    p->fifo_attr = attr_bits(p->fetch_attr);
    p->fifo_count = 8u;
    /* The map the row came from: wx_triggered changes only as the fetcher
     * reads a map entry, or with a window start that throws the row away
     * (fetcher_step, window_check). */
    p->fifo_window = p->wx_triggered;
    p->fetch_step = FETCH_MAP_ADDR;
}

/* A CGB's fetcher reads no VRAM while the window comparator matches:
 * with LCDC.5 set, WY matched and WX = 0, while the first tile is thrown
 * away, and on its last pixel if the line scrolled by a fraction of a
 * tile. The match is taken as each of the three reads sets its address;
 * under it the map read keeps the tile and attributes the fetcher held,
 * each plane's read takes the other plane's byte, and the row is pushed
 * a dot later (SameBoy GB_update_wx_glitch and cgb_wx_glitch,
 * display.c:900-914, 954, 995-996, 1045-1052). So WX = 0 with SCX % 8
 * != 0 costs a CGB's mode 3 one dot, as AGE's stat-mode-window shows on
 * the CGB-B, C and E. With WX from 1 on it matches at the position the
 * window starts on, a pixel later while the window's first tile is
 * fetched (:911-913), and a write to WX takes the match again
 * (memory.c:1430-1433): both need a write in mode 3 to show. */
static int object_fetching(const gb_ppu *p);

static void wx_glitch_update(gb_core_t *gb)
{
    gb_ppu *p = &gb->ppu;

    if (!gb_is_cgb(gb))
        return;
    if (!(p->lcdc & LCDC_WIN_ON) || !p->wy_triggered)
        p->wx_glitch = 0u;
    else if (p->wx == 0u)
        p->wx_glitch = (uint8_t)((uint8_t)(p->x_pos + 16u) <= 8u
                                 || (p->x_pos == (uint8_t)-7 && p->fractional));
    else
        p->wx_glitch =
            (uint8_t)(p->wx == (uint8_t)(p->x_pos + 7u + p->window_fetching));
}

/* A tile data read. On a CGB, a write that changes LCDC.4 on the clock
 * of the read (bus.c) leaves the address of the other tile set on the
 * bus, and for a tile under $80, whose two addresses differ, the read
 * does not give the byte there: bit 4 cleared, it gives the tile's
 * index; set, the last byte the PPU read with unsigned tile numbers,
 * a tile's or an object's (sel_data). Mealybug's PPU document has both,
 * "TILE_SEL", on every CGB but the CGB-D for the first; SameBoy has the
 * first (tile_sel_glitch, data_for_tile_sel_glitch, display.c:874-898,
 * 1003-1011) and raises the second in double speed only (sm83_cpu.c:
 * 272-296); docboy has the second (handle_bg_tile_data_sel_change_low_
 * glitch, last_unsigned_fetch_data, ppu.cpp); AGE's m3-bg-lcdc, verified
 * on the CGB-B, C and E, shows both in single speed
 * (docs/research/phase-15.md, step 7). SameBoy's CGB-D reads the byte
 * and not the index (display.c:884-894): step 16's model check. */
static uint8_t tile_data_read(gb_core_t *gb)
{
    gb_ppu *p = &gb->ppu;
    unsigned set = p->lcdc & LCDC_TILES_8000;
    uint8_t v;

    if (p->tile_sel_glitch && set && !(p->fetch_tile & 0x80u))
        return p->sel_data;
    v = vram_read(gb, p->fetch_addr + tile_bank(p));
    if (set)
        p->sel_data = v;
    if (p->tile_sel_glitch && !(p->fetch_tile & 0x80u))
        return p->fetch_tile;
    return v;
}

/* One dot of the background fetcher (SameBoy advance_fetcher_state_machine,
 * display.c:916-1107, DMG paths). LCDC.5 clear sends it back to the
 * background as it reads the next map entry. On the window it reads the
 * window map (LCDC.6) at the window's column, which advances with every
 * tile; on the background, the map column comes from SCX read now: SCX's
 * coarse bits while the first tile's pixels are thrown away, then the tile
 * after the one whose pixel just left (x_pos + 8). */
static void fetcher_step(gb_core_t *gb)
{
    gb_ppu *p = &gb->ppu;

    if (!(p->fetch_step & 1u) && p->fetch_step != FETCH_PUSH)
        wx_glitch_update(gb);
    switch (p->fetch_step) {
    case FETCH_MAP_ADDR: {
        /* A CGB's map column is the tile of the pixel about to leave,
         * one less, but while an object is fetched (display.c:943). */
        unsigned late = gb_is_cgb(gb) && !object_fetching(p) ? 1u : 0u;
        unsigned map, x;

        if (!(p->lcdc & LCDC_WIN_ON))
            p->wx_triggered = 0u;
        if (p->wx_triggered) {
            map = (p->lcdc & LCDC_WIN_MAP) ? 0x1C00u : 0x1800u;
            x = p->window_tile_x;
        } else {
            map = (p->lcdc & LCDC_BG_MAP) ? 0x1C00u : 0x1800u;
            x = (uint8_t)(p->x_pos + 16u) < 8u
                    ? p->scx >> 3
                    : ((p->scx + p->x_pos + 8u - late) >> 3) & 0x1Fu;
        }
        p->fetch_row = (uint8_t)fetch_y(p);
        p->fetch_addr = (uint16_t)(map + x + (p->fetch_row >> 3) * 32u);
        p->index_addr = p->fetch_addr;
        p->fetch_step++;
        break;
    }
    case FETCH_MAP_READ: /* a CGB reads the attributes in the same cycle
                          * (display.c:957-963) */
        if (!p->wx_glitch) {
            p->fetch_tile = vram_read(gb, p->fetch_addr);
            p->fetch_attr =
                gb_is_cgb(gb) ? vram_read(gb, p->fetch_addr + 0x2000u) : 0u;
        }
        p->fetch_step++;
        break;
    case FETCH_LOW_ADDR:
        p->fetch_addr = tile_row_addr(gb);
        p->data_addr = (uint16_t)(p->fetch_addr + tile_bank(p));
        p->fetch_step++;
        break;
    case FETCH_LOW_READ:
        p->fetch_lo = p->wx_glitch ? p->fetch_hi : tile_data_read(gb);
        p->fetch_step++;
        break;
    case FETCH_HIGH_ADDR:
        p->fetch_addr = (uint16_t)(tile_row_addr(gb) + 1u);
        p->data_addr = (uint16_t)(p->fetch_addr + tile_bank(p));
        p->fetch_step++;
        break;
    case FETCH_HIGH_READ: /* the push is tried on the same dot */
        p->fetch_hi = p->wx_glitch ? p->fetch_lo : tile_data_read(gb);
        if (p->wx_triggered)
            p->window_tile_x = (uint8_t)((p->window_tile_x + 1u) & 0x1Fu);
        p->fetch_step = FETCH_PUSH;
        if (!p->wx_glitch)
            fetcher_push(gb);
        break;
    default:
        fetcher_push(gb);
        break;
    }
}

/* The window starts, before this dot's pixel leaves, once WY has matched,
 * with LCDC.5 set, when WX is 7 more than the pixel about to leave (Pan
 * Docs, "Window"; SameBoy display.c:1870-1931, DMG paths): its line
 * counter advances, the FIFO is emptied and the fetcher starts over on the
 * window map, column 0, so the pixels wait for the fetch. WX >= 166 never
 * starts it on a line (166 advances the counter, and starts the next line
 * on the window, see mode3_end). WX = 0 starts it while the first tile's
 * pixels are thrown away, and with SCX % 8 != 0 one dot later. A DMG also
 * starts it when WX is 6 more, if WX did not change on this clock (a start
 * missed at 7 more, after LCDC.5 or WY's condition turned on): the screen
 * then loses a column, "LCD-PPU horizontal desync" (display.c:1900-1909),
 * which SameBoy gives its DMG family only: the MGB starts the window
 * there and keeps the column (display.c:1904; phase-12.md, M3, i), and
 * so does the DMG-C, on its photograph of Mealybug
 * m3_lcdc_win_en_change_multiple_wx (phase-12.md, D25). The SGB and
 * the SGB2 keep it too: they have no LCD (display.c:1904, `!GB_is_sgb`;
 * phase-13.md, M3, e).
 * A CGB has none of the DMG's cases: no start at 6 more, no extra dot for
 * WX = 0, no counter advance for WX = 166, which starts the window on its
 * last pixel instead (display.c:1896-1931; docs/research/phase-15.md,
 * M6).
 * Returns 1 when this dot does nothing else. */
static unsigned window_check(gb_core_t *gb)
{
    gb_ppu *p = &gb->ppu;
    int cgb = gb_is_cgb(gb);
    unsigned start = 0u;

    if (p->wx_triggered || !p->wy_triggered || !(p->lcdc & LCDC_WIN_ON))
        return 0u;
    if (p->wx == 0u) {
        start = p->x_pos == (uint8_t)-7
                || (p->x_pos == (uint8_t)-16 && (p->scx & 7u))
                || (p->x_pos >= (uint8_t)-15 && p->x_pos <= (uint8_t)-8);
    } else if (p->wx < 166u + (cgb ? 1u : 0u)) {
        if (p->wx == (uint8_t)(p->x_pos + 7u)) {
            start = 1u;
        } else if (!cgb && p->wx == (uint8_t)(p->x_pos + 6u)
                   && !p->wx_just_changed) {
            start = 1u;
            if ((gb->model == GB_MODEL_DMG_0 || gb->model == GB_MODEL_DMG_B)
                && p->lcd_x > 0u)
                p->lcd_x--;
        }
    }
    if (!start) {
        if (!cgb && p->wx == 166u && p->wx == (uint8_t)(p->x_pos + 7u))
            p->window_y++;
        return 0u;
    }
    p->window_y++;
    p->window_tile_x = 0u;
    p->fifo_count = 0u;
    p->wx_triggered = 1u;
    p->window_fetching = 1u;
    p->fetch_step = FETCH_MAP_ADDR;
    return p->wx == 0u && (p->scx & 7u) && !cgb;
}

/* --- Mode 3: object fetches and the OBJ FIFO (M5) ------------------------- */

/* Where an object fetch is (SameBoy display.c:1942-2030): NONE, a new dot
 * of the pipeline; NEXT, a fetch has just ended, so only the next object
 * is checked; WAIT, the background fetcher runs on until its row is ready;
 * then the tile and attributes from OAM, the low and the high tile byte,
 * 2, 2 and 1 dots; ABORTED, LCDC.1 was cleared during the fetch
 * (object_fetch_abort). */
enum {
    PPU_OBJ_NONE,
    PPU_OBJ_NEXT,
    PPU_OBJ_WAIT,
    PPU_OBJ_OAM,
    PPU_OBJ_OAM_2,
    PPU_OBJ_LOW,
    PPU_OBJ_LOW_2,
    PPU_OBJ_HIGH,
    PPU_OBJ_ABORTED
};

/* The X an object must have to be fetched now: 8 more than the pixel
 * about to leave, or 0 while the first tile is being thrown away (SameBoy
 * x_for_object_match, display.c:1508-1513). */
static uint8_t object_match_x(const gb_ppu *p)
{
    uint8_t x = (uint8_t)(p->x_pos + 8u);

    return x > (uint8_t)-16 ? 0u : x;
}

/* VRAM address of the row of the object being fetched that the line
 * shows: LCDC.2 read now; in 8x16 objects bit 0 of the tile number is
 * ignored; Y flip reverses the rows; in CGB mode attribute bit 3 picks
 * VRAM bank 1 (Pan Docs, "OAM"; SameBoy get_object_line_address,
 * display.c:1109-1124). */
static unsigned object_row_addr(const gb_core_t *gb)
{
    const gb_ppu *p = &gb->ppu;
    unsigned last = p->object_count - 1u;
    unsigned mask = object_height(p) - 1u;
    unsigned row = (p->line - p->object_y[last]) & mask;
    unsigned tile = p->oam_even; /* the latches hold tile and attributes */

    if (mask == 15u)
        tile &= 0xFEu;
    if (p->oam_odd & OBJ_Y_FLIP)
        row ^= mask;
    return tile * 16u + 2u * row
           + ((gb_cgb_mode(gb) && (p->oam_odd & OBJ_BANK)) ? 0x2000u : 0u);
}

/* A byte of that row, the low or the high one. The two reads hold the
 * VRAM bus for 4 dots from the low one's, a dot later than the reads of
 * the background's fetcher do (vram_read). */
static uint8_t object_data_read(gb_core_t *gb, unsigned high)
{
    gb_hdma *h = &gb->dma.hdma;
    uint32_t fetcher = h->ppu_dot;
    uint8_t v = vram_read(gb, object_row_addr(gb) + high);

    if (h->busy) {
        h->obj_dot = gb_ppu_frame_dot(gb) - 2u * high;
        h->ppu_dot = fetcher;
    }
    return v;
}

/* The fetched row goes into the OBJ FIFO, padded to 8 transparent
 * entries first; a pixel fills only an entry still transparent, so the
 * object fetched first wins, the smaller X and on equal X the earlier in
 * OAM (Pan Docs, "Drawing priority"; SameBoy fifo_overlay_object_row,
 * display.c:125-145). X flip reverses the row. In CGB mode the palette is
 * attribute bits 2-0, else OBP1's bit (display.c:2013-2016). On a CGB
 * whose objects are ordered by OAM index (OPRI, cgb.h), a pixel also
 * takes an entry drawn by an object later in OAM, as SameBoy compares
 * each entry's index (display.c:2021, :137). */
static void object_overlay(gb_core_t *gb, uint8_t lo, uint8_t hi)
{
    gb_ppu *p = &gb->ppu;
    uint8_t index = p->object_index[p->object_count - 1u];
    uint8_t take = (uint8_t)~(p->obj_fifo_lo | p->obj_fifo_hi);
    uint8_t pal = (p->oam_odd & OBJ_OBP1) ? 1u : 0u;
    uint8_t put;
    unsigned i;

    if (p->oam_odd & OBJ_X_FLIP) {
        lo = reverse_bits(lo);
        hi = reverse_bits(hi);
    }
    if (gb_cgb_mode(gb))
        pal = p->oam_odd & OBJ_PALETTE;
    if (gb_is_cgb(gb) && !gb->cgb.priority_by_x) {
        for (i = 0; i < 8u; i++) {
            if (p->obj_fifo_index[(p->obj_fifo_head + i) & 7u] > index)
                take = (uint8_t)(take | (0x80u >> i));
        }
    }
    p->obj_fifo_count = 8u;
    put = (uint8_t)((lo | hi) & take);
    p->obj_fifo_lo = (uint8_t)((p->obj_fifo_lo & ~put) | (lo & put));
    p->obj_fifo_hi = (uint8_t)((p->obj_fifo_hi & ~put) | (hi & put));
    p->obj_fifo_pal =
        (uint8_t)((p->obj_fifo_pal & ~put) | ((pal & 1u) ? put : 0u));
    p->obj_fifo_pal1 =
        (uint8_t)((p->obj_fifo_pal1 & ~put) | ((pal & 2u) ? put : 0u));
    p->obj_fifo_pal2 =
        (uint8_t)((p->obj_fifo_pal2 & ~put) | ((pal & 4u) ? put : 0u));
    p->obj_fifo_behind = (uint8_t)((p->obj_fifo_behind & ~put)
                                   | ((p->oam_odd & OBJ_BEHIND_BG) ? put : 0u));
    for (i = 0; i < 8u; i++) {
        if (put & (0x80u >> i))
            p->obj_fifo_index[(p->obj_fifo_head + i) & 7u] = index;
    }
}

/* One dot of the object fetch, if one runs; returns 1 when it takes the
 * dot (SameBoy display.c:1942-2030, DMG paths). Objects whose X has
 * passed are dropped first. An object is fetched when its X is the match
 * X, LCDC.1 set: a DMG skips the fetch with LCDC.1 clear, a CGB fetches
 * it anyway and reads LCDC.1 only as the pixel leaves (display.c:
 * 1943-1944, 1953; docs/research/phase-15.md, M6). The background fetcher then
 * runs on, one step per dot, while it has not read its high byte or the BG FIFO
 * is empty, and one step more; the pixels wait meanwhile. The fetch reads the
 * tile and the attributes from OAM, then the two tile bytes, and merges the row
 * into the OBJ FIFO. The next object at the same X is checked on the next dot
 * and finds the background fetcher ready, so it costs 6 dots.
 * After an aborted fetch (object_fetch_abort) the next dot pops a pixel
 * and steps the background fetcher, with no window or object check, and
 * the object stays selected: dropped once its X has passed, fetched again
 * if LCDC.1 is set while its X still matches.
 * SameBoy also holds the pixels while an object at X = 0 is pending with
 * LCDC.1 set (display.c:660-665), which only an aborted fetch can leave:
 * pop_pixel(). */
static unsigned object_fetch(gb_core_t *gb)
{
    gb_ppu *p = &gb->ppu;

    switch (p->obj_step) {
    case PPU_OBJ_NONE:
        while (p->object_count > 0u
               && p->object_x[p->object_count - 1u] < object_match_x(p))
            p->object_count--;
        /* fall through */
    case PPU_OBJ_NEXT:
        p->obj_step = PPU_OBJ_NONE;
        if (p->object_count == 0u || !((p->lcdc & LCDC_OBJ_ON) || gb_is_cgb(gb))
            || p->object_x[p->object_count - 1u] != object_match_x(p))
            return 0u;
        p->obj_step = PPU_OBJ_WAIT;
        /* fall through */
    case PPU_OBJ_WAIT: {
        unsigned waiting =
            p->fetch_step < FETCH_HIGH_READ || p->fifo_count == 0u;

        fetcher_step(gb);
        if (!waiting)
            p->obj_step = PPU_OBJ_OAM;
        return 1u;
    }
    case PPU_OBJ_OAM: {
        unsigned entry = 4u * p->object_index[p->object_count - 1u];

        fetcher_step(gb);
        dma_sync(gb);
        p->oam_even = oam_read(gb, entry + 2u);
        p->oam_odd = oam_read(gb, entry + 3u);
        p->obj_step++;
        return 1u;
    }
    case PPU_OBJ_LOW:
        p->obj_lo = p->sel_data = object_data_read(gb, 0u);
        p->obj_step++;
        return 1u;
    case PPU_OBJ_ABORTED:
        p->obj_step = PPU_OBJ_NONE;
        return 0u;
    case PPU_OBJ_HIGH:
        p->sel_data = object_data_read(gb, 1u);
        object_overlay(gb, p->obj_lo, p->sel_data);
        p->object_count--;
        p->obj_run_fetched = 1u;
        p->obj_step = PPU_OBJ_NEXT;
        return 1u;
    default: /* the second dot of a 2-dot read */
        p->obj_step++;
        return 1u;
    }
}

/* Clearing LCDC.1 on a DMG, not a CGB (memory.c:1552), while an object is
 * being fetched, from its
 * first dot until its high tile byte is read, aborts the fetch: the dots
 * left of the step under way are not spent and the pipeline resumes on
 * the next dot (SameBoy GB_write_memory, memory.c:1551-1557, with
 * during_object_fetch, display.c:1951-2000: the abort jumps to
 * abort_fetching_object, whose cycles_for_line correction is the part of
 * the sleep not run). The dot that reads the high byte is past it:
 * SameBoy clears during_object_fetch as that dot starts. So is an object
 * stacked at the X of one fetched since the last pixel left
 * (obj_run_fetched): SameBoy sets the flag again only on a pixel's dot. */
static int object_fetching(const gb_ppu *p)
{
    return !p->obj_run_fetched && p->obj_step >= PPU_OBJ_WAIT
           && p->obj_step <= PPU_OBJ_HIGH;
}

static void object_fetch_abort(gb_core_t *gb, uint8_t value)
{
    gb_ppu *p = &gb->ppu;

    if ((p->lcdc & LCDC_OBJ_ON) && !(value & LCDC_OBJ_ON) && object_fetching(p)
        && !gb_is_cgb(gb))
        p->obj_step = PPU_OBJ_ABORTED;
}

#ifdef GB_HACKS
/* HACK: a DMG LCDC write lands in two steps, 2 clocks and 1 clock before
 * its M-cycle (write_land.c, gb_land_write); clearing LCDC.1 lands with
 * the first one, not the second, while an object is being fetched or when
 * the pixel about to leave is pixel 0. SameBoy ea667ad7 GB_CONFLICT_DMG_LCDC
 * (sm83_cpu.c:218-235), which it calls "Hacks ahead": LCDC.1 is read both
 * by the object fetch and by the pixel leaving the FIFO, "and both behave
 * differently when it comes to access conflicts"; no mechanism is known.
 * Motivated by Mealybug m3_lcdc_obj_en_change and _variant; guarded by
 * sameboy_frames_objects-lcdc1-2, -3 and -e14 to -e20 (docs/HACKS.md,
 * H1). */
int gb_ppu_obj_clear_lands_early(const gb_core_t *gb)
{
    /* The MGB has no pixel 0 case (sm83_cpu.c:230; phase-12.md, M3, g,
     * D11; sameboy_frames_objects-lcdc1-e16 to -e20 on that model). */
    return (gb->model != GB_MODEL_MGB && gb->ppu.x_pos == 0u)
           || object_fetching(&gb->ppu);
}

/* HACK: a DMG STAT write is $FF for one clock and then the value
 * (write_land.c, gb_land_write; Pan Docs, "Spurious STAT interrupts"). In
 * the dot where a visible line's LY has changed and STAT still reads mode
 * 0, the mode 2 condition is already evaluated (DOT_LY); there, with the
 * mode 0 select set and the mode 2 select clear, that clock leaves the
 * mode 2 select clear, so the line, dropped by the mode 2 condition, does
 * not rise.
 * SameBoy ea667ad7 GB_CONFLICT_STAT_DMG (sm83_cpu.c:153-159) writes ~$20
 * at display_state 7 when STAT & $28 is $08: "The OAM interrupt seems to
 * be blocked by HBlank interrupts in that case, despite the timing not
 * making much sense for that. This is a hack to simulate this effect."
 * docboy does not lower the STAT line at the OAM transition unless LYC
 * matches the next line (Ppu::update_stat_irq_for_oam_mode), which gives
 * the same result. Motivated by F-1 Race (phase 7 gate, criterion 7);
 * guarded by sameboy_compare_stat-write-edge (docs/HACKS.md, H2). */
uint8_t gb_ppu_stat_write_conflict(const gb_core_t *gb)
{
    const gb_ppu *p = &gb->ppu;

    if (p->dot == DOT_LY && p->line < VISIBLE_LINES && !p->first_line
        && (p->stat & (STAT_MODE0 | STAT_MODE2)) == STAT_MODE0)
        return (uint8_t)(0xFFu & ~STAT_MODE2);
    return 0xFFu;
}
#endif /* GB_HACKS */

/* One entry leaves the OBJ FIFO with every background pixel, when it holds
 * one (render_pixel_if_possible, display.c:678-684): bits 1-0 the colour,
 * bit 2 the palette's bit 0 (OBP1 on a DMG), bit 3 behind the background,
 * bits 5-4 the palette's bits 2-1; 0 for none. */
#define OBJ_PIXEL_OBP1   0x04u
#define OBJ_PIXEL_BEHIND 0x08u

static uint8_t pop_object_pixel(gb_ppu *p)
{
    uint8_t px;

    if (p->obj_fifo_count == 0u)
        return 0u;
    px = (uint8_t)(((p->obj_fifo_lo >> 7) & 1u) | ((p->obj_fifo_hi >> 6) & 2u)
                   | ((p->obj_fifo_pal >> 5) & OBJ_PIXEL_OBP1)
                   | ((p->obj_fifo_behind >> 4) & OBJ_PIXEL_BEHIND)
                   | ((p->obj_fifo_pal1 >> 3) & 0x10u)
                   | ((p->obj_fifo_pal2 >> 2) & 0x20u));
    p->obj_fifo_lo = (uint8_t)(p->obj_fifo_lo << 1);
    p->obj_fifo_hi = (uint8_t)(p->obj_fifo_hi << 1);
    p->obj_fifo_pal = (uint8_t)(p->obj_fifo_pal << 1);
    p->obj_fifo_pal1 = (uint8_t)(p->obj_fifo_pal1 << 1);
    p->obj_fifo_pal2 = (uint8_t)(p->obj_fifo_pal2 << 1);
    p->obj_fifo_behind = (uint8_t)(p->obj_fifo_behind << 1);
    p->obj_fifo_head = (uint8_t)((p->obj_fifo_head + 1u) & 7u);
    p->obj_fifo_count--;
    return px;
}

/* One pixel leaves the BG FIFO, if it holds one (SameBoy
 * render_pixel_if_possible, display.c:653-800). While x_pos is in
 * -16..-9 the pixel is thrown away and x_pos's low bits are compared with
 * SCX's: on a match x_pos jumps to -8, so the 8 junk pixels and the first
 * SCX % 8 of the first tile are dropped; reaching -9 without one starts
 * the count again. Right after a window start, x_pos & 7 = 6 also matches
 * SCX % 8 = 7 (display.c:694, unexplained there). Pixels at x_pos -8..-1
 * are dropped too. An OBJ FIFO entry leaves with every pixel, dropped or
 * drawn. */
static void output_pixel(gb_core_t *gb, uint8_t colour, uint8_t obj);
static void first_pixel_hold(gb_core_t *gb, uint8_t colour, uint8_t obj);

static void pop_pixel(gb_core_t *gb)
{
    gb_ppu *p = &gb->ppu;
    uint8_t colour, obj;

    /* No pixel leaves while an object at X = 0 waits with LCDC.1 set,
     * which only an aborted fetch leaves behind (SameBoy
     * render_pixel_if_possible, display.c:660-665): the SGB's LCDC write
     * aborts the fetch and gives LCDC.1 back for a clock (bus.c). Here
     * no other model's write does both, the abort landing with the
     * whole value, so the SGB alone has the case (phase-13.md, "Step 3
     * as built, second part"). */
    if (is_sgb(gb) && p->object_count > 0u && (p->lcdc & LCDC_OBJ_ON)
        && p->object_x[p->object_count - 1u] == 0u)
        return;
    if (p->fifo_count == 0u)
        return;
    if (p->insert_pixel) {
        p->insert_pixel = 0u;
        colour = 0u;
    } else {
        colour = (uint8_t)(((p->fifo_lo >> 7) & 1u) | ((p->fifo_hi >> 6) & 2u)
                           | p->fifo_attr);
        p->fifo_lo = (uint8_t)(p->fifo_lo << 1);
        p->fifo_hi = (uint8_t)(p->fifo_hi << 1);
        p->fifo_count--;
    }
    obj = pop_object_pixel(p);

    if ((uint8_t)(p->x_pos + 16u) < 8u) {
        if ((p->x_pos & 7u) == (p->scx & 7u)
            || (p->window_fetching && (p->x_pos & 7u) == 6u
                && (p->scx & 7u) == 7u)) {
            p->x_pos = (uint8_t)-8;
        } else if (p->x_pos == (uint8_t)-9) {
            p->x_pos = (uint8_t)-16;
            return;
        } else {
            p->fractional = 1u; /* display.c:701-703 */
        }
    }
    p->window_fetching = 0u;
    if (p->x_pos >= GB_SCREEN_WIDTH) { /* -16..-1 as uint8_t */
        p->x_pos++;
        return;
    }

    output_pixel(gb, colour, obj);
    first_pixel_hold(gb, colour, obj);
    p->x_pos++;
}

/* The 15-bit colour `index` (0-31: palette * 4 + colour) of a CGB palette
 * memory, little-endian, bit 15 dropped (Pan Docs, "LCD Color Palettes
 * (CGB only)"; SameBoy GB_palette_changed, display.c:477-484). */
static gb_pixel palette_colour(const uint8_t *palettes, unsigned index)
{
    return (gb_pixel)((palettes[2u * index]
                       | ((unsigned)palettes[2u * index + 1u] << 8))
                      & 0x7FFFu);
}

/* A CGB's pixel, mixed as SameBoy's render_pixel_if_possible does
 * (display.c:678-790; docs/research/phase-15.md, M5, M6): the BG pixel's
 * priority is its attribute bit 7, ORed with the object's bit 7 when an
 * object pixel is drawn; in CGB mode LCDC.0 clear takes that priority
 * away, so every object pixel is on top, and the background still shows;
 * a priority over a BG colour 1-3 hides the object. In compatibility mode
 * LCDC.0 clear makes the background colour 0, as on a DMG, and each colour
 * first goes through BGP, OBP0 or OBP1 into palette 0 or 1 (Pan Docs,
 * "Compatibility palettes"). */
static gb_pixel mix_cgb(const gb_core_t *gb, uint8_t colour, uint8_t obj)
{
    const gb_ppu *p = &gb->ppu;
    int cgb_mode = gb->cgb.mode;
    unsigned bg = colour & 3u, bg_pal = (colour >> 2) & 7u;
    unsigned priority = colour & ATTR_PRIORITY;
    int draw = (obj & 3u) != 0u && (p->lcdc & LCDC_OBJ_ON);

    if ((p->stop_blocked & GB_STOP_PALETTES) && gb->cpu.stopped)
        return 0u;
    if (draw && (obj & OBJ_PIXEL_BEHIND))
        priority = 1u;
    if (!(p->lcdc & LCDC_BG_ON)) {
        if (cgb_mode)
            priority = 0u;
        else
            bg = 0u;
    }
    if (bg != 0u && priority != 0u)
        draw = 0;
    if (draw) {
        unsigned pal = ((obj >> 2) & 1u) | ((obj >> 3) & 6u);
        unsigned c = obj & 3u;

        if (!cgb_mode)
            c = shade((pal & 1u) ? p->obp1 : p->obp0, (uint8_t)c);
        return palette_colour(p->obj_palettes, pal * 4u + c);
    }
    if (!cgb_mode)
        bg = shade(p->bgp, (uint8_t)bg);
    return palette_colour(p->bg_palettes, bg_pal * 4u + bg);
}

/* The shade of a pixel of BG or window colour `colour` and object pixel
 * obj (pop_object_pixel), mixed with LCDC.0,
 * LCDC.1 and the palettes as they are now (SameBoy
 * render_pixel_if_possible, display.c:678-790, DMG paths): LCDC.0 clear
 * makes the background colour 0 on a DMG (Pan Docs, "LCDC.0"); an opaque
 * object pixel shows with LCDC.1 set unless it is behind a background
 * colour 1-3 (Pan Docs, "OAM", byte 3). The debug layer masks come first,
 * as SameBoy's switches act before its mixing (display.c:680, 725-729):
 * a hidden background or window pixel is colour 0, a hidden object pixel
 * transparent (phase-9.md, D16). A CGB's pixel is a colour (mix_cgb). */
static gb_pixel mix_pixel(const gb_core_t *gb, uint8_t colour, uint8_t obj)
{
    const gb_ppu *p = &gb->ppu;

    if (gb_is_cgb(gb))
        return mix_cgb(gb, colour, obj);
    if (!(p->lcdc & LCDC_BG_ON))
        colour = 0u;
    if ((obj & 3u) != 0u && (p->lcdc & LCDC_OBJ_ON)
        && !(colour != 0u && (obj & OBJ_PIXEL_BEHIND)))
        return shade((obj & OBJ_PIXEL_OBP1) ? p->obp1 : p->obp0,
                     (uint8_t)(obj & 3u));
    return shade(p->bgp, colour);
}

static void output_pixel(gb_core_t *gb, uint8_t colour, uint8_t obj)
{
    gb_ppu *p = &gb->ppu;

    colour &= gb->layer_bg_mask[p->fifo_window];
    obj &= gb->layer_obj_mask;
    if (gb->framebuffer != NULL)
        gb->framebuffer[p->line * GB_SCREEN_WIDTH + p->lcd_x] =
            mix_pixel(gb, colour, obj);
    p->lcd_x++;
}

/* The first pixel of a line (phase-12.md, M7, D19): column 0 shows the
 * bitwise AND of its shade on the dot it leaves and on the next dot, so it
 * is dark only if it is dark on both. A DMG-B photograph (Mealybug
 * m3_lcdc_bg_en_change_dmg_b.png) and a DMG-C (AGE m3-bg-bgp-dmgC.png)
 * show column 0 light where SameBoy and docboy draw it dark, when LCDC.0
 * or BGP changes between those two dots; the AND fits the four boundary
 * cases they hold. A hint from the die: the LCD clock's first pulse has a
 * source of its own (GateBoy, POVA against TOBA), so column 0 is captured
 * apart from the other 159. The gap: every case uses shades 0 and 3, so
 * the AND is not told apart from "the lighter shade wins"; a test that
 * changes BGP between shades 1 and 2 at that boundary would settle it.
 * The second dot is the next dot of mode 3 whatever it does, a pixel, an
 * object fetch or a window start: no reference has an object at X = 0 or
 * 1 on that boundary to tell it from the dot pixel 1 leaves.
 * The DMG-0, the DMG-B and the DMG-C take it, one mechanism, and no other
 * model: no reference taken on an MGB shows it and its oracle is SameBoy
 * (D4). A
 * batched line never needs it: its registers do not change. The pixel is
 * held as output_pixel() masked it, by the debug layers. */
static void first_pixel_hold(gb_core_t *gb, uint8_t colour, uint8_t obj)
{
    gb_ppu *p = &gb->ppu;

    if (p->lcd_x != 1u
        || (gb->model != GB_MODEL_DMG_0 && gb->model != GB_MODEL_DMG_B
            && gb->model != GB_MODEL_DMG_C))
        return;
    p->first_px = 1u;
    p->first_px_colour = colour & gb->layer_bg_mask[p->fifo_window];
    p->first_px_obj = obj & gb->layer_obj_mask;
}

static void first_pixel_capture(gb_core_t *gb)
{
    gb_ppu *p = &gb->ppu;

    if (!p->first_px)
        return;
    p->first_px = 0u;
    if (gb->framebuffer != NULL)
        gb->framebuffer[p->line * GB_SCREEN_WIDTH] &=
            mix_pixel(gb, p->first_px_colour, p->first_px_obj);
}

/* The fetch starts: the FIFO holds 8 junk pixels, the OBJ FIFO none, the
 * fetcher its first step, x_pos -16 (display.c:1845-1855, 2044). The
 * fetcher stays on the window if WX = 166 put it there as the last line
 * ended. */
static void fifo_start(gb_ppu *p)
{
    p->drawing = 1u;
    p->x_pos = (uint8_t)-16;
    p->lcd_x = 0u;
    p->first_px = 0u;
    p->fifo_lo = 0u;
    p->fifo_hi = 0u;
    p->fifo_count = 8u;
    p->fifo_window = 0u;
    p->fetch_step = FETCH_MAP_ADDR;
    p->no_insertion_glitch = 0u;
    p->obj_fifo_count = 0u;
    p->obj_fifo_lo = 0u;
    p->obj_fifo_hi = 0u;
    p->obj_fifo_pal = 0u;
    p->obj_fifo_behind = 0u;
    p->obj_step = PPU_OBJ_NONE;
    p->obj_run_fetched = 0u;
}

/* The ICD interface, an SGB's pixels for its host (phase-13.md, D7): the
 * first `count` pixels of the line, in the order they left. SameBoy hands
 * each one over as it leaves the FIFO (icd_pixel_callback, display.c:
 * 790-794); here they go together, from the framebuffer's row, as mode 3
 * ends or as the LCD is turned off in the middle of it, so the hot loop
 * gains no branch and a host sees the same calls in the same order. With
 * no framebuffer lent there are no pixels to hand over. */
static void icd_pixels(gb_core_t *gb, unsigned count)
{
    const gb_callbacks *cb = &gb->callbacks;
    unsigned x;

    if (is_sgb(gb) && cb->icd_pixel != NULL && gb->framebuffer != NULL) {
        const gb_pixel *row = &gb->framebuffer[gb->ppu.line * GB_SCREEN_WIDTH];

        for (x = 0; x < count; x++)
            cb->icd_pixel(cb->user, (uint8_t)row[x]);
    }
}

/* Mode 3 has drawn its 160th pixel (display.c:2044-2087). Columns the
 * horizontal desync left unwritten repeat the last one written. The window
 * line counter starts over after line 143; on a DMG, not a CGB
 * (display.c:2080), with WY matched,
 * LCDC.5 set and WX = 166, the next line starts on the window, at its
 * column 1, with the counter advanced; otherwise it starts on the
 * background. */
static void mode3_end(gb_core_t *gb)
{
    gb_ppu *p = &gb->ppu;

    if (gb->framebuffer != NULL) {
        gb_pixel *row = &gb->framebuffer[p->line * GB_SCREEN_WIDTH];

        for (; p->lcd_x < GB_SCREEN_WIDTH; p->lcd_x++)
            row[p->lcd_x] = p->lcd_x > 0u ? row[p->lcd_x - 1u] : 0u;
    }
    icd_pixels(gb, GB_SCREEN_WIDTH);
    p->mode = 0u;
    p->drawing = 2u;
    /* In single speed the mode 0 condition is up already, with no update
     * of the interrupt line until the next dot (mode3_dot): only a write
     * that evaluates the line sees it (display.c:2090-2092). */
    if (!gb->cgb.double_speed)
        p->irq_mode = PPU_IRQ_MODE0;
    p->hblank_dot = p->dot;
    p->fractional = 0u;
    /* The fetcher's high byte latch keeps the last byte read (display.c:
     * 2050-2053), which a CGB's next line shows if its window comparator
     * holds the fetcher from the start (wx_glitch_update). Nothing reads
     * the latch before a fetch fills it on another model. */
    if (gb_is_cgb(gb) && p->fetch_step >= FETCH_HIGH_ADDR
        && p->fetch_step <= FETCH_HIGH_READ)
        p->fetch_hi = p->fetch_lo;
    if (p->line == VISIBLE_LINES - 1u)
        p->window_y = 0xFFu;
    /* WX = 166 starts the next line on the window, at its column 1
     * (display.c:2077-2087, with LCDC.5 set here). On the DMG-C the match
     * leaves a request whatever LCDC.5 holds, and the next mode 3 reads
     * the bit (window_carry). */
    if (p->wy_triggered && p->wx == 166u && gb->model == GB_MODEL_DMG_C) {
        p->wx_triggered = PPU_WX_REQUESTED;
    } else if (p->wy_triggered && (p->lcdc & LCDC_WIN_ON) && p->wx == 166u
               && !gb_is_cgb(gb)) {
        p->wx_triggered = 1u;
        p->window_tile_x = 1u;
        p->window_y++;
    } else {
        p->wx_triggered = 0u;
    }
}

/* Whether the window has just started on a CGB's last pixel, which only
 * WX = 166 does: the mode 0 condition rises a dot after, while the pixel
 * waits for the window's first tile and STAT still reads mode 3 (display.c:
 * 1921-1923, 2037-2041, wx_166_interrupt_glitch: "it appears to activate
 * the window during HBlank, as PPU X is temporarily 160", :1874-1877).
 * An object fetched on that pixel holds it back, as it holds the dot. */
static int window_ends_line(const gb_core_t *gb)
{
    const gb_ppu *p = &gb->ppu;

    return p->x_pos == GB_SCREEN_WIDTH - 1u && p->window_fetching
           && p->wx_triggered && p->window_tile_x == 0u && gb_is_cgb(gb)
           && p->irq_mode != PPU_IRQ_MODE0;
}

/* One dot of mode 3: the window may start, an object may be fetched, then
 * a pixel leaves, the fetcher steps, and when the 160th pixel has left
 * STAT reads mode 0 at once and the interrupt line follows one dot later
 * (display.c:1870-2044, 2088-2108). With the window on, WX matching again
 * the pixel about to leave, as the fetcher is about to read a map entry
 * with a full FIFO, slips a colour 0 pixel in (display.c:1934-1941), on a
 * CGB only with WX = 0. The
 * window and that pixel are checked as a dot starts, not on the dots an
 * object fetch takes nor the one after it (display.c:1952). */
static void mode3_dot(gb_core_t *gb)
{
    gb_ppu *p = &gb->ppu;

    first_pixel_capture(gb);
    if (p->drawing == 2u) {
        p->drawing = 0u;
        p->irq_mode = PPU_IRQ_MODE0;
        stat_update(gb);
        return;
    }
    if (p->obj_step == PPU_OBJ_NONE) {
        if (window_ends_line(gb)) {
            p->irq_mode = PPU_IRQ_MODE0;
            stat_update(gb);
        }
        if (p->wy_just_checked)
            p->wy_just_checked = 0u;
        else if (window_check(gb))
            return;
        if (p->wx_triggered && !p->window_fetching
            && p->wx == (uint8_t)(p->x_pos + 7u)
            && (p->wx == 0u || !gb_is_cgb(gb))
            && p->fetch_step == FETCH_MAP_ADDR && p->fifo_count == 8u)
            p->insert_pixel = 1u;
    }
    if (object_fetch(gb))
        return;
    p->obj_run_fetched = 0u;
    pop_pixel(gb);
    fetcher_step(gb);
    if (p->x_pos == GB_SCREEN_WIDTH)
        mode3_end(gb);
}

/* --- Batched mode 3 (performance only) ------------------------------------ */

/* Running the pipeline dot by dot costs as much as the CPU, so mode 3 is
 * batched as SameBoy batches it (mode3_batching_length, display.c:
 * 1471-1505 and 1856-1869): as the fetch starts, the line's end is known
 * if nothing changes the registers the pipeline reads, 167 + SCX % 8 dots
 * later with only the background fetched (the object stand-in costs no
 * dots); the dots then pass without work and the line is drawn whole at
 * that dot. Any PPU register write before then first runs the dots held
 * back one by one (gb_ppu_write), with the registers they saw, so the
 * result is the pipeline's in every case; test_ppu's "batched mode 3"
 * compares the two paths. VRAM and OAM cannot change in mode 3: the CPU
 * is locked out (M7).
 * A line the window can reach is not batched: the fetcher is on the
 * window already (WX = 166), WY has matched with LCDC.5 set, or with
 * LCDC.5 clear and WX < 167 on a DMG, where the one-pixel push can
 * happen (display.c:1486), or a WY
 * check is pending. SameBoy leaves out the same lines, but can batch a
 * window line with no HBlank interrupt as 300 dots long, leaving the
 * batch whenever a read of STAT, LY or IF syncs its PPU; gb-c simply runs
 * those lines dot by dot. A line with an object selected is not batched
 * either: SameBoy batches it only as 300 dots with no HBlank interrupt
 * possible, under the same syncs (display.c:1495-1505). Nor is a line
 * whose mode 3 starts during an OAM DMA, which the PPU's reads meet
 * (display.c:1477; M10), or while a VRAM DMA is started (:1475). A
 * transfer started after the fetch does not break the batch, in SameBoy
 * either. */
#define BATCH_DOTS 167u

static void batch_start(gb_core_t *gb)
{
    gb_ppu *p = &gb->ppu;

    if (gb_dma_active(gb) || p->object_count != 0u || p->wx_triggered
        || gb->cpu.stopped || p->wy_check_in != 0u || gb->dma.hdma.on
        || (p->wy_triggered
            && ((p->lcdc & LCDC_WIN_ON) || (p->wx < 167u && !gb_is_cgb(gb)))))
        return;
    p->batched = 1u;
    p->batch_start = p->dot;
    p->batch_end = (uint16_t)(p->dot + BATCH_DOTS + (p->scx & 7u));
}

/* A WX = 166 match's request, on the DMG-C (ppu.h, PPU_WX_REQUESTED): the
 * fetch that starts reads LCDC.5, and with it set the line is the
 * window's from its first pixel, at column 1 of the counter's next row;
 * with it clear the request is lost. A photograph cannot tell this from
 * SameBoy's start as mode 3 ends unless LCDC.5 changes in between
 * (docs/research/dmg-revisions.md, 9). */
static void window_carry(gb_ppu *p)
{
    if (p->wx_triggered != PPU_WX_REQUESTED)
        return;
    p->wx_triggered = (p->lcdc & LCDC_WIN_ON) ? 1u : 0u;
    p->window_tile_x = 1u;
    p->window_y = (uint8_t)(p->window_y + p->wx_triggered);
}

/* The fetch starts, and its first dot runs at once: SameBoy enters its
 * mode 3 loop at mode_3_start, with no dot in between (display.c:
 * 1847-1870), which is also where a batch replays from. */
static void mode3_start(gb_core_t *gb)
{
    fifo_start(&gb->ppu);
    batch_start(gb);
    if (!gb->ppu.batched)
        mode3_dot(gb);
}

/* The batch's dots so far, run one by one: from here on the line is the
 * pipeline's. */
static void batch_replay(gb_core_t *gb)
{
    gb_ppu *p = &gb->ppu;
    uint16_t now = p->dot;

    if (!p->batched)
        return;
    p->batched = 0u;
    for (p->dot = p->batch_start; p->dot <= now; p->dot++)
        mode3_dot(gb);
    p->dot = now;
}

/* The fetcher's latches as the pipeline leaves them on a CGB, where a
 * later line can show them (wx_glitch_update, tile_data_read): the 21st
 * tile of the line fetched whole and the 22nd as far as the fetcher
 * gets, a step for each dot SCX % 8 adds to the line
 * (test_cgb_mode3's "batch leaves the latches" compares the two paths). */
static void batch_latches(gb_core_t *gb)
{
    gb_ppu *p = &gb->ppu;
    unsigned map = (p->lcdc & LCDC_BG_MAP) ? 0x1C00u : 0x1800u;
    unsigned steps = p->scx & 7u, i;

    p->fetch_row = (uint8_t)(p->line + p->scy);
    map += (p->fetch_row >> 3) * 32u;
    for (i = 0; i < 2u && (i == 0u || steps >= FETCH_LOW_ADDR); i++) {
        unsigned at = map + (((p->scx >> 3) + 20u + i) & 0x1Fu);

        p->fetch_tile = gb->vram[at];
        p->fetch_attr = gb->vram[0x2000u + at];
        p->fetch_addr = tile_row_addr(gb);
        if (i == 1u && steps < FETCH_HIGH_ADDR)
            break;
        p->fetch_lo = tile_data_read(gb);
        if (i == 1u && steps < FETCH_PUSH)
            break;
        p->fetch_addr++;
        p->fetch_hi = tile_data_read(gb);
    }
    p->fetch_step = (uint8_t)(steps < FETCH_PUSH ? steps : FETCH_PUSH);
}

/* The batch's last dot: the background of the whole line from the map at
 * (SCX + x, LY + SCY), the pixels the pipeline would have pushed with the
 * registers unchanged, mixed as they leave, with no object. */
static void batch_finish(gb_core_t *gb)
{
    gb_ppu *p = &gb->ppu;
    unsigned map = p->lcdc & LCDC_BG_MAP;
    unsigned y = (p->line + p->scy) & 0xFFu;
    int cgb = gb_is_cgb(gb);
    uint32_t tile = 0u;
    unsigned x;

    p->batched = 0u;
    for (x = 0; x < GB_SCREEN_WIDTH; x++) {
        unsigned at = (p->scx + x) & 0xFFu, bit = 7u - at % 8u;

        if (x == 0u || bit == 7u)
            tile = plane_tile(gb, map, at / 8u, y, cgb);
        output_pixel(gb,
                     (uint8_t)(((tile >> bit) & 1u)
                               | ((tile >> (bit + 7u)) & 2u) | tile >> 16),
                     0u);
    }
    p->x_pos = GB_SCREEN_WIDTH;
    if (cgb)
        batch_latches(gb);
    mode3_end(gb);
}

/* A frame boundary for the frontend (gb.h): the vblank callback, and
 * gb_run_frame() returns. A frame the panel does not show is handed over
 * blank: GB_PIXEL_LCD_OFF when the LCD is off or was just turned on, where
 * SameBoy fills its screen with its palette's fifth entry, the LCD-off
 * colour (phase-9.md, D29), and in STOP mode with the LCD on the raw shade
 * 0, its DMG palette's entry 0, which BGP does not reach
 * (GB_display_vblank, display.c:221-247; GB_update_dmg_palette, :13-28;
 * phase-6.md, D9). A write turning the LCD on ends its frame before LCDC
 * holds the new value (write_lcdc; memory.c:1514-1524), so with the LCD
 * on here only STOP mode gives shade 0. An SGB's frame is never blanked:
 * its picture is what the ICD hands over (display.c:225). A CGB's frame
 * with the LCD off is white, $7FFF, which SameBoy puts through the same
 * curve as any other colour (display.c:226-228; docs/research/
 * phase-15.md, step 4). A CGB's PPU runs on in STOP and its frames end at
 * VBlank (gb_ppu_stop), so STOP mode blanks none of them: the one after
 * the LCD turns on is white in STOP too (is_ppu_stopped, display.c:221). */
#define CGB_WHITE ((gb_pixel)0x7FFFu)

/* A CGB's panel holds its picture for a while after the last line of
 * VBlank it saw start, 144 to 152, so an LCD turned off and on in VBlank
 * comes back to it: the frame after, which the panel does not show, repeats
 * the picture instead of going blank (display.c:211-218). It does if its
 * VBlank comes before 144 lines and 1,820 clocks have passed, "just a few
 * cycles less than 4 lines", or 144 lines and 2,991 on the AGB, "no clue
 * where the AGB constant comes from (These are measured and confirmed)"
 * (:2203-2212, in 8 MiHz units; docs/research/phase-16.md, M7). */
uint32_t gb_ppu_repeat_clocks(const gb_core_t *gb)
{
    return 144u * LINE_DOTS + (gb_is_agb(gb) ? 2991u : 1820u);
}

static void end_frame(gb_core_t *gb, int blank, int vblank)
{
    gb_ppu *p = &gb->ppu;
    uint32_t most = gb_ppu_repeat_clocks(gb);

    p->vblank_line_clocks += p->clocks_since_vblank;
    if (p->vblank_line_clocks > most)
        p->vblank_line_clocks = most; /* never wraps */
    p->frame_repeated =
        vblank && blank && gb_is_cgb(gb) && p->vblank_line_clocks < most;
    if (blank && gb->framebuffer != NULL && !is_sgb(gb)) {
        int shade_0 = (p->lcdc & LCDC_ON) && gb->cpu.stopped;
        gb_pixel fill = gb_is_cgb(gb) ? CGB_WHITE
                        : shade_0     ? (gb_pixel)0u
                                      : GB_PIXEL_LCD_OFF;
        size_t i;

        for (i = 0; i < (size_t)GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT; i++)
            gb->framebuffer[i] = fill;
    }
    p->frame_ended = 1u;
    p->clocks_since_vblank = 0u;
    if (gb->callbacks.vblank != NULL)
        gb->callbacks.vblank(gb->callbacks.user);
}

/* --- Line and frame timing (M1, M3) --------------------------------------- */

/* The dots at which something happens on each kind of line, in order; the
 * last one ends the line. */
static const uint16_t visible_events[] = {DOT_LY,    DOT_MODE2, DOT_DMG_C_LYC,
                                          DOT_MODE3, DOT_FIFO,  LINE_DOTS};
static const uint16_t first_line_events[] = {DOT_FIRST_MODE3, DOT_FIRST_FIFO,
                                             LINE_DOTS};
static const uint16_t vblank_events[] = {DOT_VBLANK_LY, DOT_VBLANK_CMP,
                                         DOT_VBLANK, LINE_DOTS};
static const uint16_t last_line_events[] = {
    DOT_VBLANK_LY, DOT_153_LY_0, DOT_153_CMP_GAP, DOT_153_CMP_0, LINE_DOTS};
static const uint16_t cgb_last_line_events[] = {
    DOT_VBLANK_LY, DOT_VBLANK_CMP, DOT_153_CMP_GAP, DOT_153_CMP_0, LINE_DOTS};

/* The dot of the next event of the current line; while mode 3 draws,
 * every dot is one (gb_ppu_advance). */
static unsigned next_event(const gb_core_t *gb)
{
    const gb_ppu *p = &gb->ppu;
    const uint16_t *e = p->first_line                ? first_line_events
                        : p->line < VISIBLE_LINES    ? visible_events
                        : p->line < FRAME_LINES - 1u ? vblank_events
                        : gb_is_cgb_d_up(gb)         ? cgb_last_line_events
                                                     : last_line_events;

    while (*e <= p->dot)
        e++;
    return *e;
}

/* WY's condition holds until the frame ends (display.c:2242-2243); the
 * window line counter starts over after line 143 (mode3_end), and here
 * once more under a request that crosses VBlank, which an LCDC write may
 * have clocked since. */
static void start_frame(gb_ppu *p)
{
    p->line = 0u;
    p->wy_triggered = 0u;
    if (p->wx_triggered == PPU_WX_REQUESTED)
        p->window_y = 0xFFu;
}

/* A line ends on an SGB model. The host gets its horizontal reset after
 * a visible line and its vertical one after line 153 (display.c:2147,
 * 2247). The model's own frame is counted in lines, not read from LY:
 * each visible line that ends adds one, the 144th ends the frame, before
 * its reset, and only the end of line 153 starts the count over, so a
 * screen turned off and on moves the frame, or skips one (display.c:
 * 2142-2146, 2245; phase-13.md, M3, f and g; D30). */
static void sgb_line_end(gb_core_t *gb)
{
    gb_ppu *p = &gb->ppu;
    const gb_callbacks *cb = &gb->callbacks;

    if (p->line < VISIBLE_LINES) {
        p->lcd_line = (uint8_t)(p->lcd_line + 1u);
        if (p->lcd_line == VISIBLE_LINES)
            end_frame(gb, 0, 1);
        if (cb->icd_hreset != NULL)
            cb->icd_hreset(cb->user);
    } else if (p->line == FRAME_LINES - 1u) {
        p->lcd_line = 0u;
        if (cb->icd_vreset != NULL)
            cb->icd_vreset(cb->user);
    }
}

/* Dot 0 of a line. On lines 144-153 the comparator loses its value at
 * once (display.c:2144-2147, 2214-2219); on a visible line nothing is
 * seen before LY changes, but WY is checked against the line the
 * comparator still sees, the last one (display.c:1760-1761). On a DMG
 * this check is kept for parity with SameBoy and decides nothing found:
 * the value it sees was checked as the last line's OAM scan started, and
 * WY, LCDC.5 and the LCD switch change only through writes that schedule
 * a check of their own within 4 dots, before another write can land. Its
 * one unit test ("WY 0 after LCD on") turns red only with the LCD-on
 * check removed too. */
static void start_line(gb_core_t *gb)
{
    gb_ppu *p = &gb->ppu;

    p->dot = 0u;
    p->first_line = 0u;
    p->hblank_dot = 0u;
    if (is_sgb(gb))
        sgb_line_end(gb);
    if (++p->line == FRAME_LINES)
        start_frame(p);
    if (p->line >= VISIBLE_LINES) {
        compare_ly(gb, 0u, 0u);
    } else {
        /* Its mode 2 condition is up from here, lines 1-143, with no
         * update until LY changes: only a STAT or LYC write that
         * evaluates the line sees it (display.c:2135-2139). */
        if (p->line != 0u)
            p->irq_mode = PPU_IRQ_MODE2;
        wy_check(gb);
    }
}

/* Whether the comparator sees this line late (DOT_DMG_C_LYC): on the
 * DMG-C, but on line 0, whose comparator already holds 0 from line 153,
 * so the mode 2 condition has nothing to wait for. */
static int dmg_c_late_lyc(const gb_core_t *gb)
{
    return gb->model == GB_MODEL_DMG_C && gb->ppu.line != 0u;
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
        if (!gb_is_cgb(gb))
            p->mode = 0u;
        if (p->line != 0u) {
            p->irq_mode = PPU_IRQ_MODE2;
            p->ly_cmp_valid = 0u;
        }
        stat_update(gb);
        break;
    case DOT_MODE2:
        /* The scan starts; the mode 2 condition is seen once more and
         * then dropped for the rest of the scan, and WY is checked
         * against the new line (display.c:1789-1800). */
        p->mode = 2u;
        p->scan_index = 0u;
        p->object_count = 0u;
        p->irq_mode = PPU_IRQ_MODE2;
        if (dmg_c_late_lyc(gb)) { /* DMG_C_LYC; DOT_LY raised mode 2 */
            wy_check(gb);
            break;
        }
        compare_ly(gb, p->line, 1u);
        wy_check(gb);
        p->irq_mode = PPU_IRQ_NONE;
        stat_update(gb);
        break;
    case DOT_DMG_C_LYC:
        /* The DMG-C's comparator sees the line, 2 dots after the mode 2
         * condition rose, which holds until now so that the STAT line
         * does not drop between the two: gbmicrotest
         * lyc1_int_if_edge_a-_d against oam_int_if_edge_a-_d, checked on
         * a DMG-CPU-08 (nubo gpu/stat.rs, LYC_COMPARE_DOT; vibeEmu
         * ppu.rs, oam_irq_lead). SameBoy's DMG-B compares a dot earlier,
         * at the scan's first dot (display.c:1774-1798). */
        if (dmg_c_late_lyc(gb)) {
            compare_ly(gb, p->line, 1u);
            p->irq_mode = PPU_IRQ_NONE;
            stat_update(gb);
        }
        break;
    case DOT_MODE3:
        p->mode = 3u;
        stat_update(gb);
        break;
    case DOT_FIFO:
        window_carry(p);
        mode3_start(gb);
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
    case DOT_FIRST_FIFO:
        mode3_start(gb);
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
        if (p->line == VISIBLE_LINES && !p->stat_line && (p->stat & STAT_MODE2))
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
        /* Not the SGB's frame, which its line count ends (start_line;
         * display.c:2189-2199). */
        if (!is_sgb(gb))
            end_frame(gb, p->frame_hidden, 1);
        p->frame_hidden = 0u;
        break;
    case DOT_153_LY_0:
        /* Line 153: LY reads 0 while the comparator sees 153 for two
         * dots, then nothing, then 0 (Pan Docs, "Line 153";
         * display.c:2214-2238). The CGB-C's family takes these dots too,
         * but in double speed LY reads 153 until dot 8; the D and E see
         * 153 from dot 4 (cgb_last_line_events). SameBoy holds 153
         * through the gap on the D and E and in double speed (:2230),
         * and leaves a LYC write there out of the comparison (memory.c:
         * 1481, state 16): no line, with bit 2 kept (stat_update), is
         * the same and needs no case for the write. */
        if (!gb->cgb.double_speed)
            p->ly = 0u;
        compare_ly(gb, p->line, 1u);
        break;
    case DOT_153_CMP_GAP:
        p->ly = 0u;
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

/* The bus hands over ticks of 8 MiHz (bus.h) and the PPU runs dots, 2
 * ticks each at either speed (SameBoy GB_STATE_MACHINE(gb, display,
 * cycles, 2), display.c). In single speed they come in pairs. A lone
 * tick is double speed's, where a write to STAT or IF lands a T-cycle
 * into its M-cycle, half a dot (write_land.c). SameBoy keeps a signed
 * count of ticks, display_cycles, and a wait ends on the first tick that
 * makes it positive (GB_SLEEP, timing.h:25-32): each dot runs on its
 * first tick, and half_dot, 1 while the second is still to come, is all
 * of that count a CPU can see. A batched stretch waits for its last
 * dot's second tick (GB_BATCHPOINT, timing.h:34-40), but anything that
 * reads the PPU first runs it unbatched, so that is SameBoy's
 * bookkeeping (docs/research/phase-15.md, "Step 13 as built"). half_dot
 * is never 1 between two instructions, whose M-cycles are whole dots. */
void gb_ppu_advance(gb_core_t *gb, unsigned ticks)
{
    gb_ppu *p = &gb->ppu;
    unsigned clocks, total;

    if (p->half_dot | (ticks & 1u)) {
        if (p->half_dot && ticks > 0u) {
            ticks--;
            p->half_dot = 0u;
        }
        p->half_dot |= (uint8_t)(ticks & 1u);
        ticks++;
    }
    total = clocks = ticks / GB_TICKS_PER_CLOCK;

    p->clocks_since_vblank += clocks;
    if (!(p->lcdc & LCDC_ON) || (gb->cpu.stopped && !gb_is_cgb(gb))) {
        /* No VBlank with the LCD off: a blank frame ends when one frame's
         * clocks have passed since the last one, as SameBoy's artificial
         * VBlank does (cycles_since_vblank_callback, display.c:1595,
         * 1648-1655). Nor in STOP mode, where the DMG PPU does not advance
         * and keeps its state (display.c:1593-1599; phase-6.md, D9); a
         * CGB's runs on (gb_ppu_stop). */
        if (p->clocks_since_vblank >= GB_CLOCKS_PER_FRAME) {
            uint32_t late = p->clocks_since_vblank - GB_CLOCKS_PER_FRAME;

            end_frame(gb, 1, 0);
            p->clocks_since_vblank = late;
        }
        return;
    }
    while (clocks > 0u) {
        unsigned target;

        if (p->batched) {
            unsigned left = p->batch_end - p->dot;

            if (left > clocks)
                left = clocks;
            p->dot = (uint16_t)(p->dot + left);
            clocks -= left;
            if (p->dot == p->batch_end)
                batch_finish(gb);
            continue;
        }
        if (p->drawing) { /* every dot is an event */
            p->dot++;
            gb->stretch_clock = total - clocks;
            clocks--;
            mode3_dot(gb);
            /* A single-speed CGB whose scheduled WY check ran on a dot
             * that looks for the window's start looks for none on the
             * next (wy_just_checked, display.c:1554-1558, 1880-1882:
             * set in display_state 21, the pixels' loop). */
            if (run_wy_check(gb, 1u))
                p->wy_just_checked = (uint8_t)(gb_is_cgb(gb) && p->drawing == 1u
                                               && p->obj_step == PPU_OBJ_NONE);
            continue;
        }
        target = next_event(gb);
        unsigned step = target - p->dot;

        if (step > clocks)
            step = clocks;
        if (p->wy_check_in != 0u && step > p->wy_check_in)
            step = p->wy_check_in;
        /* 2 dots into mode 0 an armed VRAM DMA starts its block (dma.c) */
        if (gb->dma.hdma.on_hblank && p->hblank_dot != 0u
            && p->dot < p->hblank_dot + HDMA_DOTS
            && step >= p->hblank_dot + HDMA_DOTS - p->dot) {
            step = p->hblank_dot + HDMA_DOTS - p->dot;
            gb_hdma_hblank(gb);
        }
        p->dot = (uint16_t)(p->dot + step);
        clocks -= step;
        gb->stretch_clock = total - clocks - 1u;
        if (p->mode == 2u)
            scan_oam(gb, p->dot);
        if (p->dot == target) {
            if (p->first_line)
                first_line_event(gb);
            else if (p->line < VISIBLE_LINES)
                visible_event(gb);
            else
                vblank_event(gb);
            /* A line of VBlank starts, 153 aside, which has no event on that
             * dot: `clocks` more have been counted. */
            if (p->dot == DOT_VBLANK && p->line >= VISIBLE_LINES)
                p->vblank_line_clocks = clocks - p->clocks_since_vblank;
        }
        run_wy_check(gb, step);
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
 * before its mode 3 (display.c:1682-1700).
 * A single-speed CGB moves them otherwise (docs/research/phase-15.md,
 * step 6): OAM writes lock from the line's first dot and stay locked to
 * the end of mode 2, with no early VRAM lock (:1767-1771, 1818-1821);
 * OAM reads stay locked for the first dot of mode 0 on a CGB-D and E
 * (:2093); and the first line's mode 3 leaves VRAM free until its
 * fetcher starts, 5 dots in (:1698-1711).
 * In double speed three of those go back (step 12): OAM writes lock 2
 * dots into the line (:1767-1770), the first line's mode 3 locks VRAM
 * from its start (:1698-1699), and every lock outlasts mode 3 by a dot,
 * as STAT's mode does (:2090-2097; stat_mode()); there the CGB-C's
 * family leaves OAM reads free on the dot LY changes (:1775; step 17). */
#define LOCK_ALL                                                               \
    (GB_LOCK_OAM_READ | GB_LOCK_OAM_WRITE | GB_LOCK_VRAM_READ                  \
     | GB_LOCK_VRAM_WRITE)
unsigned gb_ppu_locks(const gb_core_t *gb)
{
    const gb_ppu *p = &gb->ppu;
    int cgb = gb_is_cgb(gb);
    int ds = gb->cgb.double_speed;

    if (!(p->lcdc & LCDC_ON))
        return 0u;
    if (p->drawing == 2u)
        return ds ? LOCK_ALL : gb_is_cgb_d_up(gb) ? GB_LOCK_OAM_READ : 0u;
    if (p->first_line && p->mode != 3u)
        return p->dot >= DOT_FIRST_OAM_W && p->dot < DOT_FIRST_MODE3
                   ? GB_LOCK_OAM_WRITE
                   : 0u;
    if (p->mode == 3u)
        return cgb && !ds && p->first_line && p->dot < DOT_FIRST_FIFO
                   ? GB_LOCK_OAM_READ | GB_LOCK_OAM_WRITE
                   : LOCK_ALL;
    if (p->mode == 2u)
        return p->dot < SCAN_ENTRY_37_READ || cgb
                   ? GB_LOCK_OAM_READ | GB_LOCK_OAM_WRITE
                   : GB_LOCK_OAM_READ | GB_LOCK_VRAM_READ;
    if (p->line < VISIBLE_LINES && p->dot <= DOT_LY && !p->first_line)
        return (p->dot == DOT_LY && !(ds && gb_is_cgb_early(gb))
                    ? GB_LOCK_OAM_READ
                    : 0u)
               | (cgb && (!ds || p->dot >= 2u) ? GB_LOCK_OAM_WRITE : 0u);
    return 0u;
}

/* The OAM row the scan is reading, as SameBoy's accessed_oam_row (display.c:
 * 1767-1826; phase-5.md, M2, D2): $00 from the line's start until entry 0
 * is read, then, after reading entry i, the row of entries i & ~1 plus one,
 * 8 * (i / 2) + 8, so $08 once entries 0 and 1 are read and $A0 once
 * entries 38 and 39 are; none from mode 3 on, in VBlank, with the LCD off
 * (GB_lcd_off, display.c:587) and on the first line after turning it on,
 * which scans no OAM (M9). The entries are counted whether or not an OAM
 * DMA keeps the scan from reading them (M10), as SameBoy sets the row in
 * either case. With scan_index entries read, i = scan_index - 1.
 * Like gb_ppu_locks(), it reports the PPU as far as it has run: a trigger
 * asks for it after the bus has paid the PPU its owed clocks and before
 * the access's own 4, where the locks are checked, so the row is the one
 * at the start of the access's M-cycle (phase-5.md, D3). */
uint8_t gb_ppu_oam_row(const gb_core_t *gb)
{
    const gb_ppu *p = &gb->ppu;

    if (!(p->lcdc & LCDC_ON) || p->first_line || p->line >= VISIBLE_LINES
        || p->dot >= DOT_MODE3)
        return GB_OAM_ROW_NONE;
    if (p->dot < DOT_MODE2 || p->scan_index == 0u)
        return 0x00u;
    return (uint8_t)(8u * ((p->scan_index - 1u) / 2u) + 8u);
}

/* --- Registers and lifecycle ---------------------------------------------- */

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

/* The DMG-0's boot ROM hands over earlier in the vertical blank: line 145,
 * dot 99, where gb-c's own run of dmg0_boot.bin stands at the same fetch
 * (tests/sameboy-compare/post-boot-dmg0.txt; docs/research/phase-12.md,
 * D20: SameBoy has no DMG-0). LY reads $91 and STAT $81 there, as Pan
 * Docs' table has them ("Power Up Sequence", DMG0 column), and the
 * comparator sees 145, so LYC = 0 does not match. */
#define POST_BOOT_LINE_DMG_0 145u
#define POST_BOOT_DOT_DMG_0  99u

/* The SGB's and the SGB2's boot ROM turns the LCD on and then waits for
 * line 144 four times after each of the six header packets it sends, so
 * it hands over at a fixed place in the frame: line 153 as the DMG-B's,
 * at dot 143 at the earliest, where SameBoy's SGB reads LY = $00 and STAT
 * = $85 too (tests/sameboy-compare/post-boot-sgb-*.txt). The header's
 * bits make it up to 28 dots later, which gb.c adds (sgb_boot_packets();
 * docs/research/phase-13.md, D5). */
#define POST_BOOT_DOT_SGB 143u

/* At power-on every register is 0, so the LCD is off, but OBP0 and OBP1,
 * $FF as after the boot ROM; SameBoy clears its whole state
 * (GB_reset_internal, gb.c:1716) and sets those two (gb.c:1781-1783).
 * With the LCD off the PPU sits at line 0, dot 0, as GB_lcd_off() leaves
 * it, until the boot ROM turns it on (M9, M11). */
/* The CGB-E's boot ROM hands over in the vertical blank too, at a place
 * that depends on the mode it chose (D9): line 144, dot 171, in CGB mode,
 * and line 148, dot 359, in compatibility mode, where SameBoy's
 * GB_MODEL_CGB_E stands at the $0100 fetch after cgbE_boot.bin with a
 * cartridge whose title no lookup of the boot ROM's runs on (measured at
 * commit ea667ad7: display state 13, the line's last wait, with 568 and
 * 192 ticks left, so 285 and 97 dots; tests/sameboy-compare/
 * post-boot-cgbe-*.txt read LY $90 and $94, STAT $81). Its palette
 * indexes are the boot ROM's last writes, and the objects' palettes 0
 * (docs/research/phase-15.md, M4, D9). A title the boot ROM looks up
 * hands over later; without a boot ROM the core holds no table of
 * titles (D19), so it keeps this place. */
#define POST_BOOT_CGB_LINE     144u
#define POST_BOOT_CGB_DOT      171u
#define POST_BOOT_CGB_DMG_LINE 148u
#define POST_BOOT_CGB_DMG_DOT  359u

static void post_boot_cgb(gb_core_t *gb)
{
    gb_ppu *p = &gb->ppu;
    int mode = gb_cgb_boot_path(gb);
    uint8_t line =
        (uint8_t)(mode ? POST_BOOT_CGB_LINE : POST_BOOT_CGB_DMG_LINE);

    p->line = line;
    p->dot = (uint16_t)(mode ? POST_BOOT_CGB_DOT : POST_BOOT_CGB_DMG_DOT);
    p->ly = line;
    p->ly_cmp = line;
    p->bgpi = mode ? 0xC0u : 0x88u;
    p->obpi = mode ? 0x81u : 0x90u;
}

/* cgbE_boot.bin writes white, $7FFF, to all 32 background colours; then on
 * its CGB path one $00 into OBPD's first byte, and on its DMG path palette
 * set $00 (D19) over BG palette 0 and OBJ palettes 0 and 1, which leaves
 * the indexes as post_boot_cgb() sets them ($C0 and $81, $88 and $90).
 * The other object colours keep their power-on bytes (read off SameBoy at
 * the $0100 handoff, tests/sameboy-compare/post-boot-cgbe-*.txt; Pan Docs,
 * "Compatibility palettes", the colours of set $00, its first entry). */
void gb_ppu_boot_palettes(gb_core_t *gb)
{
    static const uint16_t set00_bg[4] = {0x7FFFu, 0x1BEFu, 0x6180u, 0x0000u};
    static const uint16_t set00_obj[4] = {0x7FFFu, 0x421Fu, 0x1CF2u, 0x0000u};
    gb_ppu *p = &gb->ppu;
    unsigned i;

    for (i = 0; i < 32u; i++) {
        p->bg_palettes[2u * i] = 0xFFu;
        p->bg_palettes[2u * i + 1u] = 0x7Fu;
    }
    if (gb_cgb_boot_path(gb)) {
        p->obj_palettes[0] = 0x00u;
        return;
    }
    for (i = 0; i < 4u; i++) {
        p->bg_palettes[2u * i] = (uint8_t)set00_bg[i];
        p->bg_palettes[2u * i + 1u] = (uint8_t)(set00_bg[i] >> 8);
        p->obj_palettes[2u * i] = (uint8_t)set00_obj[i];
        p->obj_palettes[2u * i + 1u] = (uint8_t)(set00_obj[i] >> 8);
        p->obj_palettes[8u + 2u * i] = (uint8_t)set00_obj[i];
        p->obj_palettes[8u + 2u * i + 1u] = (uint8_t)(set00_obj[i] >> 8);
    }
}

static void power_on(gb_ppu *p, int cgb)
{
    uint8_t obp = cgb ? 0x00u : 0xFFu;

    memset(p, 0, sizeof *p);
    p->obp0 = obp;
    p->obp1 = obp;
    p->ly_cmp_valid = 1u;
    p->irq_mode = PPU_IRQ_NONE;
    p->window_y = 0xFFu;
}

void gb_ppu_reset(gb_core_t *gb, int power_on_state)
{
    gb_ppu *p = &gb->ppu;

    /* Every internal latch starts clear, as SameBoy's GB_reset() clears
     * its whole PPU state (gb.c:1716); the boot ROM's exit state is then
     * written over it. */
    power_on(p, gb_is_cgb(gb));
    p->vblank_line_clocks = gb_ppu_repeat_clocks(gb);
    if (power_on_state)
        return;
    p->lcdc = 0x91u;
    p->stat = 0x00u;
    p->scy = 0x00u;
    p->scx = 0x00u;
    p->lyc = 0x00u;
    p->bgp = 0xFCu;
    p->wy = 0x00u;
    p->wx = 0x00u;
    p->frame_ended = 0u;
    p->clocks_since_vblank = 0u;
    p->first_line = 0u;
    p->frame_hidden = 0u;
    p->line = POST_BOOT_LINE;
    p->dot = POST_BOOT_DOT;
    p->drawing = 0u;
    p->batched = 0u;
    p->ly = 0u;
    p->mode = 1u;
    p->irq_mode = PPU_IRQ_MODE1;
    p->ly_cmp = 0u;
    p->ly_cmp_valid = 1u;
    p->stat_line = 0u;
    p->wy_triggered = 0u;
    p->wy_check_in = 0u;
    p->window_y = 0xFFu; /* line 143 started it over */
    p->wx_triggered = 0u;
    if (gb_is_cgb(gb)) {
        post_boot_cgb(gb);
    } else if (gb->model == GB_MODEL_DMG_0) {
        p->line = POST_BOOT_LINE_DMG_0;
        p->dot = POST_BOOT_DOT_DMG_0;
        p->ly = POST_BOOT_LINE_DMG_0;
        p->ly_cmp = POST_BOOT_LINE_DMG_0;
    } else if (is_sgb(gb)) {
        p->dot = POST_BOOT_DOT_SGB;
        p->lcd_line = VISIBLE_LINES; /* the boot ROM's last frame's */
    }
    stat_update(gb);
}

/* STAT's mode bits. During the OAM scan with an OAM DMA active they read
 * 0, not 2 (SameBoy GB_STAT_update, display.c:526-528, which clears them
 * whenever it runs then, and GB_dma_run, memory.c:1889-1892, which sets
 * them back as the transfer ends during the scan; M10). SameBoy's update
 * runs as the scan starts and as DMA is written, so its STAT reads 0 for
 * the whole overlap, as here. In double speed they read 3 for a dot
 * longer: SameBoy clears them as the 160th pixel is drawn only in single
 * speed, and a dot later, with the interrupt's mode, in both
 * (display.c:2090-2103). */
static uint8_t stat_mode(const gb_core_t *gb)
{
    if (gb->ppu.mode == 2u && gb_dma_active(gb))
        return 0u;
    if (gb->ppu.drawing == 2u && gb->cgb.double_speed)
        return 3u;
    return gb->ppu.mode;
}

uint32_t gb_ppu_frame_dot(const gb_core_t *gb)
{
    return gb->ppu.line * LINE_DOTS + gb->ppu.dot;
}

void gb_ppu_unbatch(gb_core_t *gb)
{
    batch_replay(gb);
}

/* Whether an HBlank VRAM DMA armed now copies its first block at once:
 * STAT reads mode 0, the LCD off included, but on the dot before a
 * visible line's mode 2 (SameBoy write_high_memory, memory.c:1740-1742:
 * display_state 7, display.c:1789). The first line after the LCD turns on
 * never passes through that state (display.c:1661-1678). */
int gb_ppu_hdma_starts(const gb_core_t *gb)
{
    const gb_ppu *p = &gb->ppu;

    if (p->line < VISIBLE_LINES && p->dot == DOT_LY && !p->first_line)
        return 0;
    return stat_mode(gb) == 0u;
}

/* BGPD and OBPD, $FF69 and $FF6B, reach the palette memory on a CGB in
 * CGB mode, or while its boot ROM is mapped; after a boot into
 * compatibility mode they read $FF and drop writes, as SameBoy takes "a
 * broken Game & Watch Gallery 2 ROM on a real CGB" to show (memory.c:
 * 701-702, 1674-1678; docs/research/phase-15.md, M5). */
static int palette_ports_live(const gb_core_t *gb)
{
    return gb_is_cgb(gb) && (gb_cgb_mode(gb) || gb->boot_rom_mapped);
}

/* The PPU keeps the CPU out of the palette memories while it reads them:
 * from 3 dots after STAT reads mode 3, 2 on the first line after the LCD
 * is turned on, until 5 dots after it reads mode 0 (SameBoy
 * cgb_palettes_blocked, display.c:1707, 1842, 2113-2121), 3 dots after
 * the 160th pixel in double speed, where :2113 frees them.
 * A read then gives $FF and a write stores nothing, but still moves the
 * index on (memory.c:705-707, 1681-1687; SameSuite
 * ppu/blocking_bgpi_increase). */
static int palettes_blocked(const gb_core_t *gb)
{
    const gb_ppu *p = &gb->ppu;

    if (!(p->lcdc & LCDC_ON))
        return 0;
    if (p->mode == 3u)
        return p->dot
               >= (p->first_line ? DOT_FIRST_MODE3 + 2u : DOT_MODE3 + 3u);
    return p->hblank_dot != 0u
           && p->dot < p->hblank_dot + (gb->cgb.double_speed ? 3u : 5u);
}

/* STOP mode is entered, the PPU caught up: STOP read JOYP's lines first,
 * which syncs the bus (gb_cpu_joypad_lines). A CGB's PPU keeps running in
 * STOP mode (display.c:1593-1599, the DMG alone stops), but it can no
 * longer read OAM, VRAM or the palette memories, but for those the CPU
 * was locked out of as STOP came (SameBoy enter_stop_mode, sm83_cpu.c:
 * 356-367, and leave_stop_mode, :378-381): OAM and VRAM read $FF
 * (oam_read, vram_read; display.c:597-599, 826-828) and a pixel is black,
 * $0000 (display.c:760-761, 784-785). Mode 3 locks all three, so its
 * picture goes on; outside it the LCD shows black (Pan Docs, "Using the
 * STOP Instruction"; daid's stop_instr and stop_instr_gbc_mode3
 * photograph both). docboy draws the same two pictures
 * (stopcontroller.cpp:98-112, at 63fba7b0). The latch is read only while
 * the CPU is stopped, as SameBoy clears its flags on the wake, and a line
 * drawn in STOP is never batched (mode3_batching_length, display.c:1475).
 * SameBoy latches on every model; a DMG's PPU does not run in STOP, so it
 * never reads the latch. */
void gb_ppu_stop(gb_core_t *gb)
{
    gb_ppu *p = &gb->ppu;

    p->stop_blocked =
        (uint8_t)((~gb_ppu_locks(gb) & (GB_LOCK_OAM_READ | GB_LOCK_VRAM_READ))
                  | (palettes_blocked(gb) ? 0u : GB_STOP_PALETTES));
}

/* A data port's write stores at the index's bits 5-0, and with the
 * index's bit 7 set moves it on, its carry running into bit 6, which
 * reads 1 anyway (memory.c:1680-1695). */
static void palette_write(const gb_core_t *gb, uint8_t *palettes,
                          uint8_t *index, uint8_t value)
{
    if (!palettes_blocked(gb))
        palettes[*index & 0x3Fu] = value;
    if (*index & 0x80u)
        *index = (uint8_t)((*index + 1u) | 0x80u);
}

/* LY read. While the counter changes, a CGB answers with the old line and
 * the new one together, their AND: a bit reads 1 only if it is 1 in both.
 * That lasts one dot, and on the CGB-C and older a second one before it in
 * single speed, where they also hold line 153 a dot longer. Checked on a
 * CGB-E (AGE's lcd-align-ly-cgbE) and on a CGB-B and C (-cgbBC). docboy has
 * the rule as a table (ppu.cpp, generate_ly_update_table) and Gambatte as
 * `lyReg & (lyReg + 1)` (video.h, getLyReg), where SameBoy gives one line
 * or the other (docs/research/phase-15.md, "Step 21: LY read as it
 * changes"). */
static uint8_t ly_read(const gb_core_t *gb)
{
    const gb_ppu *p = &gb->ppu;
    int early_single = gb_is_cgb_early(gb) && !gb->cgb.double_speed;

    if (gb_is_cgb(gb) && p->line != 0u
        && (p->dot == DOT_VBLANK_LY
            || (early_single && p->dot == DOT_VBLANK_LY - 1u)))
        return (uint8_t)(p->line & (p->line - 1u));
    if (early_single && p->line == FRAME_LINES - 1u && p->dot == DOT_153_LY_0)
        return FRAME_LINES - 1u;
    return p->ly;
}

uint8_t gb_ppu_read(const gb_core_t *gb, uint8_t reg)
{
    const gb_ppu *p = &gb->ppu;

    switch (reg) {
    case 0x40:
        return p->lcdc;
    case 0x41: /* bit 7 reads 1 */
        return (uint8_t)(0x80u | p->stat | (p->lyc_flag << 2) | stat_mode(gb));
    case 0x42:
        return p->scy;
    case 0x43:
        return p->scx;
    case 0x44:
        return ly_read(gb);
    case 0x45:
        return p->lyc;
    case 0x47:
        return p->bgp;
    case 0x48:
        return p->obp0;
    case 0x49:
        return p->obp1;
    case 0x4A:
        return p->wy;
    case 0x4B:
        return p->wx;
    case 0x68: /* BGPI, OBPI: bit 6 reads 1, on any CGB (SameBoy
                * read_high_memory, memory.c:691-698) */
        return gb_is_cgb(gb) ? (uint8_t)(p->bgpi | 0x40u) : 0xFFu;
    case 0x6A:
        return gb_is_cgb(gb) ? (uint8_t)(p->obpi | 0x40u) : 0xFFu;
    case 0x69:
        return palette_ports_live(gb) && !palettes_blocked(gb)
                   ? p->bg_palettes[p->bgpi & 0x3Fu]
                   : 0xFFu;
    case 0x6B:
        return palette_ports_live(gb) && !palettes_blocked(gb)
                   ? p->obj_palettes[p->obpi & 0x3Fu]
                   : 0xFFu;
    default:
        return 0xFFu;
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
 * here so we don't exceed LCDC_PERIOD", memory.c:1519-1524). Either way
 * the window starts over: no WY match, its line counter before line 0, the
 * fetcher on the background (display.c:588, 1666-1667, 1713); and the
 * first line, which scans no OAM, has no object selected (display.c:
 * 1688-1689).
 * Clearing LCDC.5 while the window is being fetched turns off the one-pixel
 * push for the rest of the line (sm83_cpu.c:241-243). SameBoy reads the
 * fetcher there after the whole value lands; here the clear arrives with
 * LCDC's first step on every model but the MGB (write_land.c,
 * gb_land_write), so the fetcher is read a clock earlier (phase-12.md,
 * D25). Clearing LCDC.1 aborts an object fetch (object_fetch_abort), and
 * every LCDC write schedules a WY check (memory.c:1560). */
static void write_lcdc(gb_core_t *gb, uint8_t value)
{
    gb_ppu *p = &gb->ppu;
    uint8_t was_on = p->lcdc & LCDC_ON;

    /* Not on the SGB: its LCDC write has no such step (sm83_cpu.c:248-259
     * against :241-243; phase-13.md, M3, b). */
    if ((p->lcdc & LCDC_WIN_ON) && !(value & LCDC_WIN_ON) && p->window_fetching
        && !is_sgb(gb))
        p->no_insertion_glitch = 1u;
    /* Setting LCDC.5 while a WX = 166 request waits clocks the window's
     * line counter, before the fetch's own advance (window_carry). */
    if (p->wx_triggered == PPU_WX_REQUESTED && (value & ~p->lcdc & LCDC_WIN_ON))
        p->window_y++;
    object_fetch_abort(gb, value);
    /* Turned on: a frame ends first, while LCDC still holds the old
     * value, if more than 10 lines' clocks have passed since the last
     * one (memory.c:1519-1524). */
    if (!was_on && (value & LCDC_ON)
        && p->clocks_since_vblank > 10u * LINE_DOTS)
        end_frame(gb, 1, 0);
    p->lcdc = value;
    if (was_on == (value & LCDC_ON)) {
        schedule_wy_check(gb);
        return;
    }
    if (was_on)
        gb_hdma_lcd_off(gb); /* before STAT's mode falls to 0 (dma.c) */
    /* The LCD turned off in the middle of mode 3: the SGB's host has the
     * pixels that left, and no reset for the line (display.c:790-794). */
    if (p->drawing == 1u)
        icd_pixels(gb, p->lcd_x);
    start_frame(p);
    p->window_y = 0xFFu;
    p->wx_triggered = 0u;
    p->wy_check_in = 0u;
    p->wy_just_checked = 0u;    /* display.c:1647, as the display restarts */
    p->obj_step = PPU_OBJ_NONE; /* no fetch outlives the line it was on */
    p->dot = 0u;
    p->hblank_dot = 0u;
    p->fractional = 0u;
    p->drawing = 0u;
    p->batched = 0u;
    p->ly = 0u;
    p->mode = 0u;
    p->ly_cmp = 0u;
    p->ly_cmp_valid = 1u;
    p->object_count = 0u;
    /* The SGB's LCDC write puts the old value back for an instant
     * (write_land.c, gb_land_write; sm83_cpu.c:248-259), so in SameBoy a
     * write that turns the LCD off turns it on once more on the way, and
     * that ends a frame as turning it on does. */
    if (!(value & LCDC_ON) && is_sgb(gb)
        && p->clocks_since_vblank > 10u * LINE_DOTS)
        end_frame(gb, 1, 0);
    if (value & LCDC_ON) {
        p->frame_hidden = !is_sgb(gb);
        p->dot = (uint16_t)(DOT_LCD_ON + (gb_is_cgb(gb) ? 1u : 0u));
        p->first_line = 1u;
        gb->cgb.lcd_phase = (uint8_t)(gb->ppu_tick & 7u); /* cgb.h */
        p->irq_mode = PPU_IRQ_NONE;
        stat_update(gb);
        schedule_wy_check(gb);
    }
}

void gb_ppu_write(gb_core_t *gb, uint8_t reg, uint8_t value)
{
    gb_ppu *p = &gb->ppu;

    batch_replay(gb);

    switch (reg) {
    case 0x40:
        write_lcdc(gb, value);
        break;
    case 0x41:
        p->stat = (uint8_t)(value & STAT_SELECT);
#ifdef GB_HACKS
        /* HACK: (docs/HACKS.md, H5) in double speed a STAT write with the
         * mode 2 select set, landing a dot after the scan starts, on
         * the whole dot (display_cycles 0; half_dot is its -1), still
         * sees the mode 2 condition the scan's first dot dropped. SameBoy
         * memory.c:1568-1577, "Annoying edge timing case"; guarded by
         * sameboy_compare_ds-stat-write. */
        if (gb->cgb.double_speed && (value & STAT_MODE2)
            && p->line < VISIBLE_LINES && p->dot == DOT_MODE2 + 1u
            && !p->half_dot) {
            p->irq_mode = PPU_IRQ_MODE2;
            stat_update(gb);
            p->irq_mode = PPU_IRQ_NONE;
            break; /* in place of the write's own update (`else`) */
        }
#endif
        stat_update(gb);
        break;
    case 0x42:
        p->scy = value;
        break;
    case 0x43:
        p->scx = value;
        break;
    case 0x45:
        p->lyc = value;
#ifdef GB_HACKS
        /* HACK: (docs/HACKS.md, H4) on a CGB a LYC write in a line's
         * first two dots evaluates nothing: the line is seen again as LY
         * changes. SameBoy memory.c:1474-1480, its display_state 35,
         * "let the display routine call GB_STAT_update"; guarded by
         * sameboy_compare_ds-lyc-write. That state is a visible line's;
         * on the others the comparator sees no line on those dots and a
         * CGB's evaluation changes nothing (display.c:532), so the line
         * is not asked. The first line after the LCD turns on starts
         * past these dots, and past H5's. */
        if (gb_is_cgb(gb) && p->dot < DOT_LY - 1u)
            break;
#endif
        stat_update(gb);
        break;
    case 0x47:
        p->bgp = value;
        break;
    case 0x48:
        p->obp0 = value;
        break;
    case 0x49:
        p->obp1 = value;
        break;
    case 0x4A: /* memory.c:1458-1461 */
        p->wy = value;
        schedule_wy_check(gb);
        break;
    case 0x4B: /* memory.c:1430-1433 */
        p->wx = value;
        wx_glitch_update(gb);
        break;
    case 0x68: /* BGPI, OBPI: written on any CGB (memory.c:1664-1670) */
        if (gb_is_cgb(gb))
            p->bgpi = value;
        break;
    case 0x6A:
        if (gb_is_cgb(gb))
            p->obpi = value;
        break;
    case 0x69:
        if (palette_ports_live(gb))
            palette_write(gb, p->bg_palettes, &p->bgpi, value);
        break;
    case 0x6B:
        if (palette_ports_live(gb))
            palette_write(gb, p->obj_palettes, &p->obpi, value);
        break;
    default:
        break; /* LY is read-only; DMA ($FF46) is rung 6's */
    }
}
