/*
 * mbc5.h - the MBC5 mapper and its rumble motor (mbc5.c;
 * docs/research/phase-7.md, M5, M10). Private to src/core, which reaches
 * it through cart.h.
 */
#ifndef GB_CORE_CART_MBC5_H
#define GB_CORE_CART_MBC5_H

#include <stdint.h>

typedef struct gb_cart gb_cart;

/* MBC5 registers (GBCTR, "MBC5 mapper chip"). */
typedef struct gb_mbc5 {
    uint8_t ramg;  /* 1 when $0A was last written to $0000-$1FFF */
    uint16_t romb; /* 9 bits */
    uint8_t ramb;  /* 4 bits, or 3 with a motor */
    uint8_t motor; /* the motor line, RAMB's bit 3 on $1C-$1E (M10) */
} gb_mbc5;

/* The same six as mbc1.h. */
uint8_t gb_mbc5_read_rom(const gb_cart *cart, uint16_t addr);
uint8_t gb_mbc5_read_ram(const gb_cart *cart, uint16_t addr);
int gb_mbc5_ram_drives(const gb_cart *cart);
void gb_mbc5_write_ram(gb_cart *cart, uint16_t addr, uint8_t value);
void gb_mbc5_write_reg(gb_cart *cart, uint16_t addr, uint8_t value);
void gb_mbc5_reset(gb_cart *cart);

#endif /* GB_CORE_CART_MBC5_H */
