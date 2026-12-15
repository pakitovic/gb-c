/*
 * colour.c - a CGB's picture as 15-bit colours. See colour.h.
 */
#include "colour.h"

#include <stddef.h>

uint8_t gbsc_colour_widen(uint8_t channel)
{
    unsigned x = channel & 0x1Fu;

    return (uint8_t)(x << 3 | x >> 2);
}

int gbsc_colour_from_rgb(uint32_t rgb, uint16_t *colour)
{
    unsigned shift, result = 0;

    if (rgb > UINT32_C(0xFFFFFF))
        return 0;
    /* Red is the top byte of rgb and the low bits of the colour. */
    for (shift = 0; shift < 24u; shift += 8u) {
        uint8_t wide = (uint8_t)(rgb >> (16u - shift));
        uint8_t channel = (uint8_t)(wide >> 3);

        if (gbsc_colour_widen(channel) != wide)
            return 0;
        result |= (unsigned)channel << (shift / 8u * 5u);
    }
    *colour = (uint16_t)result;
    return 1;
}

unsigned long gbsc_colours_compare(const uint16_t *sameboy, const uint16_t *gbc,
                                   unsigned skip_columns,
                                   gbsc_colour_diff *diff)
{
    unsigned long count = 0;
    unsigned x, y;

    for (y = 0; y < GBSC_FRAME_HEIGHT; y++) {
        for (x = skip_columns; x < GBSC_FRAME_WIDTH; x++) {
            size_t i = (size_t)y * GBSC_FRAME_WIDTH + x;

            if (sameboy[i] == gbc[i] && (sameboy[i] & 0x8000u) == 0u)
                continue;
            if (count++ == 0u && diff != NULL) {
                diff->x = x;
                diff->y = y;
                diff->sameboy = sameboy[i];
                diff->gbc = gbc[i];
            }
        }
    }
    if (diff != NULL)
        diff->count = count;
    return count;
}
