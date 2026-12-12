/*
 * sgb_rom.h - synthetic ROMs that send Super Game Boy commands, for
 * tools/sameboy-compare's comparison of the composed picture with
 * SameBoy's HLE Super Game Boy (docs/research/phase-13.md, D13, "Step 6
 * as built").
 *
 * 32 KiB, no mapper, generated and deterministic like rom.h's ROMs, with
 * the header a Super Game Boy asks for ($03 at $0146, $33 at $014B). Each
 * fills the screen with one tile of eight columns, two of each shade, so
 * that every 8x8 cell shows its palette's four colours, waits for the
 * console's start to end, and then sends its packets, each followed by
 * three frames:
 *   - sgb-palettes: the screen's cells split among the four palettes,
 *     then PAL01, PAL23, PAL03 and PAL12, a colour with bit 15 set, and
 *     the commands the library ignores between them;
 *   - sgb-attributes: ATTR_BLK with every mix of its control bits,
 *     rectangles on the edges and inside out, 18 and 19 sets; ATTR_LIN,
 *     ATTR_DIV and ATTR_CHR along and past each edge;
 *   - sgb-mask: MASK_EN's four modes while BGP changes the picture and
 *     the palettes and attributes change behind the mask.
 */
#ifndef GBSC_SGB_ROM_H
#define GBSC_SGB_ROM_H

#include <stdint.h>

/* Writes the named SGB ROM into rom (GBSC_ROM_SIZE bytes). Returns 0, or
 * -1 for an unknown name. */
int gbsc_make_sgb_rom(uint8_t *rom, const char *name);

#endif /* GBSC_SGB_ROM_H */
