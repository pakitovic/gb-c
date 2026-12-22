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
 *   - apu-wave: CH3 (M7; D22, sixth step). With reads every 1, 2 and 7
 *     APU cycles, at each of 24 M-cycles after a trigger: a retrigger
 *     (wave RAM's corruption, D16), a wave RAM read fed into NR32 and a
 *     write (the DMG window on wave RAM), NR30 off and on before a
 *     retrigger (the sample buffer NR30 leaves), and, after the length ran
 *     out with the DAC on, an NR33 write and a retrigger (the reads
 *     against the wave bus pulled high and the late read).
 *   - apu-noise: CH4 (M8; D22, seventh step). Retriggers 0-7 M-cycles
 *     after a trigger from both alignments of CH4's 2 MiHz clock; then,
 *     after a trigger, NR43 written at each of 16 M-cycles for every
 *     ordered pair of a set of values (the DMG NR43 write glitches,
 *     SameBoy nr43_write(), Core/apu.c:1441-1775, D16), followed by NR43
 *     $00 so the LFSR's state shows; NR42 written at each of 8 M-cycles
 *     for every pair of a set of values (the zombie writes, the DAC and
 *     its counter turned off), then a retrigger; retriggers at each of 24
 *     M-cycles with the DAC on and off; and length 1 with each trigger
 *     (the DMG delayed start, dmg_delayed_start).
 *   - apu-mix: what the mixer reads beside the levels (D13; D22, eighth
 *     step). With the four channels playing, NR51 and then NR50 written
 *     with each of their 256 values; each channel's DAC turned off and on
 *     and the channel retriggered; then the APU powered off with NR50
 *     and NR51 set, both written while it is off, and powered on again.
 *   - apu-stop: STOP with CH2 and CH4 playing (D22, tenth step; open
 *     question 5), entered once with IME clear and once with it set, each
 *     ended by a press from the test's input script, then CH2 retriggered
 *     and NR43 written: the APU stands still in STOP, and 4 clocks more
 *     after an IME-clear STOP, the DIV reset held.
 *   - apu-div: DIV written a little under and over one frame sequencer
 *     event apart (2,048 M-cycles in single speed, 4,096 in double), at
 *     every spacing in a window of 17 M-cycles, with CH2's envelope at
 *     pace 1: the event a write causes and, in double speed, the write
 *     that finds the envelope's step put off (docs/research/phase-15.md,
 *     "Step 14 as built").
 *   - apu-nrx4: CH1 and CH2 at three fast periods, NRx4 written with no
 *     trigger and the high bits 0 at each of 32 M-cycles after the
 *     trigger: the duty position the write leaves beside a duty step
 *     (docs/HACKS.md, H6).
 *   - apu-sweep: CH1's sweep, retriggered or with NR13 or NR10 written at
 *     each of 16 M-cycles after a trigger, for four NR10 values: the
 *     calculation and the hold a trigger starts, and two sweep steps.
 * A name but apu-stop takes a suffix: "-ds" switches to double speed
 * (KEY1 and STOP, with the header's CGB flag) before anything else, and
 * "-rt" switches to double speed and back, a round trip.
 * The comparison runs them for the frames tests/sameboy-compare/
 * CMakeLists.txt and cgb.cmake give.
 */
#ifndef GBSC_APU_ROM_H
#define GBSC_APU_ROM_H

#include <stdint.h>

/* Writes the named APU ROM into rom (GBSC_ROM_SIZE bytes). Returns 0, or
 * -1 for an unknown name. */
int gbsc_make_apu_rom(uint8_t *rom, const char *name);

#endif /* GBSC_APU_ROM_H */
