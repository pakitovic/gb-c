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

#include "apu.h"
#include "cpu.h"
#include "joypad.h"
#include "ppu.h"
#include "serial.h"
#include "timer.h"

#include <stddef.h>
#include <stdint.h>

/* --- Cartridge (cart.c, mbc*.c; docs/research/phase-7.md, D2, D11) ----- */

/* Mappers this build supports. Stored as a uint8_t, never as an enum.
 * GB_MAPPER_NONE covers ROM only and ROM+RAM: no chip decodes $0000-$7FFF,
 * and RAM, when the header gives some, is wired to $A000-$BFFF. */
#define GB_MAPPER_NONE 0u
#define GB_MAPPER_MBC1 1u
#define GB_MAPPER_MBC2 2u
#define GB_MAPPER_MBC3 3u
#define GB_MAPPER_MBC5 5u

/* Largest cartridge RAM a header can declare: code $04, 128 KiB (Pan Docs,
 * "The Cartridge Header", $0149; phase-7.md, D5), MBC5's 16 banks. */
#define GB_CART_RAM_MAX 0x20000u

/* MBC1 registers (GBCTR, "MBC1 mapper chip"). */
typedef struct gb_mbc1 {
    uint8_t ramg;  /* 1 when $xA was last written to $0000-$1FFF */
    uint8_t bank1; /* 5 bits */
    uint8_t bank2; /* 2 bits */
    uint8_t mode;  /* 1 bit */
} gb_mbc1;

/* MBC2 registers (GBCTR, "MBC2 mapper chip"). */
typedef struct gb_mbc2 {
    uint8_t ramg; /* 1 when $xA was last written with A8 = 0 */
    uint8_t romb; /* 4 bits */
} gb_mbc2;

/* MBC3 registers and its real-time clock (Pan Docs, "MBC3"; phase-7.md,
 * M2, M3). The clock's five registers, S, M, H, DL and DH, are kept live
 * and latched, each holding only its own bits (D21). */
#define GB_RTC_REGS   5u
/* Bytes of the RTC's .sav footer: BGB and VBA-M's (phase-7.md, M9, D1). */
#define GB_RTC_FOOTER 48u
typedef struct gb_mbc3 {
    uint8_t ramg;       /* 1 when $xA was last written to $0000-$1FFF */
    uint8_t romb;       /* 7 bits */
    uint8_t ramb;       /* 3 bits */
    uint8_t rtc_mapped; /* RAMB bit 3: $A000-$BFFF shows a clock register */
    uint8_t live[GB_RTC_REGS];
    uint8_t latched[GB_RTC_REGS];
    uint32_t sub_second; /* clocks into the current second */
} gb_mbc3;

/* MBC5 registers (GBCTR, "MBC5 mapper chip"). */
typedef struct gb_mbc5 {
    uint8_t ramg;  /* 1 when $0A was last written to $0000-$1FFF */
    uint16_t romb; /* 9 bits */
    uint8_t ramb;  /* 4 bits, or 3 with a motor */
    uint8_t motor; /* the motor line, RAMB's bit 3 on $1C-$1E (M10) */
} gb_mbc5;

typedef struct gb_cart {
    const uint8_t *rom; /* lent by the frontend, never copied */
    size_t rom_size;
    /* ROM size rounded up to a power of two, at least 32 KiB, minus one:
     * banked addresses wrap on it as SameBoy's do (rounded_rom_size, gb.c;
     * read_mbc_rom, memory.c). Bytes past rom_size read $FF, the value
     * SameBoy pads its copy with. */
    uint32_t rom_mask;
    uint32_t ram_size; /* $0149, or MBC2's 512 cells; 0 if none */
    uint8_t mapper;    /* GB_MAPPER_* */
    uint8_t battery;   /* $03, $06, $09, $0F, $10, $13, $1B, $1E (M8) */
    uint8_t rumble;    /* 1 for $1C-$1E: MBC5 with a motor (M10) */
    uint8_t rtc;       /* 1 for $0F and $10: MBC3 with its clock (M3) */
    /* One mapper per cartridge: its registers (phase-7.md, D11). */
    union {
        gb_mbc1 mbc1;
        gb_mbc2 mbc2;
        gb_mbc3 mbc3;
        gb_mbc5 mbc5;
    } regs;
    uint8_t ram[GB_CART_RAM_MAX];
} gb_cart;

/* Checks the header and sets the cartridge up for rom. */
gb_status gb_cart_load(gb_cart *cart, const uint8_t *rom, size_t size);
/* Power-on state of the mapper registers. Cartridge RAM and the MBC3's
 * clock are kept: gb_cart_load() alone clears them. */
