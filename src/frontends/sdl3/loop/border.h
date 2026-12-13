/*
 * border.h - the Super Game Boy border of a game, borrowed for a model
 * that is not an SGB (docs/research/phase-13.md, D25).
 *
 * With "Border" set to always, a DMG or an MGB shows the border an
 * SGB-enhanced game would send to a Super Game Boy around its own 160x144
 * picture: a picture no hardware gives, which SameBoy's players offer
 * (GB_borrow_sgb_border(), Core/gb.c:276-314) and this follows. A second,
 * throwaway core is set up as an SGB (NTSC) with the library as its host,
 * runs the same ROM with no input and no sound, and the first border the
 * game sends is kept. The running core is never touched: it holds no new
 * state and saves nothing of it.
 *
 * No I/O and no allocation: the host lends the memory for the call.
 */
#ifndef GBF_BORDER_H
#define GBF_BORDER_H

#include "loop.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The frames the throwaway core runs for at most. SameBoy runs 600 with
 * its start counter at -1, 9 frames into the 106 the console holds the
 * CPU for (Core/gb.c:299-301); the library counts all 106, so 609 frames
 * here run the game's CPU for the same 503. With no boot ROM the game
 * starts some 28 frames sooner than under SameBoy, which always borrows
 * with one, and so has that many more. */
#define GBF_BORDER_FRAMES 609u

/* Looks for the border of the ROM (lent for the call) on a throwaway SGB
 * built in spare and core_memory (gb_core_size() bytes), both the
 * caller's and free again when it returns; boot is the SGB's boot ROM, or
 * NULL for a start with none, where the loop hands the library the
 * header (D9). Returns 1 with the border in picture (GBF_SGB_PIXELS
 * colours, as gb_sgb_border_picture() draws it over black), or 0, with
 * picture untouched, for a ROM whose header does not declare SGB
 * functions ($03 at $0146, Core/gb.c:282), one the core refuses, or one
 * that sends no border in GBF_BORDER_FRAMES frames. */
int gbf_border_borrow(gbf_loop *spare, void *core_memory, const uint8_t *rom,
                      size_t rom_size, const uint8_t *boot, size_t boot_size,
                      uint16_t *picture);

#ifdef __cplusplus
}
#endif

#endif /* GBF_BORDER_H */
