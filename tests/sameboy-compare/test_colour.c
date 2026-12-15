/*
 * Unit tests for the 15-bit colours of the frame comparison
 * (tools/sameboy-compare/colour.c; docs/research/phase-15.md, D10;
 * docs/ROADMAP.md, phase 15: "pictures compared as 15-bit colours"). No
 * SameBoy and no core: SameBoy's widening of a channel is rewritten here
 * from its source, scale_channel(), Core/display.c:334-337.
 */
#include "colour.h"
#include "gbt.h"

#include <stdint.h>
#include <string.h>

/* What SameBoy hands its frontend for a 15-bit colour with the colour
 * correction disabled: each channel widened, red in the top byte
 * (GB_convert_rgb15(), Core/display.c:355-365, through the bench's
 * rgb_encode callback, sameboy_side.c). */
static uint32_t sameboy_rgb(unsigned r, unsigned g, unsigned b)
{
    return (uint32_t)(r << 3 | r >> 2) << 16 | (uint32_t)(g << 3 | g >> 2) << 8
           | (uint32_t)(b << 3 | b >> 2);
}

/* The 32 levels widen to 0, 8, 16, 24, 33 ... 255: black stays black and
 * white is full white. */
static void test_widen(gbt_ctx *t)
{
    GBT_CHECK(t, gbsc_colour_widen(0u) == 0u);
    GBT_CHECK(t, gbsc_colour_widen(1u) == 8u);
    GBT_CHECK(t, gbsc_colour_widen(4u) == 33u);
    GBT_CHECK(t, gbsc_colour_widen(0x18u) == 0xC6u);
    GBT_CHECK(t, gbsc_colour_widen(0x1Fu) == 0xFFu);
}

/* Every one of the 32,768 colours comes back from SameBoy's widening as
 * itself, red in the low bits. */
static void test_every_colour_round_trips(gbt_ctx *t)
{
    unsigned r, g, b;
    unsigned long wrong = 0;

    for (r = 0; r < 32u; r++) {
        for (g = 0; g < 32u; g++) {
            for (b = 0; b < 32u; b++) {
                uint16_t colour = 0xFFFFu;

                if (!gbsc_colour_from_rgb(sameboy_rgb(r, g, b), &colour)
                    || colour != (r | g << 5 | b << 10))
                    wrong++;
            }
        }
    }
    GBT_CHECK(t, wrong == 0u);
}

/* The colours of a DMG cartridge on a CGB as AGE's how-to lists them
 * (c-sp game-boy-test-roms v7.0, age-test-roms/
 * game-boy-test-roms-howto.md; phase-15.md, D10) are 15-bit colours
 * widened: the background's blue #0063C6 is red 0, green 12, blue 24. */
static void test_compatibility_colours(gbt_ctx *t)
{
    static const struct {
        uint32_t rgb;
        uint16_t colour;
    } colours[] = {
        {UINT32_C(0x000000), 0x0000u},
        {UINT32_C(0x0063C6), 12u << 5 | 24u << 10},
        {UINT32_C(0x7BFF31), 15u | 31u << 5 | 6u << 10},
        {UINT32_C(0xFFFFFF), 0x7FFFu},
        {UINT32_C(0x943939), 18u | 7u << 5 | 7u << 10},
        {UINT32_C(0xFF8484), 31u | 16u << 5 | 16u << 10},
    };
    size_t i;

    for (i = 0; i < sizeof colours / sizeof colours[0]; i++) {
        uint16_t colour = 0xFFFFu;

        GBT_CHECK(t, gbsc_colour_from_rgb(colours[i].rgb, &colour));
        GBT_CHECK(t, colour == colours[i].colour);
    }
}

/* A channel that is no 5-bit value widened is refused and nothing is
 * written: a colour that went through a correction curve (SameBoy's level
 * 1 is 6 with its curve, Core/display.c:341), a shade of the palette the
 * bench gives SameBoy's DMG models (1, 2, 3, 4), or more than 24 bits. */
static void test_not_a_colour(gbt_ctx *t)
{
    static const uint32_t bad[] = {
        UINT32_C(0x060000), UINT32_C(0x000600), UINT32_C(0x000006),
        UINT32_C(0x010101), UINT32_C(0x030303), UINT32_C(0x040404),
        UINT32_C(0xFFFFFE), UINT32_C(0x07FFFF), UINT32_C(0x1000000),
    };
    size_t i;

    for (i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        uint16_t colour = 0x1234u;

        GBT_CHECK(t, !gbsc_colour_from_rgb(bad[i], &colour));
        GBT_CHECK(t, colour == 0x1234u);
    }
}

static uint16_t picture_a[GBSC_FRAME_PIXELS], picture_b[GBSC_FRAME_PIXELS];

