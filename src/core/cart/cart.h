/*
 * cart.h - the cartridge (cart.c; docs/research/phase-7.md, D2, D11): the
 * header, the ROM, the RAM and the dispatch to one file per mapper, each
 * with a header of its own (docs/research/phase-10.md, D17). Private to
 * src/core, which reaches it through core.h.
 */
#ifndef GB_CORE_CART_CART_H
#define GB_CORE_CART_CART_H

#include "gb/gb.h"

#include "board.h"
#include "huc1.h"
#include "huc3.h"
#include "m161.h"
#include "mbc1.h"
#include "mbc2.h"
#include "mbc3.h"
#include "mbc3_rtc.h"
#include "mbc5.h"
#include "mmm01.h"

#include <stddef.h>
#include <stdint.h>

/* Largest cartridge RAM a header can declare: code $04, 128 KiB (Pan Docs,
 * "The Cartridge Header", $0149; phase-7.md, D5), MBC5's 16 banks. */
#define GB_CART_RAM_MAX 0x20000u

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
    uint8_t rtc;       /* 1 for $0F, $10 (MBC3's clock, M3) and $FE (HuC3) */
    /* The chip's wiring, read off the ROM at load (board.c;
     * docs/research/phase-10.md, D10): an MBC1 wired as MBC1M, an MBC3
     * that is an MBC30. */
    uint8_t mbc1m;
    uint8_t mbc30;
    /* An MMM01 whose menu was dumped first (board.h; phase-10.md, D9). */
    uint8_t menu_first;
    /* One mapper per cartridge: its registers (phase-7.md, D11). */
    union {
        gb_mbc1 mbc1;
        gb_mbc2 mbc2;
        gb_mbc3 mbc3;
        gb_mbc5 mbc5;
        gb_mmm01 mmm01;
        gb_m161 m161;
        gb_huc1 huc1;
        gb_huc3 huc3;
    } regs;
    uint8_t ram[GB_CART_RAM_MAX];
} gb_cart;

/* Checks the header and sets the cartridge up for rom. */
gb_status gb_cart_load(gb_cart *cart, const uint8_t *rom, size_t size);
/* Power-on state of the mapper registers. Cartridge RAM and the clock,
 * MBC3's or the HuC3's with its microcontroller, are kept: gb_cart_load()
 * alone clears them. */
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
 * (phase-7.md, D11, D14): the MBC3's RTC or the HuC3's, on the
 * cartridge's own crystal, so whatever the CPU does, STOP included (M3;
 * phase-10.md, D19). `second` is how many of those clocks one second of
 * the crystal lasts, the model's rate: an SGB's clock is its Super NES's
 * and runs faster than the cartridge's (SameBoy rtc_run(), timing.c:425,
 * with GB_get_unmultiplied_clock_rate(); docs/research/phase-13.md, M2,
 * D4). The sub-second count is kept in clocks, so a cartridge stays on
 * one model. */
void gb_cart_advance(gb_cart *cart, uint64_t clocks, uint32_t second);

/* The battery's .sav buffer (phase-7.md, M9, D1, D15): its size, saving
 * with the clock `pending` clocks on from the cartridge's last run (it
 * runs lazily, and saving leaves it alone), and loading, after which the
 * clock has been run up to the load. */
size_t gb_cart_battery_size(const gb_cart *cart);
gb_status gb_cart_save_battery(const gb_cart *cart, uint64_t pending,
                               uint32_t second, uint8_t *buffer, size_t size,
                               uint64_t unix_time);
gb_status gb_cart_load_battery(gb_cart *cart, const uint8_t *buffer,
                               size_t size, uint64_t unix_time);

/* For the mappers: a byte of the ROM at a physical address, wrapped on
 * rom_mask; $FF past its end. */
uint8_t gb_cart_rom_byte(const gb_cart *cart, uint32_t addr);

#endif /* GB_CORE_CART_CART_H */
