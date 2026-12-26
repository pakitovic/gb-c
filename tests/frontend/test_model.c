/*
 * Unit tests of the models the player offers (src/frontends/sdl3/loop/
 * model.h; docs/research/phase-12.md, D23; phase-13.md, D23; phase-15.md,
 * the addendum of D16, P1 and P2; phase-16.md, the addendum of D7): the
 * settings values and their fallback, the model "Automatic" gives each
 * game, each model one the core runs, the DMG-A and the AGB-0 as the
 * models the core has for them, and each model's boot ROM taken only by its
 * SHA-256.
 *
 *   test_frontend_model                      the unit tests
 *   test_frontend_model MODEL BOOT_ROM_FILE  checks that the file is the
 *       boot ROM of the model named as in the settings: the official
 *       boot ROMs are fetched, never stored (AGENTS.md, rule 10), so the
 *       pinned digests are tried on the files the build fetched
 *       (tests/roms/frontend.cmake). Exit 77, skipped, when the file is
 *       missing.
 */
#include "gbt.h"
#include "loop/model.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The settings file's values are the test benches' names
 * (tools/common/model.h), "auto" for a missing or unknown one. */
static void test_settings_values_name_the_models(gbt_ctx *t)
{
    static const char *const labels[GBF_MODEL_COUNT] = {
        "Automatic",  "DMG-0",     "DMG-A", "DMG-B", "DMG-C", "MGB",
        "SGB (NTSC)", "SGB (PAL)", "SGB2",  "CGB-0", "CGB-A", "CGB-B",
        "CGB-C",      "CGB-D",     "CGB-E", "AGB-0", "AGB-A"};
    unsigned i;

    GBT_CHECK(t, gbf_model_parse("dmg-0") == GB_MODEL_DMG_0);
    GBT_CHECK(t, gbf_model_parse("dmg-a") == GBF_MODEL_DMG_A);
    GBT_CHECK(t, gbf_model_parse("dmg-b") == GB_MODEL_DMG_B);
    GBT_CHECK(t, gbf_model_parse("dmg-c") == GB_MODEL_DMG_C);
    GBT_CHECK(t, gbf_model_parse("mgb") == GB_MODEL_MGB);
    GBT_CHECK(t, gbf_model_parse("sgb") == GB_MODEL_SGB_NTSC);
    GBT_CHECK(t, gbf_model_parse("sgb-pal") == GB_MODEL_SGB_PAL);
    GBT_CHECK(t, gbf_model_parse("sgb2") == GB_MODEL_SGB2);
    GBT_CHECK(t, gbf_model_parse("cgb-0") == GB_MODEL_CGB_0);
    GBT_CHECK(t, gbf_model_parse("cgb-a") == GB_MODEL_CGB_A);
    GBT_CHECK(t, gbf_model_parse("cgb-b") == GB_MODEL_CGB_B);
    GBT_CHECK(t, gbf_model_parse("cgb-c") == GB_MODEL_CGB_C);
    GBT_CHECK(t, gbf_model_parse("cgb-d") == GB_MODEL_CGB_D);
    GBT_CHECK(t, gbf_model_parse("cgb-e") == GB_MODEL_CGB_E);
    GBT_CHECK(t, gbf_model_parse("agb-0") == GBF_MODEL_AGB_0);
    GBT_CHECK(t, gbf_model_parse("agb-a") == GB_MODEL_AGB_A);
    GBT_CHECK(t, GBF_MODEL_COUNT == 17u);
    GBT_CHECK(t, gbf_model_parse("auto") == GBF_MODEL_AUTO);
    GBT_CHECK(t, gbf_model_parse(NULL) == GBF_MODEL_AUTO);
    GBT_CHECK(t, gbf_model_parse("") == GBF_MODEL_AUTO);
    GBT_CHECK(t, gbf_model_parse("DMG-0") == GBF_MODEL_AUTO);
    GBT_CHECK(t, gbf_model_parse("cgb") == GBF_MODEL_AUTO);
    GBT_CHECK(t, gbf_model_parse("agb") == GBF_MODEL_AUTO);
    GBT_CHECK(t, gbf_model_ids[0] == GBF_MODEL_AUTO);
    for (i = 0; i < GBF_MODEL_COUNT; i++)
        GBT_CHECK(t, gbf_model_parse(gbf_model_values[i]) == gbf_model_ids[i]);
    /* What the menu calls each, in the tables' order. */
    for (i = 0; i < GBF_MODEL_COUNT; i++)
        GBT_CHECK(t, strcmp(gbf_model_labels[i], labels[i]) == 0);
    /* "Automatic" is a choice, not a model a core runs. */
    GBT_CHECK(t, gbf_model_label(GBF_MODEL_AUTO) == NULL);
    for (i = 1; i < GBF_MODEL_COUNT; i++)
        GBT_CHECK(t, gbf_model_label(gbf_model_ids[i]) == gbf_model_labels[i]);
    GBT_CHECK(t, gbf_model_label((gb_model)0) == NULL);
    GBT_CHECK(t, gbf_model_label((gb_model)99) == NULL);
}

