/*
 * picture.c - SameBoy's DMG palettes and simple frame blending
 * (picture.h; docs/research/phase-9.md, D25).
 */
#include "picture.h"

#include <math.h>
#include <stddef.h>

/* SameBoy ea667ad7, Core/display.c:8-11, darkest first, then the LCD-off
 * colour. */
/* clang-format off */
static const uint32_t palettes[GBF_PALETTE_COUNT][GBF_PICTURE_COLOURS] = {
    {0x000000u, 0x555555u, 0xAAAAAAu, 0xFFFFFFu, 0xFFFFFFu}, /* GREY */
    {0x081810u, 0x396139u, 0x84A563u, 0xC6DE8Cu, 0xD2E6A6u}, /* DMG */
    {0x07100Eu, 0x3A4C3Au, 0x818D66u, 0xC2CE93u, 0xCFDAACu}, /* MGB */
    {0x0A1C15u, 0x357862u, 0x56B495u, 0x7FE2C3u, 0x91EAD0u}, /* GBL */
};
/* clang-format on */

/* SameBoy's shader: GAMMA 2.2 (Shaders/MasterShader.fsh). */
#define GAMMA 2.2

uint32_t gbf_palette_colour(gbf_palette_id palette, unsigned entry)
{
    if ((unsigned)palette >= GBF_PALETTE_COUNT)
        palette = GBF_PALETTE_GREY;
    if (entry >= GBF_PICTURE_COLOURS)
        entry = GBF_PICTURE_COLOURS - 1u;
    return palettes[palette][entry];
}

/* One channel of the half-and-half mix in linear light, rounded to the
 * nearest 8-bit value, as a framebuffer of 8 bits per channel stores the
 * shader's output. */
static uint32_t mix_channel(uint32_t a, uint32_t b)
{
    double la = pow((double)a / 255.0, GAMMA);
    double lb = pow((double)b / 255.0, GAMMA);
    double v = pow((la + lb) / 2.0, 1.0 / GAMMA) * 255.0 + 0.5;

    if (v > 255.0)
        v = 255.0;
    return (uint32_t)v;
}

static uint32_t mix(uint32_t a, uint32_t b)
{
    uint32_t out = 0;
    unsigned shift;

    for (shift = 0; shift < 24u; shift += 8u)
        out |= mix_channel((a >> shift) & 0xFFu, (b >> shift) & 0xFFu) << shift;
    return out;
}

void gbf_picture_init(gbf_picture *p, gbf_palette_id palette, int blending)
{
    unsigned i, j;

    /* Shade s is entry 3 - s; 4 (the LCD off) is entry 4. */
    for (i = 0; i < GBF_PICTURE_COLOURS; i++)
        p->colour[i] = gbf_palette_colour(palette, i < 4u ? 3u - i : 4u);
    for (i = 0; i < GBF_PICTURE_COLOURS; i++)
        for (j = 0; j < GBF_PICTURE_COLOURS; j++)
            p->blend[i][j] = mix(p->colour[i], p->colour[j]);
    /* A level stays itself: (x << 3) | (x >> 2), SameBoy's
     * scale_channel() (Core/display.c:334-337). */
    for (i = 0; i < 32u; i++)
        for (j = 0; j < 32u; j++)
            p->level[i][j] =
                (uint8_t)mix_channel((i << 3) | (i >> 2), (j << 3) | (j >> 2));
    p->blending = blending != 0;
}

static unsigned index_of(gb_pixel v)
{
    return v < GBF_PICTURE_COLOURS ? (unsigned)v : GBF_PICTURE_COLOURS - 1u;
}

/* The 160x144 picture into rows of stride colours. */
static void render(const gbf_picture *p, const gb_pixel *current,
                   const gb_pixel *previous, uint32_t *out, size_t stride)
{
    unsigned x, y;

    if (!p->blending || previous == NULL)
        previous = current;
    for (y = 0; y < GB_SCREEN_HEIGHT; y++, out += stride) {
        for (x = 0; x < GB_SCREEN_WIDTH; x++) {
            size_t i = (size_t)y * GB_SCREEN_WIDTH + x;

            out[x] =
                current == NULL
                    ? p->colour[GBF_PICTURE_COLOURS - 1u]
                    : p->blend[index_of(current[i])][index_of(previous[i])];
        }
    }
}

void gbf_picture_render(const gbf_picture *p, const gb_pixel *current,
                        const gb_pixel *previous, uint32_t *out)
{
    render(p, current, previous, out, GB_SCREEN_WIDTH);
}

/* An RGB555 colour, red in bits 4-0 (gb_sgb.h), mixed with another. */
static uint32_t rgb555(const gbf_picture *p, uint16_t a, uint16_t b)
{
    return (uint32_t)p->level[a & 0x1Fu][b & 0x1Fu] << 16
           | (uint32_t)p->level[(a >> 5) & 0x1Fu][(b >> 5) & 0x1Fu] << 8
           | p->level[(a >> 10) & 0x1Fu][(b >> 10) & 0x1Fu];
}

void gbf_picture_render_sgb(const gbf_picture *p, const uint16_t *current,
                            const uint16_t *previous, int border, uint32_t *out)
{
    unsigned left = border ? 0u : GB_SGB_LEFT, top = border ? 0u : GB_SGB_TOP;
    unsigned width = border ? GB_SGB_WIDTH : (unsigned)GB_SCREEN_WIDTH;
    unsigned height = border ? GB_SGB_HEIGHT : (unsigned)GB_SCREEN_HEIGHT;
    unsigned x, y;

    if (!p->blending || previous == NULL)
        previous = current;
    for (y = 0; y < height; y++) {
        size_t row = (size_t)(top + y) * GB_SGB_WIDTH + left;

        for (x = 0; x < width; x++)
            *out++ = rgb555(p, current[row + x], previous[row + x]);
    }
}

void gbf_picture_render_borrowed(const gbf_picture *p, const uint16_t *border,
                                 const gb_pixel *current,
                                 const gb_pixel *previous, uint32_t *out)
{
    gbf_picture_render_sgb(p, border, NULL, 1, out);
    render(p, current, previous, out + GB_SGB_TOP * GB_SGB_WIDTH + GB_SGB_LEFT,
           GB_SGB_WIDTH);
}
