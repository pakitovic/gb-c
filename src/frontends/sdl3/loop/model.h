/*
 * model.h - the models the player offers (docs/research/phase-12.md, D23;
 * phase-13.md, D23): the DMG-0, the DMG-B, the DMG-C, the MGB, the Super
 * Game Boy on an NTSC and on a PAL Super NES and the Super Game Boy 2, with
 * the name each has in the settings file, the label the menu shows and the
 * boot ROM that goes with it. The menu's labels are short ("SGB (NTSC)"):
 * a row of the menu holds 20 characters, the option's name among them.
 *
 * The model is the host's choice, never a guess from the ROM (D7): the
 * settings file holds it ("model", the DMG-B when missing or unknown) and
 * the loop sets the core up as it at the next ROM load
 * (gbf_loop_set_model(), loop.h).
 *
 * Each model has one boot ROM file, looked for by name in the folder of
 * the settings and taken only when its SHA-256 is the one the tests'
 * sources pin (tests/roms/bootroms.cmake), as phase 9 did for the DMG's
 * (docs/research/phase-9.md, D13). The DMG-B and the DMG-C share
 * dmg_boot.bin (phase-12.md, M2), and the two SGBs sgb_boot.bin: the
 * cartridge is the same, only the Super NES's clock differs (phase-13.md,
 * M2).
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

#define GBF_MODEL_COUNT   7u
#define GBF_MODEL_DEFAULT 1u /* the DMG-B's index in the tables */

/* In the same order: the values the settings file holds ("dmg-0", "dmg-b",
 * "dmg-c", "mgb", "sgb", "sgb-pal", "sgb2", the test benches' names,
 * tools/common/model.h), the labels of the menu, and the core's models. */
extern const char *const gbf_model_values[GBF_MODEL_COUNT];
extern const char *const gbf_model_labels[GBF_MODEL_COUNT];
extern const gb_model gbf_model_ids[GBF_MODEL_COUNT];

/* The model a settings value names; the DMG-B for NULL or any other
 * text, as every typed getter of the settings falls back. */
gb_model gbf_model_parse(const char *value);

/* The label of model, or NULL when the player does not offer it. */
const char *gbf_model_label(gb_model model);

/* The file name of model's boot ROM ("dmg_boot.bin"), or NULL when the
 * player does not offer the model. */
const char *gbf_model_boot_file(gb_model model);

/* 1 when the size bytes at boot are model's boot ROM, by their SHA-256;
 * 0 for any other bytes, size or model. */
int gbf_model_boot_check(gb_model model, const uint8_t *boot, size_t size);

#ifdef __cplusplus
}
#endif

#endif /* GBF_MODEL_H */
