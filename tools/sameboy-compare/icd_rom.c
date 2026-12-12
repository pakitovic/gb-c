/*
 * icd_rom.c - the synthetic ICD ROM. See icd_rom.h. SM83 opcodes from Pan
 * Docs ("CPU Instruction Set"); LCDC, LY and SCY from Pan Docs ("LCD
 * Control", "LCD Status", "Scrolling").
 *
 * icd-lcd-off: HRAM $FF80 counts the rounds. Each round waits for line
 * 145, so that a whole frame and its vertical reset pass, then for line 2,
 * jumps into a slide of 128 NOPs at $0300 so that 128 - ($FF80 & $7F) of
 * them run, turns the LCD off with LCDC = $11, and on again two NOPs later
 * with the boot ROM's $91. The picture is the boot ROM's logo, which SCY =
 * $40 brings to line 0, so a pixel out of place shows.
 *
 * icd-lcd-wait: the same rounds, but the LCD goes off first, in line 144
 * while bit 7 of $FF80 is clear and in line 2 while it is set, and it
 * stays off for 150 turns of a 28-clock loop and the slide's NOPs, about
 * ten lines, before it is turned on. The write that turns it on ends a
 * frame when more than ten lines' clocks have passed since the last one
 * (SameBoy memory.c:1519-1524), and the rounds cross that mark one
 * M-cycle at a time: from the frame line 143 ended in the first half,
 * from the one the write that turned the LCD off ended in the second.
 * The three NOPs after the LCD is turned on set the phase of the loops
 * that wait for a line, so that line 143 ends in the M-cycle of a JR's
 * IDU step, where SameBoy counts those clocks from (sm83_cpu.c:326-334).
 *
 * icd-lcd-wait-4: icd-lcd-wait with four NOPs for the phase, which puts
 * line 144's VBlank, the frame of the models that are not an SGB, in the
 * JR's IDU step.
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

#define WAIT_LOOP 0x0158u
#define WAIT_ON   (SLIDE + 0x80u)

/* clang-format off */
static const uint8_t wait_start[] = {
    0xF3,                   /* 0150 DI */
    0x3E, 0x40, 0xE0, 0x42, /* 0151 LD A,$40; LDH (SCY),A */
    0xAF, 0xE0, 0x80,       /* 0155 XOR A; LDH ($80),A */
    /* 0158, the loop */
    0xF0, 0x44, 0xFE, 0x91, /* LDH A,(LY); CP 145 */
    0x20, 0xFA,             /* JR NZ,-6 */
    0xF0, 0x80, 0x07,       /* LDH A,($80); RLCA */
    0x38, 0x08,             /* JR C,+8 */
    0xF0, 0x44, 0xFE, 0x90, /* LDH A,(LY); CP 144 */
    0x20, 0xFA, 0x18, 0x06, /* JR NZ,-6; JR +6 */
    0xF0, 0x44, 0xFE, 0x02, /* LDH A,(LY); CP 2 */
    0x20, 0xFA,             /* JR NZ,-6 */
    0x3E, 0x11, 0xE0, 0x40, /* LD A,$11; LDH (LCDC),A: the LCD off */
    0x01, 0x96, 0x00,       /* LD BC,150 */
    0x0B, 0x78, 0xB1,       /* DEC BC; LD A,B; OR C */
    0x20, 0xFB,             /* JR NZ,-5 */
    0xF0, 0x80, 0xE6, 0x7F, /* LDH A,($80); AND $7F */
    0x6F, 0x26, 0x03, 0xE9, /* LD L,A; LD H,$03; JP (HL) */
};

static const uint8_t wait_on[] = {
    0x3E, 0x91, 0xE0, 0x40, /* LD A,$91; LDH (LCDC),A: the LCD on */
};

/* After the phase's NOPs. */
static const uint8_t wait_next[] = {
    0xF0, 0x80, 0x3C,       /* LDH A,($80); INC A */
    0xE0, 0x80,             /* LDH ($80),A */
    0xC3, WAIT_LOOP & 0xFFu, WAIT_LOOP >> 8, /* JP the loop */
};
/* clang-format on */

int gbsc_make_icd_rom(uint8_t *rom, const char *name)
{
    static const uint8_t entry[] = {0x00, 0xC3, 0x50, 0x01}; /* JP $0150 */
    /* The NOPs that set the phase: 3 for an SGB's frame, 4 for a DMG's. */
    unsigned phase = strcmp(name, "icd-lcd-wait") == 0     ? 3u
                     : strcmp(name, "icd-lcd-wait-4") == 0 ? 4u
                                                           : 0u;
    int wait = phase != 0u;

    if (!wait && strcmp(name, "icd-lcd-off") != 0)
        return -1;
    memset(rom, 0x00, GBSC_ROM_SIZE); /* $00 is NOP: the slide */
    memcpy(rom + 0x0100u, entry, sizeof entry);
    if (wait) {
        memcpy(rom + 0x0150u, wait_start, sizeof wait_start);
        memcpy(rom + WAIT_ON, wait_on, sizeof wait_on);
        memcpy(rom + WAIT_ON + sizeof wait_on + phase, wait_next,
               sizeof wait_next);
    } else {
        memcpy(rom + 0x0150u, start, sizeof start);
        memcpy(rom + SLIDE + 0x80u, after_slide, sizeof after_slide);
    }
    gbsc_rom_finish(rom, "GB-C ICD");
    return 0;
}
