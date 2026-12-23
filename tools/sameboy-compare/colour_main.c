/*
 * sameboy-colour - compares the player's colour correction (src/frontends/
 * sdl3/loop/colour.h; docs/research/phase-15.md, the addendum of D16, P3)
 * with SameBoy's GB_convert_rgb15() (Core/display.c:355-475): every
 * 15-bit colour in every mode, of a CGB's picture, an SGB's and a
 * borrowed border.
 *
 *   sameboy-colour
 *
 * Exit status: 0 no difference, 1 a difference, 2 an error.
 */
#include "loop/colour.h"
#include "sameboy_side.h"

#include <stdio.h>

int main(void)
{
    /* GB_color_correction_mode_t's number of each gbf_colour_mode
     * (Core/display.h:86-94). */
    static const unsigned theirs[GBF_COLOUR_MODES] = {0, 1, 2, 6, 3, 4, 5};
    static const char *const names[] = {"CGB", "SGB", "border"};
    static gbf_colours ours;
    static uint32_t sb[GBF_COLOURS];
    unsigned long differ = 0;
    unsigned mode, of;
    uint32_t i;

    for (mode = 0; mode < GBF_COLOUR_MODES; mode++) {
        gbf_colours_init(&ours, (gbf_colour_mode)mode);
        for (of = 0; of < 3u; of++) {
            if (gbsc_sameboy_correction((gbsc_colour_of)of, theirs[mode], sb)
                != 0) {
                fputs("sameboy-colour: out of memory\n", stderr);
                return 2;
            }
            for (i = 0; i < GBF_COLOURS; i++) {
                uint32_t gc = of == GBSC_COLOUR_CGB
                                  ? gbf_colour_cgb(&ours, (uint16_t)i)
                                  : gbf_colour_sgb(&ours, (uint16_t)i);

                if ((sb[i] & 0xFFFFFFu) != gc && differ++ < 8u)
                    printf("%s, mode %u, colour $%04X: SameBoy %06lX, gb-c "
                           "%06lX\n",
                           names[of], mode, (unsigned)i,
                           (unsigned long)(sb[i] & 0xFFFFFFu),
                           (unsigned long)gc);
            }
        }
    }
    if (differ != 0u) {
        printf("%lu colours differ\n", differ);
        return 1;
    }
    printf("no difference in %u modes\n", GBF_COLOUR_MODES);
    return 0;
}
