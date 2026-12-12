/*
 * huc3.h - the HuC3 mapper, its microcontroller and clock (huc3.c;
 * docs/research/phase-10.md, M6, D18, D19), reached through cart.h.
 */
#ifndef GB_CORE_CART_HUC3_H
#define GB_CORE_CART_HUC3_H

#include <stdint.h>

typedef struct gb_cart gb_cart;

/* Bytes of the .sav footer: SameBoy's GB_huc3_rtc_time_t (gb.h:89-95). */
#define GB_HUC3_FOOTER 17u

/* The chip's registers, which a reset puts back, then what the
 * microcontroller keeps on the cartridge's coin cell: its 256-nibble
 * memory, the access address, the last result and the clock (Pan Docs,
 * "HuC3"; D18, D19). */
typedef struct gb_huc3 {
    uint8_t mode;        /* $0000-$1FFF: what $A000-$BFFF shows, 4 bits */
    uint8_t romb;        /* 7 bits, bank 0 allowed */
    uint8_t ramb;        /* 4 bits, masked by the RAM size */
    uint8_t command;     /* mailbox: bits 6-4 of the last $B write */
    uint8_t argument;    /* and its bits 3-0 */
    uint8_t result;      /* the nibble the last command left */
    uint8_t address;     /* the memory's access address */
    uint8_t second;      /* seconds into the minute, 0-59 */
    uint16_t minutes;    /* minute of the day */
    uint16_t days;       /* 12 bits once counted; a lost clock is $FFFF */
    uint32_t sub_second; /* clocks into the current second */
    uint8_t memory[256]; /* one nibble each */
} gb_huc3;

uint8_t gb_huc3_read_rom(const gb_cart *cart, uint16_t addr);
uint8_t gb_huc3_read_ram(const gb_cart *cart, uint16_t addr);
int gb_huc3_ram_drives(const gb_cart *cart);
void gb_huc3_write_ram(gb_cart *cart, uint16_t addr, uint8_t value);
void gb_huc3_write_reg(gb_cart *cart, uint16_t addr, uint8_t value);
void gb_huc3_reset(gb_cart *cart);
/* The clock, run for `clocks` system clocks, and the .sav footer (D13,
 * D19); footer is NULL when the buffer holds none. */
void gb_huc3_advance(gb_cart *cart, uint64_t clocks, uint32_t second);
void gb_huc3_save_footer(const gb_cart *cart, uint64_t pending, uint32_t second,
                         uint8_t footer[GB_HUC3_FOOTER], uint64_t unix_time);
void gb_huc3_load_footer(gb_cart *cart, const uint8_t *footer,
                         uint64_t unix_time);

#endif /* GB_CORE_CART_HUC3_H */
