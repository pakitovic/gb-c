/*
 * model.c - the models the player offers. See model.h.
 */
#include "model.h"

#include "gb/gb_persist.h"

#include <string.h>

const char *const gbf_model_values[GBF_MODEL_COUNT] = {
    "dmg-0", "dmg-b", "dmg-c", "mgb", "sgb", "sgb-pal", "sgb2"};
const char *const gbf_model_labels[GBF_MODEL_COUNT] = {
    "DMG-0", "DMG-B", "DMG-C", "MGB", "SGB (NTSC)", "SGB (PAL)", "SGB2"};
const gb_model gbf_model_ids[GBF_MODEL_COUNT] = {
    GB_MODEL_DMG_0,    GB_MODEL_DMG_B,   GB_MODEL_DMG_C, GB_MODEL_MGB,
    GB_MODEL_SGB_NTSC, GB_MODEL_SGB_PAL, GB_MODEL_SGB2};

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
    {"sgb_boot.bin",
     "0e4ddff32fc9d1eeaae812a157dd246459b00c9e14f2f61751f661f32361e360"},
    {"sgb_boot.bin",
     "0e4ddff32fc9d1eeaae812a157dd246459b00c9e14f2f61751f661f32361e360"},
    {"sgb2_boot.bin",
     "fd243c4fb27008986316ce3df29e9cfbcdc0cd52704970555a8bb76edbec3988"},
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
