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
 *   2000:down:press 3000:down:release 4000:start:press
 *
 * gb-c asks for the interrupt up to four M-cycles after SameBoy, which
 * has no filter on the lines (docs/research/phase-6.md, D16), so the ROM
 * looks at IF, or lets the interrupt in, only once both have asked for
 * it: what is compared is which changes make a request, and the lines at
 * every instruction. When it is made is test_joypad.c's.
 *
 * 1. A is pressed at the boundary after LD B,B, with IME clear and both
 *    rows selected (the post-boot $CF). EI then lets the interrupt in.
 *    The handler reads IF and JOYP into D and E and returns with IME
 *    clear. A is released after LD C,C.
 * 2. JOYP is read until Down is pressed at clock 2,000, and EI lets that
 *    interrupt in too.
 * 3. JOYP is read until Down is released at 3,000, which asks for
 *    nothing: IF is read. Then until Start is pressed at 4,000, and IF
 *    and JOYP are read, with IME clear.
 * 4. With Start held, JOYP selects the d-pad (Start leaves the lines), IF
 *    is cleared, and JOYP selects the buttons: the write alone pulls line
 *    3 low and sets IF (M2). JOYP and IF are read only after a wait
 *    longer than SameBoy's selection switch delay (M3), which the
 *    comparison does not measure here.
 * Then a loop reads JOYP and IF for ever.
 */
#include "joypad_rom.h"

#include "rom.h"

#include <string.h>

static const char *const names[GBSC_JOYPAD_ROM_COUNT] = {
    "joypad-dispatch", "joypad-select", "joypad-dispatch-select"};

/* joypad-dispatch-select starts by selecting both rows, the $CF the DMG's
 * boot ROM leaves and the first ROM counts on: XOR A; LDH (JOYP),A. */
static const uint8_t select_both[] = {0xAF, 0xE0, 0x00};