static void fill_pictures(void)
{
    size_t i;

    for (i = 0; i < GBSC_FRAME_PIXELS; i++)
        picture_a[i] = picture_b[i] = (uint16_t)(i * 7u & 0x7FFFu);
}

/* Two equal pictures do not differ. */
static void test_equal_pictures(gbt_ctx *t)
{
    gbsc_colour_diff diff;

    fill_pictures();
    memset(&diff, 0xFF, sizeof diff);
    GBT_CHECK(t, gbsc_colours_compare(picture_a, picture_b, 0u, &diff) == 0u);
    GBT_CHECK(t, diff.count == 0u);
    GBT_CHECK(t, gbsc_colours_compare(picture_a, picture_b, 0u, NULL) == 0u);
}

/* One pixel off by one level of one channel is found where it is, with
 * both values, for each channel and at each corner. */
static void test_one_pixel_off(gbt_ctx *t)
{
    static const struct {
        unsigned x, y;
        uint16_t level;
    } cases[] = {
        {0u, 0u, 1u},     {159u, 0u, 1u << 5},  {0u, 143u, 1u << 10},
        {159u, 143u, 1u}, {80u, 72u, 1u << 10},
    };
    size_t i;

    for (i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        size_t at = (size_t)cases[i].y * GBSC_FRAME_WIDTH + cases[i].x;
        gbsc_colour_diff diff;

        fill_pictures();
        picture_b[at] ^= cases[i].level;
        GBT_CHECK(t,
                  gbsc_colours_compare(picture_a, picture_b, 0u, &diff) == 1u);
        GBT_CHECK(t, diff.count == 1u);
        GBT_CHECK(t, diff.x == cases[i].x && diff.y == cases[i].y);
        GBT_CHECK(t, diff.sameboy == picture_a[at]);
        GBT_CHECK(t, diff.gbc == picture_b[at]);
    }
}

/* Several pixels: all are counted and the first, row by row, is the one
 * reported. */
static void test_first_of_several(gbt_ctx *t)
{
    gbsc_colour_diff diff;

    fill_pictures();
    picture_b[5u * GBSC_FRAME_WIDTH + 100u] ^= 1u;
    picture_b[5u * GBSC_FRAME_WIDTH + 3u] ^= 1u;
    picture_b[90u * GBSC_FRAME_WIDTH] ^= 1u;
    GBT_CHECK(t, gbsc_colours_compare(picture_a, picture_b, 0u, &diff) == 3u);
    GBT_CHECK(t, diff.x == 3u && diff.y == 5u);
}

/* The columns skipped are not compared, and the one after them is. */
static void test_skip_columns(gbt_ctx *t)
{
    gbsc_colour_diff diff;

    fill_pictures();
    picture_b[10u * GBSC_FRAME_WIDTH] ^= 1u;
    picture_b[20u * GBSC_FRAME_WIDTH + 7u] ^= 1u;
    GBT_CHECK(t, gbsc_colours_compare(picture_a, picture_b, 8u, NULL) == 0u);
    GBT_CHECK(t, gbsc_colours_compare(picture_a, picture_b, 7u, &diff) == 1u);
    GBT_CHECK(t, diff.x == 7u && diff.y == 20u);
    GBT_CHECK(t, gbsc_colours_compare(picture_a, picture_b, 0u, NULL) == 2u);
}

/* A value with bit 15 set is no colour: a pixel neither core wrote never
 * passes as equal, and a DMG's GB_PIXEL_LCD_OFF, 4, is a colour here, so
 * it differs from white. */
static void test_not_a_colour_differs(gbt_ctx *t)
{
    gbsc_colour_diff diff;

    fill_pictures();
    picture_a[0] = picture_b[0] = 0xFFFFu;
    GBT_CHECK(t, gbsc_colours_compare(picture_a, picture_b, 0u, &diff) == 1u);
    GBT_CHECK(t, diff.x == 0u && diff.y == 0u && diff.sameboy == 0xFFFFu);
    fill_pictures();
    picture_a[0] = 0x7FFFu;
    picture_b[0] = 4u;
    GBT_CHECK(t, gbsc_colours_compare(picture_a, picture_b, 0u, NULL) == 1u);
}

int main(void)
{
    static const gbt_case cases[] = {
        {"widen", test_widen},
        {"every_colour_round_trips", test_every_colour_round_trips},
        {"compatibility_colours", test_compatibility_colours},
        {"not_a_colour", test_not_a_colour},
        {"equal_pictures", test_equal_pictures},
        {"one_pixel_off", test_one_pixel_off},
        {"first_of_several", test_first_of_several},
        {"skip_columns", test_skip_columns},
        {"not_a_colour_differs", test_not_a_colour_differs},
    };
    return gbt_run(cases, GBT_COUNT(cases));
}