/* The six CGBs and the two AGBs run and draw in colour. */
static void test_the_colour_models(gbt_ctx *t)
{
    unsigned i, cgb = 0;

    for (i = 0; i < GBF_MODEL_COUNT; i++) {
        int colour = strncmp(gbf_model_values[i], "cgb-", 4) == 0
                     || strncmp(gbf_model_values[i], "agb-", 4) == 0;

        GBT_CHECK(t, gbf_model_is_cgb(gbf_model_ids[i]) == colour);
        cgb += colour != 0;
    }
    GBT_CHECK(t, cgb == 8u);
}

/* The console the header asks for: the CGB-E with bit 7 of $0143, whatever
 * else it says; the SGB2 with $03 in $0146 and $33 in $014B, without which a
 * Super Game Boy takes no packets (Pan Docs, "The Cartridge Header"); the
 * DMG-B for any other. A model named in the settings wins. */
static void test_automatic_reads_the_header(gbt_ctx *t)
{
    static uint8_t rom[0x8000];
    unsigned i, flag;

    for (flag = 0; flag < 0x100u; flag++) {
        rom[0x0143] = (uint8_t)flag;
        rom[0x0146] = 0x00u;
        rom[0x014B] = 0x33u;
        GBT_CHECK(t, gbf_model_pick(GBF_MODEL_AUTO, rom, sizeof rom)
                         == (flag >= 0x80u ? GB_MODEL_CGB_E : GB_MODEL_DMG_B));
        rom[0x0146] = 0x03u;
        GBT_CHECK(t, gbf_model_pick(GBF_MODEL_AUTO, rom, sizeof rom)
                         == (flag >= 0x80u ? GB_MODEL_CGB_E : GB_MODEL_SGB2));
        rom[0x0143] = 0x00u;
        rom[0x0146] = (uint8_t)flag;
        GBT_CHECK(t, gbf_model_pick(GBF_MODEL_AUTO, rom, sizeof rom)
                         == (flag == 0x03u ? GB_MODEL_SGB2 : GB_MODEL_DMG_B));
        rom[0x0146] = 0x03u;
        rom[0x014B] = (uint8_t)flag;
        GBT_CHECK(t, gbf_model_pick(GBF_MODEL_AUTO, rom, sizeof rom)
                         == (flag == 0x33u ? GB_MODEL_SGB2 : GB_MODEL_DMG_B));
    }
    rom[0x014B] = 0x33u;
    for (i = 1; i < GBF_MODEL_COUNT; i++) {
        rom[0x0143] = 0xC0u;
        GBT_CHECK(t, gbf_model_pick(gbf_model_ids[i], rom, sizeof rom)
                         == gbf_model_ids[i]);
        rom[0x0143] = 0x00u;
        GBT_CHECK(t, gbf_model_pick(gbf_model_ids[i], rom, sizeof rom)
                         == gbf_model_ids[i]);
    }
    /* A file too short for a header: the core refuses it next. */
    GBT_CHECK(t,
              gbf_model_pick(GBF_MODEL_AUTO, rom, 0x014Bu) == GB_MODEL_DMG_B);
    GBT_CHECK(t, gbf_model_pick(GBF_MODEL_AUTO, rom, 0x014Cu) == GB_MODEL_SGB2);
    rom[0x0143] = 0x80u;
    GBT_CHECK(t,
              gbf_model_pick(GBF_MODEL_AUTO, rom, 0x0143u) == GB_MODEL_DMG_B);
    GBT_CHECK(t,
              gbf_model_pick(GBF_MODEL_AUTO, rom, 0x0144u) == GB_MODEL_CGB_E);
}

