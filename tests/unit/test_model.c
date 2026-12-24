/*
 * The model predicates (src/core/model_family.h; docs/research/phase-16.md,
 * "The predicates", D3, D4): what each answers on every model gb.h names. A CGB
 * must be in exactly one of "early" and "D or later", and "or later" and
 * "alone" part only on the AGB-A, a CGB to every "or later" and to neither
 * "alone".
 */
#include "core.h"

#include <stdlib.h>

#include "gbt.h"

typedef struct answers {
    uint8_t model;
    uint8_t cgb, early, d_up, de, e_up, e, agb;
} answers;

/* clang-format off */
static const answers rows[] = {
    /* model             cgb early d_up de e_up e agb */
    {GB_MODEL_DMG_B,     0,  0,    0,   0, 0,   0,  0},
    {GB_MODEL_DMG_0,     0,  0,    0,   0, 0,   0,  0},
    {GB_MODEL_DMG_C,     0,  0,    0,   0, 0,   0,  0},
    {GB_MODEL_MGB,       0,  0,    0,   0, 0,   0,  0},
    {GB_MODEL_SGB_NTSC,  0,  0,    0,   0, 0,   0,  0},
    {GB_MODEL_SGB_PAL,   0,  0,    0,   0, 0,   0,  0},
    {GB_MODEL_SGB2,      0,  0,    0,   0, 0,   0,  0},
    {GB_MODEL_CGB_E,     1,  0,    1,   1, 1,   1,  0},
    {GB_MODEL_CGB_D,     1,  0,    1,   1, 0,   0,  0},
    {GB_MODEL_CGB_C,     1,  1,    0,   0, 0,   0,  0},
    {GB_MODEL_CGB_B,     1,  1,    0,   0, 0,   0,  0},
    {GB_MODEL_CGB_0,     1,  1,    0,   0, 0,   0,  0},
    {GB_MODEL_CGB_A,     1,  1,    0,   0, 0,   0,  0},
    {GB_MODEL_AGB_A,     1,  0,    1,   0, 1,   0,  1},
};
/* clang-format on */

static void check_row(gbt_ctx *t, const gb_core_t *gb, const answers *want)
{
    GBT_CHECK(t, gb_is_cgb(gb) == want->cgb);
    GBT_CHECK(t, gb_is_cgb_early(gb) == want->early);
    GBT_CHECK(t, gb_is_cgb_d_up(gb) == want->d_up);
    GBT_CHECK(t, gb_is_cgb_de(gb) == want->de);
    GBT_CHECK(t, gb_is_cgb_e_up(gb) == want->e_up);
    GBT_CHECK(t, gb_is_cgb_e(gb) == want->e);
    GBT_CHECK(t, gb_is_agb(gb) == want->agb);
}

/* Every model, through gb_init(), which refuses one the core lacks. */
static void test_every_model(gbt_ctx *t)
{
    void *memory = malloc(gb_core_size());
    size_t i;

    if (memory == NULL)
        abort();
    for (i = 0; i < GBT_COUNT(rows); i++) {
        gb_core_t *gb = NULL;

        if (GBT_CHECK(
                t, gb_init(memory, gb_core_size(), (gb_model)rows[i].model, &gb)
                       == GB_OK))
            check_row(t, gb, &rows[i]);
    }
    free(memory);
}

/* The table above names every model gb_init() takes, once: a new
 * enumerator turns this red until it has a row. */
static void test_no_model_missing(gbt_ctx *t)
{
    void *memory = malloc(gb_core_size());
    unsigned model;
    size_t i;

    if (memory == NULL)
        abort();
    for (model = 0u; model < 0x100u; model++) {
        gb_core_t *gb = NULL;
        int named = 0;

        for (i = 0; i < GBT_COUNT(rows); i++)
            named += rows[i].model == model;
        GBT_CHECK(t,
                  named
                      == (gb_init(memory, gb_core_size(), (gb_model)model, &gb)
                          == GB_OK));
    }
    free(memory);
}

int main(void)
{
    static const gbt_case cases[] = {
        {"every_model", test_every_model},
        {"no_model_missing", test_no_model_missing},
    };

    return gbt_run(cases, GBT_COUNT(cases));
}
