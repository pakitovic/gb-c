/*
 * write_land.h - where inside its M-cycle a CPU write lands (write_land.c;
 * phase-4.md, M8, D8; phase-15.md, M9).
 * Private to src/core: bus.c, its only caller, includes it. It adds no
 * state to gb_core_t, so core.h does not.
 */
#ifndef GB_CORE_WRITE_LAND_H
#define GB_CORE_WRITE_LAND_H

#include "gb/gb.h"

#include <stdint.h>

/* Lands a CPU write where D8 puts it and returns how many T-cycles of its
 * M-cycle the PPU has run; the bus then ends the M-cycle (bus.c,
 * m_cycle_rest). */
unsigned gb_land_write(gb_core_t *gb, uint16_t addr, uint8_t value);

#endif /* GB_CORE_WRITE_LAND_H */
