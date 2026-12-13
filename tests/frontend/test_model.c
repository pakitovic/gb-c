/*
 * Unit tests of the models the player offers (src/frontends/sdl3/loop/
 * model.h; docs/research/phase-12.md, D23; phase-13.md, D23): the settings
 * values and their fallback, each model one the core runs, and each model's
 * boot ROM taken only by its SHA-256.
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
 * (tools/common/model.h), the DMG-B for a missing or unknown one. */
static void test_settings_values_name_the_models(gbt_ctx *t)
{
    unsigned i;

    GBT_CHECK(t, gbf_model_parse("dmg-0") == GB_MODEL_DMG_0);
    GBT_CHECK(t, gbf_model_parse("dmg-b") == GB_MODEL_DMG_B);
    GBT_CHECK(t, gbf_model_parse("dmg-c") == GB_MODEL_DMG_C);
    GBT_CHECK(t, gbf_model_parse("mgb") == GB_MODEL_MGB);
    GBT_CHECK(t, gbf_model_parse("sgb") == GB_MODEL_SGB_NTSC);
    GBT_CHECK(t, gbf_model_parse("sgb-pal") == GB_MODEL_SGB_PAL);
    GBT_CHECK(t, gbf_model_parse("sgb2") == GB_MODEL_SGB2);
    GBT_CHECK(t, GBF_MODEL_COUNT == 7u);
    GBT_CHECK(t, gbf_model_parse(NULL) == GB_MODEL_DMG_B);
    GBT_CHECK(t, gbf_model_parse("") == GB_MODEL_DMG_B);
    GBT_CHECK(t, gbf_model_parse("DMG-0") == GB_MODEL_DMG_B);
    GBT_CHECK(t, gbf_model_parse("cgb") == GB_MODEL_DMG_B);
    GBT_CHECK(t, gbf_model_ids[GBF_MODEL_DEFAULT] == GB_MODEL_DMG_B);
    for (i = 0; i < GBF_MODEL_COUNT; i++) {
        GBT_CHECK(t, gbf_model_parse(gbf_model_values[i]) == gbf_model_ids[i]);
        GBT_CHECK(t, gbf_model_label(gbf_model_ids[i]) == gbf_model_labels[i]);
    }
    GBT_CHECK(t, gbf_model_label((gb_model)0) == NULL);
    GBT_CHECK(t, gbf_model_label((gb_model)99) == NULL);
}

/* Every model offered is one gb_init() takes, so the loop's change of
 * model cannot fail half way (loop.c, gbf_loop_load()). */
static void test_the_core_runs_every_model_offered(gbt_ctx *t)
{
    void *memory = malloc(gb_core_size());
    unsigned i;

    if (!GBT_CHECK(t, memory != NULL))
        return;
    for (i = 0; i < GBF_MODEL_COUNT; i++) {
        gb_core_t *gb = NULL;

        GBT_CHECK(t, gb_init(memory, gb_core_size(), gbf_model_ids[i], &gb)
                         == GB_OK);
    }
    free(memory);
}

/* One boot ROM file per model, the DMG-B and the DMG-C sharing theirs
 * (phase-12.md, M2) and the SGB on an NTSC and on a PAL Super NES theirs
 * (phase-13.md, M2); bytes that are not it are refused, whatever their
 * size, and so is a model not offered. */
static void test_boot_roms_are_paired_by_model(gbt_ctx *t)
{
    uint8_t boot[GB_DMG_BOOT_ROM_SIZE + 1u];
    unsigned i;

    GBT_CHECK(t, strcmp(gbf_model_boot_file(GB_MODEL_DMG_0), "dmg0_boot.bin")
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
    for (i = 0; i < GBF_MODEL_COUNT; i++) {
        gb_model m = gbf_model_ids[i];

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
    uint8_t boot[GB_DMG_BOOT_ROM_SIZE + 1u];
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
    for (i = 0; i < GBF_MODEL_COUNT; i++)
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
    for (i = 0; i < GBF_MODEL_COUNT; i++) {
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
        {"the core runs every model offered",
         test_the_core_runs_every_model_offered},
        {"boot ROMs are paired by model", test_boot_roms_are_paired_by_model},
    };

    if (argc == 3)
        return check_file(argv[1], argv[2]);
    return gbt_run(cases, GBT_COUNT(cases));
}
