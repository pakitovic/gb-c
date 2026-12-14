/*
 * start.c - what the Super Game Boy library shows while the console
 * starts (include/gb/gb_sgb.h; docs/research/sgb-start.md, D1, D2).
 *
 * A Super Game Boy draws its logo and plays a jingle before it shows the
 * Game Boy. Both are the Super NES program's and cannot be shipped;
 * SameBoy's HLE plays an imitation of its own, and this file is that
 * imitation rewritten in standard C: render_boot_animation() and
 * render_jingle(), Core/sgb.c:523-582 and 823-945, at SameBoy's commit
 * ea667ad7.
 *
 * SameBoy is under the Expat licence:
 *
 * Copyright (c) 2015-2026 Lior Halphon
 *
 * Permission is hereby granted, free of charge, to any person obtaining a
 * copy of this software and associated documentation files (the
 * "Software"), to deal in the Software without restriction, including
 * without limitation the rights to use, copy, modify, merge, publish,
 * distribute, sublicense, and/or sell copies of the Software, and to
 * permit persons to whom the Software is furnished to do so, subject to
 * the following conditions:
 *
 * The above copyright notice and this permission notice shall be included
 * in all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS
 * OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
 * MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.
 * IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY
 * CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,
 * TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE
 * SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 */
#include "start.h"

#include "gb/gb_sgb.h"

/* The start's last frame (GB_SGB_INTRO_ANIMATION_LENGTH, Core/sgb.h:24)
 * and the frames a fade takes. */
#define LENGTH 200
#define FADE   32

/* The colours (sgb.c:541-548): the logo's values 1 and 2, its still word
 * in two shades, and the three reds of the written word. */
#define SHADE 0x14A5u
#define WORD  0x54E0u
#define RED   0x0019u
#define RED_2 0x0011u /* the stroke written a step ago */
#define RED_1 0x0009u /* the stroke being written */

/* convert_rgb15_with_fade() (sgb.c:508-521): each of a colour's three
 * levels less the fade, none below 0. */
static uint16_t faded(unsigned colour, unsigned fade)
{
    unsigned out = 0u, shift;

    for (shift = 0u; shift < 15u; shift += 5u) {
        unsigned level = (colour >> shift) & 0x1Fu;

        if (level > fade)
            out |= (level - fade) << shift;
    }
    return (uint16_t)out;
}

void gb_sgb_start_picture(int frame, uint16_t *picture)
{
    uint8_t logo[GB_SGB_LOGO_PIXELS];
    uint16_t colours[6];
    unsigned blue = 0u, red = 0u, x, y;
    /* The written word's value that is two steps old: a value is a step
     * of the pen, and a step takes two frames (sgb.c:560-571). */
    int pen = frame / 2 - 4;
    const uint8_t *in = logo;

    /* The still word rises out of black from frame 48 to 80, and
     * everything sinks into it over the last frames (sgb.c:530-540). */
    if (frame < 80 - FADE)
        blue = FADE;
    else if (frame < 80)
        blue = (unsigned)(80 - frame);
    else if (frame > LENGTH - FADE)
        red = blue = (unsigned)(frame - (LENGTH - FADE));
    colours[0] = 0u;
    colours[1] = faded(SHADE, blue);
    colours[2] = faded(WORD, blue);
    colours[3] = faded(RED, red);
    colours[4] = RED_2;
    colours[5] = RED_1;
    gb_sgb_start_logo(logo);
    picture += (GB_SGB_TOP + (GB_SGB_SCREEN_HEIGHT - GB_SGB_LOGO_HEIGHT) / 2u)
                   * GB_SGB_WIDTH
               + GB_SGB_LEFT;
    for (y = 0; y < GB_SGB_LOGO_HEIGHT; y++, picture += GB_SGB_WIDTH) {
        for (x = 0; x < GB_SGB_LOGO_WIDTH; x++) {
            int value = *in++;

            if (value >= 3) {
                if (value == pen + 1)
                    value = 5;
                else if (value == pen)
                    value = 4;
                else
                    value = value < pen ? 3 : 0;
            }
            picture[x] = colours[value];
        }
    }
}

