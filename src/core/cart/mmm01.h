/*
 * mmm01.h - the MMM01 mapper (mmm01.c; docs/research/phase-10.md, M3,
 * D11). Private to src/core, which reaches it through cart.h.
 */
#ifndef GB_CORE_CART_MMM01_H
#define GB_CORE_CART_MMM01_H

#include <stdint.h>

typedef struct gb_cart gb_cart;

/* MMM01 registers, with SameBoy's widths (the mmm01 struct, gb.h:468-483):
 * an MBC1 with extra bits the menu sets while unmapped, frozen by the
 * lock (Pan Docs, "MMM01"). */
typedef struct gb_mmm01 {
    uint8_t ramg;          /* 1 when $xA was last written to $0000-$1FFF */
    uint8_t rom_bank_low;  /* 5 bits, those under the ROM mask frozen */
    uint8_t rom_bank_mid;  /* 2 bits, frozen by the lock */
    uint8_t rom_bank_high; /* 2 bits, frozen by the lock */
    uint8_t rom_bank_mask; /* 4 bits, over ROM bank low's bits 4-1 */
    uint8_t ram_bank_low;  /* 2 bits */
    uint8_t ram_bank_high; /* 2 bits, frozen by the lock */
    uint8_t ram_bank_mask; /* 2 bits, frozen by the lock */
    uint8_t mode;          /* MBC1's mode, 1 bit */
    uint8_t mode_locked;   /* $4000 bit 6: the mode is frozen */
    uint8_t multiplex;     /* $6000 bit 6 */
    uint8_t locked;        /* $0000 bit 6: the game is mapped */
} gb_mmm01;

/* The same six as mbc1.h. */
uint8_t gb_mmm01_read_rom(const gb_cart *cart, uint16_t addr);
uint8_t gb_mmm01_read_ram(const gb_cart *cart, uint16_t addr);
int gb_mmm01_ram_drives(const gb_cart *cart);
void gb_mmm01_write_ram(gb_cart *cart, uint16_t addr, uint8_t value);
void gb_mmm01_write_reg(gb_cart *cart, uint16_t addr, uint8_t value);
void gb_mmm01_reset(gb_cart *cart);

#endif /* GB_CORE_CART_MMM01_H */
