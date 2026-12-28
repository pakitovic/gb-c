/*
 * printer-game-rom: the synthetic ROM that checks printer-game itself
 * (tests/cmake/printer_game.cmake; docs/research/phase-18.md, "Step 5 as
 * built").
 *
 *   printer-game-rom FILE
 *
 * Writes into FILE a ROM with 8 KiB of battery RAM that waits for A, unless
 * the RAM's byte $0123 is not $5A or its last one is not 0, when it stops for
 * good, and then turns its white screen black and prints two bands with a
 * feed before and one after (printer_rom.h).
 *
 * Exit status: 0; 2 for an error.
 */
#include "printer_rom.h"
#include "rom.h"

#include <stdio.h>
#include <string.h>

enum { INIT = 0x01, PRINT = 0x02, DATA = 0x04 };

#define BAND_BYTES 640u /* of a page (Pan Docs, "Game Boy Printer") */

/* Runs before printer_rom.c's program, in the room between its poll and its
 * steps. */
#define GATE 0x0240u

/* clang-format off */
static const uint8_t gate[] = {
    0x3E, 0x0A,       /* LD A,$0A */
    0xEA, 0x00, 0x00, /* LD ($0000),A: the RAM is there (Pan Docs, "MBC1") */
    0xFA, 0x23, 0xA1, /* LD A,($A123) */
    0xFE, 0x5A,       /* CP $5A */
    0x20, 0xFE,       /* JR NZ,itself */
    0xFA, 0xFF, 0xBF, /* LD A,($BFFF) */
    0xB7,             /* OR A */
    0x20, 0xFE,       /* JR NZ,itself */
    0x3E, 0x10,       /* LD A,$10 */
    0xE0, 0x00,       /* LDH (JOYP),A: the buttons */
    0xF0, 0x00,       /* wait: LDH A,(JOYP) */
    0x0F,             /* RRCA: A is low when pressed */
    0x38, 0xFB,       /* JR C,wait */
    0x3E, 0xFF,       /* LD A,$FF */
    0xE0, 0x47,       /* LDH (BGP),A: the screen turns black */
    0xC3, 0x50, 0x01, /* JP $0150 */
};
/* clang-format on */

static void make(uint8_t *rom)
{
    static const uint8_t margins[] = {1u, 0x11u, 0xE4u, 0x40u};
    static uint8_t bands[2u * BAND_BYTES];
    printer_rom p;
    unsigned i;

    for (i = 0; i < sizeof bands; i++)
        bands[i] = (uint8_t)(i * 7u >> 2);
    printer_rom_begin(&p, rom, 0);
    printer_rom_send(&p, INIT, 0u, NULL, 0u);
    printer_rom_send(&p, DATA, 0u, bands, BAND_BYTES);
    printer_rom_send(&p, DATA, 0u, bands + BAND_BYTES, BAND_BYTES);
    printer_rom_send(&p, DATA, 0u, NULL, 0u);
    printer_rom_send(&p, PRINT, 0u, margins, sizeof margins);
    memcpy(rom + GATE, gate, sizeof gate);
    rom[0x0102] = GATE & 0xFFu; /* the entry's JP */
    rom[0x0103] = GATE >> 8;
    rom[0x0147] = 0x03u; /* MBC1 with RAM and a battery */
    rom[0x0149] = 0x02u; /* 8 KiB */
    printer_rom_finish(&p);
}

int main(int argc, char **argv)
{
    static uint8_t rom[GBSC_ROM_SIZE];
    FILE *file;
    int ok;

    if (argc != 2) {
        fputs("usage: printer-game-rom FILE\n", stderr);
        return 2;
    }
    make(rom);
    file = fopen(argv[1], "wb");
    ok = file != NULL && fwrite(rom, 1, sizeof rom, file) == sizeof rom;
    if (file != NULL)
        ok = fclose(file) == 0 && ok;
    if (!ok)
        fprintf(stderr, "printer-game-rom: cannot write %s\n", argv[1]);
    return ok ? 0 : 2;
}
