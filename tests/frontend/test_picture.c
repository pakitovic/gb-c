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

/* An SGB's picture (docs/research/phase-13.md, D23): RGB555, red in bits
 * 4-0, each channel as SameBoy's scale_channel() (Core/display.c:334-337);
 * whole with the border, or the 160x144 in its middle; blended per
 * channel as the shader does. */
#define SGB_PIXELS ((size_t)GB_SGB_WIDTH * GB_SGB_HEIGHT)
static uint16_t sgb_now[SGB_PIXELS], sgb_before[SGB_PIXELS];
static uint32_t sgb_out[SGB_PIXELS + 1u];

static void test_sgb_colours_and_border(gbt_ctx *t)
{
    gbf_picture p;
    size_t i, middle = (size_t)GB_SGB_TOP * GB_SGB_WIDTH + GB_SGB_LEFT;
    size_t last = (size_t)(GB_SGB_TOP + GB_SCREEN_HEIGHT - 1u) * GB_SGB_WIDTH
                  + GB_SGB_LEFT + GB_SCREEN_WIDTH - 1u;

    gbf_picture_init(&p, GBF_PALETTE_DMG, 0);
    for (i = 0; i < SGB_PIXELS; i++)
        sgb_now[i] = 0x7FFFu;
    sgb_now[0] = 0x001Fu;           /* red */
    sgb_now[1] = 0x03E0u;           /* green */
    sgb_now[2] = 0x7C00u;           /* blue */
    sgb_now[3] = 0x0421u;           /* level 1: 8 */
    sgb_now[4] = 0x8000u | 0x4210u; /* bit 15 is not a colour; level 16 */
    sgb_now[SGB_PIXELS - 1u] = 0;
    sgb_now[middle] = 0x001Fu;
    sgb_now[middle - 1u] = 0x03E0u;
    sgb_now[last] = 0x7C00u;
    sgb_now[last + 1u] = 0x03E0u;
    sgb_out[SGB_PIXELS] = 0xDEADu;
    gbf_picture_render_sgb(&p, sgb_now, NULL, 1, sgb_out);
    GBT_CHECK(t, sgb_out[0] == 0xFF0000u);
    GBT_CHECK(t, sgb_out[1] == 0x00FF00u);
    GBT_CHECK(t, sgb_out[2] == 0x0000FFu);
    GBT_CHECK(t, sgb_out[3] == 0x080808u);
    GBT_CHECK(t, sgb_out[4] == 0x848484u);
    GBT_CHECK(t, sgb_out[5] == 0xFFFFFFu);
    GBT_CHECK(t, sgb_out[SGB_PIXELS - 1u] == 0x000000u);
    GBT_CHECK(t, sgb_out[middle] == 0xFF0000u);
    GBT_CHECK(t, sgb_out[SGB_PIXELS] == 0xDEADu);

    /* With no border: the middle alone, and nothing written past it. */
    sgb_out[PIXELS] = 0xBEEFu;
    gbf_picture_render_sgb(&p, sgb_now, NULL, 0, sgb_out);
    GBT_CHECK(t, sgb_out[0] == 0xFF0000u);
    GBT_CHECK(t, sgb_out[1] == 0xFFFFFFu);
    GBT_CHECK(t, sgb_out[PIXELS - 1u] == 0x0000FFu);
    GBT_CHECK(t, sgb_out[PIXELS] == 0xBEEFu);
}

static void test_sgb_blending(gbt_ctx *t)
{
    gbf_picture p;
    unsigned a, b;

    gbf_picture_init(&p, GBF_PALETTE_GREY, 1);
    for (a = 0; a < 32u; a++) {
        for (b = 0; b < 32u; b++) {
            uint32_t x = (a << 3) | (a >> 2), y = (b << 3) | (b >> 2);
            /* Each channel with another pair of levels. */
            unsigned a2 = 31u - a, b2 = (b + 7u) & 31u;
            uint32_t x2 = (a2 << 3) | (a2 >> 2), y2 = (b2 << 3) | (b2 >> 2);

            sgb_now[0] = (uint16_t)(a | a2 << 5 | b << 10);
            sgb_before[0] = (uint16_t)(b | b2 << 5 | a << 10);
            gbf_picture_render_sgb(&p, sgb_now, sgb_before, 1, sgb_out);
            GBT_CHECK(t, sgb_out[0]
                             == shader_mix(x << 16 | x2 << 8 | y,
                                           y << 16 | y2 << 8 | x));
        }
    }
    /* Off, or with no previous picture: the current colours. */
    sgb_now[0] = 0x7FFFu;
    sgb_before[0] = 0;
    gbf_picture_render_sgb(&p, sgb_now, NULL, 1, sgb_out);
    GBT_CHECK(t, sgb_out[0] == 0xFFFFFFu);
    gbf_picture_init(&p, GBF_PALETTE_GREY, 0);
    gbf_picture_render_sgb(&p, sgb_now, sgb_before, 1, sgb_out);
    GBT_CHECK(t, sgb_out[0] == 0xFFFFFFu);
    /* The blended middle follows the crop too. */
    gbf_picture_init(&p, GBF_PALETTE_GREY, 1);
    sgb_before[(size_t)GB_SGB_TOP * GB_SGB_WIDTH + GB_SGB_LEFT] = 0x7FFFu;
    sgb_now[(size_t)GB_SGB_TOP * GB_SGB_WIDTH + GB_SGB_LEFT] = 0;
    gbf_picture_render_sgb(&p, sgb_now, sgb_before, 0, sgb_out);
    GBT_CHECK(t, sgb_out[0] == 0xBABABAu);
}

