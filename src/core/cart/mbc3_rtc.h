/*
 * mbc3_rtc.h - the MBC3's real-time clock (mbc3_rtc.c;
 * docs/research/phase-7.md, M3; docs/research/phase-10.md, D16). Its
 * registers live in gb_mbc3 (mbc3.h). Private to src/core, which reaches
 * it through cart.h.
 */
#ifndef GB_CORE_CART_MBC3_RTC_H
#define GB_CORE_CART_MBC3_RTC_H

#include "mbc3.h"

#include <stdint.h>

/* Bytes of the RTC's .sav footer: BGB and VBA-M's (phase-7.md, M9, D1). */
#define GB_RTC_FOOTER 48u

/* A write to the clock register RAMB selects. */
void gb_mbc3_rtc_write(gb_mbc3 *m, uint8_t value);
/* Runs the clock for `clocks` system clocks. */
void gb_mbc3_advance(gb_cart *cart, uint64_t clocks, uint32_t second);
/* The RTC's .sav footer (phase-7.md, M9, D15). */
void gb_mbc3_save_footer(const gb_cart *cart, uint64_t pending, uint32_t second,
                         uint8_t footer[GB_RTC_FOOTER], uint64_t unix_time);
void gb_mbc3_load_footer(gb_cart *cart, const uint8_t *footer,
                         uint64_t unix_time);

#endif /* GB_CORE_CART_MBC3_RTC_H */
