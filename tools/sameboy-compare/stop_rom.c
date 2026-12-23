/*
 * stop_rom.c - the synthetic STOP ROMs. See stop_rom.h. SM83 opcodes from
 * Pan Docs ("CPU Instruction Set"); JOYP, the timer, DMA and IF from Pan
 * Docs ("Joypad Input", "Timer and Divider Registers", "OAM DMA
 * Transfer", "Interrupts"). Designs from the PR #83 review.
 */
#include "stop_rom.h"

#include "rom.h"

#include <string.h>

static size_t emit(uint8_t *rom, size_t at, const uint8_t *bytes, size_t n)
{
    memcpy(rom + at, bytes, n);
    return at + n;
}

/* clang-format off */

/* LY, STAT, DIV, TIMA, IF and JOYP into B, C, D, E, H and L. */
static const uint8_t reads[] = {
    0xF0, 0x44, 0x47, /* LDH A,(LY); LD B,A */
    0xF0, 0x41, 0x4F, /* LDH A,(STAT); LD C,A */
    0xF0, 0x04, 0x57, /* LDH A,(DIV); LD D,A */
    0xF0, 0x05, 0x5F, /* LDH A,(TIMA); LD E,A */
    0xF0, 0x0F, 0x67, /* LDH A,(IF); LD H,A */
    0xF0, 0x00, 0x6F, /* LDH A,(JOYP); LD L,A */
};

/* --- stop-wake ------------------------------------------------------------
 *
 * Its script presses A at 20,001, 123,457 and 300,003 clocks and releases
 * it at 60,000 and 200,000. IE is clear, so no interrupt is taken and only
 * the line wakes the CPU (M7). Each case selects the buttons, sets the
 * timer to its fastest rate (TAC = 5) from TIMA = 0, enters STOP mode,
 * reads the registers after the wake, then waits for A's release before
 * the next case, since STOP with A held would halt instead (M5). */
static const uint8_t wake_start[] = {
    0xF3,                   /* DI */
    0x31, 0xFE, 0xDF,       /* LD SP,$DFFE */
    0xAF, 0xE0, 0xFF,       /* XOR A; LDH (IE),A */
    0xE0, 0x0F,             /* LDH (IF),A */
    0x3E, 0x10, 0xE0, 0x00, /* LD A,$10; LDH (JOYP),A: the buttons */
    0x3E, 0x05, 0xE0, 0x07, /* LD A,$05; LDH (TAC),A */
};

static const uint8_t wake_tima[] = {0xAF, 0xE0, 0x05}; /* XOR A; LDH (TIMA),A */

/* Polls JOYP until A, line 0, reads high again. */
static const uint8_t wait_release[] = {
    0xF0, 0x00, 0xE6, 0x01, /* LDH A,(JOYP); AND $01 */
    0x28, 0xFA,             /* JR Z,-6 */
};

static void make_wake_rom(uint8_t *rom)
{
    static const uint8_t stop[] = {0x10, 0x00};
    size_t at = 0x0150u;
    unsigned c;

    at = emit(rom, at, wake_start, sizeof wake_start);
    for (c = 0; c < 3u; c++) {
        at = emit(rom, at, wake_tima, sizeof wake_tima);
        if (c == 1u) {
            rom[at++] = 0xFB; /* EI; NOP: IME set before STOP */
            rom[at++] = 0x00;
        } else if (c == 2u) {
            rom[at++] = 0xFB; /* EI: IME set as STOP runs (ime_toggle) */
        }
        at = emit(rom, at, stop, sizeof stop);
        at = emit(rom, at, reads, sizeof reads);
        rom[at++] = 0xF3; /* DI */
        at = emit(rom, at, wait_release, sizeof wait_release);
    }
    rom[at++] = 0x18; /* JR -2: the comparison reaches its bound */
    rom[at] = 0xFE;
}

/* --- stop-halt-dma --------------------------------------------------------
 *
 * Its script holds A from clock 0. The LCD is turned off and $8000-$809F
 * filled with $5A, so the DMA reads VRAM, off the bus the CPU fetches
 * from, and OAM reads $5A once the transfer has ended ($FF while it runs).
 * IE selects the timer, IME stays clear. Each case writes DMA, runs one
 * NOP, and STOP, which with A held halts after its second byte (M5); the
 * timer, three steps from overflow at its fastest rate, wakes the CPU; then
 * n NOPs, $FE00 read into B and TIMA into E, for n from 144 to 163, one
 * at a time: around the end of the transfer, so one DMA step more or less
 * in STOP's HALT branch, leave_stop_mode's 4 clocks or the second byte's
 * M-cycle (SameBoy sm83_cpu.c:441-449), changes what $FE00 reads. */
