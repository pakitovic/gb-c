/*
 * battery.c - comparing two .sav buffers. See battery.h.
 */
#include "battery.h"

int gbsc_cart_has_rtc(uint8_t cart_type)
{
    return cart_type == 0x0Fu || cart_type == 0x10u;
}

gbsc_battery_diff gbsc_battery_compare(const uint8_t *left, size_t left_size,
                                       const uint8_t *right, size_t right_size,
                                       int has_rtc)
{
    gbsc_battery_diff d = {GBSC_BATTERY_SAME, 0u, 0u, 0u};
    size_t end = left_size, i;

    if (left_size != right_size) {
        d.status = GBSC_BATTERY_SIZE;
        return d;
    }
    if (has_rtc && end >= GBSC_RTC_FOOTER)
        end -= GBSC_RTC_FOOTER_TIME;
    for (i = 0; i < end; i++) {
        if (left[i] != right[i]) {
            d.status = GBSC_BATTERY_BYTE;
            d.offset = i;
            d.left = left[i];
            d.right = right[i];
            return d;
        }
    }
    return d;
}

uint64_t gbsc_battery_time(const uint8_t *buffer, size_t size)
{
    const uint8_t *p = buffer + size - GBSC_RTC_FOOTER_TIME;
    uint64_t t = 0;
    unsigned i;

    for (i = GBSC_RTC_FOOTER_TIME; i-- > 0u;)
        t = t << 8 | p[i];
    return t;
}

void gbsc_battery_set_time(uint8_t *buffer, size_t size, uint64_t unix_time)
{
    uint8_t *p = buffer + size - GBSC_RTC_FOOTER_TIME;
    unsigned i;

    for (i = 0; i < GBSC_RTC_FOOTER_TIME; i++)
        p[i] = (uint8_t)(unix_time >> (8u * i));
}

void gbsc_battery_mask_rtc(uint8_t *buffer, size_t size)
{
    static const uint8_t width[5] = {0x3Fu, 0x3Fu, 0x1Fu, 0xFFu, 0xC1u};
    uint8_t *footer = buffer + size - GBSC_RTC_FOOTER;
    unsigned set, reg;

    for (set = 0; set < 2u; set++) {
        for (reg = 0; reg < 5u; reg++) {
            uint8_t *word = footer + set * 20u + reg * 4u;
            word[0] = (uint8_t)(word[0] & width[reg]);
            word[1] = word[2] = word[3] = 0u;
        }
    }
}
