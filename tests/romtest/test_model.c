/*
 * Unit tests for the model names the benches take (tools/common/model.c;
 * docs/research/phase-12.md, D7, D15; phase-13.md, D4, D12; phase-15.md,
 * D3, D11).
 */
#include "gb/gb.h"
#include "gbt.h"
#include "model.h"

#include <string.h>

/* Each of the twelve models parses from its own name and gives it back. */
static void test_names(gbt_ctx *t)
{
    static const struct {
        const char *name;
        rt_model model;
        int core;
    } models[] = {
        {"dmg-0", RT_MODEL_DMG_0, GB_MODEL_DMG_0},
        {"dmg-b", RT_MODEL_DMG_B, GB_MODEL_DMG_B},
        {"dmg-c", RT_MODEL_DMG_C, GB_MODEL_DMG_C},
        {"mgb", RT_MODEL_MGB, GB_MODEL_MGB},
        {"sgb", RT_MODEL_SGB, GB_MODEL_SGB_NTSC},
        {"sgb-pal", RT_MODEL_SGB_PAL, GB_MODEL_SGB_PAL},
        {"sgb2", RT_MODEL_SGB2, GB_MODEL_SGB2},
        {"cgb-0", RT_MODEL_CGB_0, GB_MODEL_CGB_0},
        {"cgb-b", RT_MODEL_CGB_B, GB_MODEL_CGB_B},
        {"cgb-c", RT_MODEL_CGB_C, GB_MODEL_CGB_C},
        {"cgb-d", RT_MODEL_CGB_D, GB_MODEL_CGB_D},
        {"cgb-e", RT_MODEL_CGB_E, GB_MODEL_CGB_E},
    };
    size_t i;

    for (i = 0; i < sizeof models / sizeof models[0]; i++) {
        GBT_CHECK(t, rt_model_parse(models[i].name) == models[i].model);
        GBT_CHECK(t,
                  strcmp(rt_model_name(models[i].model), models[i].name) == 0);
        GBT_CHECK(t, rt_model_core(models[i].model) == models[i].core);
        GBT_CHECK(t, strstr(RT_MODEL_NAMES, models[i].name) != NULL);
    }
}

/* The DMG-A is the DMG-B, the Game Boy Light is the MGB, the SGB is the
 * NTSC one (SameBoy's GB_MODEL_SGB, Core/model.h) and the CGB-A is the
 * CGB-B (docs/research/phase-15.md, D3): an alias is the model it names,
 * in the benches as in gb.h. */
static void test_aliases(gbt_ctx *t)
{
    GBT_CHECK(t, rt_model_parse("dmg-a") == RT_MODEL_DMG_B);
    GBT_CHECK(t, rt_model_parse("mgl") == RT_MODEL_MGB);
    GBT_CHECK(t, rt_model_core(rt_model_parse("dmg-a")) == GB_MODEL_DMG_A);
    GBT_CHECK(t, rt_model_core(rt_model_parse("mgl")) == GB_MODEL_MGL);
    GBT_CHECK(t, strstr(RT_MODEL_NAMES, "dmg-a") != NULL);
    GBT_CHECK(t, strstr(RT_MODEL_NAMES, "mgl") != NULL);
    GBT_CHECK(t, rt_model_parse("sgb-ntsc") == RT_MODEL_SGB);
    GBT_CHECK(t, rt_model_core(rt_model_parse("sgb")) == GB_MODEL_SGB);
    GBT_CHECK(t, strstr(RT_MODEL_NAMES, "sgb-ntsc") != NULL);
    GBT_CHECK(t, rt_model_parse("cgb-a") == RT_MODEL_CGB_B);
    GBT_CHECK(t, rt_model_core(rt_model_parse("cgb-a")) == GB_MODEL_CGB_A);
    GBT_CHECK(t, strstr(RT_MODEL_NAMES, "cgb-a") != NULL);
}

/* The five CGB models are the ones whose pictures are colours, and no
 * other is (phase-15.md, D10). */
static void test_is_cgb(gbt_ctx *t)
{
    static const char *const cgb[] = {"cgb-0", "cgb-a", "cgb-b",
                                      "cgb-c", "cgb-d", "cgb-e"};
    static const char *const other[] = {"dmg-0", "dmg-b",   "dmg-c", "mgb",
                                        "sgb",   "sgb-pal", "sgb2"};
    size_t i;

    for (i = 0; i < sizeof cgb / sizeof cgb[0]; i++)
        GBT_CHECK(t, rt_model_is_cgb(rt_model_parse(cgb[i])));
    for (i = 0; i < sizeof other / sizeof other[0]; i++)
        GBT_CHECK(t, !rt_model_is_cgb(rt_model_parse(other[i])));
    GBT_CHECK(t, !rt_model_is_cgb(RT_MODEL_NONE));
}

/* Anything else is no model, and no model has no name and no gb_model. */
static void test_unknown(gbt_ctx *t)
{
    GBT_CHECK(t, rt_model_parse(NULL) == RT_MODEL_NONE);
    GBT_CHECK(t, rt_model_parse("") == RT_MODEL_NONE);
    GBT_CHECK(t, rt_model_parse("dmg") == RT_MODEL_NONE);
    GBT_CHECK(t, rt_model_parse("dmg-d") == RT_MODEL_NONE);
    GBT_CHECK(t, rt_model_parse("dmg-bx") == RT_MODEL_NONE);
    GBT_CHECK(t, rt_model_parse("DMG-B") == RT_MODEL_NONE);
    GBT_CHECK(t, rt_model_parse("mgb ") == RT_MODEL_NONE);
    /* A Game Boy Color is always one of its revisions. */
    GBT_CHECK(t, rt_model_parse("cgb") == RT_MODEL_NONE);
    GBT_CHECK(t, rt_model_parse("cgb-f") == RT_MODEL_NONE);
    GBT_CHECK(t, rt_model_parse("cgbe") == RT_MODEL_NONE);
    GBT_CHECK(t, rt_model_parse("cgb-E") == RT_MODEL_NONE);
    GBT_CHECK(t, rt_model_parse("agb") == RT_MODEL_NONE);
    GBT_CHECK(t, rt_model_parse("sgb1") == RT_MODEL_NONE);
    GBT_CHECK(t, rt_model_parse("sgb-2") == RT_MODEL_NONE);
    GBT_CHECK(t, rt_model_parse("sgb2-pal") == RT_MODEL_NONE);
    GBT_CHECK(t, rt_model_name(RT_MODEL_NONE) == NULL);
    GBT_CHECK(t, rt_model_core(RT_MODEL_NONE) == 0);
}

int main(void)
{
    static const gbt_case cases[] = {
        {"names", test_names},
        {"aliases", test_aliases},
        {"is_cgb", test_is_cgb},
        {"unknown", test_unknown},
    };

    return gbt_run(cases, GBT_COUNT(cases));
}