static const uint8_t dma_start[] = {
    0xF3,                   /* DI */
    0x31, 0xFE, 0xDF,       /* LD SP,$DFFE */
    0xAF, 0xE0, 0x40,       /* XOR A; LDH (LCDC),A: the LCD off */
    0x21, 0x00, 0x80,       /* LD HL,$8000 */
    0x0E, 0xA0,             /* LD C,$A0 */
    0x3E, 0x5A,             /* LD A,$5A */
    0x22, 0x0D, 0x20, 0xFC, /* LD (HL+),A; DEC C; JR NZ,-4 */
    0x3E, 0x04, 0xE0, 0xFF, /* LD A,$04; LDH (IE),A: the timer */
    0x3E, 0x05, 0xE0, 0x07, /* LD A,$05; LDH (TAC),A */
};

static const uint8_t dma_case_start[] = {
    0x3E, 0xFD, 0xE0, 0x05, /* LD A,$FD; LDH (TIMA),A */
    0xAF, 0xE0, 0x0F,       /* XOR A; LDH (IF),A */
    0x3E, 0x80, 0xE0, 0x46, /* LD A,$80; LDH (DMA),A */
    0x00,                   /* NOP */
    0x10, 0x00,             /* STOP: halts, A held */
};

static const uint8_t dma_case_end[] = {
    0xFA, 0x00, 0xFE, 0x47, /* LD A,($FE00); LD B,A */
    0xF0, 0x05, 0x5F,       /* LDH A,(TIMA); LD E,A */
};

static void make_dma_rom(uint8_t *rom)
{
    size_t at = 0x0150u;
    unsigned n, i;

    at = emit(rom, at, dma_start, sizeof dma_start);
    for (n = 144; n < 164u; n++) {
        at = emit(rom, at, dma_case_start, sizeof dma_case_start);
        for (i = 0; i < n; i++)
            rom[at++] = 0x00; /* NOP */
        at = emit(rom, at, dma_case_end, sizeof dma_case_end);
    }
    rom[at++] = 0x18; /* JR -2 */
    rom[at] = 0xFE;
}

/* --- stop-frames ----------------------------------------------------------
 *
 * BGP $1B maps colour 0 to shade 3, and STOP is entered with the LCD on and
 * no input: SameBoy hands over frames of its DMG palette's entry 0, the
 * raw shade 0, which BGP does not reach (GB_display_vblank, display.c:
 * 221-232; GB_update_dmg_palette, :13-28; D9). */
static const uint8_t frames_code[] = {
    0xF3,                   /* DI */
    0x3E, 0x1B, 0xE0, 0x47, /* LD A,$1B; LDH (BGP),A */
    0x3E, 0x10, 0xE0, 0x00, /* LD A,$10; LDH (JOYP),A */
    0x10, 0x00,             /* STOP */
    0x18, 0xFE,             /* JR -2 */
};

/* --- stop-cgb-mode0, -mode2, -mode3 ---------------------------------------
 *
 * A CGB ROM (docs/research/phase-15.md, step 8): with the LCD off it
 * clears the map and its attributes, makes tile 1 colour 3 and puts the
 * 40 objects on it, one every 4 lines from line 0, X 80, so every line
 * has two; background palette 0 white, 7 red and
 * object palette 0 green. Then, over and over: about three frames awake,
 * wait for STAT to read the ROM's mode, STOP, wait for A's release.
 * Each wake of the script lands somewhere in a line, so the frames show
 * what the PPU drew in STOP mode and right after it: black where it could
 * not read the palettes, VRAM read as $FF (tile colour 3, palette 7)
 * where it fetched in STOP, and the object only where it could read OAM
 * (SameBoy enter_stop_mode, sm83_cpu.c:356-367). */
