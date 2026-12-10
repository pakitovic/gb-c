/*
 * mbc1.h - the MBC1 mapper (mbc1.c; docs/research/phase-3.md, M5).
 * Private to src/core, which reaches it through cart.h.
 */
#ifndef GB_CORE_CART_MBC1_H
#define GB_CORE_CART_MBC1_H

#include <stdint.h>

typedef struct gb_cart gb_cart;

/* MBC1 registers (GBCTR, "MBC1 mapper chip"). */
typedef struct gb_mbc1 {
    uint8_t ramg;  /* 1 when $xA was last written to $0000-$1FFF */
    uint8_t bank1; /* 5 bits */
    uint8_t bank2; /* 2 bits */
    uint8_t mode;  /* 1 bit */
} gb_mbc1;

/* $0000-$7FFF, $A000-$BFFF, whether its RAM answers, a register write to
 * $0000-$7FFF and the power-on registers. */
uint8_t gb_mbc1_read_rom(const gb_cart *cart, uint16_t addr);
uint8_t gb_mbc1_read_ram(const gb_cart *cart, uint16_t addr);
int gb_mbc1_ram_drives(const gb_cart *cart);
void gb_mbc1_write_ram(gb_cart *cart, uint16_t addr, uint8_t value);
void gb_mbc1_write_reg(gb_cart *cart, uint16_t addr, uint8_t value);
void gb_mbc1_reset(gb_cart *cart);

#endif /* GB_CORE_CART_MBC1_H */
