/*
 * sameboy-border - compares the Super Game Boy border the player borrows
 * for a model that is not an SGB (src/frontends/sdl3/loop/border.h;
 * docs/research/phase-13.md, D25) with the one SameBoy borrows for its
 * DMG-B, or for its CGB-E (GB_borrow_sgb_border(), Core/gb.c:276-314),
 * on one of the SGB synthetic ROMs (sgb_rom.h). No hardware shows a borrowed
 * border, so SameBoy's is the only reference.
 *
 *   sameboy-border BOOT_ROM NAME [MODEL]
 *
 * BOOT_ROM is the SGB's, MODEL the one SameBoy borrows for, the DMG-B
 * when not given. gb-c borrows twice, with the boot ROM and with
 * none (the header by hand, D9), and each must give SameBoy's border, or
 * none where SameBoy finds none. The 256x224 picture is compared around
 * its middle 160x144, which is each core's own screen.
 *
 * Exit status: 0 no difference, 1 a difference, 2 usage or an error, 77
 * the boot ROM is missing (CTest's SKIP_RETURN_CODE).
 */
#include "loop/border.h"
#include "loop/loop.h"
#include "rom.h"
#include "sameboy_side.h"
#include "sgb_rom.h"

#include "gb/gb.h"
#include "gb/gb_sgb.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PIXELS ((size_t)GB_SGB_WIDTH * GB_SGB_HEIGHT)

static int inside(size_t i)
{
    size_t x = i % GB_SGB_WIDTH, y = i / GB_SGB_WIDTH;

    return x >= GB_SGB_LEFT && x < GB_SGB_LEFT + GB_SCREEN_WIDTH
           && y >= GB_SGB_TOP && y < GB_SGB_TOP + GB_SCREEN_HEIGHT;
}

/* The pixels around the screen that differ, the first few printed. */
static unsigned long differing(const uint16_t *sb, const uint16_t *gc)
{
    unsigned long count = 0;
    size_t i;

    for (i = 0; i < PIXELS; i++) {
        if (inside(i) || sb[i] == gc[i])
            continue;
        if (count++ < 8u)
            printf("  column %3u, row %3u: SameBoy $%04X, gb-c $%04X\n",
                   (unsigned)(i % GB_SGB_WIDTH), (unsigned)(i / GB_SGB_WIDTH),
                   (unsigned)sb[i], (unsigned)gc[i]);
    }
    return count;
}

int main(int argc, char **argv)
{
    static uint8_t rom[GBSC_ROM_SIZE], boot[GB_DMG_BOOT_ROM_SIZE];
    static uint16_t sb[GB_SGB_WIDTH * GB_SGB_HEIGHT];
    static uint16_t gc[GB_SGB_WIDTH * GB_SGB_HEIGHT];
    gbf_loop *spare = malloc(sizeof *spare);
    void *core = malloc(gb_core_size());
    FILE *in;
    rt_model model = RT_MODEL_DMG_B;
    int rc = 0, has, pass;

    if (argc == 4)
        model = rt_model_parse(argv[3]);
    if (argc < 3 || argc > 4 || model == RT_MODEL_NONE
        || gbsc_make_sgb_rom(rom, argv[2]) != 0 || spare == NULL
        || core == NULL) {
        fputs("usage: sameboy-border BOOT_ROM NAME [MODEL] "
              "(an SGB ROM of sgb_rom.h)\n",
              stderr);
        free(spare);
        free(core);
        return 2;
    }
    in = fopen(argv[1], "rb");
    if (in == NULL || fread(boot, 1, sizeof boot, in) != sizeof boot) {
        if (in != NULL)
            (void)fclose(in);
        printf("skipped: no boot ROM at %s\n", argv[1]);
        free(spare);
        free(core);
        return 77;
    }
    (void)fclose(in);
    has = gbsc_sameboy_borrowed_border(model, boot, sizeof boot, rom,
                                       sizeof rom, sb);
    if (has < 0) {
        fputs("sameboy-border: SameBoy gave no frame\n", stderr);
        rc = 2;
    }
    for (pass = 0; rc != 2 && pass < 2; pass++) {
        const char *how = pass == 0 ? "with the boot ROM" : "with no boot ROM";
        int got = gbf_border_borrow(spare, core, rom, sizeof rom,
                                    pass == 0 ? boot : NULL,
                                    pass == 0 ? sizeof boot : 0u, gc);

        if (got != has) {
            printf("%s: SameBoy %s a border, gb-c %s\n", how,
                   has ? "borrows" : "finds no", got ? "borrows one" : "none");
            rc = 1;
        } else if (has) {
            unsigned long count = differing(sb, gc);

            if (count != 0u) {
                printf("%s: %lu pixels differ\n", how, count);
                rc = 1;
            }
        }
    }
    if (rc == 0)
        printf(has ? "no difference in the borrowed border\n"
                   : "no border borrowed by either\n");
    free(spare);
    free(core);
    return rc;
}
