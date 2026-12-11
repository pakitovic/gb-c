/*
 * model.c - the models the player offers. See model.h.
 */
#include "model.h"

#include "gb/gb_persist.h"

#include <string.h>

const char *const gbf_model_values[GBF_MODEL_COUNT] = {"dmg-0", "dmg-b",
                                                       "dmg-c", "mgb"};
const char *const gbf_model_labels[GBF_MODEL_COUNT] = {"DMG-0", "DMG-B",
                                                       "DMG-C", "MGB"};
const gb_model gbf_model_ids[GBF_MODEL_COUNT] = {GB_MODEL_DMG_0, GB_MODEL_DMG_B,
                                                 GB_MODEL_DMG_C, GB_MODEL_MGB};

/* The boot ROMs gb-c's tests fetch, with the SHA-256 their sources pin
 * (tests/roms/bootroms.cmake). */
static const struct {
    const char *file;
    const char *sha256;
} boot_roms[GBF_MODEL_COUNT] = {
    {"dmg0_boot.bin",
     "26e71cf01e301e5dc40e987cd2ecbf6d0276245890ac829db2a25323da86818e"},
    {"dmg_boot.bin",
     "cf053eccb4ccafff9e67339d4e78e98dce7d1ed59be819d2a1ba2232c6fce1c7"},
    {"dmg_boot.bin",
     "cf053eccb4ccafff9e67339d4e78e98dce7d1ed59be819d2a1ba2232c6fce1c7"},
    {"mgb_boot.bin",
     "a8cb5f4f1f16f2573ed2ecd8daedb9c5d1dd2c30a481f9b179b5d725d95eafe2"},
};

/* The index of model in the tables, or GBF_MODEL_COUNT. */
static unsigned find(gb_model model)
{
    unsigned i;

    for (i = 0; i < GBF_MODEL_COUNT; i++)
        if (gbf_model_ids[i] == model)
            break;
    return i;
}

gb_model gbf_model_parse(const char *value)
{
    unsigned i;

    for (i = 0; value != NULL && i < GBF_MODEL_COUNT; i++)
        if (strcmp(value, gbf_model_values[i]) == 0)
            return gbf_model_ids[i];
    return gbf_model_ids[GBF_MODEL_DEFAULT];
}

const char *gbf_model_label(gb_model model)
{
    unsigned i = find(model);

    return i < GBF_MODEL_COUNT ? gbf_model_labels[i] : NULL;
}

const char *gbf_model_boot_file(gb_model model)
{
    unsigned i = find(model);

    return i < GBF_MODEL_COUNT ? boot_roms[i].file : NULL;
}

int gbf_model_boot_check(gb_model model, const uint8_t *boot, size_t size)
{
    static const char digits[] = "0123456789abcdef";
    uint8_t digest[GB_PERSIST_SHA256_SIZE];
    unsigned i = find(model), b;

    if (i == GBF_MODEL_COUNT || boot == NULL || size != GB_DMG_BOOT_ROM_SIZE)
        return 0;
    gb_persist_sha256(boot, size, digest);
    for (b = 0; b < GB_PERSIST_SHA256_SIZE; b++)
        if (boot_roms[i].sha256[2u * b] != digits[digest[b] >> 4]
            || boot_roms[i].sha256[2u * b + 1u] != digits[digest[b] & 0x0Fu])
            return 0;
    return 1;
}
