/*
 * oam_bug.h - the DMG OAM corruption bug (oam_bug.c; phase-5.md, M1-M6;
 * phase-12.md, D22).
 * Private to src/core: bus.c, its only caller, includes it. It adds no
 * state to gb_core_t, so core.h does not.
 */
#ifndef GB_CORE_OAM_BUG_H
#define GB_CORE_OAM_BUG_H

#include "gb/gb.h"

#include <stdint.h>

/* The row the PPU's mode 2 scan is reading is corrupted with the write
 * pattern, which an IDU cycle shares, or with the read pattern. */
void gb_oam_bug_write(gb_core_t *gb);
void gb_oam_bug_read(gb_core_t *gb);
/* A CPU access to $FE00-$FEFF at the edges of mode 2, outside the write
 * lock: a read where only reads are locked, and a write that lands. */
void gb_oam_bug_edge_read(gb_core_t *gb, uint16_t addr);
void gb_oam_bug_edge_write(gb_core_t *gb, uint16_t addr, uint8_t value);
/* A byte stored at $FE00 + low on a CGB (SameBoy write_oam(), memory.c:
 * 1333-1361): OAM below $A0, past it the RAM of the CGB-D and older
 * (cgb.c, gb_cgb_fea0), nothing on the CGB-E. */
void gb_cgb_oam_store(gb_core_t *gb, uint8_t low, uint8_t value);

#endif /* GB_CORE_OAM_BUG_H */
