/*
 * icd_rom.c - the synthetic ICD ROM. See icd_rom.h. SM83 opcodes from Pan
 * Docs ("CPU Instruction Set"); LCDC, LY and SCY from Pan Docs ("LCD
 * Control", "LCD Status", "Scrolling").
 *
 * HRAM $FF80 counts the rounds. Each round waits for line 145, so that a
 * whole frame and its vertical reset pass, then for line 2, jumps into a
 * slide of 128 NOPs at $0300 so that 128 - ($FF80 & $7F) of them run,
 * turns the LCD off with LCDC = $11, and on again two NOPs later with the
 * boot ROM's $91. The picture is the boot ROM's logo, which SCY = $40
 * brings to line 0, so a pixel out of place shows.
 */
#include "icd_rom.h"

#include "rom.h"

#include <string.h>

#define LOOP  0x0158u
#define SLIDE 0x0300u

/* clang-format off */
static const uint8_t start[] = {
    0xF3,                   /* 0150 DI */
    0x3E, 0x40, 0xE0, 0x42, /* 0151 LD A,$40; LDH (SCY),A */
    0xAF, 0xE0, 0x80,       /* 0155 XOR A; LDH ($80),A */
    /* 0158, the loop */
    0xF0, 0x44, 0xFE, 0x91, /* LDH A,(LY); CP 145 */
    0x20, 0xFA,             /* JR NZ,-6 */
    0xF0, 0x44, 0xFE, 0x02, /* LDH A,(LY); CP 2 */
    0x20, 0xFA,             /* JR NZ,-6 */
    0xF0, 0x80, 0xE6, 0x7F, /* LDH A,($80); AND $7F */
    0x6F, 0x26, 0x03, 0xE9, /* LD L,A; LD H,$03; JP (HL) */
};

static const uint8_t after_slide[] = {
    0x3E, 0x11, 0xE0, 0x40, /* LD A,$11; LDH (LCDC),A: the LCD off */
    0x00, 0x00,             /* NOP; NOP */
    0x3E, 0x91, 0xE0, 0x40, /* LD A,$91; LDH (LCDC),A: and on */
    0xF0, 0x80, 0x3C,       /* LDH A,($80); INC A */
    0xE0, 0x80,             /* LDH ($80),A */
    0xC3, LOOP & 0xFFu, LOOP >> 8, /* JP the loop */
};
/* clang-format on */

int gbsc_make_icd_rom(uint8_t *rom, const char *name)
{
    static const uint8_t entry[] = {0x00, 0xC3, 0x50, 0x01}; /* JP $0150 */

    if (strcmp(name, "icd-lcd-off") != 0)
        return -1;
    memset(rom, 0x00, GBSC_ROM_SIZE); /* $00 is NOP: the slide */
    memcpy(rom + 0x0100u, entry, sizeof entry);
    memcpy(rom + 0x0150u, start, sizeof start);
    memcpy(rom + SLIDE + 0x80u, after_slide, sizeof after_slide);
    gbsc_rom_finish(rom, "GB-C ICD");
    return 0;
}
