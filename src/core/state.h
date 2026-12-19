/*
 * state.h - the walk save states are written and read by (state.c;
 * docs/research/phase-11.md, D7), shared with the CGB's blocks
 * (state_cgb.c; docs/research/phase-15.md, D13, D23).
 */
#ifndef GB_CORE_STATE_H
#define GB_CORE_STATE_H

#include "gb/gb.h"

#include <stddef.h>
#include <stdint.h>

/* save: out is the buffer; load: in is; neither: only the size is
 * counted. dry: nothing is stored into the core (a save, or a load's
 * first pass). bad: the buffer ran short or a value was refused. mode,
 * dot and drawing: the PPU's, as the state holds them, for the CGB's
 * blocks to check against, since a load's first pass leaves the core's
 * own unchanged. */
typedef struct walker {
    uint8_t *out;
    const uint8_t *in;
    size_t pos, size;
    unsigned dry, bad;
    unsigned mode, dot, drawing;
} walker;

/* One byte, n bytes in index order, and a value refused unless ok
 * (state.c, D7, D21). */
unsigned gb_state_u8(walker *w, uint8_t *p);
void gb_state_bytes(walker *w, uint8_t *p, size_t n);
void gb_state_need(walker *w, int ok);

/* The CGB's blocks, written after every other only for a CGB model, so a
 * DMG family model's state keeps its bytes; a load restores the fixed
 * registers of any other model (state_cgb.c). */
void gb_state_walk_cgb(walker *w, gb_core_t *gb);

#endif /* GB_CORE_STATE_H */
