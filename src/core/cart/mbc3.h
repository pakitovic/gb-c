/*
 * mbc3.h - the MBC3 mapper and its real-time clock (mbc3.c;
 * docs/research/phase-7.md, M2-M4). Private to src/core, which reaches it
 * through cart.h.
 */
#ifndef GB_CORE_CART_MBC3_H
#define GB_CORE_CART_MBC3_H

#include <stdint.h>

typedef struct gb_cart gb_cart;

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

/* The same six as mbc1.h, and its clock's advance. */
uint8_t gb_mbc3_read_rom(const gb_cart *cart, uint16_t addr);
uint8_t gb_mbc3_read_ram(const gb_cart *cart, uint16_t addr);
int gb_mbc3_ram_drives(const gb_cart *cart);
void gb_mbc3_write_ram(gb_cart *cart, uint16_t addr, uint8_t value);
void gb_mbc3_write_reg(gb_cart *cart, uint16_t addr, uint8_t value);
void gb_mbc3_reset(gb_cart *cart);
void gb_mbc3_advance(gb_cart *cart, uint64_t clocks);
/* The RTC's .sav footer (phase-7.md, M9, D15). */
void gb_mbc3_save_footer(const gb_cart *cart, uint64_t pending,
                         uint8_t footer[GB_RTC_FOOTER], uint64_t unix_time);
void gb_mbc3_load_footer(gb_cart *cart, const uint8_t *footer,
                         uint64_t unix_time);

#endif /* GB_CORE_CART_MBC3_H */
