/*
 * write_land.c - where inside its M-cycle a CPU write lands, by register
 * and model: SameBoy's conflict maps (sm83_cpu.c:30-82, 113-306), out of
 * bus.c since phase 15 (docs/research/phase-15.md, before step 13). The
 * bus (bus.c) runs the M-cycle around the write and calls this unit for
 * the write itself; this unit hands the PPU the T-cycles it lands after
 * through the bus (bus.h, gb_bus_run_owed, gb_bus_run_now).
 */
#include "write_land.h"
#include "core.h"

/* A CPU write to $FF00-$FF7F lands where SameBoy's dmg_conflict_map puts
 * it (sm83_cpu.c:56-68, 113-178; phase-4.md, D8). Those rung 3 needs:
 *   - IF one clock into the M-cycle (GB_CONFLICT_WRITE_CPU): a request
 *     the PPU raises in that first clock is overwritten by the CPU's
 *     value (Mooneye di_timing-GS, intr_1_2_timing-GS);
 *   - STAT, on DMG, as $FF for one clock and then the value
 *     (GB_CONFLICT_STAT_DMG; Pan Docs, "Spurious STAT interrupts"): every
 *     select bit is set for that clock, so the line rises if any condition
 *     holds. SameBoy's special case at display_state 7, which it calls "a
 *     hack" (sm83_cpu.c:153-159), was not copied by D8; F-1 Race needs
 *     it, and it is hack H2 (docs/HACKS.md; phase-7.md).
 * Rung 4 adds LCDC, on DMG one clock BEFORE the M-cycle starts
 * (GB_CONFLICT_DMG_LCDC, sm83_cpu.c:218-243: it applies the pending clocks
 * but 2, writes the old value with the new BG enable bit, applies one
 * more clock and writes the new value; "these interact directly with the
 * LCD, so they appear to be affected by it"): turning the LCD on or off is
 * seen one dot earlier than any other write (Mooneye lcdon_timing-GS), and
 * setting the BG enable bit one dot earlier still, by the pixel leaving
 * the FIFO on that dot (rung 5). The earlier write is the old value OR
 * the new bit 0 (sm83_cpu.c:237), so clearing the bit lands with the rest
 * of LCDC, 1 clock early. Of SameBoy's object fetch cases ("Hacks
 * ahead"), clearing LCDC.1 lands with the earlier write during an object
 * fetch or at pixel 0, a last-resort hack (docs/HACKS.md, H1). Rung 5
 * adds the scroll registers, which the fetcher reads: SCX 2 clocks before
 * the M-cycle (GB_CONFLICT_SCX_DMG_AND_CGB_DOUBLE, sm83_cpu.c:302-306) and
 * SCY 1 clock before (GB_CONFLICT_READ_NEW, sm83_cpu.c:137-141). WX lands as
 * the M-cycle starts, but for its first clock the window does not start on WX
 * being 6 more than the pixel about to leave (GB_CONFLICT_WX_DMG,
 * wx_just_changed, sm83_cpu.c:263-269).
 * An early write runs the PPU through the owed clocks but those it lands
 * before, and those clocks stay owed; nothing is owed only when a test
 * drives the bus with no M-cycle before, and the write then lands as the
 * M-cycle starts.
 * Rung 5's last part adds the palettes, which the pixel leaving the FIFO
 * reads: on DMG, BGP, OBP0 and OBP1 land 2 clocks before the M-cycle, and
 * for that first clock the PPU sees the old value OR the new one
 * (GB_CONFLICT_PALETTE_DMG, sm83_cpu.c:195-203; docboy last_bgp, citing
 * Mealybug m3_bgp_change; daid ppu_scanline_bgp). The OR is the same step
 * as LCDC's earlier write, whose OR covers the BG enable bit only.
 * A single-speed CGB has a map of its own (cgb_conflict_map, sm83_cpu.c:
 * 31-42; docs/research/phase-15.md, M9): its palettes land whole 2 clocks
 * before the M-cycle on the CGB-D and E and 1 clock before it on the
 * CGB-C's family (GB_CONFLICT_PALETTE_CGB, :205-216; step 17), LCDC, SCX
 * and SCY as it starts, and WX a clock in.
 * So has a CGB in double speed (cgb_double_conflict_map, :44-54; step
 * 13), where an M-cycle is 2 dots: SCX lands 2 T-cycles before the
 * M-cycle, a dot, and LCDC in two steps, all but bits 0 and 7 there and
 * the whole value as the M-cycle starts; STAT keeps its old bit 3, not
 * bit 6, for the first T-cycle, half a dot; LYC and WX land as the
 * M-cycle starts, and the palettes too. SCY does on the D and E, as
 * SameBoy, which names none there; on the CGB-C's family it lands with
 * SCX, a dot before: Gambatte's 15 pictures of a CGB-CPU-04 with SCY
 * written in double speed (scy/scy_during_m3*_ds_*_cgb04c.png), and its
 * own core lands the two registers alike (gambatte-core d819bad196,
 * libgambatte/src/video.cpp:513-522).
 * Every other write lands as the M-cycle starts (GB_CONFLICT_READ_OLD),
 * LYC included.
 * An AGB is a CGB-E here but for the write that turns the LCD off
 * (gb_land_write). */

