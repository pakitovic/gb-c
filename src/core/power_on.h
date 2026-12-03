/*
 * power_on.h - the seed of the power-on RAM contents
 * (docs/research/phase-4.md, M13, D6).
 *
 * A header of its own, with nothing but the seed, because
 * tools/sameboy-compare seeds SameBoy with the same value from a file that
 * includes SameBoy's headers, whose GB_ names clash with include/gb/gb.h.
 *
 * On hardware WRAM, HRAM and OAM power on with garbage. gb-c fills them
 * with the pattern SameBoy draws for a DMG-B (Core/gb.c, reset_ram) from
 * its generator (Core/random.c, GB_random), started from this fixed seed so
 * that every power cycle is the same (D6). Any fixed value would do; 0 is
 * the one with nothing to explain. The bytes it gives are never all $00 or
 * $FF, which BullyGB's "Uninitialized RAM State" rejects (initram.asm).
 */
#ifndef GB_CORE_POWER_ON_H
#define GB_CORE_POWER_ON_H

#include <stdint.h>

#define GB_POWER_ON_SEED UINT64_C(0)

#endif /* GB_CORE_POWER_ON_H */
