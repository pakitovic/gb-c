/*
 * ppu.h - the DMG PPU (ppu.c; phase-4.md, M1-M6, M9, M12, D1).
 * Private to src/core, which reaches it through core.h.
 */
#ifndef GB_CORE_PPU_H
#define GB_CORE_PPU_H

#include "gb/gb.h"

#include <stdint.h>

typedef struct gb_ppu {
    /* Registers $FF40-$FF4B but DMA (Pan Docs, "LCD Control", "LCD Status
     * Registers", "Scrolling", "Palettes"). */
    uint8_t lcdc;
    uint8_t stat; /* bits 6-3, the interrupt selects */
    uint8_t scy, scx;
    uint8_t ly; /* what LY reads */
    uint8_t lyc;
    uint8_t bgp, obp0, obp1;
    uint8_t wy, wx;
    /* BGPI and OBPI, $FF68 and $FF6A, as written: the CGB's palette
     * indexes (docs/research/phase-15.md, M4, M5), and the two palette
     * memories they address through BGPD and OBPD, eight palettes of four
     * 15-bit colours each, little-endian (Pan Docs, "LCD Color Palettes
     * (CGB only)"; SameBoy background_palettes_data, object_palettes_data).
     * A CGB's state alone holds them (state_cgb.c). */
    uint8_t bgpi, obpi;
    uint8_t bg_palettes[64], obj_palettes[64];

    uint8_t line;       /* 0-153 */
    uint16_t dot;       /* 0-456 into the line */
    uint8_t mode;       /* what STAT bits 1-0 read */
    uint8_t first_line; /* the first line after turning the LCD on (M9) */

    /* The STAT interrupt line (M1, M2), as SameBoy splits it
     * (GB_STAT_update, display.c:523-560): the LY value the comparator
     * sees, which is not LY at every dot and is no value at all for a few
     * dots around each LY change (ly_cmp_valid = 0); STAT bit 2, set and
     * cleared only when the comparator is evaluated; the LYC half of the
     * line, which keeps its level while the comparator sees no value; the
     * mode the interrupt logic sees, which is not STAT's (PPU_IRQ_* in
     * ppu.c); and the line itself. */
    uint8_t ly_cmp;
    uint8_t ly_cmp_valid;
    uint8_t lyc_flag;
    uint8_t lyc_line;
    uint8_t irq_mode;
    uint8_t stat_line;

    /* Mode 2 (M4): the OAM entry read next, 0-40 (the OAM row the
     * corruption bug needs follows from it, gb_ppu_oam_row()), and the
     * objects selected: their OAM index and the Y and X the scan read,
     * sorted as SameBoy's visible_objs (display.c:611-651), the next to
     * fetch last: smallest X, then earliest in OAM. Mode 3 drops each one once
     * fetched or passed. */
    uint8_t scan_index;
    uint8_t object_count;
    uint8_t object_index[10];
    uint8_t object_y[10];
    uint8_t object_x[10];
    /* The PPU's two OAM data latches, the even and the odd byte of the
     * last word it read: the scan's Y and X, then the tile and attributes
     * of the object fetched in mode 3 (SameBoy mode2_y_bus, and
     * mode2_x_bus in a union with object_flags, "They're the same bus",
     * gb.h:606-611). An OAM DMA keeps the scan from reloading them (M10). */
    uint8_t oam_even, oam_odd;

    /* Mode 3's object fetch (M5; SameBoy display.c:1942-2030): obj_step,
     * where it is (PPU_OBJ_* in ppu.c); obj_lo, its low tile byte. The OBJ
     * FIFO is four 8-bit shift registers, leftmost pixel in bit 7: the
     * colour's low and high bits, OBP1 selected, behind the background;
     * obj_fifo_count entries left, transparent past the last pixel. */
    uint8_t obj_step;
    /* obj_run_fetched: an object's high tile byte has been read since
     * the last pixel left, so the objects stacked at the same X are
     * fetched outside SameBoy's during_object_fetch, which that read
     * clears and only the next pixel's dot sets again (display.c:1951,
     * 2000, 2030): clearing LCDC.1 neither aborts them nor lands early. */
    uint8_t obj_run_fetched;
    uint8_t obj_lo;
    uint8_t obj_fifo_lo, obj_fifo_hi, obj_fifo_pal, obj_fifo_behind;
    uint8_t obj_fifo_count;
    /* A CGB's OBJ FIFO also holds, per entry, the palette's bits 2 and 1
     * as two more shift registers (obj_fifo_pal is bit 0, OBP1 on a DMG),
     * and the OAM index of the object that drew it, which decides an
     * overlap when objects are ordered by index (M6; SameBoy
     * GB_fifo_item_t.priority, fifo_overlay_object_row, display.c:
     * 125-145): obj_fifo_index[(obj_fifo_head + i) & 7] is entry i,
     * entry 0 leaving next. */
    uint8_t obj_fifo_pal1, obj_fifo_pal2;
    uint8_t obj_fifo_index[8];
    uint8_t obj_fifo_head;

    /* The window (M5; Pan Docs, "Window"), as SameBoy's DMG paths
     * (display.c:508-521, 916-1107, 1870-1945, 2077-2087): wy_triggered,
     * WY matched the line the comparator sees in this frame; wy_check_in,
     * the dots left to a WY check a WY or LCDC write scheduled, or 0;
     * window_y, the window's line counter (0xFF before its first line);
     * wx_triggered, the fetcher is on the window, or PPU_WX_REQUESTED
     * between a DMG-C's WX = 166 match and the next mode 3, which starts
     * on the window if LCDC.5 is set by then (Gambatte's win_draw_start,
     * libgambatte/src/video/ppu.cpp; vibeEmu's dmg_window_start_pending,
     * ppu.rs; docs/research/dmg-revisions.md, 9); window_tile_x, the
     * window map column it fetches next; window_fetching, the window has
     * just restarted the fetcher and no pixel has left since (SameBoy's
     * window_is_being_fetched); insert_pixel, a colour 0 pixel leaves
     * next without shifting the FIFO; no_insertion_glitch, an LCDC write
     * cleared LCDC.5 while the window was being fetched, which turns off
     * the one-pixel push of this line; wx_just_changed, the clock right
     * after a WX write lands. */
#define PPU_WX_REQUESTED 2u
    uint8_t wy_triggered;
    uint8_t wy_check_in;
    uint8_t window_y;
    uint8_t wx_triggered;
    uint8_t window_tile_x;
    uint8_t window_fetching;
    uint8_t insert_pixel;
    uint8_t no_insertion_glitch;
    uint8_t wx_just_changed;

    /* Mode 3 (M5): the background fetcher and the BG FIFO, as SameBoy's
     * (advance_fetcher_state_machine, render_pixel_if_possible). drawing
     * is 1 while pixels leave the FIFO, one per dot, and 2 for the dot
     * after the last one. x_pos is SameBoy's position_in_line: it counts
     * from -16 (as uint8_t) through the pixels thrown away, then 0-159
     * for the pixels drawn; lcd_x is the screen column written next. The
     * FIFO is two 8-bit shift registers, the low and high bit planes,
     * leftmost pixel in bit 7, with fifo_count pixels left. The fetcher
     * runs fetch_step 0-6, two dots per VRAM read (address, then data),
     * with fetch_addr the address latched for the read. */
    uint8_t drawing;
    uint8_t x_pos;
    uint8_t lcd_x;
    uint8_t fifo_lo, fifo_hi, fifo_count;
    /* A CGB's tile attributes travel with the FIFO's load, which is always
     * one fetch: fetch_attr is read from VRAM bank 1 with the tile index,
     * fifo_attr goes with the eight pixels (palette, bits 2-0; priority,
     * bit 7). 0 on any other model (M6; Pan Docs, "BG Map Attributes";
     * SameBoy display.c:957-963). */
    uint8_t fetch_attr, fifo_attr;
    /* A CGB's line (docs/research/phase-15.md, M7, step 6): wx_glitch,
     * the window comparator matches and holds the fetcher; fractional,
     * a pixel of the first tile left before SCX's low bits matched
     * (SameBoy's cgb_wx_glitch, line_has_fractional_scrolling); hblank_dot, the
     * dot STAT read mode 0 on this line, 0 before it, from which the palette
     * memories stay locked 5 dots. */
    uint8_t wx_glitch, fractional;
    uint16_t hblank_dot;
    /* A CGB's writes in mode 3 (step 7): fetch_row, the map's row as the
     * fetcher read the tile's index, which its two data reads keep (a
     * CGB-D and E; SameBoy's fetcher_y, display.c:945-948, 974);
     * tile_sel_glitch, the clock on which a write changed LCDC.4 (bus.c),
     * and sel_data, the last tile data byte read with unsigned tile
     * numbers, which a read on that clock can give (ppu.c,
     * tile_data_read); wy_just_checked, a scheduled WY check ran on a
     * pixel's dot, and the next dot starts no window (SameBoy's flag of
     * that name, display.c:1556-1558, 1880-1882). */
    uint8_t fetch_row, tile_sel_glitch, sel_data, wy_just_checked;
    /* A CGB's STOP (step 8): the PPU's reads STOP mode blocks, latched as
     * it is entered, GB_LOCK_OAM_READ, GB_LOCK_VRAM_READ and
     * GB_STOP_PALETTES (ppu.c, gb_ppu_stop). Read only while the CPU is
     * stopped; the next STOP sets it again. */
    uint8_t stop_blocked;
    /* The dot under way has run on its first tick and its second is
     * still to come (ppu.c, gb_ppu_advance): double speed, inside an
     * M-cycle. 0 between instructions, so no state holds it. */
    uint8_t half_dot;
    /* A CGB's VRAM read on the dot after mode 3 (step 9; ppu.c,
     * gb_ppu_vram_bus_read): the fetcher's last map entry and tile data
     * addresses, offsets into VRAM, the data's with its bank as SameBoy's
     * last_tile_data_address has it, though no read sees the bank (SameBoy's
     * last_tile_index_address and last_tile_data_address), and the last
     * byte the CPU's or the DMA's VRAM read gave (cpu_vram_bus). */
    uint16_t index_addr, data_addr;
    uint8_t vram_bus;
    /* Debug state, not hardware: 1 if the FIFO's current load was fetched
     * on the window. Read only by the layer mask in output_pixel(), never
     * by a timing decision (debug-layers.md, point 3; phase-9.md, D16). A
     * load's eight pixels always come from one fetcher, and the colour 0
     * pixel a DMG pushes where WX would start the window counts as
     * background. */
    uint8_t fifo_window;
    uint8_t fetch_step;
    uint8_t fetch_tile, fetch_lo, fetch_hi;
    uint16_t fetch_addr;
    /* The LCD's capture of column 0 (phase-12.md, M7, D19): first_px is 1
     * from the dot pixel 0 leaves to the next one, with its BG colour and
     * object pixel, mixed again on that dot. The panel's side, as the
     * framebuffer it writes: left out of a state, and a load clears it
     * (state.c). */
    uint8_t first_px, first_px_colour, first_px_obj;
    /* SameBoy's batched mode 3 (mode3_batching_length): the dots of a
     * line drawn whole when it ends, batch_start to batch_end, unless a
     * register write replays them one by one first (ppu.c). Not hardware
     * state: the dots it holds back are exactly the ones the pipeline
     * would run with the registers unchanged. */
    uint8_t batched;
    uint16_t batch_start, batch_end;

    /* Frame boundaries for gb_run_frame(): set at VBlank, or with the LCD
     * off once a frame's clocks have passed since the last one. */
    uint8_t frame_ended;
    uint32_t clocks_since_vblank;
    /* The frame after the LCD is turned on, which the panel does not show
     * (M9). */
    uint8_t frame_hidden;
    /* A CGB's hidden frame that repeats the picture before it (end_frame):
     * the clocks from the last line of VBlank to start to the last frame
     * boundary, modulo 2^32, so with clocks_since_vblank those since that
     * line; and what gb_frame_repeated() answers, which no state holds. */
    uint32_t vblank_line_clocks;
    uint8_t frame_repeated;
    /* SGB models only: the visible lines ended since line 153 last did.
     * Turning the LCD off and on does not clear it, and it wraps as
     * SameBoy's does (current_lcd_line, a uint8_t, gb.h:619). Their frame
     * ends when it reaches 144 (phase-13.md, M3, f and g; D30). */
    uint8_t lcd_line;
} gb_ppu;

