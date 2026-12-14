/*
 * The Super Game Boy library's start: its logo and the animation that
 * draws it (src/sgb/start.c, src/sgb/start_logo.c;
 * docs/research/sgb-start.md, D1, D5).
 *
 * The animation is SameBoy's render_boot_animation() (Core/sgb.c:523-582)
 * and is compared with it pixel for pixel by tools/sameboy-compare, with
 * SameBoy's logo. Here it is checked on gb-c's own logo, which that
 * comparison does not see.
 */
#include "gb/gb_sgb.h"

#include <stdint.h>
#include <string.h>

#include "gbt.h"
#include "start.h"

#define PICTURE (GB_SGB_WIDTH * GB_SGB_HEIGHT)

/* The logo's first row on the screen. */
#define LOGO_TOP ((GB_SGB_SCREEN_HEIGHT - GB_SGB_LOGO_HEIGHT) / 2u)

static uint8_t logo[GB_SGB_LOGO_PIXELS];
static uint16_t picture[PICTURE];

/* The logo's data: every pixel written, a value from 0 to 15 each; the
 * word "Super" SameBoy's, 646 pixels of the values 3 to 15, each value
 * present; and the drawing the maintainer chose (D1), by its FNV-1a
 * hash, so that a changed pixel is a decision and not an accident. */
static void test_logo(gbt_ctx *t)
{
    unsigned counts[16] = {0u}, v, bad = 0u, script = 0u;
    uint64_t hash = 0xCBF29CE484222325u;
    size_t i;

    memset(logo, 0xFF, sizeof logo);
    gb_sgb_start_logo(logo);
    for (i = 0; i < sizeof logo; i++) {
        if (logo[i] > 15u)
            bad++;
        else
            counts[logo[i]]++;
        hash = (hash ^ logo[i]) * 0x100000001B3u;
    }
    GBT_CHECK(t, bad == 0u);
    for (v = 3u; v < 16u; v++) {
        GBT_CHECK(t, counts[v] != 0u);
        script += counts[v];
    }
    GBT_CHECK(t, script == 646u);
    GBT_CHECK(t, counts[1] != 0u && counts[2] != 0u);
    GBT_CHECK(t, hash == 0x416D02CF164DEE70u);
}

/* The colour the screen shows where the logo first has a value, in the
 * picture of the frame SameBoy counts as n (from -9, Core/gb.c:1755,
 * sgb.c:588). */
static uint16_t shown(unsigned value, int n)
{
    gb_sgb_t s;
    size_t i;
    int f;

    gb_sgb_start_logo(logo);
    for (i = 0; i < sizeof logo && logo[i] != value; i++) {
    }
    gb_sgb_reset(&s);
    for (f = -9; f <= n; f++)
        gb_sgb_frame(&s, picture);
    return picture[(GB_SGB_TOP + LOGO_TOP + i / GB_SGB_LOGO_WIDTH)
                       * GB_SGB_WIDTH
                   + GB_SGB_LEFT + i % GB_SGB_LOGO_WIDTH];
}

/* The written word (sgb.c:560-571): a value v is a step of the pen and a
 * step takes two frames. It is black until frame 2 * (v + 3), then dark
 * red, a brighter red and the full red, which stays. */
static void test_script(gbt_ctx *t)
{
    unsigned v;

    for (v = 3u; v < 16u; v += 6u) {
        int n = 2 * ((int)v + 3);

        GBT_CHECK(t, shown(v, n - 1) == 0x0000u);
        GBT_CHECK(t, shown(v, n) == 0x0009u);
        GBT_CHECK(t, shown(v, n + 1) == 0x0009u);
        GBT_CHECK(t, shown(v, n + 2) == 0x0011u);
        GBT_CHECK(t, shown(v, n + 3) == 0x0011u);
        GBT_CHECK(t, shown(v, n + 4) == 0x0019u);
        GBT_CHECK(t, shown(v, 168) == 0x0019u);
    }
}

/* The still word (sgb.c:530-537, 541-545): black until frame 48, then
 * each level one step brighter a frame, whole from frame 80. */
static void test_word(gbt_ctx *t)
{
    GBT_CHECK(t, shown(2u, 48) == 0x0000u);
    GBT_CHECK(t, shown(2u, 60) == 0x0400u); /* $54E0 less 20: blue 1 */
    GBT_CHECK(t, shown(2u, 64) == 0x1400u); /* less 16: blue 5 */
    GBT_CHECK(t, shown(2u, 75) == 0x4040u); /* less 5: green 2, blue 16 */
    GBT_CHECK(t, shown(2u, 80) == 0x54E0u);
    GBT_CHECK(t, shown(1u, 79) == 0x1084u); /* $14A5 less 1 */
    GBT_CHECK(t, shown(1u, 80) == 0x14A5u);
    GBT_CHECK(t, shown(0u, 80) == 0x0000u);
}

/* The end (sgb.c:538-540): from frame 169 everything loses a level a
 * frame, and the 200th picture is the Game Boy's. */
static void test_fade_out(gbt_ctx *t)
{
    GBT_CHECK(t, shown(2u, 168) == 0x54E0u);
    GBT_CHECK(t, shown(2u, 169) == 0x50C0u);
    GBT_CHECK(t, shown(3u, 169) == 0x0018u);
    GBT_CHECK(t, shown(1u, 184) == 0x0000u); /* 5 less 16 */
    GBT_CHECK(t, shown(3u, 184) == 0x0009u);
    GBT_CHECK(t, shown(2u, 189) == 0x0000u);
    GBT_CHECK(t, shown(3u, 193) == 0x0000u);
    /* The Game Boy's picture, colour 0 of the first palette. */
    GBT_CHECK(t, shown(3u, 200) == 0x67BFu);
}

/* The logo takes the screen's middle 56 rows; the rows above and below
 * are black, and nothing is drawn outside the screen but the border. */
static void test_rows(gbt_ctx *t)
{
    unsigned x, y, lit = 0u, rows = 0u;

    (void)shown(3u, 120);
    for (y = 0; y < GB_SGB_SCREEN_HEIGHT; y++) {
        unsigned row = 0u;

        for (x = 0; x < GB_SGB_SCREEN_WIDTH; x++)
            row += picture[(GB_SGB_TOP + y) * GB_SGB_WIDTH + GB_SGB_LEFT + x]
                   != 0u;
        if (y < LOGO_TOP || y >= LOGO_TOP + GB_SGB_LOGO_HEIGHT)
            lit += row;
        else
            rows += row != 0u;
    }
    GBT_CHECK(t, lit == 0u);
    GBT_CHECK(t, rows > 40u);
}

int main(void)
{
    static const gbt_case cases[] = {
        {"logo", test_logo}, {"script", test_script},
        {"word", test_word}, {"fade out", test_fade_out},
        {"rows", test_rows},
    };
    return gbt_run(cases, GBT_COUNT(cases));
}
