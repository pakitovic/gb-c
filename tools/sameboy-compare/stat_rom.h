/*
 * stat_rom.h - a synthetic ROM for tools/sameboy-compare's instruction
 * comparison of the DMG STAT write at the edge between HBlank and OAM
 * mode (docs/research/phase-7.md, "Commercial ROMs"; docs/HACKS.md, H2).
 *
 * 32 KiB, no mapper, generated and deterministic like rom.h's ROMs:
 *   - stat-write-edge: STAT selects $58, $28, $48 or $68, LYC never
 *     matched or matching the next line, then $40 is written to STAT
 *     at every M-cycle across the start of the next line,
 *     and IF is read right after into a register, so whether that write
 *     requests a STAT interrupt is compared at every instruction.
 */
#ifndef GBSC_STAT_ROM_H
#define GBSC_STAT_ROM_H

#include <stdint.h>

/* Writes the named STAT ROM into rom (GBSC_ROM_SIZE bytes). Returns 0, or
 * -1 for an unknown name. */
int gbsc_make_stat_rom(uint8_t *rom, const char *name);

#endif /* GBSC_STAT_ROM_H */
