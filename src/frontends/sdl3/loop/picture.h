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
 * A Super Game Boy's picture comes from its library as RGB555 colours,
 * 256x224 with the border (include/gb/gb_sgb.h), and a CGB's or an AGB's from
 * the core as gb_pixel, 160x144. No palette of the player touches either: their
 * colours are the colour correction's (colour.h; docs/research/
 * phase-15.md, the addendum of D16; phase-16.md, the addendum of D7). Blending
 * mixes the two frames' screen colours the same way, as SameBoy's shader does
 * after its conversion, from a table of the 256 x 256 pairs of a channel's
 * levels. Their LCD that is off is the core's white, $7FFF, through the
 * correction as any colour (Core/display.c:227), and so is a pixel the
 * core never wrote, whose low 15 bits are the same.
 *
 * Colours are 0xRRGGBB in a uint32_t, so the SDL layer can upload them as
 * a native-endian XRGB8888 texture.
 */
#ifndef GBF_PICTURE_H
#define GBF_PICTURE_H

#include "colour.h"
#include "gb/gb.h"
#include "gb/gb_sgb.h"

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
    gbf_colours colours;     /* of a CGB, an AGB, an SGB, a border */
    uint8_t level[256][256]; /* two channels mixed */
    int blending;            /* nonzero: mix with the previous frame */
} gbf_picture;

/* Sets up p for palette (GBF_PALETTE_GREY when out of range), with frame
 * blending on when blending is nonzero and the colour correction in mode
 * colour. */
void gbf_picture_init(gbf_picture *p, gbf_palette_id palette, int blending,
                      gbf_colour_mode colour);

/* The colour of entry (0-4) of palette, 0xRRGGBB; entry 4 for an entry
 * out of range. */
uint32_t gbf_palette_colour(gbf_palette_id palette, unsigned entry);

/* Writes the 160x144 picture into out: current through the palette, mixed
 * with previous when blending is on and previous is not NULL. */
void gbf_picture_render(const gbf_picture *p, const gb_pixel *current,
                        const gb_pixel *previous, uint32_t *out);

/* The same of a CGB or an AGB, model, whose pixels are 15-bit colours
 * (gb.h, gb_pixel): through the colour correction of that model's LCD, mixed
 * as above. White, as an LCD that is off, when current is NULL. */
void gbf_picture_render_cgb(const gbf_picture *p, gb_model model,
                            const gb_pixel *current, const gb_pixel *previous,
                            uint32_t *out);

/* An SGB's picture (GB_SGB_WIDTH x GB_SGB_HEIGHT RGB555 colours, the
 * library's) into out, mixed with previous as gbf_picture_render() mixes:
 * the whole of it with border nonzero, else only the Game Boy's 160x144
 * in its middle (GB_SGB_LEFT, GB_SGB_TOP), in the SGB's colours. */
void gbf_picture_render_sgb(const gbf_picture *p, const uint16_t *current,
                            const uint16_t *previous, int border,
                            uint32_t *out);

/* A borrowed border (border.h; docs/research/phase-13.md, D25) around
 * the picture of a model that is not an SGB, GB_SGB_WIDTH x GB_SGB_HEIGHT
 * into out: border's colours as gbf_picture_render_sgb() gives them, and
 * in the middle (GB_SGB_LEFT, GB_SGB_TOP) the 160x144 picture as
 * gbf_picture_render() gives it, palette and blending, or
 * gbf_picture_render_cgb() when model is a CGB or the AGB. Nothing of the
 * border covers the middle, as SameBoy draws only the tiles around it
 * (Core/display.c:277-281); a NULL current leaves the middle to the
 * colour of an LCD that is off. */
void gbf_picture_render_borrowed(const gbf_picture *p, const uint16_t *border,
                                 gb_model model, const gb_pixel *current,
                                 const gb_pixel *previous, uint32_t *out);

#ifdef __cplusplus
}
#endif

#endif /* GBF_PICTURE_H */