/* Power-on state if power_on, else the DMG boot ROM's handoff at $0100
 * (phase-4.md, D9). */
void gb_ppu_reset(gb_core_t *gb, int power_on);
/* The palettes a CGB's boot ROM leaves at $0100 over the power-on ones
 * (gb.c), for its path (gb_cgb_boot_path()). */
void gb_ppu_boot_palettes(gb_core_t *gb);
/* Runs the PPU for that many ticks of 8 MiHz, 2 to a dot (bus.h). */
void gb_ppu_advance(gb_core_t *gb, unsigned ticks);
/* STOP mode is entered (gb_cpu_div_reset): latches what a CGB's
 * PPU cannot read while it lasts (stop_blocked). */
void gb_ppu_stop(gb_core_t *gb);
/* The PPU's locks on the CPU's access to VRAM and OAM at the current dot
 * (M7): a set of GB_LOCK_* bits. */
#define GB_LOCK_OAM_READ   0x01u
#define GB_LOCK_OAM_WRITE  0x02u
#define GB_LOCK_VRAM_READ  0x04u
#define GB_LOCK_VRAM_WRITE 0x08u
unsigned gb_ppu_locks(const gb_core_t *gb);
/* Not a lock: STOP mode blocks the PPU's palette reads (stop_blocked). */
#define GB_STOP_PALETTES 0x10u
/* The byte offset in OAM of the 8-byte row the OAM scan is reading at the
 * current dot, $00-$A0, or GB_OAM_ROW_NONE when it reads none (phase 5,
 * docs/research/phase-5.md, M2, D2): what the OAM corruption bug
 * corrupts. */