/* The DMG-C (docs/research/phase-12.md, M5, D13): LCDC's first step
 * carries bits 2, 3, 4 and 6, the fetcher's, where the DMG-B's carries bit
 * 0 when it is set, and SCY lands with SCX, 2 clocks before the M-cycle.
 * Photographs of the blob revision show both (Mealybug *_dmg_blob.png;
 * docs/research/dmg-revisions.md, 1 and 2); SameBoy has no DMG-C.
 * SCX lands in two steps: bits 3 to 7, which the fetcher reads for the
 * map column, 2 clocks before the M-cycle as on the DMG-B, and bits 0 to
 * 2, which the pixel pipeline compares while it throws the first tile's
 * pixels away, 1 clock before. Gambatte's DMG-CPU-08 pictures show it
 * (scx_during_m3/scx_0761c0/scx_during_m3_2 and _3), and no DMG-B
 * photograph does, so the DMG-B keeps SameBoy's single step
 * (dmg-revisions.md, 8; nubo's WriteTiming::DmgScx models the same). */
#define DMG_C_LCDC_EARLY 0x5Cu

/* The SGB and the SGB2 (docs/research/phase-13.md, M3, a and b; D19):
 * SameBoy's sgb_conflict_map (sm83_cpu.c:70-82), which it heads "Todo:
 * Verify on an SGB1". A palette lands whole 1 clock before the M-cycle
 * (GB_CONFLICT_READ_NEW). LCDC's new value lands 2 clocks before and
 * the old one comes back at once, then the new one lands for good a
 * clock later (GB_CONFLICT_SGB_LCDC, sm83_cpu.c:248-259, "Hack to force
 * aborting object fetch"): what a write does as it lands happens a clock
 * early, an object fetch's abort and the LCD turning off among them,
 * but the PPU reads the old value for that clock, with no OR of bit 0
 * and no pixel 0 case. */
static int is_sgb(const gb_core_t *gb)
{
    return gb->model == GB_MODEL_SGB_NTSC || gb->model == GB_MODEL_SGB_PAL
           || gb->model == GB_MODEL_SGB2;
}

/* The T-cycles before its M-cycle at which a write to addr lands. */
static unsigned lands_early(const gb_core_t *gb, uint16_t addr)
{
    if (gb_is_cgb(gb) && gb->cgb.double_speed)
        return addr == 0xFF40u || addr == 0xFF43u
                       || (addr == 0xFF42u && gb_is_cgb_early(gb))
                   ? 2u
                   : 0u;
    if (gb_is_cgb(gb)) /* 2 on the D and E, 1 on the C's family */
        return addr >= 0xFF47u && addr <= 0xFF49u
                   ? (gb_is_cgb_early(gb) ? 1u : 2u)
                   : 0u;
    switch (addr) {
    case 0xFF40u:
        return 2u; /* LCDC: its first step; the rest 1 */
    case 0xFF42u:  /* SCY: with SCX on the DMG-C */
        return gb->model == GB_MODEL_DMG_C ? 2u : 1u;
    case 0xFF43u: /* SCX */
        return 2u;
    case 0xFF47u: /* BGP */
    case 0xFF48u: /* OBP0 */
    case 0xFF49u: /* OBP1 */
        return is_sgb(gb) ? 1u : 2u;
    default:
        return 0u;
    }
}

