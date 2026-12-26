/*
 * model.c - the models the player offers. See model.h.
 */
#include "model.h"

#include "gb/gb_persist.h"

#include <string.h>

/* The CGB flag: bit 7 is set in a game that runs in colour, whether it
 * runs on a DMG too ($80) or not ($C0) (Pan Docs, "The Cartridge Header",
 * "0143 - CGB flag"). */
#define CGB_FLAG     0x0143u
/* A Super Game Boy takes a game's packets only with $03 in the SGB flag and
 * $33 in the old licensee code (Pan Docs, "0146 - SGB flag"; src/sgb/sgb.c). */
#define SGB_FLAG     0x0146u
#define OLD_LICENSEE 0x014Bu

const char *const gbf_model_values[GBF_MODEL_COUNT] = {
    "auto",  "dmg-0",   "dmg-a", "dmg-b", "dmg-c", "mgb",
    "sgb",   "sgb-pal", "sgb2",  "cgb-0", "cgb-a", "cgb-b",
    "cgb-c", "cgb-d",   "cgb-e", "agb-0", "agb-a"};
const char *const gbf_model_labels[GBF_MODEL_COUNT] = {
    "Automatic",  "DMG-0",     "DMG-A", "DMG-B", "DMG-C", "MGB",
    "SGB (NTSC)", "SGB (PAL)", "SGB2",  "CGB-0", "CGB-A", "CGB-B",
    "CGB-C",      "CGB-D",     "CGB-E", "AGB-0", "AGB-A"};
const gb_model gbf_model_ids[GBF_MODEL_COUNT] = {
    GBF_MODEL_AUTO, GB_MODEL_DMG_0, GBF_MODEL_DMG_A,   GB_MODEL_DMG_B,
    GB_MODEL_DMG_C, GB_MODEL_MGB,   GB_MODEL_SGB_NTSC, GB_MODEL_SGB_PAL,
    GB_MODEL_SGB2,  GB_MODEL_CGB_0, GB_MODEL_CGB_A,    GB_MODEL_CGB_B,
    GB_MODEL_CGB_C, GB_MODEL_CGB_D, GB_MODEL_CGB_E,    GBF_MODEL_AGB_0,
    GB_MODEL_AGB_A};

/* The boot ROMs gb-c's tests fetch, with the SHA-256 their sources pin
 * (tests/roms/bootroms.cmake). */
static const struct {
    const char *file;
    const char *sha256;
} boot_roms[GBF_MODEL_COUNT] = {
    {NULL, NULL}, /* "Automatic" has none of its own */
    {"dmg0_boot.bin",
     "26e71cf01e301e5dc40e987cd2ecbf6d0276245890ac829db2a25323da86818e"},
    {"dmg_boot.bin",
     "cf053eccb4ccafff9e67339d4e78e98dce7d1ed59be819d2a1ba2232c6fce1c7"},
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
    {"cgb0_boot.bin",
     "3a307a41689bee99a9a32ea021bf45136906c86b2e4f06c806738398e4f92e45"},
    {"cgb_boot.bin",
     "b4f2e416a35eef52cba161b159c7c8523a92594facb924b3ede0d722867c50c7"},
    {"cgb_boot.bin",
     "b4f2e416a35eef52cba161b159c7c8523a92594facb924b3ede0d722867c50c7"},
    {"cgb_boot.bin",
     "b4f2e416a35eef52cba161b159c7c8523a92594facb924b3ede0d722867c50c7"},
    {"cgb_boot.bin",
     "b4f2e416a35eef52cba161b159c7c8523a92594facb924b3ede0d722867c50c7"},
    {"cgbE_boot.bin",
     "c56299bedd56debdbf36442238636bf5887a65c5173b33995682052353804da9"},
    {"cgb_agb0_boot.bin",
     "fe2d45405531756d87622abde6127c804bd675cb968081b2c052497a470ffeb2"},
    {"cgb_agb_boot.bin",
     "fe3cceb79930c4cb6c6f62f742c2562fd4c96b827584ef8ea89d49b387bd6860"},
};

/* The index of model in the tables, or GBF_MODEL_COUNT, for
 * GBF_MODEL_AUTO too. */
static unsigned find(gb_model model)
{
    unsigned i;

    for (i = 1; i < GBF_MODEL_COUNT; i++)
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
    return GBF_MODEL_AUTO;
}

gb_model gbf_model_pick(gb_model model, const uint8_t *rom, size_t size)
{
    if (model != GBF_MODEL_AUTO)
        return model;
    if (size > CGB_FLAG && (rom[CGB_FLAG] & 0x80u) != 0u)
        return GB_MODEL_CGB_E;
    if (size > OLD_LICENSEE && rom[SGB_FLAG] == 0x03u
        && rom[OLD_LICENSEE] == 0x33u)
        return GB_MODEL_SGB2;
    return GB_MODEL_DMG_B;
}

gb_model gbf_model_core(gb_model model)
{
    if (model == GBF_MODEL_DMG_A)
        return GB_MODEL_DMG_B;
    return model == GBF_MODEL_AGB_0 ? GB_MODEL_AGB_A : model;
}

int gbf_model_is_cgb(gb_model model)
{
    switch (gbf_model_core(model)) {
    case GB_MODEL_CGB_0:
    case GB_MODEL_CGB_A:
    case GB_MODEL_CGB_B:
    case GB_MODEL_CGB_C:
    case GB_MODEL_CGB_D:
    case GB_MODEL_CGB_E:
    case GB_MODEL_AGB_A:
        return 1;
    default:
        return 0;
    }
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

size_t gbf_model_boot_size(gb_model model)
{
    return gbf_model_is_cgb(model) ? GB_CGB_BOOT_ROM_SIZE
                                   : GB_DMG_BOOT_ROM_SIZE;
}

int gbf_model_boot_check(gb_model model, const uint8_t *boot, size_t size)
{
    static const char digits[] = "0123456789abcdef";
    uint8_t digest[GB_PERSIST_SHA256_SIZE];
    unsigned i = find(model), b;

    if (i == GBF_MODEL_COUNT || boot == NULL
        || size != gbf_model_boot_size(model))
        return 0;
    gb_persist_sha256(boot, size, digest);
    for (b = 0; b < GB_PERSIST_SHA256_SIZE; b++)
        if (boot_roms[i].sha256[2u * b] != digits[digest[b] >> 4]
            || boot_roms[i].sha256[2u * b + 1u] != digits[digest[b] & 0x0Fu])
            return 0;
    return 1;
}
