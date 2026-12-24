/*
 * Unit tests of the colour correction (src/frontends/sdl3/loop/colour.h;
 * docs/research/phase-15.md, the addendum of D16, P3; phase-16.md, the
 * addendum of D7): SameBoy's seven modes on every 15-bit colour, by the SHA-256
 * of each table, and a few colours in the open so that a failure says which
 * step is wrong. The expected values are what SameBoy's GB_convert_rgb15()
 * (Core/display.c: 355-475) gives for a CGB, an AGB and an SGB; sameboy-colour
 * compares the two functions again where SameBoy is built
 * (tests/sameboy-compare/ cgb.cmake). No mix of two channels falls nearer than
 * 0.0003 of a level to a tie, so the digests are the same on every target.
 */
#include "gbt.h"
#include "loop/colour.h"

#include "gb/gb_persist.h"

#include <string.h>

static gbf_colours colours;

/* The bytes red, green, blue of all 32,768 colours, in order. */
static void digest(uint32_t (*colour)(const gbf_colours *, uint16_t), char *hex)
{
    static const char digits[] = "0123456789abcdef";
    static uint8_t bytes[GBF_COLOURS * 3u];
    uint8_t sha[GB_PERSIST_SHA256_SIZE];
    uint32_t i;

    for (i = 0; i < GBF_COLOURS; i++) {
        uint32_t v = colour(&colours, (uint16_t)i);

        bytes[3u * i] = (uint8_t)(v >> 16);
        bytes[3u * i + 1u] = (uint8_t)(v >> 8);
        bytes[3u * i + 2u] = (uint8_t)v;
    }
    gb_persist_sha256(bytes, sizeof bytes, sha);
    for (i = 0; i < GB_PERSIST_SHA256_SIZE; i++) {
        hex[2u * i] = digits[sha[i] >> 4];
        hex[2u * i + 1u] = digits[sha[i] & 0x0Fu];
    }
    hex[2u * i] = '\0';
}

#define SAMPLES 6u
static const uint16_t samples[SAMPLES] = {
    0x7FFFu, /* white */
    0x001Fu, /* red */
    0x03E0u, /* green */
    0x7C00u, /* blue */
    0x2210u, /* red and green at 16, blue at 8 */
    0x0421u, /* the darkest grey */
};

/* In gbf_colour_mode order. */
typedef struct expected {
    uint32_t sample[SAMPLES];
    const char *sha256;
} expected;
static const expected cgb[GBF_COLOUR_MODES] = {
    {{0xFFFFFFu, 0xFF0000u, 0x00FF00u, 0x0000FFu, 0x848442u, 0x080808u},
     "2a5ce4a7af86d02efefe0ab954c45e1a985cb4e012a61de2c0246a831549ead1"},
    {{0xFFFFFFu, 0xFF0000u, 0x00FF00u, 0x0000FFu, 0xA1A142u, 0x060606u},
     "40a9350b1049078aaaa28b8909aa9258c362524c9d2ce98682f423d72f7aa23a"},
    {{0xFFFFFFu, 0xFF0000u, 0x00D500u, 0x006BFFu, 0xA18D42u, 0x060606u},
     "b00e20376ad2a3d44b02b85bb78a9e9f583aa8255d2f4d9b44b6243123089523"},
    {{0xFFFFFFu, 0xFF0000u, 0x00E000u, 0x0088FFu, 0xA19042u, 0x060606u},
     "d8c760f8ebb7ee0297ad7efad4411a6e334aaf1a281b0cf258c267b4f8f00444"},
    {{0xFFFFFFu, 0xFF0000u, 0x00FF00u, 0x006BFFu, 0xA18D42u, 0x060606u},
     "4ab91f37b9ea6aca152238e80d5f7ab20ca32012738aa8de10bf57e7aaaf4619"},
    {{0xDBDFD7u, 0xD02925u, 0x2CBE25u, 0x3086CFu, 0x968C52u, 0x2B2723u},
     "7cf97603c9f47388240279868a7550ce0f034d0844c35eb6f84caba65786f6e2"},
    {{0xA1A69Cu, 0x9A2C29u, 0x309029u, 0x326B97u, 0x746F46u, 0x2F2B28u},
     "59ba241d5fc3e5161a4b484a24d16378689ee7875651a5bccff6070c73694fc2"},
};

