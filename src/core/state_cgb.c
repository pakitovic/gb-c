/*
 * state_cgb.c - the CGB's blocks of a save state (docs/research/
 * phase-15.md, D13, D23), walked after every other block and only for a
 * CGB model, so that a DMG family model's state keeps its bytes, its
 * format version and its committed digests. Each step of phase 15 adds
 * the state of what it builds here, in core.h's order.
 *
 * Step 3: the CGB's system registers (cgb.h), the PPU's palette indexes,
 * then the banks a DMG does not have: VRAM bank 1 and WRAM banks 2 to 7
 * (state.c writes VRAM bank 0 and WRAM banks 0 and 1).
 * Step 4: the palette memories and the PPU's CGB pipeline state, the
 * attributes in the fetcher and the BG FIFO, and the OBJ FIFO's palette
 * bits and OAM indexes (ppu.h).
 * Step 5: the VRAM DMA's addresses, blocks left and HBlank arming (dma.h).
 * Step 6: the PPU's CGB line state (ppu.h).
 * Step 11: what a CGB's APU keeps that a DMG's does not (apu.h).
 * Step 12: the speed and a switch under way (cgb.h).
 */
#include "core.h"
#include "state.h"

#include <string.h>

/* A bank is an index into VRAM or WRAM, so a state is refused unless it
 * is one SVBK and VBK can pick (D21), SVBK's bits 2-0 included: 0 picks
 * bank 1, and SVBK reads $00 until it is first written, then bits 7-3
 * set (cgb.c). */
static void walk_cgb(walker *w, gb_cgb *c)
{
    unsigned mode, svbk, bank;

    mode = gb_state_u8(w, &c->mode);

    /* the mode is only ever KEY0's (memory.c:1633-1638) */
    gb_state_need(w, mode == ((gb_state_u8(w, &c->key0) & 0x0Cu) ? 0u : 1u));
    gb_state_need(w, gb_state_u8(w, &c->key1) <= 1u);
    gb_state_need(w, gb_state_u8(w, &c->vram_bank) <= 1u);
    svbk = gb_state_u8(w, &c->svbk);
    bank = gb_state_u8(w, &c->wram_bank);
    gb_state_need(w, bank == ((svbk & 7u) != 0u ? (svbk & 7u) : 1u)
                         && (svbk == 0u || (svbk & 0xF8u) == 0xF8u));
    gb_state_need(w, gb_state_u8(w, &c->opri) <= 1u);
    gb_state_need(w, gb_state_u8(w, &c->priority_by_x) <= 1u);
    gb_state_u8(w, &c->rp);
    gb_state_u8(w, &c->ff72);
    gb_state_u8(w, &c->ff73);
    gb_state_u8(w, &c->ff74);
    gb_state_need(w, (gb_state_u8(w, &c->ff75) & ~0x70u) == 0u);
}

/* The OBJ FIFO's indexes are OAM entries, 0-39, and its head one of its
 * eight entries (ppu.c, object_overlay). */
static void walk_cgb_ppu(walker *w, gb_ppu *p)
{
    unsigned i;

    gb_state_bytes(w, p->bg_palettes, sizeof p->bg_palettes);
    gb_state_bytes(w, p->obj_palettes, sizeof p->obj_palettes);
    gb_state_u8(w, &p->fetch_attr);
    gb_state_need(w, (gb_state_u8(w, &p->fifo_attr) & 0x63u) == 0u);
    gb_state_u8(w, &p->obj_fifo_pal1);
    gb_state_u8(w, &p->obj_fifo_pal2);
    for (i = 0; i < 8u; i++)
        gb_state_need(w, gb_state_u8(w, &p->obj_fifo_index[i]) < 40u);
    gb_state_need(w, gb_state_u8(w, &p->obj_fifo_head) < 8u);
}

/* A 16-bit field, low byte first as state.c writes them: its value.
 * The two bytes are walked in two statements, since the order a
 * compiler evaluates an expression's operands in is unspecified (C17
 * 6.5p3): MSVC read the high byte first. */
static unsigned walk_u16(walker *w, uint16_t *p)
{
    uint8_t lo = (uint8_t)*p, hi = (uint8_t)(*p >> 8);
    unsigned v = gb_state_u8(w, &lo);

    v |= (unsigned)gb_state_u8(w, &hi) << 8;
    if (!w->dry)
        *p = (uint16_t)v;
    return v;
}

/* Step 6: the window comparator's match and the line's fractional
 * scroll, flags, and the dot mode 0 began on: none before it, and in
 * mode 0 a dot already passed, after mode 3's first (ppu.c, dot 84). */
