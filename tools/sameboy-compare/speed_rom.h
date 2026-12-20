/*
 * speed_rom.h - synthetic ROMs for tools/sameboy-compare's comparison of
 * the CGB's speed switch (docs/research/phase-15.md, M8, step 12).
 *
 * 32 KiB CGB ROMs, no mapper, generated and deterministic like rom.h's
 * ROMs. Each one switches speed once per frame, to double speed and
 * back in turn, at a delay swept one M-cycle at a time across a line,
 * so each direction meets every M-cycle of a line, and then reads the
 * registers the switch moves. The "ds-" ones stay in double speed and
 * write STAT, IF or LYC at every M-cycle of a line (step 13). They are
 * judged instruction by instruction (compare).
 */
#ifndef GBSC_SPEED_ROM_H
#define GBSC_SPEED_ROM_H

#include <stdint.h>

/* The number of these ROMs, and the name of the i-th (i < the count),
 * which --synthetic takes. */
#define GBSC_SPEED_ROM_COUNT 11u
const char *gbsc_speed_rom_name(unsigned i);

/* Writes the named ROM into rom (GBSC_ROM_SIZE bytes). Returns 0, or -1
 * for an unknown name. */
int gbsc_make_speed_rom(uint8_t *rom, const char *name);

#endif /* GBSC_SPEED_ROM_H */