/* Every model offered is one gb_init() takes, as gbf_model_core() names
 * it, so the loop's change of model cannot fail half way (loop.c,
 * gbf_loop_load()). */
static void test_the_core_runs_every_model_offered(gbt_ctx *t)
{
    void *memory = malloc(gb_core_size());
    unsigned i;

    if (!GBT_CHECK(t, memory != NULL))
        return;
    for (i = 1; i < GBF_MODEL_COUNT; i++) {
        gb_core_t *gb = NULL;

        GBT_CHECK(t, gb_init(memory, gb_core_size(),
                             gbf_model_core(gbf_model_ids[i]), &gb)
                         == GB_OK);
    }
    free(memory);
}

/* The DMG-A and the AGB-0 are names of the player's: the core runs a
 * DMG-B, with the same boot ROM (gb.h), and an AGB-A, with another
 * (phase-16.md, Q2). Every other choice is the core's own model. */
static void test_two_names_run_as_another_model(gbt_ctx *t)
{
    unsigned i;

    GBT_CHECK(t, gbf_model_core(GBF_MODEL_DMG_A) == GB_MODEL_DMG_B);
    GBT_CHECK(t, gbf_model_core(GBF_MODEL_AGB_0) == GB_MODEL_AGB_A);
    for (i = 0; i < GBF_MODEL_COUNT; i++) {
        gb_model m = gbf_model_ids[i];

        if (m != GBF_MODEL_DMG_A && m != GBF_MODEL_AGB_0)
            GBT_CHECK(t, gbf_model_core(m) == m);
    }
}

/* One boot ROM file per model, the DMG-A, B and C sharing theirs
 * (phase-12.md, M2) and the SGB on an NTSC and on a PAL Super NES theirs
 * (phase-13.md, M2), the CGB-A, B, C and D cgb_boot.bin, and the CGB-0 and
 * the CGB-E one each (phase-15.md, "Evidence"), and so the AGB-0 and the
 * AGB-A (phase-16.md, M1); bytes that are not it are refused, whatever their
 * size, and so is a model not offered. */
