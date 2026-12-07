/*
 * gb-c's power-on RAM against SameBoy's (docs/research/phase-4.md, M13,
 * D6): both sides are powered on from the same seed, and every byte of
 * WRAM, HRAM, OAM and wave RAM must match (wave RAM: docs/research/
 * phase-8.md, D14; CH3 plays on neither side, so wave RAM reads as
 * stored). SameBoy is read right after its power-on
 * reset, before its boot ROM runs, and gb-c right after gb_reset(). gb-c
 * starts with the LCD on, as the boot ROM leaves it, in VBlank (D9), where
 * the PPU locks no OAM (M7).
 *
 * Plain C: SameBoy is reached through tools/sameboy-compare's side
 * interface only. Usage: test_power_on_ram <dmg_boot.bin>; exits 77
 * (skipped) when the boot ROM is missing.
 */
#include "gb/gb.h"
#include "gbt.h"
#include "rom.h"
#include "sameboy_side.h"

#include <stdio.h>
#include <stdlib.h>

static uint8_t boot_rom[GB_DMG_BOOT_ROM_SIZE];
static uint8_t rom[GBSC_ROM_SIZE];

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
    s = gbsc_sameboy_new(boot_rom, sizeof boot_rom, rom, sizeof rom);
    if (s == NULL || memory == NULL
        || gb_init(memory, gb_core_size(), GB_MODEL_DMG_B, &gb) != GB_OK
        || gb_load_rom(gb, rom, sizeof rom) != GB_OK)
        abort();
    gb_reset(gb);

    compare_range(t, s, gb, 0xC000u, 0xDFFFu); /* WRAM */
    compare_range(t, s, gb, 0xFF80u, 0xFFFEu); /* HRAM */
    compare_range(t, s, gb, 0xFE00u, 0xFE9Fu); /* OAM */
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

    if (argc != 2 || (f = fopen(argv[1], "rb")) == NULL) {
        printf("skipped: no DMG boot ROM\n");
        return 77;
    }
    if (fread(boot_rom, 1, sizeof boot_rom, f) != sizeof boot_rom) {
        fclose(f);
        printf("skipped: the DMG boot ROM is not %u bytes\n",
               GB_DMG_BOOT_ROM_SIZE);
        return 77;
    }
    fclose(f);
    return gbt_run(cases, GBT_COUNT(cases));
}
