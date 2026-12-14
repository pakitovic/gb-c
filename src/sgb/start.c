/*
 * start.c - what the Super Game Boy library shows while the console
 * starts (include/gb/gb_sgb.h; docs/research/sgb-start.md, D1, D2).
 *
 * A Super Game Boy draws its logo and plays a jingle before it shows the
 * Game Boy. Both are the Super NES program's and cannot be shipped;
 * SameBoy's HLE plays an imitation of its own, and this file is that
 * imitation rewritten in standard C: render_boot_animation(),
 * Core/sgb.c:523-582, at SameBoy's commit ea667ad7.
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
