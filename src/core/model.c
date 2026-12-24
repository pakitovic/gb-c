/*
 * model.c - the model predicates (model_family.h).
 */
#include "core.h"

int gb_is_cgb(const gb_core_t *gb)
{
    return gb->model >= GB_MODEL_CGB_E && gb->model <= GB_MODEL_AGB_A;
}

int gb_is_cgb_early(const gb_core_t *gb)
{
    return gb->model >= GB_MODEL_CGB_C && gb->model <= GB_MODEL_CGB_A;
}

int gb_is_cgb_d_up(const gb_core_t *gb)
{
    return gb_is_cgb(gb) && !gb_is_cgb_early(gb);
}

int gb_is_cgb_de(const gb_core_t *gb)
{
    return gb->model == GB_MODEL_CGB_D || gb->model == GB_MODEL_CGB_E;
}

int gb_is_cgb_e_up(const gb_core_t *gb)
{
    return gb_is_cgb_d_up(gb) && gb->model != GB_MODEL_CGB_D;
}

int gb_is_cgb_e(const gb_core_t *gb)
{
    return gb->model == GB_MODEL_CGB_E;
}

int gb_is_agb(const gb_core_t *gb)
{
    return gb->model == GB_MODEL_AGB_A;
}
