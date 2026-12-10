/*
 * scramble.h - pours garbage into a core for the save-state round trip
 * (docs/research/phase-11.md, D22).
 *
 * Through the public API a core can only be had from gb_init(), which
 * zeroes it, so a field a state forgets would be put back to zero, a value
 * many fields hold anyway. This helper fills every byte of the core with a
 * pattern instead, and puts back only what a state leaves out (M2): the
 * lent ROM and framebuffer, the callbacks, the layer masks, the power-on
 * seed, the boot ROM and whether one is loaded, and what gb_load_rom()
 * reads off the header. A load into the scrambled core must then restore
 * every other byte the machine reads, or the run's hashes change.
 *
 * Bench-only: it includes the core's private layout (src/core/core.h), as
 * the unit tests do, and allocates, which the core may not (AGENTS.md,
 * rule 6).
 */
#ifndef GBT_SCRAMBLE_H
#define GBT_SCRAMBLE_H

#include "gb/gb.h"

#include <stdint.h>

/* Fills gb with pattern but for what a state leaves out. Returns 1, or 0
 * if it is out of memory (gb is then unchanged). */
int gbt_scramble_core(gb_core_t *gb, uint8_t pattern);

#endif /* GBT_SCRAMBLE_H */
