/*
 * joypad_rom.h - a synthetic ROM for tools/sameboy-compare's instruction
 * comparison of the joypad interrupt (docs/research/phase-6.md, M2, M4,
 * D2).
 *
 * 32 KiB, no mapper, generated and deterministic like rom.h's ROMs. It
 * waits for presses from the comparison's input script, with the interrupt
 * let in after them and with IME clear, then exposes a held button with a
 * JOYP selection write, and reads IF and JOYP into registers after each:
 * which changes ask for the interrupt, and when a press reaches the lines,
 * is compared (joypad-dispatch); when it is asked for is not, since
 * SameBoy has no filter there (docs/research/phase-6.md, D16). A second ROM
 * holds two buttons and changes the JOYP selection, reading JOYP at every
 * M-cycle after each change (joypad-select, SameBoy's selection switch
 * delay, M3). Their scripts are in tests/sameboy-compare/CMakeLists.txt.
 * A third is the first with both rows selected by a write of its own
 * (joypad-dispatch-select), for the SGB models, whose boot ROM leaves
 * none selected (docs/research/phase-13.md, M4, "Step 4 as built").
 */
#ifndef GBSC_JOYPAD_ROM_H
#define GBSC_JOYPAD_ROM_H

#include <stdint.h>

/* The number of joypad ROMs, and the name of the i-th (i < the count),
 * which --synthetic takes. */
#define GBSC_JOYPAD_ROM_COUNT 3u
const char *gbsc_joypad_rom_name(unsigned i);

/* Writes the named joypad ROM into rom (GBSC_ROM_SIZE bytes). Returns 0,
 * or -1 for an unknown name. */
int gbsc_make_joypad_rom(uint8_t *rom, const char *name);

#endif /* GBSC_JOYPAD_ROM_H */
