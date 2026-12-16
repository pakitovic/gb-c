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
 */
#include "core.h"
#include "state.h"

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

/* Any other model's state holds none of it: a load gives it the
 * registers every DMG family model has, fixed (WRAM bank 1, VRAM bank
 * 0, objects by X), into whatever core it lands in. */
void gb_state_walk_cgb(walker *w, gb_core_t *gb)
{
    if (!gb_is_cgb(gb)) {
        if (w->in != NULL && !w->dry)
            gb_cgb_reset(gb, 1, 0x00u);
        return;
    }
    walk_cgb(w, &gb->cgb);
    gb_state_u8(w, &gb->ppu.bgpi);
    gb_state_u8(w, &gb->ppu.obpi);
    gb_state_bytes(w, gb->vram + 0x2000u, sizeof gb->vram - 0x2000u);
    gb_state_bytes(w, gb->wram + 0x2000u, sizeof gb->wram - 0x2000u);
}
