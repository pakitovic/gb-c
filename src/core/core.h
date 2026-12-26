/*
 * core.h - the layout of gb_core_t. Private to src/core: frontends only see
 * include/gb/gb.h.
 *
 * One struct holds the whole machine (AGENTS.md, rule 5), sized at compile
 * time so that the frontend can allocate it (rule 6). Units take the core
 * they act on; none keeps a pointer to anything outside it but the ROM the
 * frontend lent (gb_load_rom).
 *
 * Each unit declares its state and its interface in a header of its own,
 * counted with its .c file in AGENTS.md's line budgets; this file only
 * assembles them and does not count towards any row. The cartridge's
 * headers live in src/core/cart/ (docs/research/phase-10.md, D17).
 */
#ifndef GB_CORE_CORE_H
#define GB_CORE_CORE_H

#include "gb/gb.h"

#include "apu.h"
#include "bus.h"
#include "cart/cart.h"
#include "cgb.h"
#include "cpu.h"
#include "dma.h"
#include "joypad.h"
#include "ppu.h"
#include "serial.h"
#include "timer.h"

#include <stddef.h>
#include <stdint.h>

/* --- The machine --------------------------------------------------------- */

struct gb_core {
    /* First member: the bus converts the gb_cpu pointer the CPU passes back
     * into the core (C17 6.7.2.1p15). */
    gb_cpu cpu;

    /* The model (gb_model), set by gb_init() and never changed: each unit
     * compares it where a mechanism of its own depends on it, as SameBoy
     * reads gb->model (docs/research/phase-12.md, M1, D8). A save state
     * writes it and a state of another model is refused (D14). */
    uint8_t model;

    gb_callbacks callbacks;
    gb_pixel *framebuffer;
    /* Debug layer switches (gb_set_hidden_layers; debug-layers.md;
     * phase-9.md, D16), not emulated state: AND masks applied to the pixel
     * leaving the FIFO (ppu.c, output_pixel). layer_bg_mask is indexed by
     * the FIFO load's window flag: $FF shows the background (0) or the
     * window (1) colour, with a CGB's palette and priority bits (ppu.c,
     * attr_bits), 0 makes it colour 0 of palette 0, as SameBoy's empty
     * item (display.c:725-729). layer_obj_mask is $FF to
     * show the object pixel, $FC to drop its colour, which leaves it
     * transparent. gb_init() shows every layer; gb_reset() keeps them. */
    uint8_t layer_bg_mask[2];
    uint8_t layer_obj_mask;

    /* Time since gb_reset() in ticks of 8 MiHz, half a clock of the API's
     * (bus.h; docs/research/phase-15.md, M2, D6). */
    uint64_t ticks;
    /* The tick up to which the cartridge's own clock has run: the bus
     * runs it lazily, before each write to the cartridge (bus.c). */
    uint64_t cart_tick;
    /* Ticks of past M-cycles the bus has not handed the PPU yet (bus.c):
     * those of the M-cycles since the last access. */
    uint32_t ppu_owed;
    /* The same for the OAM DMA, in the CPU's T-cycles and counting only
     * M-cycles in which the CPU was neither halted, stopped nor locked
     * (bus.c). */
    uint32_t dma_owed;
    /* While the bus runs a stretch of owed time (bus.c, run_stretch): the
     * DMA's T-cycles in it, those the PPU has caught the DMA up by in
     * mode 3, and the dots of it the PPU has run (ppu.c, dma_sync). 0
     * between stretches. */
    uint32_t dma_due;
    uint32_t dma_paid;
    uint32_t stretch_clock;
    /* The tick the PPU has run to (bus.c, run_stretch), and the tick the
     * DMA's reads see and drive the external bus at (run_owed). */
    uint64_t ppu_tick;
    uint64_t dma_bus_tick;
    uint8_t stop_requested;
    /* The external data bus (bus.c): the last value an access drove on
     * it, and the tick it was driven at. */
    uint8_t ext_bus;
    uint64_t ext_bus_tick;

    /* Seed of the power-on RAM, set by gb_init() (power_on.h; phase-4.md,
     * D6). */
    uint64_t power_on_seed;

    /* The boot ROM (phase-4.md, M11): loaded by gb_load_boot_rom(), mapped
     * over $0000-$00FF from gb_reset() until $FF50 bit 0 is written, and
     * over $0200-$08FF too on a CGB (docs/research/phase-15.md, M3, D9). */
    uint8_t boot_rom[GB_CGB_BOOT_ROM_SIZE];
    uint8_t boot_rom_loaded;
    uint8_t boot_rom_mapped;

    uint8_t ie;    /* IE, $FFFF: 8 bits of plain storage (GBCTR) */
    uint8_t iflag; /* IF, $FF0F: bits 4-0 */

    gb_cart cart;
    gb_timer timer;
    gb_serial serial;
    gb_joypad joypad;
    gb_ppu ppu;
    gb_dma dma;
    gb_apu apu;
    gb_cgb cgb;

    /* Every bank on every model, as SameBoy's CGB holds them (memory.c,
     * :679-689; docs/research/phase-15.md, M3, D8): two of VRAM, eight of
     * WRAM. A DMG uses VRAM bank 0 and WRAM banks 0 and 1 (cgb.h). */
    uint8_t vram[0x4000];
    uint8_t wram[0x8000];
    uint8_t oam[0xA0];
    uint8_t hram[0x7F];
};

/* The model predicates, inline, read the struct above. */
#include "model_family.h"

#endif /* GB_CORE_CORE_H */
