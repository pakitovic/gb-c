/*
 * apu_rom.h - synthetic ROMs for tools/sameboy-compare's audio comparisons
 * (docs/research/phase-8.md, D16, D21).
 *
 * 32 KiB, no mapper, generated and deterministic like rom.h's ROMs:
 *   - apu-pulse: the pulse channels and their envelope (M3, M6; D22,
 *     fourth step). CH2 is triggered with one NR22 value and written
 *     another after a delay, for every pair of a set of values and delays
 *     spread over the envelope's 64 Hz period, so the DMG NRx2 "zombie"
 *     writes (SameBoy nrx2_glitch(), Core/apu.c:555-569) meet armed,
 *     unarmed and locked envelopes; then CH1 and CH2 take NRx3, NRx4 and
 *     NRx1 writes and retriggers at every M-cycle of a duty step, so the
 *     period reload, the duty latch and the trigger delay are compared;
 *     CH2 is restarted after its length runs out, and NR22 is written
 *     across one 64 Hz period after pace 1 triggers, so some writes land
 *     while the envelope's step is armed (its countdown reload).
 * The comparison runs it for the frames tests/sameboy-compare/
 * CMakeLists.txt gives.
 */
#ifndef GBSC_APU_ROM_H
#define GBSC_APU_ROM_H

#include <stdint.h>

/* Writes the named APU ROM into rom (GBSC_ROM_SIZE bytes). Returns 0, or
 * -1 for an unknown name. */
int gbsc_make_apu_rom(uint8_t *rom, const char *name);

#endif /* GBSC_APU_ROM_H */
