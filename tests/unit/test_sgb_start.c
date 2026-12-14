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

/* A library whose next picture is the one SameBoy counts as frame n. */
static void at_frame(gb_sgb_t *s, int n)
{
    int f;

    gb_sgb_reset(s);
    for (f = -10; f < n; f++)
        gb_sgb_frame(s, picture);
}

/* The loudest of a frame's 800 samples at 48 kHz. */
static int peak(gb_sgb_t *s)
{
    int i, top = 0;

    for (i = 0; i < 800; i++) {
        int sample = gb_sgb_jingle(s, 48000u);

        if (sample < 0)
            sample = -sample;
        if (sample > top)
            top = sample;
    }
    return top;
}

/* The jingle's span (render_jingle(), sgb.c:884-892): silence in the ten
 * frames before frame 0 and once the Game Boy is shown, sound between;
 * and its last frames have faded to nothing (sgb.c:924-926). */
static void test_jingle_span(gbt_ctx *t)
{
    gb_sgb_t s;

    at_frame(&s, -10);
    GBT_CHECK(t, peak(&s) == 0);
    at_frame(&s, -1);
    GBT_CHECK(t, peak(&s) == 0);
    at_frame(&s, 0);
    GBT_CHECK(t, peak(&s) > 1000);
    at_frame(&s, 199);
    GBT_CHECK(t, peak(&s) == 0);
    at_frame(&s, 200);
    GBT_CHECK(t, gb_sgb_shows(&s));
    s.jingle[0] = 0x12345678u;
    GBT_CHECK(t, peak(&s) == 0);
    GBT_CHECK(t, s.jingle[0] == 0x12345678u);
}

/* The chord (sgb.c:872-880, 894, 918-923): no note until frame 67, then
 * one more every three frames, seven by frame 85; each note's phase
 * moves by its pitch over the rate, here in 2^-31 cycles. */
static void test_jingle_notes(gbt_ctx *t)
{
    static const uint32_t hz100[7] = {46616u,  58733u,  69846u, 83061u,
                                      104650u, 124451u, 156798u};
    gb_sgb_t s;
    int n;
    unsigned f, notes;

    for (n = 60; n < 90; n++) {
        at_frame(&s, n);
        (void)gb_sgb_jingle(&s, 48000u);
        for (f = 0, notes = 0u; f < 7u; f++) {
            uint32_t step =
                (uint32_t)(((uint64_t)hz100[f] << 31) / 100u / 48000u);

            GBT_CHECK(t, s.jingle[f] == 0u || s.jingle[f] == step);
            notes += s.jingle[f] != 0u;
        }
        GBT_CHECK(t, notes
                         == (n < 67    ? 0u
                             : n >= 85 ? 7u
                                       : (unsigned)(n - 64) / 3u));
    }
    /* Half the rate, twice the step. */
    at_frame(&s, 70);
    (void)gb_sgb_jingle(&s, 24000u);
    GBT_CHECK(t,
              s.jingle[0] == (uint32_t)(((uint64_t)46616u << 31) / 2400000u));
}

/* The sweep (sgb.c:928-935) is the only part with noise in it, and it
 * ends at frame 120: from there the samples do not depend on the noise
 * source, before they do. The source is the library's own state, so two
 * libraries play the same jingle. */
static void test_jingle_sweep(gbt_ctx *t)
{
    gb_sgb_t a, b;
    int i, same;

    at_frame(&a, 60);
    b = a;
    b.jingle[10] ^= 0x55555555u;
    for (i = 0, same = 0; i < 800; i++)
        same += gb_sgb_jingle(&a, 48000u) == gb_sgb_jingle(&b, 48000u);
    GBT_CHECK(t, same < 100);
    at_frame(&a, 120);
    b = a;
    b.jingle[10] ^= 0x55555555u;
    for (i = 0, same = 0; i < 800; i++)
        same += gb_sgb_jingle(&a, 48000u) == gb_sgb_jingle(&b, 48000u);
    GBT_CHECK(t, same == 800);
    at_frame(&a, 30);
    at_frame(&b, 30);
    for (i = 0, same = 0; i < 800; i++)
        same += gb_sgb_jingle(&a, 48000u) == gb_sgb_jingle(&b, 48000u);
    GBT_CHECK(t, same == 800);
}

/* The chord's fade (sgb.c:924-926): the cube of the frames left of the
 * last hundred. Played whole, the jingle is at its loudest while the
 * chord is full and before it fades, and never clips. */
static void test_jingle_fade(gbt_ctx *t)
{
    gb_sgb_t s;
    int n, loud[200], top = 0;

    gb_sgb_reset(&s);
    for (n = -10; n < 200; n++) {
        int now = peak(&s);

        if (n >= 0)
            loud[n] = now;
        if (now > top)
            top = now;
        gb_sgb_frame(&s, picture);
    }
    GBT_CHECK(t, top < 32767);
    GBT_CHECK(t, loud[90] > loud[60]);
    GBT_CHECK(t, loud[130] < loud[100]);
    GBT_CHECK(t, loud[160] < loud[130] / 4);
    GBT_CHECK(t, loud[190] < 8);
}

/* Every sample of the jingle at 48,000 Hz, 800 a frame, folded into one
 * committed hash: the envelope's tests above leave the timbre free (the
 * scale, the modulators, the sweep's partials, the filter and the shape
 * of fm_sin(), sgb.c:822-864), and this pins it. The figure was taken
 * from this code when it matched SameBoy's formulas in double
 * (docs/research/sgb-start.md, "As built"). */
static void test_jingle_samples(gbt_ctx *t)
{
    gb_sgb_t s;
    uint64_t hash = 0xCBF29CE484222325u;
    unsigned i;
    int n;

    gb_sgb_reset(&s);
    for (n = -10; n < 200; n++) {
        for (i = 0; i < 800u; i++) {
            int32_t sample = gb_sgb_jingle(&s, 48000u);
            uint32_t bits = (uint32_t)(sample + 32768);

            hash = (hash ^ (bits & 0xFFu)) * 0x100000001B3u;
            hash = (hash ^ (bits >> 8)) * 0x100000001B3u;
        }
        gb_sgb_frame(&s, picture);
    }
    GBT_CHECK(t, hash == 0x7814F5803D690BE5u);
}

int main(void)
{
    static const gbt_case cases[] = {
        {"logo", test_logo},
        {"script", test_script},
        {"word", test_word},
        {"fade out", test_fade_out},
        {"rows", test_rows},
        {"jingle span", test_jingle_span},
        {"jingle notes", test_jingle_notes},
        {"jingle sweep", test_jingle_sweep},
        {"jingle fade", test_jingle_fade},
        {"jingle samples", test_jingle_samples},
    };
    return gbt_run(cases, GBT_COUNT(cases));
}
