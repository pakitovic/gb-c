/*
 * battery.c - comparing two .sav buffers. See battery.h.
 */
#include "battery.h"

gbsc_footer gbsc_cart_footer(uint8_t cart_type)
{
    if (cart_type == 0x0Fu || cart_type == 0x10u)
        return GBSC_FOOTER_MBC3;
    return cart_type == 0xFEu ? GBSC_FOOTER_HUC3 : GBSC_FOOTER_NONE;
}

/* Where the footer's time starts, or size when the buffer holds none. */
static size_t time_at(size_t size, gbsc_footer footer)
{
    if (footer == GBSC_FOOTER_MBC3 && size >= GBSC_RTC_FOOTER)
        return size - GBSC_RTC_FOOTER_TIME;
    if (footer == GBSC_FOOTER_HUC3 && size >= GBSC_HUC3_FOOTER)
        return size - GBSC_HUC3_FOOTER;
    return size;
}

gbsc_battery_diff gbsc_battery_compare(const uint8_t *left, size_t left_size,
                                       const uint8_t *right, size_t right_size,
                                       gbsc_footer footer)
{
    gbsc_battery_diff d = {GBSC_BATTERY_SAME, 0u, 0u, 0u};
    size_t skip = time_at(left_size, footer), i;

    if (left_size != right_size) {
        d.status = GBSC_BATTERY_SIZE;
        return d;
    }
    for (i = 0; i < left_size; i++) {
        if (i >= skip && i < skip + GBSC_RTC_FOOTER_TIME)
            continue;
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

uint64_t gbsc_battery_time(const uint8_t *buffer, size_t size,
                           gbsc_footer footer)
{
    const uint8_t *p = buffer + time_at(size, footer);
    uint64_t t = 0;
    unsigned i;

    for (i = GBSC_RTC_FOOTER_TIME; i-- > 0u;)
        t = t << 8 | p[i];
    return t;
}

void gbsc_battery_set_time(uint8_t *buffer, size_t size, gbsc_footer footer,
                           uint64_t unix_time)
{
    uint8_t *p = buffer + time_at(size, footer);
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

void gbsc_battery_mask_huc3_clock(uint8_t *buffer, size_t size)
{
    uint8_t *clock = buffer + size - GBSC_HUC3_FOOTER + 8u;

    clock[0] = clock[1] = clock[2] = clock[3] = 0u;
}
