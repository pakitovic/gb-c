/*
 * huc1.h - the HuC1 mapper (huc1.c; docs/research/phase-10.md, M5, M8,
 * D12). Private to src/core, which reaches it through cart.h.
 */
#ifndef GB_CORE_CART_HUC1_H
#define GB_CORE_CART_HUC1_H

#include <stdint.h>

typedef struct gb_cart gb_cart;

/* HuC1 registers (Pan Docs, "HuC1"; SameBoy gb.h:485-489). */
typedef struct gb_huc1 {
    uint8_t romb; /* 6 bits */
    uint8_t ramb; /* 3 bits */
    uint8_t ir;   /* 1 in IR mode, 0 in RAM mode */
} gb_huc1;

/* The same six as mbc1.h. */
uint8_t gb_huc1_read_rom(const gb_cart *cart, uint16_t addr);
uint8_t gb_huc1_read_ram(const gb_cart *cart, uint16_t addr);
int gb_huc1_ram_drives(const gb_cart *cart);
void gb_huc1_write_ram(gb_cart *cart, uint16_t addr, uint8_t value);
void gb_huc1_write_reg(gb_cart *cart, uint16_t addr, uint8_t value);
void gb_huc1_reset(gb_cart *cart);

#endif /* GB_CORE_CART_HUC1_H */
