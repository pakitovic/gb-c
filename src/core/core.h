/*
 * core.h - the layout of gb_core_t and the interfaces between the core's
 * units. Private to src/core: frontends only see include/gb/gb.h.
 *
 * One struct holds the whole machine (AGENTS.md, rule 5), sized at compile
 * time so that the frontend can allocate it (rule 6). Units take the core
 * they act on; none keeps a pointer to anything outside it but the ROM the
 * frontend lent (gb_load_rom).
 */
#ifndef GB_CORE_CORE_H
#define GB_CORE_CORE_H

#include "gb/gb.h"

#include "cpu.h"

#include <stddef.h>
#include <stdint.h>

/* --- Cartridge (cart.c; docs/research/phase-3.md, M5) --------------------- */

/* Mappers this build supports. Stored as a uint8_t, never as an enum. */
#define GB_MAPPER_NONE 0u
#define GB_MAPPER_MBC1 1u

/* Largest cartridge RAM of a supported mapper: MBC1, 4 banks of 8 KiB
 * (Pan Docs, "MBC1"; header code $03). */
#define GB_CART_RAM_MAX 0x8000u

typedef struct gb_cart {
    const uint8_t *rom; /* lent by the frontend, never copied */
    size_t rom_size;
    /* ROM size rounded up to a power of two, at least 32 KiB, minus one:
     * banked addresses wrap on it as SameBoy's do (rounded_rom_size, gb.c;
     * read_mbc_rom, memory.c). Bytes past rom_size read $FF, the value
     * SameBoy pads its copy with. */
    uint32_t rom_mask;
    uint32_t ram_size; /* from the header, $0149; 0 if none */
    uint8_t mapper;    /* GB_MAPPER_* */
    /* MBC1 registers (GBCTR, "MBC1 mapper chip"). */
    uint8_t ramg;  /* 1 when $xA was last written to $0000-$1FFF */
    uint8_t bank1; /* 5 bits */
    uint8_t bank2; /* 2 bits */
    uint8_t mode;  /* 1 bit */
    uint8_t ram[GB_CART_RAM_MAX];
} gb_cart;

/* Checks the header and sets the cartridge up for rom. */
gb_status gb_cart_load(gb_cart *cart, const uint8_t *rom, size_t size);
/* Power-on state of the mapper registers. Cartridge RAM is kept. */
void gb_cart_reset(gb_cart *cart);
/* $0000-$7FFF and $A000-$BFFF. */
uint8_t gb_cart_read(const gb_cart *cart, uint16_t addr);
void gb_cart_write(gb_cart *cart, uint16_t addr, uint8_t value);

/* --- System counter and timer (timer.c; phase-3.md, M4, D1, D2) --------- */

/* One 16-bit counter of clocks, stepped by 4 once per M-cycle. DIV is its
 * upper byte; the timer and the serial port watch its bits, the APU will
 * (phase 5). Every change goes through gb_timer_set_counter(), which
 * reports falling edges to them, as SameBoy's
 * GB_set_internal_div_counter() does (timing.c:271-295). */
typedef struct gb_timer {
    uint16_t counter;
    uint8_t tima;
    uint8_t tma;
    uint8_t tac;    /* bits 2-0 */
    uint8_t input;  /* the latch: last TAC.enable AND counter[bit] (D2) */
    uint8_t reload; /* overflow state, TIMA_* in timer.c (D2) */
} gb_timer;

void gb_timer_reset(gb_core_t *gb);
void gb_timer_set_counter(gb_core_t *gb, uint16_t value);
/* One M-cycle of the counter and the reload state. */
void gb_timer_m_cycle(gb_core_t *gb);
/* $FF04-$FF07, reg = 4-7. */
uint8_t gb_timer_read(const gb_core_t *gb, uint8_t reg);
void gb_timer_write(gb_core_t *gb, uint8_t reg, uint8_t value);

/* --- Serial port (serial.c; phase-3.md, M6, D3) --------------------------- */

typedef struct gb_serial {
    uint8_t sb;
    uint8_t sc;    /* bits 7 and 0; the rest read 1 */
    uint8_t clock; /* the divide-by-two stage after counter bit 7 */
    uint8_t count; /* bits shifted in the current transfer */
    uint8_t sent;  /* the last 8 bits shifted out */
} gb_serial;

void gb_serial_reset(gb_core_t *gb);
/* A falling edge of counter bit 7. */
void gb_serial_counter_edge(gb_core_t *gb);
uint8_t gb_serial_read(const gb_core_t *gb, uint8_t reg);
void gb_serial_write(gb_core_t *gb, uint8_t reg, uint8_t value);

/* --- The machine --------------------------------------------------------- */

struct gb_core {
    /* First member: the bus converts the gb_cpu pointer the CPU passes back
     * into the core (C17 6.7.2.1p15). */
    gb_cpu cpu;

    gb_callbacks callbacks;
    gb_pixel *framebuffer;

    uint64_t clocks;       /* since gb_reset() */
    uint32_t frame_clocks; /* into the current frame of the LCD-off clock */
    uint8_t stop_requested;

    /* Seed of the power-on RAM, set by gb_init() (power_on.h; phase-4.md,
     * D6). */
    uint64_t power_on_seed;

    uint8_t ie;    /* IE, $FFFF: 8 bits of plain storage (GBCTR) */
    uint8_t iflag; /* IF, $FF0F: bits 4-0 */

    gb_cart cart;
    gb_timer timer;
    gb_serial serial;

    uint8_t vram[0x2000];
    uint8_t wram[0x2000];
    uint8_t oam[0xA0];
    uint8_t hram[0x7F];
};

/* --- Bus (bus.c; phase-3.md, M1-M3, D4, D5) ----------------------------- */

/* What the CPU reads at addr. No read in phase 3 has a side effect, so the
 * same function serves gb_peek(). */
uint8_t gb_bus_read(const gb_core_t *gb, uint16_t addr);
void gb_bus_write(gb_core_t *gb, uint16_t addr, uint8_t value);

#endif /* GB_CORE_CORE_H */
