/*
 * dma_rom.h - synthetic ROMs for tools/sameboy-compare's instruction
 * comparison of OAM DMA against the CPU (docs/research/phase-4.md, M10;
 * phase 4, rung 6).
 *
 * 32 KiB, no mapper, generated and deterministic like rom.h's ROMs. Each
 * one runs a routine from HRAM that starts an OAM DMA and, after a delay
 * swept one M-cycle at a time across the whole transfer, reads or writes
 * the buses the DMA uses, restarts it or halts the CPU; the values read,
 * and checksums of OAM and VRAM afterwards, pass through the registers,
 * which are compared at every instruction.
 */
#ifndef GBSC_DMA_ROM_H
#define GBSC_DMA_ROM_H

#include <stdint.h>

/* The number of DMA ROMs, and the name of the i-th (i < the count), which
 * --synthetic takes. */
#define GBSC_DMA_ROM_COUNT 6u
const char *gbsc_dma_rom_name(unsigned i);

/* Writes the named DMA ROM into rom (GBSC_ROM_SIZE bytes). Returns 0, or
 * -1 for an unknown name. */
int gbsc_make_dma_rom(uint8_t *rom, const char *name);

#endif /* GBSC_DMA_ROM_H */