static void test_boot_roms_are_paired_by_model(gbt_ctx *t)
{
    static const struct {
        gb_model model;
        const char *file;
    } cgb[] = {
        {GB_MODEL_CGB_0, "cgb0_boot.bin"},
        {GB_MODEL_CGB_A, "cgb_boot.bin"},
        {GB_MODEL_CGB_B, "cgb_boot.bin"},
        {GB_MODEL_CGB_C, "cgb_boot.bin"},
        {GB_MODEL_CGB_D, "cgb_boot.bin"},
        {GB_MODEL_CGB_E, "cgbE_boot.bin"},
        {GBF_MODEL_AGB_0, "cgb_agb0_boot.bin"},
        {GB_MODEL_AGB_A, "cgb_agb_boot.bin"},
    };
    static uint8_t boot[GB_CGB_BOOT_ROM_SIZE + 1u];
    unsigned i;

    for (i = 0; i < sizeof cgb / sizeof cgb[0]; i++)
        GBT_CHECK(t,
                  strcmp(gbf_model_boot_file(cgb[i].model), cgb[i].file) == 0);
    GBT_CHECK(t, strcmp(gbf_model_boot_file(GB_MODEL_DMG_0), "dmg0_boot.bin")
                     == 0);
    GBT_CHECK(t, strcmp(gbf_model_boot_file(GBF_MODEL_DMG_A), "dmg_boot.bin")
                     == 0);
    GBT_CHECK(t,
              strcmp(gbf_model_boot_file(GB_MODEL_DMG_B), "dmg_boot.bin") == 0);
    GBT_CHECK(t,
              strcmp(gbf_model_boot_file(GB_MODEL_DMG_C), "dmg_boot.bin") == 0);
    GBT_CHECK(t,
              strcmp(gbf_model_boot_file(GB_MODEL_MGB), "mgb_boot.bin") == 0);
    GBT_CHECK(t, strcmp(gbf_model_boot_file(GB_MODEL_SGB_NTSC), "sgb_boot.bin")
                     == 0);
    GBT_CHECK(t, strcmp(gbf_model_boot_file(GB_MODEL_SGB_PAL), "sgb_boot.bin")
                     == 0);
    GBT_CHECK(t,
              strcmp(gbf_model_boot_file(GB_MODEL_SGB2), "sgb2_boot.bin") == 0);
    GBT_CHECK(t, gbf_model_boot_file((gb_model)0) == NULL);
    memset(boot, 0, sizeof boot);
    for (i = 1; i < GBF_MODEL_COUNT; i++) {
        gb_model m = gbf_model_ids[i];

        GBT_CHECK(t, gbf_model_boot_size(m)
                         == (gbf_model_is_cgb(m) ? 2304u : 256u));
        GBT_CHECK(t, !gbf_model_boot_check(m, boot, GB_CGB_BOOT_ROM_SIZE));
        GBT_CHECK(t, !gbf_model_boot_check(m, boot, GB_DMG_BOOT_ROM_SIZE));
        GBT_CHECK(t, !gbf_model_boot_check(m, boot, sizeof boot));
        GBT_CHECK(t, !gbf_model_boot_check(m, boot, 0));
        GBT_CHECK(t, !gbf_model_boot_check(m, NULL, GB_DMG_BOOT_ROM_SIZE));
    }
}

/* The file is the boot ROM of the model named, and of no model with
 * another file; a byte changed, and it is no model's. */
static int check_file(const char *name, const char *path)
{
    static uint8_t boot[GB_CGB_BOOT_ROM_SIZE + 1u];
    gb_model model = gbf_model_parse(name);
    FILE *f = fopen(path, "rb");
    size_t size;
    unsigned i;

    if (f == NULL) {
        printf("skipped: no %s\n", path);
        return 77;
    }
    size = fread(boot, 1, sizeof boot, f);
    (void)fclose(f);
    for (i = 1; i < GBF_MODEL_COUNT; i++)
        if (strcmp(name, gbf_model_values[i]) == 0)
            break;
    if (i == GBF_MODEL_COUNT) {
        printf("fail: %s is not a model\n", name);
        return 1;
    }
    if (!gbf_model_boot_check(model, boot, size)) {
        printf("fail: %s is not the boot ROM of %s\n", path, name);
        return 1;
    }
    for (i = 1; i < GBF_MODEL_COUNT; i++) {
        int same = strcmp(gbf_model_boot_file(gbf_model_ids[i]),
                          gbf_model_boot_file(model))
                   == 0;

        if (gbf_model_boot_check(gbf_model_ids[i], boot, size) != same) {
            printf("fail: %s against %s\n", path, gbf_model_values[i]);
            return 1;
        }
    }
    boot[0x80] ^= 0x01u;
    if (gbf_model_boot_check(model, boot, size)) {
        printf("fail: a changed byte passes\n");
        return 1;
    }
    printf("pass: %s is the boot ROM of %s\n", path, name);
    return 0;
}

int main(int argc, char **argv)
{
    static const gbt_case cases[] = {
        {"settings values name the models",
         test_settings_values_name_the_models},
        {"the colour models", test_the_colour_models},
        {"Automatic reads the header", test_automatic_reads_the_header},
        {"the core runs every model offered",
         test_the_core_runs_every_model_offered},
        {"two names run as another model", test_two_names_run_as_another_model},
        {"boot ROMs are paired by model", test_boot_roms_are_paired_by_model},
    };

    if (argc == 3)
        return check_file(argv[1], argv[2]);
    return gbt_run(cases, GBT_COUNT(cases));
}