static unsigned land(gb_core_t *gb, uint16_t addr, uint8_t value)
{
    unsigned early = lands_early(gb, addr);

    if (early > 0u) {
        gb_bus_run_owed(gb, early);
        if (is_sgb(gb)) {
            if (addr == 0xFF40u) {
                uint8_t old = gb_bus_read(gb, addr);

                /* A PPU just turned on does nothing in its first clock
                 * (display.c:1660-1662), so the clock of the old value
                 * shows only in an LCD that stays on: one turned off is
                 * off from here, and one turned on a clock later. */
                if (!((old ^ value) & 0x80u) || (old & 0x80u))
                    gb_bus_write(gb, addr, value);
                if (!((old ^ value) & 0x80u))
                    gb_bus_write(gb, addr, old);
                gb_bus_run_owed(gb, 1u);
            }
        } else if (gb_is_cgb(gb) && addr == 0xFF40u) {
            /* Double speed: LCDC's first step keeps the old bits 0 and
             * 7, and the PPU's flag of a change of bit 4 is up for the
             * 2 T-cycles to the second, one dot
             * (GB_CONFLICT_LCDC_CGB_DOUBLE, sm83_cpu.c:283-295). */
            uint8_t old = gb->ppu.lcdc;

            gb_bus_write(gb, addr, (uint8_t)((value & ~0x81u) | (old & 0x81u)));
            gb->ppu.tile_sel_glitch = ((old ^ value) & 0x10u) ? 1u : 0u;
            gb_bus_run_owed(gb, 0u);
            gb->ppu.tile_sel_glitch = 0u;
        } else if (addr == 0xFF43u && gb->model == GB_MODEL_DMG_C) {
            /* The DMG-C's SCX in two steps: the fetcher's five bits
             * here, the discard comparator's three a clock later. */
            uint8_t old = gb_bus_read(gb, addr);

            gb_bus_write(gb, addr, (uint8_t)((old & 0x07u) | (value & 0xF8u)));
            gb_bus_run_owed(gb, 1u);
        } else if (!gb_is_cgb(gb) && addr != 0xFF42u && addr != 0xFF43u) {
            /* One clock of the old value OR the new bits: LCDC's BG enable
             * bit, or the whole palette; on the DMG-C, LCDC's fetcher bits
             * replace the old ones instead. */
            uint8_t ored = addr == 0xFF40u ? (uint8_t)(value & 0x01u) : value;
            uint8_t old = gb_bus_read(gb, addr);

            if (addr == 0xFF40u && gb->model == GB_MODEL_DMG_C) {
                ored = (uint8_t)(value & DMG_C_LCDC_EARLY);
                old = (uint8_t)(old & ~DMG_C_LCDC_EARLY);
            }

            /* Clearing LCDC.5 travels with this step on the DMG-0, B and
             * C, a clock before SameBoy's DMG lands it: Mealybug's
             * m3_lcdc_win_en_change_multiple_wx photographs, _dmg_b and
             * _dmg_blob (phase-12.md, D25). The MGB keeps SameBoy's. */
            if (addr == 0xFF40u && gb->model != GB_MODEL_MGB)
                old = (uint8_t)(old & (value | ~0x20u));
#ifdef GB_HACKS
            /* HACK: (docs/HACKS.md, H1; gb_ppu_obj_clear_lands_early)
             * clearing LCDC.1 lands with this write during an object
             * fetch or at pixel 0 (SameBoy sm83_cpu.c:230-235). */
            if (addr == 0xFF40u && !(value & 0x02u)
                && gb_ppu_obj_clear_lands_early(gb))
                old = (uint8_t)(old & ~0x02u);
#endif
            gb_bus_write(gb, addr, (uint8_t)(old | ored));
            gb_bus_run_owed(gb, 1u);
        }
        gb_bus_write(gb, addr, value);
        return 0u;
    }
    gb_bus_sync(gb);
    /* IF, and a CGB's LYC and WX, a clock into the landing
     * (GB_CONFLICT_WRITE_CPU, sm83_cpu.c:33-34, 41, 143-147). */
    if (addr == 0xFF0Fu
        || ((addr == 0xFF45u || addr == 0xFF4Bu) && gb_is_cgb(gb)
            && !gb->cgb.double_speed)) {
        gb_bus_run_now(gb, 1u);
        gb_bus_write(gb, addr, value);
        return 1u;
    }
    if (addr == 0xFF41u && gb_is_cgb(gb)) {
        /* A CGB's STAT keeps its old bit 6 for the write's first clock
         * (GB_CONFLICT_STAT_CGB, sm83_cpu.c:168-178); in double speed
         * its old bit 3, for a T-cycle (GB_CONFLICT_STAT_CGB_DOUBLE,
         * :301-309). */
        uint8_t old = gb_bus_read(gb, addr);
        uint8_t keep = gb->cgb.double_speed ? 0x08u : 0x40u;

        gb_bus_write(gb, addr, (uint8_t)((old & keep) | (value & ~keep)));
        gb_bus_run_now(gb, 1u);
        gb_bus_write(gb, addr, value);
        return 1u;
    }
    if (addr == 0xFF41u) {
#ifdef GB_HACKS
        /* HACK: (docs/HACKS.md, H2; gb_ppu_stat_write_conflict) not $FF
         * at the HBlank to OAM edge with the mode 0 select alone. */
        gb_bus_write(gb, addr, gb_ppu_stat_write_conflict(gb));
#else
        gb_bus_write(gb, addr, 0xFFu);
#endif
        gb_bus_run_now(gb, 1u);
        gb_bus_write(gb, addr, value);
        return 1u;
    }
    /* A DMG's WX, and a CGB's LCDC when its bit 4 changes: the PPU's
     * flag of each is up for the write's first clock (GB_CONFLICT_WX_DMG,
     * GB_CONFLICT_LCDC_CGB, sm83_cpu.c:263-281, which raises LCDC's when
     * the bit is cleared only; ppu.c, tile_data_read). */
    if ((addr == 0xFF4Bu && !gb_is_cgb(gb))
        || (addr == 0xFF40u && gb_is_cgb(gb)
            && ((gb->ppu.lcdc ^ value) & 0x10u))) {
        gb_bus_write(gb, addr, value);
        gb->ppu.wx_just_changed = addr == 0xFF4Bu ? 1u : 0u;
        gb->ppu.tile_sel_glitch = addr == 0xFF40u ? 1u : 0u;
        gb_bus_run_now(gb, 1u);
        gb->ppu.wx_just_changed = gb->ppu.tile_sel_glitch = 0u;
        return 1u;
    }
    gb_bus_cpu_write(gb, addr, value);
    return 0u;
}

