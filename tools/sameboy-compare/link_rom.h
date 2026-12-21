/*
 * link_rom.h - synthetic ROM pairs for tools/sameboy-compare's comparison
 * of two consoles joined by a cable (docs/research/phase-14.md, M3, M4,
 * M6-M8, D10).
 *
 * 32 KiB, no mapper, generated and deterministic like rom.h's ROMs. A
 * pair is two ROMs, "<pair>-1" for the first console and "<pair>-2" for
 * the second. Both run the same code with other constants, in rounds
 * that take the same time on both: a round clears IF, writes SB and SC,
 * makes a first write a few hundred clocks later (the master's SC = $81
 * that starts its transfer) and a second one about 1,200 clocks after
 * it, in the middle of the byte, and goes on for longer than the byte
 * takes. Between the writes it reads SB, SC and IF into B, C and D again
 * and again, so the traces show every bit as it lands. The first console
 * is the master unless said.
 *
 *   link-basic      eight transfers to a slave armed with SC = $80, which
 *                   runs one NOP more each round, so the pulses meet its
 *                   instructions at every phase (M3, M4).
 *   link-dropped    the slave leaves SC bit 7 clear, with bit 0 clear and
 *                   set: its pulses are dropped and the master reads
 *                   zeros (M3).
 *   link-late       the slave arms in the middle of the byte: it takes
 *                   only the pulses that are left, and its transfer does
 *                   not end (M3).
 *   link-sb-master  the master writes SB in the middle of a bit: the bit
 *                   it latched when the bit started is the one that goes
 *                   out (M4).
 *   link-sb-slave   the slave writes SB in the middle of a bit: its bit
 *                   is read at the clock's edge (M4).
 *   link-sc-master  the master rewrites SC in the middle: $81 again, $80,
 *                   $01 and $00 (M7).
 *   link-sc-slave   the slave rewrites SC in the middle: $80 again, $00
 *                   and $81, which makes two masters of them (M7).
 *   link-masters    both start a transfer on their internal clocks: each
 *                   reads $FF (M6).
 *   link-slaves     both arm with SC = $80: nothing moves (M6).
 *   link-halt       the first console is the slave: it arms, enables the
 *                   serial interrupt with IME clear and halts until the
 *                   eighth pulse sets IF bit 3, as a game waits for its
 *                   byte; eight transfers. Halted, it needs no time of
 *                   its own, so it also suits two consoles whose boot
 *                   ROMs end at different times (an SGB2 and a DMG).
 *   link-stop-master  the master enters STOP mode in the middle of the
 *                   byte, which waits; its script wakes it with a press
 *                   of A, and the byte ends (M8).
 *   link-stop-slave the slave arms and enters STOP mode: it takes the
 *                   eight pulses stopped, and IF bit 3 does not wake it;
 *                   its script does, with a press of A (M8).
 *   link-battery    an MBC1 with RAM and a battery: each console sends
 *                   the first byte of its cartridge RAM, twice, so the
 *                   .sav each was given crosses the cable (--sav).
 *   link-clock      the same on an MBC3 with a clock, which --sav
 *                   refuses.
 * The CGB's pairs set the CGB flag and run in CGB mode on a CGB
 * (phase-15.md, M12, D14), the slave writing SC = $82 in some rounds,
 * which bit 1 does not change on the external clock:
 *   link-cgb-normal, link-cgb-ds-normal
 *                   link-basic's rounds on the normal clock, SC = $81, in
 *                   single speed and, after a switch, in double; the
 *                   master moves to the fast clock in the middle of its
 *                   seventh byte (SC = $83) and writes $82 in its eighth.
 *   link-cgb-fast, link-cgb-ds-fast
 *                   the same on the fast clock, SC = $83.
 *   link-cgb-mixed  the master in double speed, alternating the two
 *                   clocks, and a slave in single speed that halts until
 *                   its byte has come, as link-halt's.
 *   link-cgb-mixed-slave
 *                   the same with the master in single speed, after a
 *                   switch to double and back so that the slave, in
 *                   double speed, is armed first.
 *   link-cgb-compat no CGB flag: compatibility mode, where SC = $83 keeps
 *                   the normal clock.
 * The scripts are in tests/sameboy-compare/CMakeLists.txt.
 */
#ifndef GBSC_LINK_ROM_H
#define GBSC_LINK_ROM_H

#include <stdint.h>

/* Writes the named ROM, a pair's name with -1 or -2, into rom
 * (GBSC_ROM_SIZE bytes). Returns 0, or -1 for an unknown name. */
int gbsc_make_link_rom(uint8_t *rom, const char *name);

#endif /* GBSC_LINK_ROM_H */