static const expected agb[GBF_COLOUR_MODES] = {
    {{0xFFFFFFu, 0xFF0000u, 0x00FF00u, 0x0000FFu, 0x848442u, 0x080808u},
     "2a5ce4a7af86d02efefe0ab954c45e1a985cb4e012a61de2c0246a831549ead1"},
    {{0xFFFFFFu, 0xFF0000u, 0x00FF00u, 0x0000FFu, 0x70702Fu, 0x030303u},
     "f8c7d28c5a9454a3c6422eafb06a79324d1abe62c776fc1037833cf7bf7a349b"},
    {{0xFFFFFFu, 0xFF0000u, 0x00E400u, 0x0053FFu, 0x70672Fu, 0x030303u},
     "b3f61b0ac8e477923ab2a844c34aa069036f90ab00f97252166330e21359fb37"},
    {{0xFFFFFFu, 0xFF0000u, 0x00EB00u, 0x0071FFu, 0x70682Fu, 0x030303u},
     "14c7e9941bde5fbda5bbb3c9330aa170790e62ea3d1922940ebc6b38022204ce"},
    {{0xFFFFFFu, 0xFF0000u, 0x00FF00u, 0x0053FFu, 0x70672Fu, 0x030303u},
     "50d589fa0d5e0ef4504d6ffef96c03f2cada13c47515eac8ee8d53a253172029"},
    {{0xDFDBD7u, 0xD31715u, 0x19C015u, 0x1C6ACDu, 0x6B6237u, 0x151311u},
     "e1e7728598d122691c1d6c9e3e3920265b58c1d2699c67bbfb718fd0d2fb7242"},
    {{0xA6A49Cu, 0x9E1B19u, 0x1E9119u, 0x215596u, 0x564F30u, 0x1C1917u},
     "6a95db5f25eef734e44982502ccfefe9abb498cec22ececf7c335d860447435e"},
};

static void check(gbt_ctx *t, uint32_t (*colour)(const gbf_colours *, uint16_t),
                  const expected *lcd)
{
    char hex[2u * GB_PERSIST_SHA256_SIZE + 1u];
    unsigned m, i;

    for (m = 0; m < GBF_COLOUR_MODES; m++) {
        gbf_colours_init(&colours, (gbf_colour_mode)m);
        for (i = 0; i < SAMPLES; i++)
            GBT_CHECK(t, colour(&colours, samples[i]) == lcd[m].sample[i]);
        digest(colour, hex);
        GBT_CHECK(t, strcmp(hex, lcd[m].sha256) == 0);
        /* Bit 15 is not a colour. */
        GBT_CHECK(t, colour(&colours, 0xA210u) == lcd[m].sample[4]);
    }
}

static void test_a_cgbs_colours_are_sameboys(gbt_ctx *t)
{
    check(t, gbf_colour_cgb, cgb);
}

/* The AGB's LCD: a darker curve, less blue in the green and its own
 * ranges; with the correction off, the CGB's table. */
static void test_an_agbs_colours_are_sameboys(gbt_ctx *t)
{
    check(t, gbf_colour_agb, agb);
}

/* An SGB has one curve, and none with the correction off: the modes that
 * mix channels are a CGB's LCD (Core/display.c:361-370). */
static void test_an_sgb_has_one_curve(gbt_ctx *t)
{
    char hex[2u * GB_PERSIST_SHA256_SIZE + 1u];
    unsigned m;

    gbf_colours_init(&colours, GBF_COLOUR_OFF);
    digest(gbf_colour_sgb, hex);
    GBT_CHECK(t, strcmp(hex, cgb[GBF_COLOUR_OFF].sha256) == 0);
    for (m = GBF_COLOUR_CURVES; m < GBF_COLOUR_MODES; m++) {
        gbf_colours_init(&colours, (gbf_colour_mode)m);
        GBT_CHECK(t, gbf_colour_sgb(&colours, 0x7FFFu) == 0xFFFFFFu);
        GBT_CHECK(t, gbf_colour_sgb(&colours, 0x2210u) == 0x72722Au);
        GBT_CHECK(t, gbf_colour_sgb(&colours, 0xA210u) == 0x72722Au);
        digest(gbf_colour_sgb, hex);
        GBT_CHECK(t, strcmp(hex, "a2bfd86f1dc1a5ab4ebde49863cb0e29"
                                 "457d2a50daf9fd57d04f8e191e627fbe")
                         == 0);
    }
}

static void test_an_unknown_mode_is_the_default(gbt_ctx *t)
{
    gbf_colours_init(&colours, (gbf_colour_mode)GBF_COLOUR_MODES);
    GBT_CHECK(t, gbf_colour_cgb(&colours, 0x7C00u) == 0x006BFFu);
    GBT_CHECK(t, gbf_colour_agb(&colours, 0x7C00u) == 0x0053FFu);
}

int main(void)
{
    static const gbt_case cases[] = {
        {"a CGB's colours are SameBoy's", test_a_cgbs_colours_are_sameboys},
        {"an AGB's colours are SameBoy's", test_an_agbs_colours_are_sameboys},
        {"an SGB has one curve", test_an_sgb_has_one_curve},
        {"an unknown mode is the default", test_an_unknown_mode_is_the_default},
    };
    return gbt_run(cases, GBT_COUNT(cases));
}
