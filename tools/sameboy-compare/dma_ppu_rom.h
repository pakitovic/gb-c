/*
 * dma_ppu_rom.h - synthetic ROMs for tools/sameboy-compare's comparison of
 * OAM DMA against the PPU (docs/research/phase-4.md, M10; phase 4,
 * rung 7).
 *
 * 32 KiB, no mapper, generated and deterministic like rom.h's ROMs. With
 * the LCD on and objects on the lines it reaches, each one starts an OAM
 * DMA once per frame at a delay swept one M-cycle at a time across a
 * line, so the transfer meets every dot of the OAM scan and of mode 3.
 * The "dma-ppu-*" ROMs are judged frame by frame (frames), the
 * "dma-stat" ROMs instruction by instruction (compare), on STAT read
 * every 2 M-cycles during the transfer, "dma-stat-ds" in a CGB's double
 * speed.
 */
#ifndef GBSC_DMA_PPU_ROM_H
#define GBSC_DMA_PPU_ROM_H

#include <stdint.h>

/* The number of these ROMs, and the name of the i-th (i < the count),
 * which --synthetic takes. */
#define GBSC_DMA_PPU_ROM_COUNT 12u
const char *gbsc_dma_ppu_rom_name(unsigned i);

/* Writes the named ROM into rom (GBSC_ROM_SIZE bytes). Returns 0, or -1
 * for an unknown name. */
int gbsc_make_dma_ppu_rom(uint8_t *rom, const char *name);

#endif /* GBSC_DMA_PPU_ROM_H */