void gb_cart_reset(gb_cart *cart);
/* $0000-$7FFF and $A000-$BFFF. */
uint8_t gb_cart_read(const gb_cart *cart, uint16_t addr);
/* Whether the cartridge answers a read at addr: 0 where nothing drives
 * the external bus, which then returns its last value (bus.c), and
 * gb_cart_read() $FF. */
int gb_cart_drives(const gb_cart *cart, uint16_t addr);
void gb_cart_write(gb_cart *cart, uint16_t addr, uint8_t value);

/* The cartridge's motor line: 1 while it drives the rumble motor (MBC5's
 * RAMB bit 3 on a type with a motor; phase-7.md, M10, D9), else 0. */
uint8_t gb_cart_motor(const gb_cart *cart);

/* Runs the cartridge's own clock for `clocks` clocks of the system's
 * (phase-7.md, D11, D14): the MBC3's RTC, on its own crystal, so
 * whatever the CPU does, STOP included (M3). */
void gb_cart_advance(gb_cart *cart, uint64_t clocks);

/* The battery's .sav buffer (phase-7.md, M9, D1, D15): its size, saving
 * with the clock `pending` clocks on from the cartridge's last run (it
 * runs lazily, and saving leaves it alone), and loading, after which the
 * clock has been run up to the load. */
size_t gb_cart_battery_size(const gb_cart *cart);
gb_status gb_cart_save_battery(const gb_cart *cart, uint64_t pending,
                               uint8_t *buffer, size_t size,
                               uint64_t unix_time);
gb_status gb_cart_load_battery(gb_cart *cart, const uint8_t *buffer,
                               size_t size, uint64_t unix_time);

/* For the mappers: a byte of the ROM at a physical address, wrapped on
 * rom_mask; $FF past its end. */
uint8_t gb_cart_rom_byte(const gb_cart *cart, uint32_t addr);

/* MBC1 (mbc1.c): $0000-$7FFF, $A000-$BFFF, whether its RAM answers, a
 * register write to $0000-$7FFF and the power-on registers. */
uint8_t gb_mbc1_read_rom(const gb_cart *cart, uint16_t addr);
uint8_t gb_mbc1_read_ram(const gb_cart *cart, uint16_t addr);
int gb_mbc1_ram_drives(const gb_cart *cart);
void gb_mbc1_write_ram(gb_cart *cart, uint16_t addr, uint8_t value);
void gb_mbc1_write_reg(gb_cart *cart, uint16_t addr, uint8_t value);
void gb_mbc1_reset(gb_cart *cart);

/* MBC2 (mbc2.c), the same six. */
uint8_t gb_mbc2_read_rom(const gb_cart *cart, uint16_t addr);
uint8_t gb_mbc2_read_ram(const gb_cart *cart, uint16_t addr);
int gb_mbc2_ram_drives(const gb_cart *cart);
void gb_mbc2_write_ram(gb_cart *cart, uint16_t addr, uint8_t value);
void gb_mbc2_write_reg(gb_cart *cart, uint16_t addr, uint8_t value);
void gb_mbc2_reset(gb_cart *cart);

/* MBC3 (mbc3.c), the same six and its clock's advance. */
uint8_t gb_mbc3_read_rom(const gb_cart *cart, uint16_t addr);
uint8_t gb_mbc3_read_ram(const gb_cart *cart, uint16_t addr);
int gb_mbc3_ram_drives(const gb_cart *cart);
void gb_mbc3_write_ram(gb_cart *cart, uint16_t addr, uint8_t value);
void gb_mbc3_write_reg(gb_cart *cart, uint16_t addr, uint8_t value);
void gb_mbc3_reset(gb_cart *cart);
void gb_mbc3_advance(gb_cart *cart, uint64_t clocks);
/* The RTC's .sav footer (mbc3.c; phase-7.md, M9, D15). */
void gb_mbc3_save_footer(const gb_cart *cart, uint64_t pending,
                         uint8_t footer[GB_RTC_FOOTER], uint64_t unix_time);
void gb_mbc3_load_footer(gb_cart *cart, const uint8_t *footer,
                         uint64_t unix_time);

/* MBC5 (mbc5.c), the same six. */
uint8_t gb_mbc5_read_rom(const gb_cart *cart, uint16_t addr);
uint8_t gb_mbc5_read_ram(const gb_cart *cart, uint16_t addr);
int gb_mbc5_ram_drives(const gb_cart *cart);
void gb_mbc5_write_ram(gb_cart *cart, uint16_t addr, uint8_t value);
void gb_mbc5_write_reg(gb_cart *cart, uint16_t addr, uint8_t value);
void gb_mbc5_reset(gb_cart *cart);

/* --- OAM DMA (dma.c; phase-4.md, M10) ------------------------------------ */

