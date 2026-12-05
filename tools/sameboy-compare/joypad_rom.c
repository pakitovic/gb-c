/*
 * joypad_rom.c - the synthetic joypad interrupt ROM. See joypad_rom.h.
 * SM83 opcodes from Pan Docs ("CPU Instruction Set"); JOYP, IF and IE from
 * Pan Docs ("Joypad Input", "Interrupts").
 *
 * IE selects the joypad interrupt only, so no other source takes part, and
 * the LCD is turned off first, so no VBlank request lands in the IF values
 * read (which then do not depend on the boot ROM either).
 * Its script (tests/sameboy-compare/CMakeLists.txt):
 *
 *   ld-b-b:a:press ld-c-c:a:release
 *   100000:down:press 150000:down:release 200000:start:press
 *
 * 1. Running with IME set: A is pressed at the boundary after LD B,B,
 *    with both rows selected (the post-boot $CF), so IF is set during
 *    the next instruction, and the dispatch follows it (M4). The handler
 *    reads IF and JOYP into D and E and returns with IME clear. A is
 *    released after LD C,C.
 * 2. Halted with IME set, until Down is pressed at clock 100,000: the
 *    halted CPU sees it within the M-cycle it samples IF in.
 * 3. Halted with IME clear, through Down's release (no edge), until Start
 *    is pressed at 200,000: the CPU wakes without a dispatch and reads IF
 *    and JOYP.
 * 4. With Start held, JOYP selects the d-pad (Start leaves the lines), IF
 *    is cleared, and JOYP selects the buttons: the write alone pulls line
 *    3 low and sets IF (M2). JOYP is read only after a wait longer than
 *    SameBoy's selection switch delay (M3), which the comparison does not
 *    measure here.
 * Then a loop reads JOYP and IF for ever.
 */
#include "joypad_rom.h"

#include "rom.h"

#include <string.h>

static const char *const names[GBSC_JOYPAD_ROM_COUNT] = {"joypad-dispatch"};

/* clang-format off */
static const uint8_t code[] = {
    0x31, 0xFE, 0xDF,       /* LD SP,$DFFE */
    0xAF, 0xE0, 0x40,       /* XOR A; LDH (LCDC),A: the LCD off */
    0x3E, 0x10, 0xE0, 0xFF, /* LD A,$10; LDH (IE),A: joypad only */
    /* 1: running, IME set */
    0xAF, 0xE0, 0x0F,       /* XOR A; LDH (IF),A */
    0xFB, 0x00,             /* EI; NOP */
    0x40,                   /* LD B,B: A is pressed after it */
    0x00, 0x00, 0x00, 0x00, /* NOPs: the dispatch comes after the first */
    0xF3,                   /* DI */
    0x49, 0x00,             /* LD C,C: A is released after it; NOP */
    /* 2: halted, IME set */
    0xAF, 0xE0, 0x0F,       /* XOR A; LDH (IF),A */
    0xFB, 0x76, 0x00,       /* EI; HALT; NOP */
    /* 3: halted, IME clear */
    0xF3,                   /* DI */
    0xAF, 0xE0, 0x0F,       /* XOR A; LDH (IF),A */
    0x76, 0x00,             /* HALT; NOP */
    0xF0, 0x0F, 0x57,       /* LDH A,(IF); LD D,A */
    0xF0, 0x00, 0x5F,       /* LDH A,(JOYP); LD E,A */
    /* 4: a selection write exposes the held Start */
    0x3E, 0x20, 0xE0, 0x00, /* LD A,$20; LDH (JOYP),A: the d-pad */
    0x06, 0x20, 0x05, 0x20, 0xFD, /* LD B,32; DEC B; JR NZ,-3 */
    0xAF, 0xE0, 0x0F,       /* XOR A; LDH (IF),A */
    0x3E, 0x10, 0xE0, 0x00, /* LD A,$10; LDH (JOYP),A: the buttons */
    0xF0, 0x0F, 0x57,       /* LDH A,(IF); LD D,A */
    0x06, 0x20, 0x05, 0x20, 0xFD, /* LD B,32; DEC B; JR NZ,-3 */
    0xF0, 0x00, 0x5F,       /* LDH A,(JOYP); LD E,A */
    /* the loop */
    0xF0, 0x00, 0x5F,       /* LDH A,(JOYP); LD E,A */
    0xF0, 0x0F, 0x57,       /* LDH A,(IF); LD D,A */
    0x0C, 0x18, 0xF7,       /* INC C; JR -9 */
};

/* The joypad vector, $0060: LDH A,(IF); LD D,A; LDH A,(JOYP); LD E,A;
 * RET, which leaves IME clear. */
static const uint8_t handler[] = {
    0xF0, 0x0F, 0x57, 0xF0, 0x00, 0x5F, 0xC9,
};
/* clang-format on */

const char *gbsc_joypad_rom_name(unsigned i)
{
    return i < GBSC_JOYPAD_ROM_COUNT ? names[i] : NULL;
}

int gbsc_make_joypad_rom(uint8_t *rom, const char *name)
{
    static const uint8_t entry[] = {0x00, 0xC3, 0x50, 0x01}; /* JP $0150 */

    if (strcmp(name, names[0]) != 0)
        return -1;
    memset(rom, 0x00, GBSC_ROM_SIZE);
    memcpy(rom + 0x0060u, handler, sizeof handler);
    memcpy(rom + 0x0100u, entry, sizeof entry);
    memcpy(rom + 0x0150u, code, sizeof code);
    gbsc_rom_finish(rom, "GB-C JOYPAD");
    return 0;
}
