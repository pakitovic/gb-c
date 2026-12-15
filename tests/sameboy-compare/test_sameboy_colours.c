/*
 * SameBoy's picture as 15-bit colours (tools/sameboy-compare/
 * sameboy_side.c, gbsc_sameboy_colours(); docs/research/phase-15.md, D10;
 * docs/ROADMAP.md, phase 15: "pictures compared as 15-bit colours").
 *
 * The frame comparison of a CGB model reads SameBoy's picture back from
 * the 8 bits a channel SameBoy hands its frontend, which is exact only
 * with its colour correction disabled. This test holds that the bench
 * sets a CGB side up so: SameBoy's CGB-E runs its boot ROM, whose logo
 * fades through many colours, and every pixel of every frame comes back
 * as a 15-bit colour; the screen it leaves a blank DMG cartridge with is
 * the white of palette memory, $7FFF. A DMG-B side, whose picture is
 * shades, is refused, so a comparison in colours can never pass on
 * shades.
 *
 * Usage: test_sameboy_colours <cgbE_boot.bin> <dmg_boot.bin>; exits 77
 * (skipped) when either boot ROM is missing.
 */
#include "colour.h"
#include "gbt.h"
#include "model.h"
#include "rom.h"
#include "sameboy_side.h"

#include <stdio.h>
#include <string.h>

/* A CGB's boot ROM: 256 bytes, 256 unused, 1,792 more (Pan Docs, "Power
 * Up Sequence"). */
#define CGB_BOOT_ROM_SIZE 2304u
#define DMG_BOOT_ROM_SIZE 256u

/* Frames run: SameBoy's CGB-E hands a DMG cartridge over at $0100 in
 * well under 300. */
#define FRAMES 300u

static uint8_t cgb_boot_rom[CGB_BOOT_ROM_SIZE];
static uint8_t dmg_boot_rom[DMG_BOOT_ROM_SIZE];
static uint8_t rom[GBSC_ROM_SIZE];
static uint8_t shades[GBSC_FRAME_PIXELS];
static uint16_t colours[GBSC_FRAME_PIXELS];
static uint8_t seen[0x8000u];

static void test_cgb_pictures_are_colours(gbt_ctx *t)
{
    gbsc_sameboy *s = gbsc_sameboy_new_model(
        RT_MODEL_CGB_E, cgb_boot_rom, sizeof cgb_boot_rom, rom, sizeof rom);
    unsigned f, distinct = 0, not_colours = 0, no_frame = 0;
    size_t i;

    GBT_CHECK(t, s != NULL);
    if (s == NULL)
        return;
    memset(seen, 0, sizeof seen);
    for (f = 0; f < FRAMES && no_frame == 0u; f++) {
        if (gbsc_sameboy_frame(s, shades) != 0) {
            no_frame++;
            break;
        }
        memset(colours, 0xFF, sizeof colours);
        if (gbsc_sameboy_colours(s, colours) != 0) {
            not_colours++;
            continue;
        }
        for (i = 0; i < GBSC_FRAME_PIXELS; i++) {
            if (colours[i] > 0x7FFFu)
                not_colours++;
            else
                seen[colours[i]] = 1;
        }
    }
    for (i = 0; i < sizeof seen; i++)
        distinct += seen[i];
    printf("  %u frames, %u distinct colours\n", f, distinct);
    GBT_CHECK(t, no_frame == 0u);
    GBT_CHECK(t, not_colours == 0u);
    /* The logo's fade: far more than the four colours of a palette. */
    GBT_CHECK(t, distinct > 16u);
    /* The last frame: the blank cartridge's screen, all white. */
    for (i = 0; i < GBSC_FRAME_PIXELS && colours[i] == 0x7FFFu; i++)
        ;
    GBT_CHECK(t, i == GBSC_FRAME_PIXELS);
    gbsc_sameboy_free(s);
}

static void test_dmg_pictures_are_not(gbt_ctx *t)
{
    gbsc_sameboy *s = gbsc_sameboy_new_model(
        RT_MODEL_DMG_B, dmg_boot_rom, sizeof dmg_boot_rom, rom, sizeof rom);
    unsigned f;

    GBT_CHECK(t, s != NULL);
    if (s == NULL)
        return;
    for (f = 0; f < 4u; f++)
        GBT_CHECK(t, gbsc_sameboy_frame(s, shades) == 0);
    GBT_CHECK(t, gbsc_sameboy_colours(s, colours) != 0);
    gbsc_sameboy_free(s);
}

static int read_boot_rom(const char *path, uint8_t *out, size_t size)
{
    FILE *f = fopen(path, "rb");
    size_t got;

    if (f == NULL) {
        printf("skipped: %s is missing\n", path);
        return 77;
    }
    got = fread(out, 1, size, f);
    fclose(f);
    if (got != size) {
        fprintf(stderr, "%s is not a %lu-byte boot ROM\n", path,
                (unsigned long)size);
        return 2;
    }
    return 0;
}

int main(int argc, char **argv)
{
    static const gbt_case cases[] = {
        {"cgb_pictures_are_colours", test_cgb_pictures_are_colours},
        {"dmg_pictures_are_not", test_dmg_pictures_are_not},
    };
    int rc;

    if (argc != 3) {
        fputs("usage: test_sameboy_colours <cgbE_boot.bin> <dmg_boot.bin>\n",
              stderr);
        return 2;
    }
    rc = read_boot_rom(argv[1], cgb_boot_rom, sizeof cgb_boot_rom);
    if (rc == 0)
        rc = read_boot_rom(argv[2], dmg_boot_rom, sizeof dmg_boot_rom);
    if (rc != 0)
        return rc;
    gbsc_make_rom(rom, GBSC_ROM_CHECKSUM_ZERO);
    return gbt_run(cases, GBT_COUNT(cases));
}
