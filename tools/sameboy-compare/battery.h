/*
 * battery.h - comparing two .sav buffers for tools/sameboy-compare
 * (docs/research/phase-7.md, M9, D22).
 *
 * A .sav is the raw cartridge RAM, then for MBC3 with RTC the 48-byte
 * footer of BGB and VBA-M: the live S, M, H, DL, DH and the latched ones,
 * each a little-endian 32-bit word, then a little-endian 64-bit Unix time
 * (SameBoy, rtc_save_t, Core/gb.c:789-813). D22 compares SameBoy's and
 * gb-c's byte for byte but for that time, which SameBoy takes from the
 * host clock (gb.c:879) and gb-c from its frontend: it is checked apart.
 *
 * Strict C17, no SameBoy: unit-tested on every CI job.
 */
#ifndef GBSC_BATTERY_H
#define GBSC_BATTERY_H

#include <stddef.h>
#include <stdint.h>

/* The RTC footer and the time at its end. */
#define GBSC_RTC_FOOTER      48u
#define GBSC_RTC_FOOTER_TIME 8u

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

/* Whether a cartridge type has an MBC3 real-time clock, so its .sav ends
 * in the footer (Pan Docs, "The Cartridge Header", $0147: $0F, $10). */
int gbsc_cart_has_rtc(uint8_t cart_type);

/* Compares two .sav buffers. With has_rtc, the last GBSC_RTC_FOOTER_TIME
 * bytes of a buffer that holds a footer are skipped. */
gbsc_battery_diff gbsc_battery_compare(const uint8_t *left, size_t left_size,
                                       const uint8_t *right, size_t right_size,
                                       int has_rtc);

/* Keeps only each RTC register's bits in both register sets of a footer:
 * S and M 6 bits, H 5, DL 8, DH bits 0, 6 and 7 (docs/research/phase-7.md,
 * D21: gb-c keeps no bit a register lacks, SameBoy stores the byte
 * written), and clears the upper three bytes of each word. For the gate
 * ROMs that write unused RTC bits. buffer holds at least GBSC_RTC_FOOTER
 * bytes. */
void gbsc_battery_mask_rtc(uint8_t *buffer, size_t size);

/* The footer's Unix time, and setting it, in a buffer of at least
 * GBSC_RTC_FOOTER bytes. */
uint64_t gbsc_battery_time(const uint8_t *buffer, size_t size);
void gbsc_battery_set_time(uint8_t *buffer, size_t size, uint64_t unix_time);

#endif /* GBSC_BATTERY_H */
