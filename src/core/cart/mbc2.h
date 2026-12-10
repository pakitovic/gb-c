/*
 * mbc2.h - the MBC2 mapper (mbc2.c; docs/research/phase-7.md, M1).
 * Private to src/core, which reaches it through cart.h.
 */
#ifndef GB_CORE_CART_MBC2_H
#define GB_CORE_CART_MBC2_H

#include <stdint.h>

typedef struct gb_cart gb_cart;

/* MBC2 registers (GBCTR, "MBC2 mapper chip"). */
typedef struct gb_mbc2 {
    uint8_t ramg; /* 1 when $xA was last written with A8 = 0 */
    uint8_t romb; /* 4 bits */
} gb_mbc2;

/* The same six as mbc1.h. */
uint8_t gb_mbc2_read_rom(const gb_cart *cart, uint16_t addr);
uint8_t gb_mbc2_read_ram(const gb_cart *cart, uint16_t addr);
int gb_mbc2_ram_drives(const gb_cart *cart);
void gb_mbc2_write_ram(gb_cart *cart, uint16_t addr, uint8_t value);
void gb_mbc2_write_reg(gb_cart *cart, uint16_t addr, uint8_t value);
void gb_mbc2_reset(gb_cart *cart);

#endif /* GB_CORE_CART_MBC2_H */
