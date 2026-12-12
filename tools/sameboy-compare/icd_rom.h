/*
 * icd_rom.h - a synthetic ROM for tools/sameboy-compare's comparison of
 * the picture an SGB model hands over through the ICD interface
 * (docs/research/phase-13.md, D7, "Step 4 as built").
 *
 * 32 KiB, no mapper, generated and deterministic like rom.h's ROMs:
 *   - icd-lcd-off: with the boot ROM's logo scrolled to the top lines, the
 *     LCD is turned off and on again once a frame, each time one M-cycle
 *     later in lines 2 and 3 than the time before, over 128 M-cycles: during
 * the OAM scan, with some pixels of mode 3 out, in HBlank before the line ends,
 * and as the next line starts. A host that counts columns by the pixels and
 * rows by the horizontal resets shows where each stopped: the pixels of a line
 * cut short stay in its row, and a line turned off in HBlank has no reset.
 *   - icd-lcd-wait: the LCD is turned off in line 144, or in line 2, and
 *     on again about ten lines later, one M-cycle sooner each round, for
 *     the frames an SGB's host is given with the LCD off (icd_rom.c).
 *   - icd-lcd-wait-4: the same with the phase a DMG model's frame needs,
 *     which ends 5 dots later than an SGB's (phase-13.md, D31).
 */
#ifndef GBSC_ICD_ROM_H
#define GBSC_ICD_ROM_H

#include <stdint.h>

/* Writes the named ICD ROM into rom (GBSC_ROM_SIZE bytes). Returns 0, or
 * -1 for an unknown name. */
int gbsc_make_icd_rom(uint8_t *rom, const char *name);

#endif /* GBSC_ICD_ROM_H */
