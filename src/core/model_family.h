/*
 * model_family.h - which console the core is (gb->model), asked by family
 * (docs/research/phase-15.md, D5; phase-16.md, "The predicates", D3, D4).
 *
 * SameBoy orders its models and compares them, and its AGB comes after the
 * CGB-E: `model > GB_MODEL_CGB_C` holds on an AGB and `model ==
 * GB_MODEL_CGB_D || model == GB_MODEL_CGB_E` does not. Each has a name of
 * its own here, so each mechanism says which one it means: "or later" (_up)
 * follows SameBoy's comparison, and the exact ones its named models. The
 * enumerators of gb.h are in no such order (their values are those save
 * states keep), so no other unit compares them by range.
 *
 * They are inline because the PPU, the bus and the APU ask them on every
 * dot or M-cycle, and a call to another file costs more than the test
 * (docs/research/phase-17.md, M2). core.h includes this header after
 * struct gb_core, which they read. The header is not called model.h
 * because the benches' model names are (tools/common/model.h), and the
 * tests that read the core's private headers include both.
 */
#ifndef GB_CORE_MODEL_FAMILY_H
#define GB_CORE_MODEL_FAMILY_H

#include "gb/gb.h"

/* The model is one of the six CGBs (phase-15.md, M1) or the AGB, which
 * has a CGB's banks, palettes, speeds and compatibility mode (phase-16.md,
 * D3; SameBoy GB_is_cgb()). */
static inline int gb_is_cgb(const gb_core_t *gb)
{
    return gb->model >= GB_MODEL_CGB_E && gb->model <= GB_MODEL_AGB_A;
}

/* The CGB-C, B, A and 0, SameBoy's `model <= GB_MODEL_CGB_C`, which keep
 * much of the DMG's that the CGB-D changed (phase-15.md, "CGB-0 to C (<=
 * C) against D and later", D5). */
static inline int gb_is_cgb_early(const gb_core_t *gb)
{
    return gb->model >= GB_MODEL_CGB_C && gb->model <= GB_MODEL_CGB_A;
}

/* The CGB-D and later: SameBoy's `model > GB_MODEL_CGB_C`. */
static inline int gb_is_cgb_d_up(const gb_core_t *gb)
{
    return gb_is_cgb(gb) && !gb_is_cgb_early(gb);
}

/* The CGB-D and E alone, where SameBoy names the two. */
static inline int gb_is_cgb_de(const gb_core_t *gb)
{
    return gb->model == GB_MODEL_CGB_D || gb->model == GB_MODEL_CGB_E;
}

/* The CGB-E and later: SameBoy's `model >= GB_MODEL_CGB_E` (phase-15.md,
 * "CGB-E alone, or E and later"). */
static inline int gb_is_cgb_e_up(const gb_core_t *gb)
{
    return gb_is_cgb_d_up(gb) && gb->model != GB_MODEL_CGB_D;
}

/* The CGB-E alone, where SameBoy tests `model != GB_MODEL_CGB_E`. */
static inline int gb_is_cgb_e(const gb_core_t *gb)
{
    return gb->model == GB_MODEL_CGB_E;
}

/* The AGB, SameBoy's `model > GB_MODEL_CGB_E`. */
static inline int gb_is_agb(const gb_core_t *gb)
{
    return gb->model == GB_MODEL_AGB_A;
}

#endif /* GB_CORE_MODEL_FAMILY_H */
