/*
 * picture.h - from the core's gb_pixel values to screen colours: SameBoy's
 * four DMG palettes and its simple frame blending (docs/research/
 * phase-9.md, P4, D11, D25).
 *
 * The core hands over raw shades (include/gb/gb.h, gb_pixel): 0 to 3 after
 * BGP, OBP0 and OBP1, and 4, GB_PIXEL_LCD_OFF, while the LCD drives no
 * pixel (D29). A palette has five colours, as SameBoy's (Core/display.c:8-11):
 * its entries 0-3 run from the darkest shade to the lightest, so shade s
 * takes entry 3 - s, and entry 4 is the colour of an LCD that is off. Any
 * value above 4, such as a pixel the core never wrote (GBF_PIXEL_UNWRITTEN,
 * loop.h), shows as an LCD that is off.
 *
 * Blending mixes the current and the previous frame half and half in
 * linear light, as SameBoy's shader does in its simple mode
 * (Shaders/MasterShader.fsh: pow(mix(current, previous, 0.5), 1 / GAMMA)
 * over colours raised to GAMMA, 2.2). With five colours there are only 25
 * pairs, so the blend is a table built when the palette is chosen (with
 * floating point, once), and the per-frame path is a table lookup.
 *
 * Colours are 0xRRGGBB in a uint32_t, so the SDL layer can upload them as
 * a native-endian XRGB8888 texture.
 */
#ifndef GBF_PICTURE_H
#define GBF_PICTURE_H

#include "gb/gb.h"

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* SameBoy's DMG palettes (GB_PALETTE_GREY, _DMG, _MGB, _GBL). */
typedef enum gbf_palette_id {
    GBF_PALETTE_GREY,
    GBF_PALETTE_DMG,
    GBF_PALETTE_MGB,
    GBF_PALETTE_GBL
} gbf_palette_id;

#define GBF_PALETTE_COUNT   4u
#define GBF_PICTURE_COLOURS 5u

/* Private: of known size so that the caller allocates it. */
typedef struct gbf_picture {
    uint32_t colour[GBF_PICTURE_COLOURS];
    uint32_t blend[GBF_PICTURE_COLOURS][GBF_PICTURE_COLOURS];
    int blending; /* nonzero: mix with the previous frame */
} gbf_picture;

/* Sets up p for palette (GBF_PALETTE_GREY when out of range), with frame
 * blending on when blending is nonzero. */
void gbf_picture_init(gbf_picture *p, gbf_palette_id palette, int blending);

/* The colour of entry (0-4) of palette, 0xRRGGBB; entry 4 for an entry
 * out of range. */
uint32_t gbf_palette_colour(gbf_palette_id palette, unsigned entry);

/* Writes the 160x144 picture into out: current through the palette, mixed
 * with previous when blending is on and previous is not NULL. */
void gbf_picture_render(const gbf_picture *p, const gb_pixel *current,
                        const gb_pixel *previous, uint32_t *out);

#ifdef __cplusplus
}
#endif

#endif /* GBF_PICTURE_H */
