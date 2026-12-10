/*
 * bus.h - the system bus and the external data bus (bus.c; phase-3.md,
 * M1-M3, D4, D5; phase-8.md, D30).
 * Private to src/core, which reaches it through core.h.
 */
#ifndef GB_CORE_BUS_H
#define GB_CORE_BUS_H

#include "gb/gb.h"

#include <stdint.h>

/* What the CPU reads at addr. No read in phase 3 has a side effect, so the
 * same function serves gb_peek(). */
uint8_t gb_bus_read(const gb_core_t *gb, uint16_t addr);
void gb_bus_write(gb_core_t *gb, uint16_t addr, uint8_t value);
/* Hands the PPU the clocks the bus still owes it (bus.c). gb_step() and
 * gb_run_frame() call it after every instruction. */
void gb_bus_sync(gb_core_t *gb);

/* The external data bus (bus.c): whether a read at addr is answered, the
 * bus's value at clock, and a value driven on it at clock. */
int gb_bus_answers(const gb_core_t *gb, uint16_t addr);
uint8_t gb_ext_bus_at(const gb_core_t *gb, uint64_t clock);
void gb_ext_bus_drive(gb_core_t *gb, uint16_t addr, uint8_t value,
                      uint64_t clock);

#endif /* GB_CORE_BUS_H */
