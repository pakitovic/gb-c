/*
 * window_rom.h - synthetic window ROMs for tools/sameboy-compare's frame
 * comparison (docs/research/phase-4.md, M5, rung 5's second part).
 *
 * 32 KiB, no mapper, generated and deterministic like rom.h's ROMs. Each
 * one draws a background and a window of distinct tiles and, from a STAT
 * mode 2 interrupt on every line, writes a window register at a delay that
 * moves with LY, so the frames sweep the window's mechanisms against every
 * phase of the M-cycle: LCDC.5 toggles, WX and WY writes, WX against every
 * SCX % 8. Judged frame by frame against SameBoy, never by a reference
 * image.
 */
#ifndef GBSC_WINDOW_ROM_H
#define GBSC_WINDOW_ROM_H

#include <stdint.h>

/* The number of window ROMs, and the name of the i-th (i < the count),
 * which --synthetic takes. */
#define GBSC_WINDOW_ROM_COUNT 22u
const char *gbsc_window_rom_name(unsigned i);

/* Writes the named window ROM into rom (GBSC_ROM_SIZE bytes). Returns 0,
 * or -1 for an unknown name. */
int gbsc_make_window_rom(uint8_t *rom, const char *name);

#endif /* GBSC_WINDOW_ROM_H */
