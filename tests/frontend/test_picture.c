/*
 * Unit tests of the picture tables (src/frontends/sdl3/loop/picture.h;
 * docs/research/phase-9.md, P4, D25, D29): SameBoy's four DMG palettes,
 * shade s as entry 3 - s and GB_PIXEL_LCD_OFF as entry 4
 * (Core/display.c:8-28), and simple frame blending as SameBoy's shader
 * computes it (Shaders/MasterShader.fsh: gamma 2.2, ratio 0.5).
 */
#include "gbt.h"
#include "loop/loop.h"
#include "loop/picture.h"

#include <math.h>
#include <string.h>

#define PIXELS ((size_t)GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT)

static gb_pixel current[PIXELS], previous[PIXELS];
static uint32_t out[PIXELS];

static void test_palettes_are_sameboys(gbt_ctx *t)
{
    /* GB_PALETTE_DMG, darkest to lightest, then the LCD off. */
    GBT_CHECK(t, gbf_palette_colour(GBF_PALETTE_DMG, 0) == 0x081810u);
    GBT_CHECK(t, gbf_palette_colour(GBF_PALETTE_DMG, 3) == 0xC6DE8Cu);
    GBT_CHECK(t, gbf_palette_colour(GBF_PALETTE_DMG, 4) == 0xD2E6A6u);
    GBT_CHECK(t, gbf_palette_colour(GBF_PALETTE_GREY, 1) == 0x555555u);
    GBT_CHECK(t, gbf_palette_colour(GBF_PALETTE_MGB, 2) == 0x818D66u);
    GBT_CHECK(t, gbf_palette_colour(GBF_PALETTE_GBL, 4) == 0x91EAD0u);
    GBT_CHECK(t, gbf_palette_colour(GBF_PALETTE_GBL, 9) == 0x91EAD0u);
}

/* Shade 0 is BGP's white, the palette's lightest entry; 4 and any value
 * the core never wrote show the LCD off. */
static void test_shades_map_lightest_first(gbt_ctx *t)
{
    gbf_picture p;

    gbf_picture_init(&p, GBF_PALETTE_DMG, 0);
    current[0] = 0;
    current[1] = 1;
    current[2] = 2;
    current[3] = 3;
    current[4] = GB_PIXEL_LCD_OFF;
    current[5] = GBF_PIXEL_UNWRITTEN;
    gbf_picture_render(&p, current, NULL, out);
    GBT_CHECK(t, out[0] == 0xC6DE8Cu);
    GBT_CHECK(t, out[1] == 0x84A563u);
    GBT_CHECK(t, out[2] == 0x396139u);
    GBT_CHECK(t, out[3] == 0x081810u);
    GBT_CHECK(t, out[4] == 0xD2E6A6u);
    GBT_CHECK(t, out[5] == 0xD2E6A6u);
}

/* SameBoy's formula, per channel, rounded to 8 bits. */
static uint32_t shader_mix(uint32_t a, uint32_t b)
{
    uint32_t r = 0;
    unsigned shift;

    for (shift = 0; shift < 24u; shift += 8u) {
        double x = pow(((a >> shift) & 0xFFu) / 255.0, 2.2);
        double y = pow(((b >> shift) & 0xFFu) / 255.0, 2.2);
        double v = pow((x + y) * 0.5, 1.0 / 2.2) * 255.0;
        r |= (uint32_t)lround(v) << shift;
    }
    return r;
}

static void test_blending_mixes_in_linear_light(gbt_ctx *t)
{
    gbf_picture p;
    unsigned id, i, j;

    /* Black and white mix to 186, not to 128: (0.5)^(1/2.2) x 255. */
    gbf_picture_init(&p, GBF_PALETTE_GREY, 1);
    current[0] = 3;
    previous[0] = 0;
    gbf_picture_render(&p, current, previous, out);
    GBT_CHECK(t, out[0] == 0xBABABAu);

    for (id = 0; id < GBF_PALETTE_COUNT; id++) {
        gbf_picture_init(&p, (gbf_palette_id)id, 1);
        for (i = 0; i < 5u; i++) {
            for (j = 0; j < 5u; j++) {
                current[0] = (gb_pixel)i;
                previous[0] = (gb_pixel)j;
                gbf_picture_render(&p, current, previous, out);
                GBT_CHECK(t, out[0] == shader_mix(p.colour[i], p.colour[j]));
            }
            /* A pixel that stays is its own colour. */
            GBT_CHECK(t, p.blend[i][i] == p.colour[i]);
        }
    }
}

static void test_blending_off_or_no_previous_frame(gbt_ctx *t)
{
    gbf_picture p;

    current[0] = 3;
    previous[0] = 0;
    gbf_picture_init(&p, GBF_PALETTE_GREY, 0);
    gbf_picture_render(&p, current, previous, out);
    GBT_CHECK(t, out[0] == 0x000000u);
    gbf_picture_init(&p, GBF_PALETTE_GREY, 1);
    gbf_picture_render(&p, current, NULL, out);
    GBT_CHECK(t, out[0] == 0x000000u);
}

int main(void)
{
    static const gbt_case cases[] = {
        {"palettes are SameBoy's", test_palettes_are_sameboys},
        {"shades map lightest first", test_shades_map_lightest_first},
        {"blending mixes in linear light", test_blending_mixes_in_linear_light},
        {"blending off or no previous frame",
         test_blending_off_or_no_previous_frame},
    };
    return gbt_run(cases, GBT_COUNT(cases));
}
