/*
 * oam_bug_rom.h - synthetic ROMs for tools/sameboy-compare's instruction
 * comparison of the DMG OAM corruption bug (docs/research/phase-5.md, D7,
 * D10, D11).
 *
 * 32 KiB, no mapper, generated and deterministic like rom.h's ROMs. Each
 * one fills OAM with a varied pattern, makes one access, a read or a
 * write of $FExx or an IDU cycle with a value there, at an M-cycle swept
 * one at a time across a line's mode 2 and its edges, and then reads the
 * whole of OAM into A, byte by byte, in the next VBlank: a wrong row or a
 * wrong formula changes a register, and the comparison stops there.
 */
#ifndef GBSC_OAM_BUG_ROM_H
#define GBSC_OAM_BUG_ROM_H

#include <stdint.h>

/* The number of OAM bug ROMs, and the name of the i-th (i < the count),
 * which --synthetic takes. */
#define GBSC_OAM_BUG_ROM_COUNT 5u
const char *gbsc_oam_bug_rom_name(unsigned i);

/* Writes the named OAM bug ROM into rom (GBSC_ROM_SIZE bytes). Returns 0,
 * or -1 for an unknown name. */
int gbsc_make_oam_bug_rom(uint8_t *rom, const char *name);

#endif /* GBSC_OAM_BUG_ROM_H */