static void walk_cgb_line(walker *w, gb_ppu *p)
{
    unsigned hblank;

    gb_state_need(w, gb_state_u8(w, &p->wx_glitch) <= 1u);
    gb_state_need(w, gb_state_u8(w, &p->fractional) <= 1u);
    hblank = walk_u16(w, &p->hblank_dot);
    gb_state_need(
        w, hblank == 0u || (w->mode == 0u && hblank > 84u && hblank <= w->dot));
    /* Step 7: the row the fetcher keeps, and two flags; the one a WY
     * check leaves is cleared by mode 3's next dot, so it is up only
     * while pixels leave (ppu.c, gb_ppu_advance). */
    gb_state_u8(w, &p->fetch_row);
    gb_state_u8(w, &p->sel_data);
    gb_state_need(w, gb_state_u8(w, &p->tile_sel_glitch) <= 1u);
    gb_state_need(w, gb_state_u8(w, &p->wy_just_checked)
                         <= (w->drawing == 1u ? 1u : 0u));
    /* Step 8: the reads STOP mode blocks (ppu.c, gb_ppu_stop). */
    gb_state_need(w,
                  (gb_state_u8(w, &p->stop_blocked)
                   & ~(GB_LOCK_OAM_READ | GB_LOCK_VRAM_READ | GB_STOP_PALETTES))
                      == 0u);
}

/* Step 21: the clocks since a line of VBlank last started, up to the most
 * that still repeat a picture (ppu.c, end_frame). */
static void walk_repeat(walker *w, gb_ppu *p)
{
    uint32_t since = p->vblank_line_clocks + p->clocks_since_vblank;
    uint16_t lo;
    uint8_t hi;

    if (since > GB_PPU_REPEAT_CLOCKS)
        since = GB_PPU_REPEAT_CLOCKS;
    lo = (uint16_t)since;
    hi = (uint8_t)(since >> 16);
    since = walk_u16(w, &lo);
    since |= (uint32_t)gb_state_u8(w, &hi) << 16;
    gb_state_need(w, since <= GB_PPU_REPEAT_CLOCKS);
    if (w->in != NULL && !w->dry)
        p->vblank_line_clocks = since - p->clocks_since_vblank;
}

/* A general transfer runs inside the step its fetch starts (dma.c), so
 * a state, taken between steps, never holds one half done: both
 * addresses then end on a block of 16, and at most 128 blocks are left,
 * one at least while a transfer is started or an HBlank one armed
 * (memory.c:1731-1742). One started by the step's last write still runs
 * at the next fetch, so `on` is kept, and so is the block an armed
 * HBlank transfer has started; `wake` is what HALT or STOP last saw. */
static void walk_hdma(walker *w, gb_hdma *h)
{
    unsigned src = walk_u16(w, &h->src), steps, hblank;

    gb_state_need(w, ((src | walk_u16(w, &h->dest)) & 0xFu) == 0u);
    steps = gb_state_u8(w, &h->steps_left);
    gb_state_need(w, steps <= 128u);
    hblank = gb_state_u8(w, &h->on_hblank);
    gb_state_need(w, hblank <= (steps != 0u ? 1u : 0u));
    gb_state_need(w, gb_state_u8(w, &h->on) <= (steps != 0u ? 1u : 0u));
    gb_state_need(w, gb_state_u8(w, &h->wake) <= 1u);
    if (w->in != NULL && !w->dry) {
        h->stall = 0u;
        h->busy = 0u;
    }
}

/* Step 9: a CGB's PPU met the OAM DMA on the VRAM bus and holds the
 * address until the DMA's next copy (dma.h; ppu.c, vram_read); the
 * fetcher's last addresses and the VRAM bus's last byte, which a read on
 * the dot after mode 3 sees (ppu.h; ppu.c, gb_ppu_vram_bus_read). */
static void walk_vram_bus(walker *w, gb_core_t *gb)
{
    gb_dma *d = &gb->dma;
    gb_ppu *p = &gb->ppu;

    gb_state_need(w, gb_state_u8(w, &d->ppu_clash) <= 1u);
    gb_state_need(w, walk_u16(w, &d->ppu_clash_addr) < 0x4000u);
    gb_state_need(w, walk_u16(w, &p->index_addr) < 0x2000u);
    gb_state_need(w, walk_u16(w, &p->data_addr) < 0x4000u);
    gb_state_u8(w, &p->vram_bus);
}

/* Step 11: what is left of each pulse channel's trigger delay, 6 APU
 * cycles at most (apu.c, trigger_square), and the two notes the LFSR's
 * last shift left for the CGB-E's NR43 writes (shift_lfsr). Step 14:
 * the envelope step a DIV-APU event leaves for the next counter step in
 * double speed (gb_apu_env_pending), and whether each pulse channel has
 * stepped since its trigger (H6). */