static const uint8_t cgb_setup[] = {
    0xF3,                   /* DI */
    0x31, 0xFE, 0xDF,       /* LD SP,$DFFE */
    0xAF, 0xE0, 0x40,       /* XOR A; LDH (LCDC),A: the LCD off */
    0x3E, 0x01, 0xE0, 0x4F, /* LD A,1; LDH (VBK),A */
    0xCD, 0x00, 0x02,       /* CALL $0200: clear the attributes */
    0xAF, 0xE0, 0x4F,       /* XOR A; LDH (VBK),A */
    0xCD, 0x00, 0x02,       /* CALL $0200: clear the map */
    0x21, 0x00, 0x80,       /* LD HL,$8000 */
    0x0E, 0x10,             /* LD C,16 */
    0xAF, 0x22, 0x0D,       /* XOR A; LD (HL+),A; DEC C */
    0x20, 0xFB,             /* JR NZ,-5: tile 0 colour 0 */
    0x0E, 0x10,             /* LD C,16 */
    0x3E, 0xFF, 0x22, 0x0D, /* LD A,$FF; LD (HL+),A; DEC C */
    0x20, 0xFA,             /* JR NZ,-6: tile 1 colour 3 */
    0x21, 0x00, 0xFE,       /* LD HL,$FE00 */
    0x3E, 0x10, 0x0E, 0x28, /* LD A,16; LD C,40 */
    0x22, 0x36, 0x58, 0x23, /* LD (HL+),A: Y; LD (HL),88: X, 80 */
    0x36, 0x01, 0x23,       /* INC HL; LD (HL),1: tile 1 */
    0x36, 0x00, 0x23,       /* INC HL; LD (HL),0: attributes; INC HL */
    0xC6, 0x04, 0x0D,       /* ADD A,4; DEC C */
    0x20, 0xF1,             /* JR NZ,-15: 40 objects, one each 4 lines */
    0x3E, 0x80, 0xE0, 0x68, /* LD A,$80; LDH (BCPS),A */
    0x0E, 0x04,             /* LD C,4 */
    0x3E, 0xFF, 0xE0, 0x69, /* LD A,$FF; LDH (BCPD),A */
    0x3E, 0x7F, 0xE0, 0x69, /* LD A,$7F; LDH (BCPD),A */
    0x0D, 0x20, 0xF5,       /* DEC C; JR NZ,-11: palette 0 white */
    0x3E, 0xB8, 0xE0, 0x68, /* LD A,$B8; LDH (BCPS),A */
    0x0E, 0x04,             /* LD C,4 */
    0x3E, 0x1F, 0xE0, 0x69, /* LD A,$1F; LDH (BCPD),A */
    0xAF, 0xE0, 0x69,       /* XOR A; LDH (BCPD),A */
    0x0D, 0x20, 0xF6,       /* DEC C; JR NZ,-10: palette 7 red */
    0x3E, 0x80, 0xE0, 0x6A, /* LD A,$80; LDH (OCPS),A */
    0x0E, 0x04,             /* LD C,4 */
    0x3E, 0xE0, 0xE0, 0x6B, /* LD A,$E0; LDH (OCPD),A */
    0x3E, 0x03, 0xE0, 0x6B, /* LD A,$03; LDH (OCPD),A */
    0x0D, 0x20, 0xF5,       /* DEC C; JR NZ,-11: object palette 0 green */
    0x3E, 0x10, 0xE0, 0x00, /* LD A,$10; LDH (JOYP),A: the buttons */
    0x3E, 0x93, 0xE0, 0x40, /* LD A,$93; LDH (LCDC),A: on, $8000, OBJ */
};

/* The loop; byte 13 is the mode, and the JP at its end goes back to it.
 * The wait comes first, so the first STOP is not in the frame the LCD
 * turned on in, which SameBoy does not show (display.c:211-218). */
static const uint8_t cgb_loop[] = {
    0x01, 0x00, 0x20,       /* LD BC,$2000 */
    0x0B, 0x78, 0xB1,       /* DEC BC; LD A,B; OR C */
    0x20, 0xFB,             /* JR NZ,-5: about three frames */
    0xF0, 0x41, 0xE6, 0x03, /* LDH A,(STAT); AND 3 */
    0xFE, 0x00, 0x20, 0xF8, /* CP mode; JR NZ,-8 */
    0x10, 0x00,             /* STOP */
    0xF0, 0x00, 0xE6, 0x01, /* LDH A,(JOYP); AND $01 */
    0x28, 0xFA,             /* JR Z,-6: until A is released */
};

/* At $0200: 1,024 zeros from $9800, in the bank VBK selects. */
static const uint8_t cgb_clear[] = {
    0x21, 0x00, 0x98,       /* LD HL,$9800 */
    0x01, 0x00, 0x04,       /* LD BC,$0400 */
    0xAF, 0x22, 0x0B,       /* XOR A; LD (HL+),A; DEC BC */
    0x78, 0xB1, 0x20, 0xF9, /* LD A,B; OR C; JR NZ,-7 */
    0xC9,                   /* RET */
};

static void make_cgb_rom(uint8_t *rom, uint8_t mode)
{
    size_t at = emit(rom, 0x0150u, cgb_setup, sizeof cgb_setup);
    size_t loop = at;

    at = emit(rom, at, cgb_loop, sizeof cgb_loop);
    rom[loop + 13u] = mode;
    rom[at++] = 0xC3; /* JP loop */
    rom[at++] = (uint8_t)(loop & 0xFFu);
    rom[at] = (uint8_t)(loop >> 8);
    emit(rom, 0x0200u, cgb_clear, sizeof cgb_clear);
    rom[0x0143u] = 0x80u; /* CGB mode */
}