/* --- The jingle (render_jingle(), sgb.c:823-945; D3) -----------------------
 *
 * SameBoy's formulas term by term, in fixed point where SameBoy has
 * doubles: levels are in 1/32,768ths, angles in 2^-32 turns, so that an
 * angle wraps as an unsigned number does. */

/* A quarter of a sine, 64 steps (SameBoy's table has 128). */
/* clang-format off */
static const uint16_t quarter[65] = {
        0,   804,  1608,  2410,  3212,  4011,  4808,  5602,  6393,
     7179,  7962,  8739,  9512, 10278, 11039, 11793, 12539, 13279,
    14010, 14732, 15446, 16151, 16846, 17530, 18204, 18868, 19519,
    20159, 20787, 21403, 22005, 22594, 23170, 23731, 24279, 24811,
    25329, 25832, 26319, 26790, 27245, 27683, 28105, 28510, 28898,
    29268, 29621, 29956, 30273, 30571, 30852, 31113, 31356, 31580,
    31785, 31971, 32137, 32285, 32412, 32521, 32609, 32678, 32728,
    32757, 32767,
};
/* clang-format on */

/* The members of gb_sgb_t.jingle past the seven notes' phases. */
enum { SWEEP_HIGH = 7, SWEEP_LOW, FILTER, NOISE };

/* The notes, in hundredths of a hertz: B flat 4, D5, F5, A flat 5, C6,
 * E flat 6 and G6 (sgb.c:872-880). */
static const uint32_t notes[7] = {
    46616u, 58733u, 69846u, 83061u, 104650u, 124451u, 156798u,
};

/* The table of fm_sin(), interpolated: the sine of an angle of up to a
 * quarter of a turn. */
static int32_t table(uint32_t in)
{
    int32_t low;

    if (in >= 0x40000000u)
        return 32767;
    low = quarter[in >> 24];
    return low
           + (int32_t)(((quarter[(in >> 24) + 1u] - low)
                        * (int32_t)((in >> 8) & 0xFFFFu))
                       / 65536);
}

/* fm_sin() (sgb.c:822-847), which is not a sine past its first quarter:
 * it mirrors the phase, counted in turns, and calls itself, and the call
 * divides by 2 pi again, so the second quarter is the sine of (1/2 - p)
 * radians and the second half minus the sine of (1 - p) radians, p in
 * turns. The steps this leaves at a quarter and at half a turn are part
 * of the jingle's timbre. 683,565,276 is 2^32 / (2 pi). */
static int32_t sine(uint32_t angle)
{
    if (angle > 0x80000000u)
        return -table((uint32_t)((uint64_t)(0u - angle) * 683565276u >> 32));
    if (angle > 0x40000000u)
        return table(
            (uint32_t)((uint64_t)(0x80000000u - angle) * 683565276u >> 32));
    return table(angle);
}

/* A level read as radians, as an angle: 2^32 / (2 pi) / 32,767. */
static uint32_t radians(int32_t level)
{
    return (uint32_t)(level * 20861);
}

/* fm_synth() (sgb.c:849-855): a carrier and three more, each modulated
 * by a sine 1, 1.5 and 2 times its pitch. phase counts 2^-31 cycles. */
static int32_t synth(uint32_t phase)
{
    uint32_t turn = phase * 2u;

    return (sine(turn) + sine(turn + radians(sine(turn)))
            + sine(turn + radians(sine(phase * 3u)))
            + sine(turn + radians(sine(phase * 4u))))
           / 4;
}

/* fm_sweep() (sgb.c:857-864): eight partials, each 1.25 times the pitch
 * of the one before and a little quieter. phase counts 2^-32 cycles. */