typedef struct gb_dma {
    uint8_t reg; /* what DMA ($FF46) reads: the last value written */
    /* SameBoy's dma_current_dest (Core/memory.c:1879-1917): $FF for the
     * warm-up after a write, $00-$9F the OAM byte copied next, $A0 once
     * all 160 are copied, $A1 idle. */
    uint8_t dest;
    uint16_t src;       /* the address read next */
    uint8_t phase;      /* clocks toward the next step, 0-3 */
    uint8_t restarting; /* the write started it over a running transfer */
} gb_dma;

/* Idle, DMA reading $FF (SameBoy GB_reset, gb.c:1745, 1783). */
void gb_dma_reset(gb_core_t *gb);
/* Runs the transfer for that many clocks. */
void gb_dma_advance(gb_core_t *gb, unsigned clocks);
/* The external data bus (bus.c): whether a read at addr is answered, the
 * bus's value at clock, and a value driven on it at clock. */
int gb_bus_answers(const gb_core_t *gb, uint16_t addr);
uint8_t gb_ext_bus_at(const gb_core_t *gb, uint64_t clock);
void gb_ext_bus_drive(gb_core_t *gb, uint16_t addr, uint8_t value,
                      uint64_t clock);
uint8_t gb_dma_read(const gb_core_t *gb);
void gb_dma_write(gb_core_t *gb, uint8_t value);
/* 1 while a transfer is active, its warm-up included. */
int gb_dma_active(const gb_core_t *gb);
/* 1 if a CPU access to addr would meet the DMA on its bus. */
int gb_dma_conflict(const gb_core_t *gb, uint16_t addr);
/* 1 if a CPU read of $FE00-$FEFF sees $FF because of the DMA. */
int gb_dma_blocks_oam_read(const gb_core_t *gb);

/* --- The machine --------------------------------------------------------- */

struct gb_core {
    /* First member: the bus converts the gb_cpu pointer the CPU passes back
     * into the core (C17 6.7.2.1p15). */
    gb_cpu cpu;

    gb_callbacks callbacks;
    gb_pixel *framebuffer;
    /* Debug layer switches (gb_set_hidden_layers; debug-layers.md;
     * phase-9.md, D16), not emulated state: AND masks applied to the pixel
     * leaving the FIFO (ppu.c, output_pixel). layer_bg_mask is indexed by
     * the FIFO load's window flag: 3 shows the background (0) or the
     * window (1) colour, 0 makes it colour 0. layer_obj_mask is $FF to
     * show the object pixel, $FC to drop its colour, which leaves it
     * transparent. gb_init() shows every layer; gb_reset() keeps them. */
    uint8_t layer_bg_mask[2];
    uint8_t layer_obj_mask;

    uint64_t clocks; /* since gb_reset() */
    /* The clock up to which the cartridge's own clock has run: the bus
     * runs it lazily, before each write to the cartridge (bus.c). */
    uint64_t cart_clock;
    /* Clocks of past M-cycles the bus has not handed the PPU yet (bus.c):
     * those of the M-cycles since the last access. */
    uint32_t ppu_owed;
    /* The same for the OAM DMA, counting only M-cycles in which the CPU
     * was neither halted, stopped nor locked (bus.c). */
    uint32_t dma_owed;
    /* While the bus runs a stretch of owed time (bus.c, run_stretch): the
     * DMA clocks in it, those the PPU has caught the DMA up by in mode 3,
     * and the clocks of it the PPU has run (ppu.c, dma_sync). 0 between
     * stretches. */
    uint32_t dma_due;
    uint32_t dma_paid;
    uint32_t stretch_clock;
    /* The clock the PPU has run to (bus.c, run_stretch), and the clock
     * the DMA's reads see and drive the external bus at (run_owed). */
    uint64_t ppu_clock;
    uint64_t dma_bus_clock;
    uint8_t stop_requested;
    /* The external data bus (bus.c): the last value an access drove on
     * it, and the clock it was driven at. */
    uint8_t ext_bus;
    uint64_t ext_bus_clock;

    /* Seed of the power-on RAM, set by gb_init() (power_on.h; phase-4.md,
     * D6). */
    uint64_t power_on_seed;

    /* The boot ROM (phase-4.md, M11): loaded by gb_load_boot_rom(), mapped
     * over $0000-$00FF from gb_reset() until $FF50 bit 0 is written. */
    uint8_t boot_rom[GB_DMG_BOOT_ROM_SIZE];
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
/* Hands the PPU the clocks the bus still owes it (bus.c). gb_step() and
 * gb_run_frame() call it after every instruction. */
void gb_bus_sync(gb_core_t *gb);

#endif /* GB_CORE_CORE_H */
