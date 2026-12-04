/*
 * dispatch_rom.h - synthetic ROMs for tools/sameboy-compare's instruction
 * comparison of interrupt dispatch against requests raised during it
 * (docs/research/phase-4.md, the CPU/IF change).
 *
 * 32 KiB, no mapper, generated and deterministic like rom.h's ROMs. Each
 * one dispatches an interrupt, with IME set by EI, while a request from
 * the PPU's STAT line (mode 0) or the timer lands at every clock of the
 * five dispatch M-cycles, and the handler reads IF: the vector taken and
 * the IF value read are compared at every instruction.
 */
#ifndef GBSC_DISPATCH_ROM_H
#define GBSC_DISPATCH_ROM_H

#include <stdint.h>

/* The number of dispatch ROMs, and the name of the i-th (i < the count),
 * which --synthetic takes. */
#define GBSC_DISPATCH_ROM_COUNT 4u
const char *gbsc_dispatch_rom_name(unsigned i);

/* Writes the named dispatch ROM into rom (GBSC_ROM_SIZE bytes). Returns 0,
 * or -1 for an unknown name. */
int gbsc_make_dispatch_rom(uint8_t *rom, const char *name);

#endif /* GBSC_DISPATCH_ROM_H */