/* clang-format off */
static const uint8_t code[] = {
    0x31, 0xFE, 0xDF,       /* LD SP,$DFFE */
    0xAF, 0xE0, 0x40,       /* XOR A; LDH (LCDC),A: the LCD off */
    0x3E, 0x10, 0xE0, 0xFF, /* LD A,$10; LDH (IE),A: joypad only */
    /* 1: a press */
    0xF3,                   /* DI */
    0xAF, 0xE0, 0x0F,       /* XOR A; LDH (IF),A */
    0x40,                   /* LD B,B: A is pressed after it */
    0x00, 0x00, 0x00, 0x00, /* NOPs: the request */
    0xFB, 0x00, 0x00,       /* EI; NOPs: the dispatch, after the first */
    0x49, 0x00, 0x00, 0x00, /* LD C,C: A is released after it; NOPs */
    /* 2: a press while JOYP is read */
    0xAF, 0xE0, 0x0F,       /* XOR A; LDH (IF),A */
    0xF0, 0x00, 0xE6, 0x0F, /* LDH A,(JOYP); AND $0F */
    0xFE, 0x0F, 0x28, 0xF8, /* CP $0F; JR Z,-8: until a line is low */
    0xFB, 0x00, 0x00,       /* EI; NOPs */
    /* 3: a release, then a press, IME clear */
    0xAF, 0xE0, 0x0F,       /* XOR A; LDH (IF),A */
    0xF0, 0x00, 0xE6, 0x0F, /* LDH A,(JOYP); AND $0F */
    0xFE, 0x0F, 0x20, 0xF8, /* CP $0F; JR NZ,-8: until none is */
    0xF0, 0x0F, 0x57,       /* LDH A,(IF); LD D,A */
    0xF0, 0x00, 0xE6, 0x0F, /* LDH A,(JOYP); AND $0F */
    0xFE, 0x0F, 0x28, 0xF8, /* CP $0F; JR Z,-8: until one is again */
    0xF0, 0x0F, 0x57,       /* LDH A,(IF); LD D,A */
    0xF0, 0x00, 0x5F,       /* LDH A,(JOYP); LD E,A */
    /* 4: a selection write exposes the held Start */
    0x3E, 0x20, 0xE0, 0x00, /* LD A,$20; LDH (JOYP),A: the d-pad */
    0x06, 0x20, 0x05, 0x20, 0xFD, /* LD B,32; DEC B; JR NZ,-3 */
    0xAF, 0xE0, 0x0F,       /* XOR A; LDH (IF),A */
    0x3E, 0x10, 0xE0, 0x00, /* LD A,$10; LDH (JOYP),A: the buttons */
    0x06, 0x20, 0x05, 0x20, 0xFD, /* LD B,32; DEC B; JR NZ,-3 */
    0xF0, 0x0F, 0x57,       /* LDH A,(IF); LD D,A */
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

/* --- joypad-select: the selection switch delay (phase-6.md, M3, D1) ------
 *
 * Its script holds A and Left, pressed after the first two LD B,B: Left
 * is line 1 of the d-pad row and A line 0 of the button row, so each of
 * the four selections reads its own nibble (d-pad $D, buttons $E, both
 * $C, none $F). Each case writes its first selection to JOYP and waits
 * 128 clocks, more than SameBoy's longest delay (24), so the rows have
 * settled; writes its second selection, and for a chained case
 * a third one 4 M-cycles later (LD A,D; LDH), or 2 (LD (HL),D), inside
 * the delay the second one started; then reads JOYP with LDH A,(C) every
 * 2 M-cycles for 32 M-cycles. Each case runs twice, the
 * second time with a NOP before the reads, so every M-cycle after the
 * write is read: when the rows switch and what bits 5-4 read are compared
 * at every instruction. IF is not read: gb-c's filter looks at whether any
 * line is low and SameBoy at each line (phase-6.md, D16), so of two rows
 * swapped with a button held in each, only SameBoy asks for the
 * interrupt (test_joypad.c, switch_swap_rows). The
 * twelve changes cover every row of M3's table; the chained ones a second
 * write that completes the pending switch, one that rewrites the pending
 * value, one equal to the rows wired during the delay, and a short switch
 * started while a longer one has more left, which keeps the longer
 * (memory.c:1597-1625). The last two cases change a button inside the
 * delay, where the switch landing and the buttons reaching the lines meet
 * (GB_joypad_run, joypad.c:212-251): the script presses and releases
 * Start, of the button row, while 00 -> 30 lets both rows go, then
 * releases and presses Left, of the d-pad row, while 00 -> 10 lets it go.
 */

/* clang-format off */
static const uint8_t select_start[] = {
    0x31, 0xFE, 0xDF,       /* LD SP,$DFFE */
    0xAF, 0xE0, 0x40,       /* XOR A; LDH (LCDC),A: the LCD off */
    0xE0, 0xFF,             /* LDH (IE),A: no interrupt is taken */
    0x0E, 0x00,             /* LD C,$00: LDH A,(C) reads JOYP */
    0x21, 0x00, 0xFF,       /* LD HL,$FF00: LD (HL),D writes it */
    0x40, 0x40, 0x00,       /* LD B,B; LD B,B: A, then Left; NOP */
};

/* {first, second, third, gap}: third 0xFF, no third write; gap 1, the
 * third write 2 M-cycles after the second, else 4; gap 2, no third write
 * but an LD B,B 2 M-cycles after the second, for the next input of the
 * script to land inside the delay. */
static const uint8_t select_cases[][4] = {
    {0x00, 0x10, 0xFF, 0}, {0x00, 0x20, 0xFF, 0}, {0x00, 0x30, 0xFF, 0},
    {0x10, 0x00, 0xFF, 0}, {0x10, 0x20, 0xFF, 0}, {0x10, 0x30, 0xFF, 0},
    {0x20, 0x00, 0xFF, 0}, {0x20, 0x10, 0xFF, 0}, {0x20, 0x30, 0xFF, 0},
    {0x30, 0x00, 0xFF, 0}, {0x30, 0x10, 0xFF, 0}, {0x30, 0x20, 0xFF, 0},
    {0x00, 0x30, 0x10, 0}, {0x00, 0x10, 0x20, 0}, {0x10, 0x20, 0x30, 0},
    {0x20, 0x30, 0x00, 0}, {0x00, 0x30, 0x30, 0}, {0x00, 0x30, 0x00, 0},
    {0x00, 0x10, 0x30, 1}, {0x20, 0x10, 0x30, 1}, {0x00, 0x20, 0x10, 1},
    {0x00, 0x30, 0xFF, 2}, {0x00, 0x10, 0xFF, 2},
};
/* clang-format on */

static size_t emit(uint8_t *rom, size_t at, const uint8_t *bytes, size_t n)
{
    memcpy(rom + at, bytes, n);
    return at + n;
}

static size_t emit_select_case(uint8_t *rom, size_t at, const uint8_t *c,
                               unsigned nops)
{
    /* clang-format off */
    const uint8_t first[] = {
        0x3E, c[0], 0xE0, 0x00,       /* LD A,first; LDH (JOYP),A */
        0x1E, 0x08, 0x1D, 0x20, 0xFD, /* LD E,8; DEC E; JR NZ,-3 */
        0x3E, c[1], 0x16, c[2],       /* LD A,second; LD D,third */
        0xE0, 0x00,                   /* LDH (JOYP),A */
    };
    const uint8_t third[] = {0x7A, 0xE0, 0x00}; /* LD A,D; LDH (JOYP),A */
    /* clang-format on */
    unsigned i;

    at = emit(rom, at, first, sizeof first);
    if (c[3] == 2u)
        rom[at++] = 0x40; /* LD B,B: the next input lands after it */
    else if (c[2] != 0xFFu && c[3])
        rom[at++] = 0x72; /* LD (HL),D */
    else if (c[2] != 0xFFu)
        at = emit(rom, at, third, sizeof third);
    for (i = 0; i < nops; i++)
        rom[at++] = 0x00; /* NOP */
    for (i = 0; i < 16u; i++)
        rom[at++] = 0xF2; /* LDH A,(C) */
    return at;
}

static void make_select_rom(uint8_t *rom)
{
    size_t at = 0x0150u;
    size_t i;
    unsigned nops;

    at = emit(rom, at, select_start, sizeof select_start);
    for (i = 0; i < sizeof select_cases / sizeof select_cases[0]; i++)
        for (nops = 0; nops < 2u; nops++)
            at = emit_select_case(rom, at, select_cases[i], nops);
    rom[at++] = 0x18; /* JR -2: the comparison reaches its bound */
    rom[at] = 0xFE;
}

int gbsc_make_joypad_rom(uint8_t *rom, const char *name)
{
    static const uint8_t entry[] = {0x00, 0xC3, 0x50, 0x01}; /* JP $0150 */

    if (strcmp(name, names[0]) != 0 && strcmp(name, names[1]) != 0
        && strcmp(name, names[2]) != 0)
        return -1;
    memset(rom, 0x00, GBSC_ROM_SIZE);
    memcpy(rom + 0x0100u, entry, sizeof entry);
    if (strcmp(name, names[1]) != 0) {
        size_t at = 0x0150u;

        memcpy(rom + 0x0060u, handler, sizeof handler);
        if (strcmp(name, names[2]) == 0)
            at = emit(rom, at, select_both, sizeof select_both);
        memcpy(rom + at, code, sizeof code);
    } else {
        make_select_rom(rom);
    }
    gbsc_rom_finish(rom, "GB-C JOYPAD");
    return 0;
}
