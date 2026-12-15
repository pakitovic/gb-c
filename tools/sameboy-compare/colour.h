/*
 * colour.h - a CGB's picture as 15-bit colours, for the frame comparison
 * (docs/research/phase-15.md, D10).
 *
 * A CGB's pixel is the colour its palette memory holds, 5 bits a channel,
 * red in the low bits (Pan Docs, "LCD Color Palettes (CGB only)"), which
 * is what gb-c's core writes into its framebuffer (gb/gb.h, gb_pixel).
 * SameBoy hands its frontend 8 bits a channel instead, after its colour
 * correction. With the correction disabled it only widens each channel,
 * as (x << 3) | (x >> 2) (scale_channel(), GB_convert_rgb15(),
 * Core/display.c:334-365), so the 5 bits come back exactly and the two
 * cores are compared before any curve: a difference is then the core's,
 * never the screen's.
 *
 * Plain C, no SameBoy and no core: unit-tested on every CI job
 * (tests/sameboy-compare/test_compare.c).
 */
#ifndef GBSC_COLOUR_H
#define GBSC_COLOUR_H

#include <stdint.h>

#define GBSC_FRAME_WIDTH  160u
#define GBSC_FRAME_HEIGHT 144u
#define GBSC_FRAME_PIXELS (GBSC_FRAME_WIDTH * GBSC_FRAME_HEIGHT)

/* A 5-bit channel widened to 8 as SameBoy's scale_channel() does. */
uint8_t gbsc_colour_widen(uint8_t channel);

/* The 15-bit colour of rgb, 0xRRGGBB as SameBoy's frontend gets it with
 * the colour correction disabled. Returns 1 and writes the colour, red in
 * the low bits and bit 15 clear; returns 0 when a channel is not a 5-bit
 * value widened, which a corrected colour is (or one that is not a CGB's:
 * a shade of the DMG palettes the bench gives SameBoy), and writes
 * nothing. */
int gbsc_colour_from_rgb(uint32_t rgb, uint16_t *colour);

typedef struct gbsc_colour_diff {
    unsigned long count; /* the pixels that differ */
    unsigned x, y;       /* the first of them, row by row */
    uint16_t sameboy, gbc;
} gbsc_colour_diff;

/* Compares two 160x144 pictures of 15-bit colours, exactly. The first
 * skip_columns columns of every line are not compared. Returns the number
 * of pixels that differ, and fills *diff, which may be NULL. A value that
 * is no colour (bit 15 set, such as a pixel a core never wrote) differs
 * from every colour, and from itself. */
unsigned long gbsc_colours_compare(const uint16_t *sameboy, const uint16_t *gbc,
                                   unsigned skip_columns,
                                   gbsc_colour_diff *diff);

#endif /* GBSC_COLOUR_H */