/* An AGB's LCD stays on for half an M-cycle after LCDC.7 is cleared in
 * single speed (docs/research/phase-16.md, M9, "Step 8 as built"): the
 * clear lands 2 T-cycles into the M-cycle, 2 dots, so what the PPU
 * raises in them still reaches IF. The rest of the value is left where
 * a CGB's lands, which no dump measures. TCAGBD, 8.2, has the LCD "on
 * for 1 more cycle"; a GBA's and a GBA SP's dumps of AntonioND's
 * gbc-hw-tests, vbl_mode1_lcdoff_dmg_mode and _gbc_mode, ask for 2
 * T-cycles or more in single speed. In double speed they fit any delay
 * up to 2 T-cycles, none included, so there the clear lands as SameBoy's
 * does, with the CGB's (maintainer's decision, 2026-12-24). */
#define AGB_LCD_OFF_AT 2u

unsigned gb_land_write(gb_core_t *gb, uint16_t addr, uint8_t value)
{
    unsigned at;

    if (addr != 0xFF40u || !gb_is_agb(gb) || gb->cgb.double_speed
        || !(gb->ppu.lcdc & 0x80u) || (value & 0x80u))
        return land(gb, addr, value);
    at = land(gb, addr, (uint8_t)(value | 0x80u));
    gb_bus_run_now(gb, AGB_LCD_OFF_AT - at);
    gb_bus_write(gb, addr, value);
    return AGB_LCD_OFF_AT;
}
