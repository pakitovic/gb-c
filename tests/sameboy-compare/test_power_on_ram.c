/*
 * gb-c's power-on RAM against SameBoy's (docs/research/phase-4.md, M13,
 * D6): both sides are powered on from the same seed, and every byte of
 * WRAM, HRAM, OAM and wave RAM must match (wave RAM: docs/research/
 * phase-8.md, D14; CH3 plays on neither side, so wave RAM reads as
 * stored). Both are read right after the power-on reset, before the boot
 * ROM they hold runs: without one gb-c's reset is the handoff, where the
 * SGB's boot ROM has left its packets at $C000 (gb.c,
 * sgb_boot_packets()). The LCD is off on both, so the PPU locks no OAM
 * (M7).
 *
 * Plain C: SameBoy is reached through tools/sameboy-compare's side
 * interface only. Usage: test_power_on_ram <boot.bin> [model]; exits 77
 * (skipped) when the boot ROM is missing. The model is a name of
 * tools/common/model.h and the boot ROM its own; without one both cores
 * are DMG-Bs. SameBoy's MGB draws WRAM and wave RAM its own way
 * (reset_ram(), Core/gb.c; docs/research/phase-12.md, M3 a, b), and so
 * does its CGB-E, whose WRAM is 32 KiB, every bank compared byte by byte,
 * whose palette memories are drawn last (step 4), and whose boot ROM is
 * 2,304 bytes (docs/research/phase-15.md, D8, D9).
 */
#include "core.h"
#include "gbt.h"
#include "rom.h"
#include "sameboy_side.h"

#include <stdio.h>
#include <stdlib.h>

static uint8_t boot_rom[GB_CGB_BOOT_ROM_SIZE];
static size_t boot_size = GB_DMG_BOOT_ROM_SIZE;
static uint8_t rom[GBSC_ROM_SIZE];
static rt_model model = RT_MODEL_DMG_B;

static void compare_range(gbt_ctx *t, gbsc_sameboy *s, const gb_core_t *gb,
                          uint16_t first, uint16_t last)
{
    unsigned addr;
    unsigned differing = 0;

    for (addr = first; addr <= last; addr++) {
        uint8_t want = gbsc_sameboy_peek(s, (uint16_t)addr);
        uint8_t got = gb_peek(gb, (uint16_t)addr);

        if (want != got && differing++ < 4u)
            fprintf(stderr, "  $%04X: gb-c $%02X, SameBoy $%02X\n", addr,
                    (unsigned)got, (unsigned)want);
    }
    GBT_CHECK(t, differing == 0u);
}

static void test_power_on_ram_matches_sameboy(gbt_ctx *t)
{
    gbsc_sameboy *s;
    void *memory = malloc(gb_core_size());
    gb_core_t *gb;

    gbsc_make_rom(rom, GBSC_ROM_CHECKSUM_ZERO);
    s = gbsc_sameboy_new_model(model, boot_rom, boot_size, rom, sizeof rom);
    if (s == NULL || memory == NULL)
        abort();
    if (gb_init(memory, gb_core_size(), (gb_model)rt_model_core(model), &gb)
        != GB_OK) {
        fprintf(stderr, "  the core does not run the model: %s\n",
                rt_model_name(model));
        GBT_CHECK(t, 0);
        gbsc_sameboy_free(s);
        free(memory);
        return;
    }
    if (gb_load_rom(gb, rom, sizeof rom) != GB_OK
        || gb_load_boot_rom(gb, boot_rom, boot_size) != GB_OK)
        abort();
    gb_reset(gb);

    compare_range(t, s, gb, 0xC000u, 0xDFFFu); /* WRAM, banks 0 and 1 */
    if (gb_is_cgb(gb)) {                       /* and every other bank */
        size_t i, differing = 0u;

        for (i = 0; i < sizeof gb->wram; i++)
            if (gb->wram[i] != gbsc_sameboy_wram(s, i) && differing++ < 4u)
                fprintf(stderr, "  WRAM[$%04X]: gb-c $%02X, SameBoy $%02X\n",
                        (unsigned)i, (unsigned)gb->wram[i],
                        (unsigned)gbsc_sameboy_wram(s, i));
        GBT_CHECK(t, differing == 0u);
        /* and the palette memories (phase-15.md, step 4) */
        for (differing = 0u, i = 0; i < 128u; i++) {
            uint8_t got = i < 64u ? gb->ppu.bg_palettes[i]
                                  : gb->ppu.obj_palettes[i - 64u];

            if (got != gbsc_sameboy_palette(s, i) && differing++ < 4u)
                fprintf(stderr, "  palette[$%02X]: gb-c $%02X, SameBoy $%02X\n",
                        (unsigned)i, (unsigned)got,
                        (unsigned)gbsc_sameboy_palette(s, i));
        }
        GBT_CHECK(t, differing == 0u);
    }
    compare_range(t, s, gb, 0xFF80u, 0xFFFEu); /* HRAM */
    compare_range(t, s, gb, 0xFE00u, 0xFEFFu); /* OAM and $FEA0-$FEFF */
    compare_range(t, s, gb, 0xFF30u, 0xFF3Fu); /* wave RAM */

    gbsc_sameboy_free(s);
    free(memory);
}

int main(int argc, char **argv)
{
    static const gbt_case cases[] = {
        {"power-on RAM matches SameBoy's", test_power_on_ram_matches_sameboy},
    };
    FILE *f;

    if (argc == 3) {
        model = rt_model_parse(argv[2]);
        if (model == RT_MODEL_NONE || !gbsc_sameboy_has_model(model)) {
            fprintf(stderr, "test_power_on_ram: no such model in SameBoy\n");
            return 2;
        }
    }
    if (argc < 2 || argc > 3 || (f = fopen(argv[1], "rb")) == NULL) {
        printf("skipped: no boot ROM\n");
        return 77;
    }
    if (model >= RT_MODEL_CGB_0 && model <= RT_MODEL_CGB_E)
        boot_size = GB_CGB_BOOT_ROM_SIZE;
    if (fread(boot_rom, 1, boot_size, f) != boot_size) {
        fclose(f);
        printf("skipped: the boot ROM is not %u bytes\n", (unsigned)boot_size);
        return 77;
    }
    fclose(f);
    return gbt_run(cases, GBT_COUNT(cases));
}