static void walk_cgb_apu(walker *w, gb_apu *a)
{
    gb_state_need(w, gb_state_u8(w, &a->square[0].delay) <= 6u);
    gb_state_need(w, gb_state_u8(w, &a->square[1].delay) <= 6u);
    gb_state_need(w, gb_state_u8(w, &a->noise.bit7_before) <= 1u);
    gb_state_need(w, gb_state_u8(w, &a->noise.stepped_narrow) <= 1u);
    gb_state_need(w, gb_state_u8(w, &a->env_pending) <= 2u);
    gb_state_need(w, gb_state_u8(w, &a->square[0].did_tick) <= 1u);
    gb_state_need(w, gb_state_u8(w, &a->square[1].did_tick) <= 1u);
}

/* Step 12: the speed; of a switch under way, the T-cycles to the change
 * of speed, 6 at most and only towards double speed, those the 8 MiHz
 * side is held for, 5 at most, and the pause's, $20008 at most (cgb.c,
 * gb_cpu_speed_switch); the LCD's phase, a tick modulo 8. state.c's
 * times stay whole clocks in double speed: an instruction ends on one,
 * and nothing stamps a time inside an M-cycle (phase-15.md, step 12). */
static void walk_speed(walker *w, gb_cgb *c)
{
    uint16_t lo = (uint16_t)c->pause;
    uint8_t hi = (uint8_t)(c->pause >> 16);
    unsigned speed = gb_state_u8(w, &c->double_speed), pause;

    gb_state_need(w, speed <= 1u);
    gb_state_need(w, gb_state_u8(w, &c->switch_in) <= (speed ? 0u : 6u));
    gb_state_need(w, gb_state_u8(w, &c->freeze) <= 5u);
    pause = walk_u16(w, &lo);
    pause |= (unsigned)gb_state_u8(w, &hi) << 16;
    gb_state_need(w, pause <= 0x20008u);
    gb_state_need(w, gb_state_u8(w, &c->lcd_phase) <= 7u);
    if (w->in != NULL && !w->dry) {
        c->pause = pause;
        c->switching = (uint8_t)(c->freeze || c->switch_in || pause);
    }
}

/* Any other model's state holds none of it: a load gives it the
 * registers every DMG family model has, fixed (WRAM bank 1, VRAM bank
 * 0, objects by X), the pipeline's CGB bits clear, as a DMG's fetcher
 * leaves them (ppu.c), and no VRAM DMA, into whatever core it lands
 * in. */
void gb_state_walk_cgb(walker *w, gb_core_t *gb)
{
    /* A dot is whole between two instructions (ppu.c, gb_ppu_advance). */
    if (w->in != NULL && !w->dry)
        gb->ppu.half_dot = gb->ppu.frame_repeated = 0u;
    if (!gb_is_cgb(gb)) {
        if (w->in != NULL && !w->dry) {
            gb_ppu *p = &gb->ppu;

            gb_cgb_reset(gb, 1, 0x00u);
            memset(&gb->dma.hdma, 0, sizeof gb->dma.hdma);
            p->fetch_attr = p->fifo_attr = 0u;
            p->obj_fifo_pal1 = p->obj_fifo_pal2 = 0u;
            p->obj_fifo_head = 0u;
            p->wx_glitch = p->fractional = 0u;
            p->fetch_row = p->tile_sel_glitch = p->wy_just_checked = 0u;
            p->stop_blocked = 0u;
            p->sel_data = 0u;
            p->hblank_dot = 0u;
            gb->dma.ppu_clash = 0u;
            gb->dma.ppu_clash_addr = 0x0000u;
            p->index_addr = 0x0000u;
            p->data_addr = 0x0000u;
            p->vram_bus = 0x00u;
            gb->apu.square[0].delay = gb->apu.square[1].delay = 0u;
            gb->apu.noise.bit7_before = gb->apu.noise.stepped_narrow = 0u;
            gb->apu.env_pending = 0u;
            gb->apu.square[0].did_tick = gb->apu.square[1].did_tick = 0u;
        }
        return;
    }
    walk_cgb(w, &gb->cgb);
    gb_state_u8(w, &gb->ppu.bgpi);
    gb_state_u8(w, &gb->ppu.obpi);
    gb_state_bytes(w, gb->vram + 0x2000u, sizeof gb->vram - 0x2000u);
    gb_state_bytes(w, gb->wram + 0x2000u, sizeof gb->wram - 0x2000u);
    walk_cgb_ppu(w, &gb->ppu);
    walk_hdma(w, &gb->dma.hdma);
    walk_cgb_line(w, &gb->ppu);
    walk_vram_bus(w, gb);
    walk_cgb_apu(w, &gb->apu);
    walk_speed(w, &gb->cgb);
    walk_repeat(w, &gb->ppu);
    if (gb_cgb_fea0(gb, 0xA0u) >= 0) /* a RAM at $FEA0-$FEFF (cgb.c) */
        gb_state_bytes(w, gb->cgb.fea0, sizeof gb->cgb.fea0);
}
