/*
 * ppu_rom.h - synthetic window and object ROMs for tools/sameboy-compare's
 * frame comparison (docs/research/phase-4.md, M5, rung 5's second,
 * third and fourth parts).
 *
 * 32 KiB, no mapper, generated and deterministic like rom.h's ROMs. Each
 * one draws a background and a window of distinct tiles and, from a STAT
 * mode 2 interrupt on every line, writes a register at a delay that moves
 * with LY, so the frames sweep the PPU's mechanisms against every phase
 * of the M-cycle. The window ROMs ("window-*"): LCDC.5 toggles, WX and WY
 * writes, WX against every SCX % 8, and BGP written mid-line
 * ("palette-*"). The object ROMs ("objects-*"): 40 objects swept over
 * every X against SCX % 8, with LCDC.0, LCDC.1, SCY, 8x16, window and
 * palette variants, and the fetcher's LCDC bits 2, 3, 4 and 6 toggled
 * mid-line (docs/research/phase-12.md, D6). The "cgb-" ones run a few of
 * them in CGB mode, with palettes, tile attributes and VRAM bank 1
 * (docs/research/phase-15.md, step 4), and the "ds-" ones in CGB mode
 * and double speed (step 13). Judged frame by frame against
 * SameBoy, never by a reference image.
 */
#ifndef GBSC_PPU_ROM_H
#define GBSC_PPU_ROM_H

#include <stdint.h>

/* The number of window and object ROMs, and the name of the i-th (i <
 * the count), which --synthetic takes. */
#define GBSC_PPU_ROM_COUNT 127u
const char *gbsc_ppu_rom_name(unsigned i);

/* Writes the named window or object ROM into rom (GBSC_ROM_SIZE bytes).
 * Returns 0, or -1 for an unknown name. */
int gbsc_make_ppu_rom(uint8_t *rom, const char *name);

#endif /* GBSC_PPU_ROM_H */
