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
/* Hands the PPU the ticks the bus still owes it (bus.c). gb_step() and
 * gb_run_frame() call it after every instruction. */
void gb_bus_sync(gb_core_t *gb);

/* Time inside the core (docs/research/phase-15.md, M2, D6). The bus counts
 * ticks of 8,388,608 Hz, half a clock of the API's (gb.h), as SameBoy's
 * GB_advance_cycles() does once it has doubled its cycles in single speed
 * (timing.c:518-520): the PPU, the joypad and the external bus's decay are
 * handed ticks, and a dot is 2 of them at either speed. The CPU's
 * T-cycles, which the timer, the serial port and the OAM DMA count, are
 * GB_TICKS_PER_T(gb) ticks each, by the speed (cgb.h). */
#define GB_TICKS_PER_CLOCK 2u

/* The bus's side of a write that lands inside its M-cycle (bus.c;
 * write_land.c): run the ticks owed to the PPU and the DMA but those of
 * the last `early` T-cycles; run `cycles` T-cycles of the M-cycle under
 * way at once, after a sync; and a CPU write through the locks and the
 * OAM DMA's conflicts, as the M-cycle starts. */
void gb_bus_run_owed(gb_core_t *gb, unsigned early);
void gb_bus_run_now(gb_core_t *gb, unsigned cycles);
void gb_bus_cpu_write(gb_core_t *gb, uint16_t addr, uint8_t value);

/* T-cycles the CPU is held by a general transfer (bus.c, dma.c). */
void gb_bus_stall(gb_core_t *gb, unsigned cycles);

/* Runs the cartridge's own clock up to now (bus.c). */
void gb_bus_run_cart(gb_core_t *gb);

/* The external data bus (bus.c): whether a read at addr is answered, the
 * bus's value at a tick, and a value driven on it at a tick. */
int gb_bus_answers(const gb_core_t *gb, uint16_t addr);
uint8_t gb_ext_bus_at(const gb_core_t *gb, uint64_t tick);
void gb_ext_bus_drive(gb_core_t *gb, uint16_t addr, uint8_t value,
                      uint64_t tick);

/* The banked memories (bus.c; docs/research/phase-15.md, M3): whether the
 * boot ROM answers at addr, and the index in the core's VRAM of addr in
 * $8000-$9FFF and in its WRAM of addr in $C000-$FDFF, through the banks
 * VBK and SVBK pick (cgb.h). */
int gb_boot_rom_at(const gb_core_t *gb, uint16_t addr);
uint16_t gb_vram_index(const gb_core_t *gb, uint16_t addr);
uint16_t gb_wram_index(const gb_core_t *gb, uint16_t addr);

#endif /* GB_CORE_BUS_H */
