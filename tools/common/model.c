/*
 * model.c - the model names the test benches take. See model.h.
 */
#include "model.h"

#include "gb/gb.h"

#include <stddef.h>
#include <string.h>

rt_model rt_model_parse(const char *name)
{
    static const struct {
        const char *name;
        rt_model model;
    } names[] = {
        {"dmg-0", RT_MODEL_DMG_0},     {"dmg-a", RT_MODEL_DMG_B},
        {"dmg-b", RT_MODEL_DMG_B},     {"dmg-c", RT_MODEL_DMG_C},
        {"mgb", RT_MODEL_MGB},         {"mgl", RT_MODEL_MGB},
        {"sgb", RT_MODEL_SGB},         {"sgb-ntsc", RT_MODEL_SGB},
        {"sgb-pal", RT_MODEL_SGB_PAL}, {"sgb2", RT_MODEL_SGB2},
        {"cgb-0", RT_MODEL_CGB_0},     {"cgb-a", RT_MODEL_CGB_A},
        {"cgb-b", RT_MODEL_CGB_B},     {"cgb-c", RT_MODEL_CGB_C},
        {"cgb-d", RT_MODEL_CGB_D},     {"cgb-e", RT_MODEL_CGB_E},
        {"agb-a", RT_MODEL_AGB_A},
    };
    size_t i;

    if (name == NULL)
        return RT_MODEL_NONE;
    for (i = 0; i < sizeof names / sizeof names[0]; i++)
        if (strcmp(name, names[i].name) == 0)
            return names[i].model;
    return RT_MODEL_NONE;
}

const char *rt_model_name(rt_model model)
{
    switch (model) {
    case RT_MODEL_DMG_0:
        return "dmg-0";
    case RT_MODEL_DMG_B:
        return "dmg-b";
    case RT_MODEL_DMG_C:
        return "dmg-c";
    case RT_MODEL_MGB:
        return "mgb";
    case RT_MODEL_SGB:
        return "sgb";
    case RT_MODEL_SGB_PAL:
        return "sgb-pal";
    case RT_MODEL_SGB2:
        return "sgb2";
    case RT_MODEL_CGB_0:
        return "cgb-0";
    case RT_MODEL_CGB_A:
        return "cgb-a";
    case RT_MODEL_CGB_B:
        return "cgb-b";
    case RT_MODEL_CGB_C:
        return "cgb-c";
    case RT_MODEL_CGB_D:
        return "cgb-d";
    case RT_MODEL_CGB_E:
        return "cgb-e";
    case RT_MODEL_AGB_A:
        return "agb-a";
    case RT_MODEL_NONE:
        break;
    }
    return NULL;
}

int rt_model_is_cgb(rt_model model)
{
    return model == RT_MODEL_CGB_0 || model == RT_MODEL_CGB_A
           || model == RT_MODEL_CGB_B || model == RT_MODEL_CGB_C
           || model == RT_MODEL_CGB_D || model == RT_MODEL_CGB_E
           || model == RT_MODEL_AGB_A;
}

int rt_model_core(rt_model model)
{
    switch (model) {
    case RT_MODEL_DMG_0:
        return GB_MODEL_DMG_0;
    case RT_MODEL_DMG_B:
        return GB_MODEL_DMG_B;
    case RT_MODEL_DMG_C:
        return GB_MODEL_DMG_C;
    case RT_MODEL_MGB:
        return GB_MODEL_MGB;
    case RT_MODEL_SGB:
        return GB_MODEL_SGB_NTSC;
    case RT_MODEL_SGB_PAL:
        return GB_MODEL_SGB_PAL;
    case RT_MODEL_SGB2:
        return GB_MODEL_SGB2;
    case RT_MODEL_CGB_0:
        return GB_MODEL_CGB_0;
    case RT_MODEL_CGB_A:
        return GB_MODEL_CGB_A;
    case RT_MODEL_CGB_B:
        return GB_MODEL_CGB_B;
    case RT_MODEL_CGB_C:
        return GB_MODEL_CGB_C;
    case RT_MODEL_CGB_D:
        return GB_MODEL_CGB_D;
    case RT_MODEL_CGB_E:
        return GB_MODEL_CGB_E;
    case RT_MODEL_AGB_A:
        return GB_MODEL_AGB_A;
    case RT_MODEL_NONE:
        break;
    }
    return 0;
}
