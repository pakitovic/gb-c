/*
 * stop_rom.h - synthetic ROMs for tools/sameboy-compare's comparisons of
 * STOP (docs/research/phase-6.md, M5-M7, D4, D5, D9, D11).
 *
 * 32 KiB, no mapper, generated and deterministic like rom.h's ROMs:
 *   - stop-wake: STOP mode with the LCD on and the timer at its fastest,
 *     with IME clear, with IME set, and with EI right before STOP, each
 *     woken by a press of the script; right after the wake LY, STAT, DIV,
 *     TIMA, IF and JOYP are read into registers, so the PPU frozen in STOP,
 *     the DIV reset and its hold, and the 8 wake clocks are compared at
 *     every instruction.
 *   - stop-halt-dma: an OAM DMA from VRAM, then STOP with A held, which
 *     halts; the timer wakes the CPU, and $FE00 is read n NOPs later for n
 *     around the end of the transfer, so how many DMA clocks STOP's HALT
 *     branch runs is compared.
 *   - stop-frames: STOP with the LCD on and BGP $1B, never woken, for the
 *     frame comparison: the frames handed over while stopped.
 *   - stop-cgb-mode0, -mode2 and -mode3: CGB ROMs that run STOP over and
 *     over as STAT reads that mode, each woken by the script, with a
 *     background and objects on every line, for the frame comparison
 *     of what a CGB's PPU draws in STOP mode and right after it
 *     (docs/research/phase-15.md, step 8).
 *   - lcd-repeat-cgb: not STOP, but the same picture with the LCD turned
 *     off and on after a VBlank, for the frame a CGB repeats
 *     (docs/research/phase-15.md, step 21).
 * Their scripts are in tests/sameboy-compare/CMakeLists.txt.
 */
#ifndef GBSC_STOP_ROM_H
#define GBSC_STOP_ROM_H

#include <stdint.h>

/* Writes the named STOP ROM into rom (GBSC_ROM_SIZE bytes). Returns 0, or
 * -1 for an unknown name. */
int gbsc_make_stop_rom(uint8_t *rom, const char *name);

#endif /* GBSC_STOP_ROM_H */
