/*
 * sgb_rom.h - synthetic ROMs that send Super Game Boy commands, for
 * tools/sameboy-compare's comparison of the composed picture with
 * SameBoy's HLE Super Game Boy (docs/research/phase-13.md, D13, "Step 6
 * as built").
 *
 * 32 KiB, no mapper, generated and deterministic like rom.h's ROMs, with
 * the header a Super Game Boy asks for ($03 at $0146, $33 at $014B). Each
 * numbers the screen's 360 cells with the tiles 0 to 255 and round again,
 * so that the screen shows the 4 KiB at $8000 as a transfer reads them,
 * fills them with a tile of eight columns, two of each shade, so that
 * every 8x8 cell shows its palette's four colours, waits for the
 * console's start to end, and then runs its table of packets, bytes for
 * BGP, waits in frames and blocks of 4 KiB to show:
 *   - sgb-palettes: the screen's cells split among the four palettes,
 *     then PAL01, PAL23, PAL03 and PAL12, a colour with bit 15 set, and
 *     the commands the library ignores between them;
 *   - sgb-attributes: ATTR_BLK with every mix of its control bits,
 *     rectangles on the edges and inside out, 18 and 19 sets; ATTR_LIN,
 *     ATTR_DIV and ATTR_CHR along and past each edge;
 *   - sgb-mask: MASK_EN's four modes while BGP changes the picture and
 *     the palettes and attributes change behind the mask;
 *   - sgb-transfers: PAL_TRN and PAL_SET, ATTR_TRN and ATTR_SET, before
 *     and after their data, the attribute file and the mask's end PAL_SET
 *     carries, and the screen changing in each of the three frames
 *     between a transfer's command and its read;
 *   - sgb-border: CHR_TRN of both halves and PCT_TRN, a border fading
 *     in, a second taking its place and a third sent in the middle of
 *     the second's fade, with map entries that are not drawn;
 *   - sgb-border-dual: sgb-border with the CGB flag $80, a game for both
 *     consoles, whose border a CGB borrows;
 *   - sgb-title-zelda, sgb-title-kirby, sgb-title-none: no SGB functions
 *     in the header and a title of their own, with and without a palette
 *     in the console's table, and commands that are not taken.
 */
#ifndef GBSC_SGB_ROM_H
#define GBSC_SGB_ROM_H

#include <stdint.h>

/* Writes the named SGB ROM into rom (GBSC_ROM_SIZE bytes). Returns 0, or
 * -1 for an unknown name. */
int gbsc_make_sgb_rom(uint8_t *rom, const char *name);

#endif /* GBSC_SGB_ROM_H */