/* A borrowed border (docs/research/phase-13.md, D25): the border's
 * colours around, the model's own picture in the middle, through the
 * palette and the blending, and nothing of the border over it. */
static void test_borrowed_border(gbt_ctx *t)
{
    gbf_picture p;
    size_t i, middle = (size_t)GB_SGB_TOP * GB_SGB_WIDTH + GB_SGB_LEFT;
    size_t last = (size_t)(GB_SGB_TOP + GB_SCREEN_HEIGHT - 1u) * GB_SGB_WIDTH
                  + GB_SGB_LEFT + GB_SCREEN_WIDTH - 1u;
    unsigned wrong = 0;

    for (i = 0; i < SGB_PIXELS; i++)
        sgb_now[i] = 0x001Fu; /* red, over the middle too */
    for (i = 0; i < PIXELS; i++) {
        current[i] = 3;
        previous[i] = 3;
    }
    current[0] = 0;
    current[PIXELS - 1u] = 1;
    previous[PIXELS - 1u] = 0;
    gbf_picture_init(&p, GBF_PALETTE_DMG, 1);
    sgb_out[SGB_PIXELS] = 0xDEADu;
    gbf_picture_render_borrowed(&p, sgb_now, current, previous, sgb_out);
    GBT_CHECK(t, sgb_out[0] == 0xFF0000u);
    GBT_CHECK(t, sgb_out[middle - 1u] == 0xFF0000u);
    GBT_CHECK(t, sgb_out[middle] == shader_mix(0xC6DE8Cu, 0x081810u));
    GBT_CHECK(t, sgb_out[middle + 1u] == 0x081810u);
    GBT_CHECK(t, sgb_out[last] == shader_mix(0x84A563u, 0xC6DE8Cu));
    GBT_CHECK(t, sgb_out[last + 1u] == 0xFF0000u);
    GBT_CHECK(t, sgb_out[SGB_PIXELS - 1u] == 0xFF0000u);
    GBT_CHECK(t, sgb_out[SGB_PIXELS] == 0xDEADu);
    for (i = 0; i < SGB_PIXELS; i++) {
        size_t x = i % GB_SGB_WIDTH, y = i / GB_SGB_WIDTH;
        int inside = x >= GB_SGB_LEFT && x < GB_SGB_LEFT + GB_SCREEN_WIDTH
                     && y >= GB_SGB_TOP && y < GB_SGB_TOP + GB_SCREEN_HEIGHT;

        wrong += inside == (sgb_out[i] == 0xFF0000u);
    }
    GBT_CHECK(t, wrong == 0u);
    /* Nothing drawn yet: the LCD off inside the border. */
    gbf_picture_render_borrowed(&p, sgb_now, NULL, NULL, sgb_out);
    GBT_CHECK(t, sgb_out[middle] == 0xD2E6A6u);
    GBT_CHECK(t, sgb_out[last] == 0xD2E6A6u);
    GBT_CHECK(t, sgb_out[last + 1u] == 0xFF0000u);
}

int main(void)
{
    static const gbt_case cases[] = {
        {"palettes are SameBoy's", test_palettes_are_sameboys},
        {"shades map lightest first", test_shades_map_lightest_first},
        {"blending mixes in linear light", test_blending_mixes_in_linear_light},
        {"blending off or no previous frame",
         test_blending_off_or_no_previous_frame},
        {"SGB colours and border (phase 13, D23)", test_sgb_colours_and_border},
        {"SGB blending (phase 13, D23)", test_sgb_blending},
        {"borrowed border (phase 13, D25)", test_borrowed_border},
    };
    return gbt_run(cases, GBT_COUNT(cases));
}
