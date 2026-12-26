/*
 * model.h - the models the player offers (docs/research/phase-12.md, D23;
 * phase-13.md, D23; phase-15.md, the addendum of D16, P1 and P2;
 * phase-16.md, the addendum of D7): the DMG-0 to the DMG-C, the MGB, the
 * Super Game Boy on an NTSC and on a PAL Super NES, the Super Game Boy 2,
 * the CGB-0 to the CGB-E, and the AGB-0 and the AGB-A, the Game Boy
 * Advance, with the name each has in the settings file, the label the menu
 * shows and the boot ROM that goes with it. The menu's labels are short
 * ("SGB (NTSC)"): a row of the menu holds 20 characters, the option's name
 * among them.
 *
 * The model is the host's choice, never a guess of the core's (D7): the
 * settings file holds it ("model") and the loop sets the core up as it at
 * the next ROM load (gbf_loop_set_model(), loop.h). "Automatic", the
 * choice when it is missing or unknown, is the player picking the console
 * a cartridge goes into, by the header's CGB flag (gbf_model_pick();
 * phase-15.md, D28): the core is always told a model.
 *
 * Each model has one boot ROM file, looked for by name in the folder of
 * the settings and taken only when its SHA-256 is the one the tests'
 * sources pin (tests/roms/bootroms.cmake), as phase 9 did for the DMG's
 * (docs/research/phase-9.md, D13). The DMG-A, B and C share
 * dmg_boot.bin (phase-12.md, M2), and the two SGBs sgb_boot.bin: the
 * cartridge is the same, only the Super NES's clock differs (phase-13.md,
 * M2). The CGB-A, B, C and D share cgb_boot.bin; a CGB's and an AGB's are
 * 2,304 bytes and every other 256.
 *
 * The DMG-A and the AGB-0 are names of the player's alone, so that the
 * menu lists the consoles there were (maintainer's decisions, 2026-12-26):
 * to the core a DMG-A is a DMG-B, which no test tells apart (gb.h), and an
 * AGB-0 an AGB-A with another boot ROM (phase-16.md, Q2). Each is a choice
 * here, as "Automatic" is, and gbf_model_core() gives the model the loop
 * is told.
 *
 * No I/O and no allocation: the host reads the file.
 */
#ifndef GBF_MODEL_H
#define GBF_MODEL_H

#include "gb/gb.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* "Automatic": never a gb_model, so no core is set up as it. */
#define GBF_MODEL_AUTO ((gb_model)0)

/* The two names a core is never told: see gbf_model_core(). */
#define GBF_MODEL_DMG_A ((gb_model)100)
#define GBF_MODEL_AGB_0 ((gb_model)101)

#define GBF_MODEL_COUNT      17u /* "Automatic", the first, included */
/* The models a game with no CGB flag can go to with "Automatic" ("For
 * GB"): their first index in the tables, how many, and the DMG-B's index
 * among them. */
#define GBF_MODEL_GB_FIRST   1u
#define GBF_MODEL_GB_COUNT   8u
#define GBF_MODEL_GB_DEFAULT 2u

/* In the same order: the values the settings file holds ("auto", then the
 * test benches' names, tools/common/model.h: "dmg-0", "dmg-a", "dmg-b",
 * "dmg-c", "mgb", "sgb", "sgb-pal", "sgb2", "cgb-0", "cgb-a" to "cgb-e",
 * "agb-a"; "agb-0" is the player's own), the labels of the menu, and the
 * models. */
extern const char *const gbf_model_values[GBF_MODEL_COUNT];
extern const char *const gbf_model_labels[GBF_MODEL_COUNT];
extern const gb_model gbf_model_ids[GBF_MODEL_COUNT];

/* The model a settings value names; GBF_MODEL_AUTO for "auto", NULL or
 * any other text, as every typed getter of the settings falls back. */
gb_model gbf_model_parse(const char *value);

/* The same of "For GB", which offers no CGB and no AGB: the DMG-B for any text
 * that does not name one of its models. */
gb_model gbf_model_parse_gb(const char *value);

/* The model the ROM of size bytes starts as: model, or with
 * GBF_MODEL_AUTO the CGB-E for a game whose header has the CGB flag's bit
 * 7 set and for_gb for any other (phase-15.md, D28; SameBoy,
 * SDL/main.c:1109). */
gb_model gbf_model_pick(gb_model model, gb_model for_gb, const uint8_t *rom,
                        size_t size);

/* The model a core is set up as for model: the DMG-B for the DMG-A, the
 * AGB-A for the AGB-0, and model itself for any other. */
gb_model gbf_model_core(gb_model model);

/* 1 for the six CGB models and the two AGBs, which run and draw as one,
 * else 0. */
int gbf_model_is_cgb(gb_model model);

/* The label of model, or NULL when the player does not offer it, as for
 * GBF_MODEL_AUTO. */
const char *gbf_model_label(gb_model model);

/* The file name of model's boot ROM ("dmg_boot.bin"), or NULL when the
 * player does not offer the model. */
const char *gbf_model_boot_file(gb_model model);

/* The bytes of model's boot ROM: GB_CGB_BOOT_ROM_SIZE, the largest, on a
 * CGB and the AGB, and GB_DMG_BOOT_ROM_SIZE on any other. */
size_t gbf_model_boot_size(gb_model model);

/* 1 when the size bytes at boot are model's boot ROM, by their SHA-256;
 * 0 for any other bytes, size or model. */
int gbf_model_boot_check(gb_model model, const uint8_t *boot, size_t size);

#ifdef __cplusplus
}
#endif

#endif /* GBF_MODEL_H */
