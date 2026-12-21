/*
 * hdma_rom.h - synthetic ROMs for tools/sameboy-compare's comparison of
 * the CGB's VRAM DMA (docs/research/phase-15.md, M10, step 10).
 *
 * 32 KiB CGB ROMs, no mapper, generated and deterministic like rom.h's
 * ROMs. Each one starts a transfer once per frame at a delay swept one
 * M-cycle at a time across a line, so each kind of start meets every
 * M-cycle of a line, and reads back what it left in both VRAM banks. They
 * are judged instruction by instruction (compare). Those named "-ds" run
 * in double speed (step 14).
 */
#ifndef GBSC_HDMA_ROM_H
#define GBSC_HDMA_ROM_H

#include <stdint.h>

/* The number of these ROMs, and the name of the i-th (i < the count),
 * which --synthetic takes. */
#define GBSC_HDMA_ROM_COUNT 20u
const char *gbsc_hdma_rom_name(unsigned i);

/* Writes the named ROM into rom (GBSC_ROM_SIZE bytes). Returns 0, or -1
 * for an unknown name. */
int gbsc_make_hdma_rom(uint8_t *rom, const char *name);

#endif /* GBSC_HDMA_ROM_H */
