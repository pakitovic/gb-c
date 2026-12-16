/*
 * rom.h - synthetic test ROMs for tools/sameboy-compare
 * (docs/research/phase-1.md, "D5 refined for gate criteria 4 and 5").
 *
 * 32 KiB, no mapper: NOP; JP $0150 at the entry point, the logo, a minimal
 * header with a correct header checksum, and INC B; JR -3 at $0150, so that
 * every trace entry differs from the previous one. Generated, never
 * downloaded, and deterministic.
 */
#ifndef GBSC_ROM_H
#define GBSC_ROM_H

#include <stdint.h>

#define GBSC_ROM_SIZE 32768u

typedef enum gbsc_rom_kind {
    /* The header checksum at $014D is $00: the DMG boot ROM leaves H and C
     * clear (Pan Docs, "Power Up Sequence"). */
    GBSC_ROM_CHECKSUM_ZERO = 1,
    /* The header checksum is not $00: H and C are left set. */
    GBSC_ROM_CHECKSUM_NONZERO = 2,
    /* The non-zero checksum's ROM with the CGB flag ($0143) $80: a CGB
     * runs it in CGB mode (Pan Docs, "CGB flag"; phase-15.md, D9). */
    GBSC_ROM_CGB = 3
} gbsc_rom_kind;

/* Writes the ROM of the given kind into rom (GBSC_ROM_SIZE bytes). */
void gbsc_make_rom(uint8_t *rom, gbsc_rom_kind kind);

/* Writes the logo and the title name (at most 15 characters) into rom
 * (GBSC_ROM_SIZE bytes) and then the header and global checksums; every
 * other header byte is left as it is ($00: DMG, ROM only, 32 KiB, no RAM,
 * when rom was zeroed). For the other synthetic ROMs (ppu_rom.h). */
void gbsc_rom_finish(uint8_t *rom, const char *name);

/* The licensee ROMs (phase-15.md, "Step 5 as built"): the CGB boot ROM
 * compares the old licensee code ($014B) and the new one ($0144-$0145)
 * before it hands over, and the time those comparisons take moves DIV.
 * Each ROM reads DIV with LDH A,($04) back to back from $0150, 12 clocks
 * apart: 256 mod 12 is 4, so over three reads DIV's edge is found to
 * within 4 clocks. NAME is licensee-00 (old code $00), licensee-33zz,
 * licensee-3302 or licensee-3310 (old code $33, new code "ZZ", "02" or
 * "10"), with -cgb for the CGB flag $80. Writes the ROM into rom
 * (GBSC_ROM_SIZE bytes) and returns 0, or -1 if NAME is not one. */
int gbsc_make_licensee_rom(uint8_t *rom, const char *name);

#endif /* GBSC_ROM_H */