static int32_t sweep(uint64_t phase)
{
    uint64_t angle =
        phase + (uint64_t)((int64_t)sine((uint32_t)phase * 4u) * 20861 / 4);
    int32_t sum = 0;
    unsigned i;

    for (i = 0; i < 8u; i++, angle *= 5u)
        sum += sine((uint32_t)(angle >> (2u * i))) * (int32_t)(8u - i);
    return sum / 36;
}

/* 2^(steps / 40) in 2^-24ths: pow(2, n / 20.0) and pow(2, n / 40.0)
 * (sgb.c:895-896). */
static uint64_t octaves(unsigned steps)
{
    uint64_t value = 0x1000000u;
    unsigned i;

    for (i = 0; i < steps % 40u; i++)
        value = value * 17070477u >> 24; /* 2^(1/40) */
    return value << (steps / 40u);
}

int16_t gb_sgb_jingle(gb_sgb_t *s, uint32_t rate)
{
    /* As render_jingle() reads intro_animation before the frame's
     * picture counts it (sgb.c:586-588). */
    int frame = (int)s->start - 10, stage = (frame - 64) / 3, f;
    int64_t level = 0;

    if (frame < 0 || frame >= LENGTH || rate == 0u)
        return 0;
    /* The chord (sgb.c:894, 918-926): a note more every three frames
     * from the 67th, each at 0.75 of its level halved with every note
     * that came after it, plus 0.25; the whole chord fades with the cube
     * of the frames left, from the 100th on. */
    for (f = 0; f < 7 && f < stage; f++) {
        int after = stage - f;
        int32_t gain = (after < 16 ? 49152 >> after : 0) + 16384;

        level += (int64_t)synth(s->jingle[f]) * gain / (5 * 65536);
        s->jingle[f] += (uint32_t)(((uint64_t)notes[f] << 31) / 100u / rate);
    }
    if (frame > 100) {
        int64_t left = LENGTH - frame;

        level = level * left * left * left / 1000000;
    }
    /* The sweep (sgb.c:895-900, 928-935), until the 120th frame: a tone
     * whose pitch doubles every 40 frames, 0.3 of it and 0.7 of noise,
     * through a low-pass filter whose cutoff doubles every 20 frames,
     * fading with the square of the frames left. */
    if (frame < 120) {
        uint64_t cutoff = (2000u * octaves((unsigned)frame * 2u) >> 8) / rate;
        uint64_t phase =
            (uint64_t)s->jingle[SWEEP_HIGH] << 32 | s->jingle[SWEEP_LOW];
        /* The filter's last level, in two's complement. */
        int64_t last = s->jingle[FILTER] < 0x80000000u
                           ? (int64_t)s->jingle[FILTER]
                           : (int64_t)s->jingle[FILTER] - 0x100000000;
        int64_t left = 120 - frame, next;

        if (cutoff > 65536u)
            cutoff = 65536u;
        s->jingle[NOISE] = s->jingle[NOISE] * 1664525u + 1013904223u;
        next =
            (sweep(phase) * 3 + ((int32_t)(s->jingle[NOISE] >> 16) - 32768) * 7)
            / 10;
        phase += ((1000u * octaves((unsigned)frame)) << 8) / rate;
        s->jingle[SWEEP_HIGH] = (uint32_t)(phase >> 32);
        s->jingle[SWEEP_LOW] = (uint32_t)phase;
        last =
            (next * (int64_t)cutoff + last * (65536 - (int64_t)cutoff)) / 65536;
        s->jingle[FILTER] = (uint32_t)last;
        level += last * left * left * 8 / (120 * 120 * 10);
    }
    /* Full scale is $7000 (sgb.c:937). */
    level = level * 0x7000 / 32768;
    if (level > INT16_MAX)
        level = INT16_MAX;
    return (int16_t)(level < INT16_MIN ? INT16_MIN : level);
}
