/*
 * m161.h - M161, the latch of Mani's 4 in 1 (m161.c;
 * docs/research/phase-10.md, M4, D12). Private to src/core, which reaches
 * it through cart.h.
 */
#ifndef GB_CORE_CART_M161_H
#define GB_CORE_CART_M161_H

#include <stdint.h>

typedef struct gb_cart gb_cart;

/* The 74HC161A's state (Pan Docs, "M161"; docboy m161.h). */
typedef struct gb_m161 {
    uint8_t bank;   /* 3 bits: the 32 KiB bank of $0000-$7FFF */
    uint8_t locked; /* 1 once the first write has latched the bank */
} gb_m161;

uint8_t gb_m161_read_rom(const gb_cart *cart, uint16_t addr);
void gb_m161_write_reg(gb_cart *cart, uint8_t value);
void gb_m161_reset(gb_cart *cart);

#endif /* GB_CORE_CART_M161_H */
