/*
 * colour.c - SameBoy's colour correction modes as tables. See colour.h.
 */
#include "colour.h"

#include <math.h>

/* SameBoy ea667ad7, Core/display.c:341, :346 and :351: a channel of a CGB's
 * LCD, of an AGB's and of an SGB's picture. */
static const uint8_t cgb_curve[32] = {0,   6,   12,  20,  28,  36,  45,  56,
                                      66,  76,  88,  100, 113, 125, 137, 149,
                                      161, 172, 182, 192, 202, 210, 218, 225,
                                      232, 238, 243, 247, 250, 252, 254, 255};
static const uint8_t agb_curve[32] = {0,   3,   8,   14,  20,  26,  33,  40,
                                      47,  54,  62,  70,  78,  86,  94,  103,
                                      112, 120, 129, 138, 147, 157, 166, 176,
                                      185, 195, 205, 215, 225, 235, 245, 255};
static const uint8_t sgb_curve[32] = {0,   2,   5,   9,   15,  20,  27,  34,
                                      42,  50,  58,  67,  76,  85,  94,  104,
                                      114, 123, 133, 143, 153, 163, 173, 182,
                                      192, 202, 211, 220, 229, 238, 247, 255};

/* The range of each channel, red, green and blue, in the two modes that
 * narrow it. */
typedef struct range {
    int low[3], high[3];
} range;

/* What tells an LCD's colours from another's: its curve, the parts of green
 * the eye gets for each part of blue (Core/display.c:387-393) and its two
 * ranges (:410-419, 430-439). */
typedef struct lcd {
    const uint8_t *curve;
    double green_parts;
    range reduced, low;
} lcd;
static const lcd cgb_lcd = {cgb_curve,
                            3.0,
                            {{40, 36, 32}, {220, 224, 216}},
                            {{45, 41, 38}, {162, 167, 157}}};
static const lcd agb_lcd = {agb_curve,
                            5.0,
                            {{20, 18, 16}, {224, 220, 216}},
                            {{27, 24, 22}, {167, 165, 157}}};

/* A channel with no correction, scale_channel() (Core/display.c:334). */
static uint8_t plain(unsigned x)
{
    return (uint8_t)((x << 3) | (x >> 2));
}

/* The green the eye gets for each pair of green and blue levels: three
 * parts of green on a CGB, five on an AGB, and one of blue, mixed at gamma.
 * The high-contrast modes use a gamma of 1.6 to keep the blues from washing
 * out, the others the screen's 2.2 (Core/display.c:378-398). */
static void mix_green(const lcd *l, uint8_t green[32][32], double gamma)
{
    double light[32];
    unsigned g, b;

    for (g = 0; g < 32u; g++)
        light[g] = pow(l->curve[g] / 255.0, gamma);
    for (g = 0; g < 32u; g++) {
        for (b = 0; b < 32u; b++) {
            double mixed =
                (light[g] * l->green_parts + light[b]) / (l->green_parts + 1.0);

            green[g][b] = g == b
                              ? l->curve[g]
                              : (uint8_t)round(pow(mixed, 1.0 / gamma) * 255.0);
        }
    }
}

/* A sixteenth of each channel given to the other two, then the range
 * narrowed (Core/display.c:401-440), in SameBoy's integers. */
static void narrow(int c[3], const range *to)
{
    int r = c[0], g = c[1], b = c[2];
    unsigned i;

    c[0] = r * 15 / 16 + (g + b) / 32;
    c[1] = g * 15 / 16 + (r + b) / 32;
    c[2] = b * 15 / 16 + (r + g) / 32;
    for (i = 0; i < 3u; i++)
        c[i] = c[i] * (to->high[i] - to->low[i]) / 255 + to->low[i];
}

static int brightest(const int c[3])
{
    int m = c[0] > c[1] ? c[0] : c[1];

    return m > c[2] ? m : c[2];
}

static int darkest(const int c[3])
{
    int m = c[0] < c[1] ? c[0] : c[1];

    return m < c[2] ? m : c[2];
}

/* The colour stretched until its brightest and its darkest channel are
 * those it had before green was mixed (Core/display.c:441-459). */
static void stretch(int c[3], const int before[3])
{
    int was = brightest(before), is = brightest(c);
    unsigned i;

    for (i = 0; is != 0 && i < 3u; i++)
        c[i] = c[i] * was / is;
    was = 255 - darkest(before);
    is = 255 - darkest(c);
    for (i = 0; is != 0 && i < 3u; i++)
        c[i] = 255 - (255 - c[i]) * was / is;
}

/* The table of l's colours in mode. */
static void fill(const lcd *l, gbf_colour_mode mode, uint32_t *table)
{
    uint8_t green[32][32];
    uint32_t i;

    mix_green(l, green,
              mode == GBF_COLOUR_BALANCED || mode == GBF_COLOUR_BOOST ? 1.6
                                                                      : 2.2);
    for (i = 0; i < GBF_COLOURS; i++) {
        unsigned r = i & 0x1Fu, g = (i >> 5) & 0x1Fu, b = i >> 10;
        int curved[3], out[3];

        curved[0] = out[0] = l->curve[r];
        curved[1] = l->curve[g];
        curved[2] = out[2] = l->curve[b];
        out[1] = green[g][b];
        switch (mode) {
        case GBF_COLOUR_OFF:
            out[0] = plain(r);
            out[1] = plain(g);
            out[2] = plain(b);
            break;
        case GBF_COLOUR_CURVES:
            out[1] = curved[1];
            break;
        case GBF_COLOUR_BALANCED:
        case GBF_COLOUR_ACCURATE:
            break;
        case GBF_COLOUR_BOOST:
            stretch(out, curved);
            break;
        case GBF_COLOUR_REDUCED:
            narrow(out, &l->reduced);
            break;
        case GBF_COLOUR_LOW:
            narrow(out, &l->low);
            break;
        }
        table[i] =
            (uint32_t)out[0] << 16 | (uint32_t)out[1] << 8 | (uint32_t)out[2];
    }
}

void gbf_colours_init(gbf_colours *c, gbf_colour_mode mode)
{
    unsigned i;

    if ((unsigned)mode >= GBF_COLOUR_MODES)
        mode = GBF_COLOUR_BALANCED;
    for (i = 0; i < 32u; i++)
        c->sgb[i] = mode == GBF_COLOUR_OFF ? plain(i) : sgb_curve[i];
    fill(&cgb_lcd, mode, c->cgb);
    fill(&agb_lcd, mode, c->agb);
}

uint32_t gbf_colour_cgb(const gbf_colours *c, uint16_t colour)
{
    return c->cgb[colour & 0x7FFFu];
}

uint32_t gbf_colour_agb(const gbf_colours *c, uint16_t colour)
{
    return c->agb[colour & 0x7FFFu];
}

uint32_t gbf_colour_sgb(const gbf_colours *c, uint16_t colour)
{
    return (uint32_t)c->sgb[colour & 0x1Fu] << 16
           | (uint32_t)c->sgb[(colour >> 5) & 0x1Fu] << 8
           | c->sgb[(colour >> 10) & 0x1Fu];
}
