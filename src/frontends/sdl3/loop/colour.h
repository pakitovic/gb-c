/*
 * colour.h - from the consoles' 15-bit colours to screen colours:
 * SameBoy's colour correction modes as tables (docs/research/phase-15.md,
 * D27 and the addendum of D16, P3; phase-16.md, the addendum of D7).
 *
 * The core and the Super Game Boy library hand over RGB555 colours, red
 * in bits 4-0, as the console's LCD or television is told them. How a
 * screen shows them is the player's, and this follows SameBoy's
 * GB_convert_rgb15() (Core/display.c:355-475) in its seven modes: a curve
 * per channel, then, on a CGB and an AGB, some of the blue in the green,
 * as the LCD's filters overlap, and a narrower or a wider range. The AGB's
 * LCD has a darker curve, less blue in the green and ranges of its own. An
 * SGB's picture and a border get a curve of their own and no mixing, in
 * every mode but the first.
 *
 * The tables are filled when the mode is chosen, with floating point
 * then, and read once per pixel. No I/O and no allocation.
 *
 * Colours are 0xRRGGBB in a uint32_t, as picture.h's.
 */
#ifndef GBF_COLOUR_H
#define GBF_COLOUR_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* GB_color_correction_mode_t's modes, in the order SameBoy's menu goes
 * through them (SDL/gui.c:1341-1355). */
typedef enum gbf_colour_mode {
    GBF_COLOUR_OFF,      /* GB_COLOR_CORRECTION_DISABLED */
    GBF_COLOUR_CURVES,   /* _CORRECT_CURVES */
    GBF_COLOUR_BALANCED, /* _MODERN_BALANCED, SameBoy's default and ours */
    GBF_COLOUR_ACCURATE, /* _MODERN_ACCURATE */
    GBF_COLOUR_BOOST,    /* _MODERN_BOOST_CONTRAST */
    GBF_COLOUR_REDUCED,  /* _REDUCE_CONTRAST */
    GBF_COLOUR_LOW       /* _LOW_CONTRAST */
} gbf_colour_mode;

#define GBF_COLOUR_MODES 7u
#define GBF_COLOURS      32768u

/* Private: of known size so that the caller allocates it. */
typedef struct gbf_colours {
    uint32_t cgb[GBF_COLOURS]; /* a CGB's colour, by its 15 bits */
    uint32_t agb[GBF_COLOURS]; /* an AGB's, the same way */
    uint8_t sgb[32];           /* a channel of an SGB's or of a border */
} gbf_colours;

/* Fills c for mode (GBF_COLOUR_BALANCED when out of range). */
void gbf_colours_init(gbf_colours *c, gbf_colour_mode mode);

/* The screen colour of an RGB555 colour, whose bit 15 is ignored: of a
 * CGB's picture, of an AGB's, and of an SGB's picture or a border. */
uint32_t gbf_colour_cgb(const gbf_colours *c, uint16_t colour);
uint32_t gbf_colour_agb(const gbf_colours *c, uint16_t colour);
uint32_t gbf_colour_sgb(const gbf_colours *c, uint16_t colour);

#ifdef __cplusplus
}
#endif

#endif /* GBF_COLOUR_H */
