/*
 * battery.h - comparing two .sav buffers for tools/sameboy-compare
 * (docs/research/phase-7.md, M9, D22; docs/research/phase-10.md, D13).
 *
 * A .sav is the raw cartridge RAM, then for MBC3 with RTC the 48-byte
 * footer of BGB and VBA-M: the live S, M, H, DL, DH and the latched ones,
 * each a little-endian 32-bit word, then a little-endian 64-bit Unix time
 * (SameBoy, rtc_save_t, Core/gb.c:789-813); for HuC3 SameBoy's 17 bytes,
 * the 64-bit time first (GB_huc3_rtc_time_t, gb.h:89-95). D22 compares
 * SameBoy's and gb-c's byte for byte but for that time, which SameBoy
 * takes from the host clock (gb.c:879) or its last minute (HuC3, gb.c:868)
 * and gb-c from its frontend: it is checked apart.
 *
 * Strict C17, no SameBoy: unit-tested on every CI job.
 */
#ifndef GBSC_BATTERY_H
#define GBSC_BATTERY_H

#include <stddef.h>
#include <stdint.h>

/* The RTC footer and the time at its end; HuC3's footer and its time,
 * at its start. */
#define GBSC_RTC_FOOTER      48u
#define GBSC_RTC_FOOTER_TIME 8u
#define GBSC_HUC3_FOOTER     17u

/* Which footer follows the RAM. */
typedef enum gbsc_footer {
    GBSC_FOOTER_NONE,
    GBSC_FOOTER_MBC3, /* 48 bytes, time last */
    GBSC_FOOTER_HUC3  /* 17 bytes, time first */
} gbsc_footer;

typedef enum gbsc_battery_status {
    GBSC_BATTERY_SAME, /* equal, the footer's time aside */
    GBSC_BATTERY_SIZE, /* sizes differ */
    GBSC_BATTERY_BYTE  /* a byte differs at offset */
} gbsc_battery_status;

typedef struct gbsc_battery_diff {
    gbsc_battery_status status;
    size_t offset;       /* first differing byte (GBSC_BATTERY_BYTE) */
    uint8_t left, right; /* its two values */
} gbsc_battery_diff;

/* The footer a cartridge type's .sav ends in (Pan Docs, "The Cartridge
 * Header", $0147): MBC3's for $0F and $10, HuC3's for $FE. */
gbsc_footer gbsc_cart_footer(uint8_t cart_type);

/* Compares two .sav buffers, skipping the 8 bytes of the footer's time
 * in a buffer that holds a footer. */
gbsc_battery_diff gbsc_battery_compare(const uint8_t *left, size_t left_size,
                                       const uint8_t *right, size_t right_size,
                                       gbsc_footer footer);

/* Keeps only each RTC register's bits in both register sets of a footer:
 * S and M 6 bits, H 5, DL 8, DH bits 0, 6 and 7 (docs/research/phase-7.md,
 * D21: gb-c keeps no bit a register lacks, SameBoy stores the byte
 * written), and clears the upper three bytes of each word. For the gate
 * ROMs that write unused RTC bits. buffer holds at least GBSC_RTC_FOOTER
 * bytes. */
void gbsc_battery_mask_rtc(uint8_t *buffer, size_t size);

/* Clears the minutes and days of a HuC3 footer (its bytes 8 to 11), for
 * the ROMs that write MCU nibbles $00-$06, SameBoy's live minutes and days
 * and gb-c's memory (docs/research/phase-10.md, D18): the time and the
 * alarm are still compared. buffer holds at least GBSC_HUC3_FOOTER
 * bytes. */
void gbsc_battery_mask_huc3_clock(uint8_t *buffer, size_t size);

/* The footer's Unix time, and setting it, in a buffer that holds a
 * footer (not GBSC_FOOTER_NONE). */
uint64_t gbsc_battery_time(const uint8_t *buffer, size_t size,
                           gbsc_footer footer);
void gbsc_battery_set_time(uint8_t *buffer, size_t size, gbsc_footer footer,
                           uint64_t unix_time);

#endif /* GBSC_BATTERY_H */