#define GB_OAM_ROW_NONE  0xFFu
uint8_t gb_ppu_oam_row(const gb_core_t *gb);
/* $FF40-$FF4B, reg = $40-$4B. */
uint8_t gb_ppu_read(const gb_core_t *gb, uint8_t reg);
/* 1 if an HBlank VRAM DMA armed now starts its first block (ppu.c). */
int gb_ppu_hdma_starts(const gb_core_t *gb);
/* The clocks since a line of VBlank last started within which a frame the
 * panel does not show repeats the picture before it, by model (ppu.c). */
uint32_t gb_ppu_repeat_clocks(const gb_core_t *gb);
/* The dot the PPU has run to, counted from line 0's first. */
uint32_t gb_ppu_frame_dot(const gb_core_t *gb);
/* Runs the dots a batched mode 3 holds back, so that a VRAM DMA started
 * inside it meets the fetches the line makes (dma.c, gb_hdma_run). */
void gb_ppu_unbatch(gb_core_t *gb);
/* A VRAM read of the CPU or the OAM DMA at addr, $8000-$9FFF, in the
 * CPU's bank, not locked (ppu.c). */
uint8_t gb_ppu_vram_bus_read(gb_core_t *gb, uint16_t addr);
void gb_ppu_write(gb_core_t *gb, uint8_t reg, uint8_t value);
#ifdef GB_HACKS
/* HACK: (docs/HACKS.md, H1) whether clearing LCDC.1 now lands with the
 * earlier of LCDC's two writes (write_land.c, gb_land_write). */
int gb_ppu_obj_clear_lands_early(const gb_core_t *gb);
/* HACK: (docs/HACKS.md, H2) the value a DMG STAT write holds for its first
 * clock: $FF, or $FF without the mode 2 select at the HBlank to OAM edge
 * (write_land.c, gb_land_write). */
uint8_t gb_ppu_stat_write_conflict(const gb_core_t *gb);
#endif

#endif /* GB_CORE_PPU_H */