/* --- lcd-repeat-cgb -------------------------------------------------------
 *
 * The same picture, with the LCD turned off and on once every two frames,
 * after a VBlank: colour 0 of palette 0 takes a new value first, so a
 * repeated picture is told from a new one and from a blank one, and a
 * slide of 512 NOPs entered one further each time moves the pause one
 * M-cycle at a time, 257 to 512 of them, across the point four lines into
 * VBlank from which a CGB no longer keeps its picture (display.c:211-218,
 * 2204-2212; docs/research/phase-15.md, step 21). */
#define SLIDE 0x1000u

static const uint8_t repeat_loop[] = {
    0x0E, 0x02,             /* LD C,2 */
    0xF0, 0x44, 0xFE, 0x8F, /* LDH A,(LY); CP 143 */
    0x20, 0xFA,             /* JR NZ,-6 */
    0xF0, 0x44, 0xFE, 0x90, /* LDH A,(LY); CP 144 */
    0x20, 0xFA,             /* JR NZ,-6 */
    0x0D, 0x20, 0xF1,       /* DEC C; JR NZ,-15: two VBlanks */
    0x3E, 0x80, 0xE0, 0x68, /* LD A,$80; LDH (BCPS),A */
    0x78, 0xE0, 0x69,       /* LD A,B; LDH (BCPD),A */
    0x68, 0x26, 0x10,       /* LD L,B; LD H,$10 */
    0x04, 0xE9,             /* INC B; JP HL: into the slide */
};

static const uint8_t repeat_end[] = {
    0xAF, 0xE0, 0x40,       /* XOR A; LDH (LCDC),A: off */
    0x3E, 0x93, 0xE0, 0x40, /* LD A,$93; LDH (LCDC),A: on */
};

static void make_repeat_rom(uint8_t *rom)
{
    size_t at = emit(rom, 0x0150u, cgb_setup, sizeof cgb_setup);
    size_t loop;

    rom[at++] = 0x06; /* LD B,0 */
    rom[at++] = 0x00;
    loop = at;
    emit(rom, at, repeat_loop, sizeof repeat_loop);
    at = emit(rom, SLIDE + 512u, repeat_end, sizeof repeat_end);
    rom[at++] = 0xC3; /* JP loop */
    rom[at++] = (uint8_t)(loop & 0xFFu);
    rom[at] = (uint8_t)(loop >> 8);
    emit(rom, 0x0200u, cgb_clear, sizeof cgb_clear);
    rom[0x0143u] = 0x80u; /* CGB mode */
}

/* clang-format on */

int gbsc_make_stop_rom(uint8_t *rom, const char *name)
{
    static const uint8_t entry[] = {0x00, 0xC3, 0x50, 0x01}; /* JP $0150 */

    static const char *const cgb[] = {"stop-cgb-mode0", "stop-cgb-mode2",
                                      "stop-cgb-mode3"};
    unsigned i;

    for (i = 0; i < 3u; i++) {
        if (strcmp(name, cgb[i]) == 0) {
            memset(rom, 0x00, GBSC_ROM_SIZE);
            memcpy(rom + 0x0100u, entry, sizeof entry);
            make_cgb_rom(rom, (uint8_t)(i == 0u ? 0u : i + 1u));
            gbsc_rom_finish(rom, "GB-C STOP CGB");
            return 0;
        }
    }
    if (strcmp(name, "lcd-repeat-cgb") == 0) {
        memset(rom, 0x00, GBSC_ROM_SIZE);
        memcpy(rom + 0x0100u, entry, sizeof entry);
        make_repeat_rom(rom);
        gbsc_rom_finish(rom, "GB-C LCD CGB");
        return 0;
    }
    if (strcmp(name, "stop-wake") != 0 && strcmp(name, "stop-halt-dma") != 0
        && strcmp(name, "stop-frames") != 0)
        return -1;
    memset(rom, 0x00, GBSC_ROM_SIZE);
    memcpy(rom + 0x0100u, entry, sizeof entry);
    if (strcmp(name, "stop-wake") == 0)
        make_wake_rom(rom);
    else if (strcmp(name, "stop-halt-dma") == 0)
        make_dma_rom(rom);
    else
        memcpy(rom + 0x0150u, frames_code, sizeof frames_code);
    gbsc_rom_finish(rom, "GB-C STOP");
    return 0;
}
