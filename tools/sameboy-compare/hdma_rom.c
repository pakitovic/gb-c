/*
 * hdma_rom.c - synthetic ROMs of the CGB's VRAM DMA. See hdma_rom.h.
 * SM83 opcodes from Pan Docs ("CPU Instruction Set"); HDMA1-HDMA5, the
 * timer, OAM DMA and STOP from Pan Docs ("LCD VRAM DMA Transfers", "Timer
 * and Divider Registers", "OAM DMA Transfer", "Using the STOP
 * Instruction").
 *
 * Setup, with the LCD off: WRAM $C000-$C1FF holds 3L + 1 of each address,
 * the source, so a block copied from 16 bytes further on differs in every
 * byte; LYC is the ROM's line with STAT's LYC interrupt, IME clear; the
 * timer runs at its fastest (TAC = 5); JOYP selects the buttons; the
 * map holds tile $90, colour 1 of palette 0, red, on every pixel, so a
 * fetch that reads anything else shows in a picture; the LCD is turned
 * on with the background alone (LCDC = $91), so the lines hold no
 * object.
 *
 * Every frame: HALT until the ROM's line starts (LY = LYC); HDMA1-HDMA4
 * are written, the source $C000 + 16 * (d % 16) and the destination
 * $8800; then, d M-cycles later (a loop of 4 M-cycles per step, then 0-3
 * NOPs), the body runs, with HDMA5's value in D. d is the frame number
 * modulo 128, more than the 114 M-cycles of a line. After the body the
 * ROM waits for line 144, stops an HBlank transfer still armed, and
 * reads back $8800-$882F in both banks with LD A,(HL+), which the
 * comparison sees in A. The bodies:
 *   - hdma-gdma: line 144; a general transfer of 3 blocks, then HDMA5
 *     read. In VBlank the PPU reads nothing, so every byte lands.
 *   - hdma-gdma-line: line 62; the same transfer, across the OAM scan,
 *     mode 3 and HBlank, then HDMA5, LY, STAT and DIV read: the time it
 *     holds the CPU. Nothing is read back: the bytes written in mode 3
 *     are where gb-c differs from SameBoy's CGB-E (dma.c, ppu_has_bus).
 *   - hdma-hblank: line 62; an HBlank transfer of 3 blocks, then HDMA5
 *     read 70 times, every 2 M-cycles: where each block starts.
 *   - hdma-halt, -halt-ime: line 62; an HBlank transfer of 4 blocks, then
 *     HALT three times, woken by the timer 108, 64 and 24 M-cycles
 *     later (IE = timer), with HDMA5 and LY read after each; -ime with
 *     EI before each HALT, so the wake dispatches to $0050. Nothing is
 *     read back here either: a block that an HBlank starts as HALT's
 *     own M-cycle runs waits for the wake, which can come in mode 3.
 *   - hdma-irq: line 62; IME set and the timer 64 M-cycles from its
 *     interrupt, an HBlank transfer of 4 blocks, then HDMA5 read 70
 *     times: the block a dispatch starts in mode 0 with a CPU that was
 *     never asleep since the frame's HALT, in mode 2.
 *   - hdma-lcd-off: line 62; an HBlank transfer of 4 blocks, then the
 *     LCD turned off and HDMA5 read twice. The bytes are read back with
 *     the LCD off, which is then turned on again.
 *   - hdma-stop: line 62; an HBlank transfer of 4 blocks, then STOP
 *     (IE = 0), woken by A in the comparison's script, and HDMA5 read
 *     six times and LY once.
 *   - hdma-dma: line 144; an OAM DMA from $C100 is started before the
 *     delay, so the general transfer of 3 blocks starts on each of its
 *     first 128 M-cycles; after it ends, OAM is read back too.
 *   - hdma-dma-vram: the same with the OAM DMA from $8000, the block the
 *     transfer writes, so each byte the OAM DMA copies afterwards is one
 *     the transfer has or has not yet written.
 *
 * Step 14, "-ds": each of them in double speed (KEY1 and STOP in the
 * setup, with the LCD off and IE clear), where a transfer's byte takes 4
 * T-cycles of the CPU's clock and every byte of a general transfer goes
 * to OAM too while an OAM DMA runs (SameBoy, memory.c:1919-1983). d is
 * the frame number modulo 256, more than a line's 228 M-cycles, the
 * reads of HDMA5 are 140 and the timer's reloads are set for the same
 * wakes, in M-cycles twice as many.
 */
#include "hdma_rom.h"

#include "rom.h"

#include <stdlib.h>
#include <string.h>

enum body {
    BODY_GDMA,
    BODY_GDMA_LINE,
    BODY_HBLANK,
    BODY_HALT,
    BODY_HALT_IME,
    BODY_IRQ,
    BODY_LCD_OFF,
    BODY_STOP,
    BODY_DMA,
    BODY_DMA_VRAM
};

typedef struct hdma_rom {
    const char *name;
    enum body body;
    uint8_t line;
    uint8_t hdma5;
    uint8_t ie; /* IE while the body runs */
    uint8_t ds; /* double speed from the setup on */
} hdma_rom;

static const hdma_rom roms[GBSC_HDMA_ROM_COUNT] = {
    {"hdma-gdma", BODY_GDMA, 144u, 0x02u, 0x02u, 0u},
    {"hdma-gdma-line", BODY_GDMA_LINE, 62u, 0x02u, 0x02u, 0u},
    {"hdma-hblank", BODY_HBLANK, 62u, 0x82u, 0x02u, 0u},
    {"hdma-halt", BODY_HALT, 62u, 0x83u, 0x04u, 0u},
    {"hdma-halt-ime", BODY_HALT_IME, 62u, 0x83u, 0x04u, 0u},
    {"hdma-irq", BODY_IRQ, 62u, 0x83u, 0x04u, 0u},
    {"hdma-lcd-off", BODY_LCD_OFF, 62u, 0x83u, 0x02u, 0u},
    {"hdma-stop", BODY_STOP, 62u, 0x83u, 0x00u, 0u},
    {"hdma-dma", BODY_DMA, 144u, 0x02u, 0x02u, 0u},
    {"hdma-dma-vram", BODY_DMA_VRAM, 144u, 0x02u, 0x02u, 0u},
    {"hdma-gdma-ds", BODY_GDMA, 144u, 0x02u, 0x02u, 1u},
    {"hdma-gdma-line-ds", BODY_GDMA_LINE, 62u, 0x02u, 0x02u, 1u},
    {"hdma-hblank-ds", BODY_HBLANK, 62u, 0x82u, 0x02u, 1u},
    {"hdma-halt-ds", BODY_HALT, 62u, 0x83u, 0x04u, 1u},
    {"hdma-halt-ime-ds", BODY_HALT_IME, 62u, 0x83u, 0x04u, 1u},
    {"hdma-irq-ds", BODY_IRQ, 62u, 0x83u, 0x04u, 1u},
    {"hdma-lcd-off-ds", BODY_LCD_OFF, 62u, 0x83u, 0x02u, 1u},
    {"hdma-stop-ds", BODY_STOP, 62u, 0x83u, 0x00u, 1u},
    {"hdma-dma-ds", BODY_DMA, 144u, 0x02u, 0x02u, 1u},
    {"hdma-dma-vram-ds", BODY_DMA_VRAM, 144u, 0x02u, 0x02u, 1u},
};

#define ROUTINE  0x0700u
#define SLED_END 0x0708u
#define READ     0x0600u /* reads $8800-$882F back */
#define READ_OAM 0x0640u /* reads OAM back */
#define VARS     0xD000u /* d */
#define READS    70u

typedef struct as {
    uint8_t *rom;
    unsigned pc;
} as;

static void db(as *a, uint8_t byte)
{
    a->rom[a->pc++] = byte;
}

static void db2(as *a, uint8_t b0, uint8_t b1)
{
    db(a, b0);
    db(a, b1);
}

static void db16(as *a, uint8_t op, unsigned value)
{
    db(a, op);
    db2(a, (uint8_t)(value & 0xFFu), (uint8_t)(value >> 8));
}

/* LD A,value; LDH (reg),A */
static void ldh_write(as *a, uint8_t reg, uint8_t value)
{
    db2(a, 0x3Eu, value);
    db2(a, 0xE0u, reg);
}

/* XOR A; LDH (IF),A; HALT; NOP, with IE = STAT and LYC = line. */
static void halt_until(as *a, uint8_t line)
{
    ldh_write(a, 0xFFu, 0x02u);
    ldh_write(a, 0x45u, line);
    db(a, 0xAFu);
    db2(a, 0xE0u, 0x0Fu);
    db2(a, 0x76u, 0x00u);
}

static void repeat(as *a, uint8_t op, unsigned n)
{
    while (n-- != 0u)
        db(a, op);
}

/* The routine: the delay, then the body. On entry: B the delay loop's
 * count, HL the sled entry, D HDMA5's value, C $55. */
static void make_routine(as *a, const hdma_rom *r)
{
    static const uint8_t timas[3] = {0xE5u, 0xF0u, 0xFAu};
    static const uint8_t ds_timas[3] = {0xCAu, 0xE0u, 0xF4u};
    unsigned reads = r->ds != 0u ? 2u * READS : READS;
    unsigned i;

    a->pc = ROUTINE;
    db(a, 0x78u);         /* LD A,B */
    db(a, 0x3Du);         /* DEC A */
    db2(a, 0x20u, 0xFDu); /* JR NZ,-3 */
    db(a, 0xE9u);         /* JP HL */
    repeat(a, 0x00u, 3u); /* the sled */
    if (a->pc != SLED_END)
        abort();
    if (r->body == BODY_IRQ) {
        ldh_write(a, 0x05u, r->ds != 0u ? 0xE0u : 0xF0u); /* TIMA */
        db(a, 0xAFu);
        db2(a, 0xE0u, 0x0Fu); /* IF = 0 */
        db(a, 0xFBu);         /* EI */
    }
    db(a, 0x7Au); /* LD A,D */
    db(a, 0xE2u); /* LDH (C),A: HDMA5 */
    switch (r->body) {
    case BODY_GDMA:
        db(a, 0xF2u); /* LDH A,(C) */
        break;
    case BODY_DMA:
    case BODY_DMA_VRAM:
        db(a, 0xF2u);
        db2(a, 0x3Eu, 0x32u); /* LD A,50; DEC A; JR NZ,-3: the DMA ends */
        db(a, 0x3Du);
        db2(a, 0x20u, 0xFDu);
        break;
    case BODY_GDMA_LINE:
        db(a, 0xF2u);
        db2(a, 0xF0u, 0x44u); /* LDH A,(LY) */
        db(a, 0x47u);         /* LD B,A */
        db2(a, 0xF0u, 0x41u); /* LDH A,(STAT) */
        db(a, 0x5Fu);         /* LD E,A */
        db2(a, 0xF0u, 0x04u); /* LDH A,(DIV) */
        break;
    case BODY_HBLANK:
        repeat(a, 0xF2u, reads);
        break;
    case BODY_IRQ:
        repeat(a, 0xF2u, reads);
        db(a, 0xF3u); /* DI */
        break;
    case BODY_HALT:
    case BODY_HALT_IME:
        for (i = 0; i < 3u; i++) {
            ldh_write(a, 0x05u, r->ds != 0u ? ds_timas[i] : timas[i]);
            db(a, 0xAFu);
            db2(a, 0xE0u, 0x0Fu); /* IF = 0 */
            if (r->body == BODY_HALT_IME)
                db(a, 0xFBu);     /* EI */
            db2(a, 0x76u, 0x00u); /* HALT; NOP */
            db(a, 0xF2u);         /* LDH A,(C) */
            db2(a, 0xF0u, 0x44u); /* LDH A,(LY) */
        }
        break;
    case BODY_LCD_OFF:
        ldh_write(a, 0x40u, 0x11u); /* LCDC: off */
        db2(a, 0xF2u, 0xF2u);
        break;
    case BODY_STOP:
        db2(a, 0x10u, 0x00u); /* STOP */
        repeat(a, 0xF2u, 6u);
        db2(a, 0xF0u, 0x44u); /* LDH A,(LY) */
        /* LDH A,(JOYP); AND 1; JR Z,-6: until A is released */
        db2(a, 0xF0u, 0x00u);
        db2(a, 0xE6u, 0x01u);
        db2(a, 0x28u, 0xFAu);
        break;
    }
    db(a, 0xC9u); /* RET */
}

static void make(as *a, const hdma_rom *r)
{
    unsigned loop;

    make_routine(a, r);
    a->pc = READ;
    db16(a, 0x21u, 0x8800u); /* LD HL,$8800 */
    repeat(a, 0x2Au, 48u);   /* LD A,(HL+) */
    db(a, 0xC9u);
    a->pc = READ_OAM;
    db16(a, 0x21u, 0xFE00u);
    repeat(a, 0x2Au, 160u);
    db(a, 0xC9u);

    a->pc = 0x0150u;
    db(a, 0xF3u);            /* DI */
    db16(a, 0x31u, 0xFFFEu); /* LD SP,$FFFE */
    db2(a, 0xF0u, 0x44u);    /* LDH A,(LY) */
    db2(a, 0xFEu, 0x90u);    /* CP 144 */
    db2(a, 0x20u, 0xFAu);    /* JR NZ,-6 */
    db(a, 0xAFu);            /* XOR A */
    db2(a, 0xE0u, 0x40u);    /* LDH (LCDC),A: the LCD off */
    /* WRAM: 3L + 1. LD HL,$C000; LD A,L; ADD A,A; ADD A,L; INC A;
     * LD (HL+),A; LD A,H; CP $C2; JR NZ,-10. */
    db16(a, 0x21u, 0xC000u);
    db(a, 0x7Du);
    db(a, 0x87u);
    db(a, 0x85u);
    db(a, 0x3Cu);
    db(a, 0x22u);
    db(a, 0x7Cu);
    db2(a, 0xFEu, 0xC2u);
    db2(a, 0x20u, 0xF6u);
    /* Tile $90, colour 1: LD HL,$8900; LD B,8; LD A,$FF; LD (HL+),A;
     * XOR A; LD (HL+),A; DEC B; JR NZ,-8. */
    db16(a, 0x21u, 0x8900u);
    db2(a, 0x06u, 0x08u);
    db2(a, 0x3Eu, 0xFFu);
    db(a, 0x22u);
    db(a, 0xAFu);
    db(a, 0x22u);
    db(a, 0x05u);
    db2(a, 0x20u, 0xF8u);
    /* The map: LD HL,$9800; LD A,$90; LD (HL+),A; LD A,H; CP $9C;
     * JR NZ,-8. */
    db16(a, 0x21u, 0x9800u);
    db2(a, 0x3Eu, 0x90u);
    db(a, 0x22u);
    db(a, 0x7Cu);
    db2(a, 0xFEu, 0x9Cu);
    db2(a, 0x20u, 0xF8u);
    ldh_write(a, 0x68u, 0x82u); /* BCPS: palette 0, colour 1 */
    ldh_write(a, 0x69u, 0x1Fu); /* BCPD: red */
    ldh_write(a, 0x69u, 0x00u);
    ldh_write(a, 0x41u, 0x40u); /* STAT: the LYC interrupt */
    ldh_write(a, 0x07u, 0x05u); /* TAC */
    ldh_write(a, 0x00u, 0x10u); /* JOYP: the buttons */
    db(a, 0xAFu);               /* XOR A */
    db16(a, 0xEAu, VARS);       /* d = 0 */
    if (r->ds != 0u) {
        db2(a, 0xE0u, 0xFFu);       /* IE = 0 */
        db2(a, 0xE0u, 0x0Fu);       /* IF = 0 */
        ldh_write(a, 0x4Du, 0x01u); /* KEY1 and STOP: double speed */
        db2(a, 0x10u, 0x00u);
    }
    ldh_write(a, 0x40u, 0x91u); /* LCDC: on */

    loop = a->pc;
    halt_until(a, r->line);
    ldh_write(a, 0x51u, 0xC0u); /* HDMA1 */
    db16(a, 0xFAu, VARS);       /* LD A,(d) */
    db2(a, 0xCBu, 0x37u);       /* SWAP A */
    db2(a, 0xE6u, 0xF0u);       /* AND $F0 */
    db2(a, 0xE0u, 0x52u);       /* HDMA2 */
    ldh_write(a, 0x53u, 0x88u); /* HDMA3 */
    ldh_write(a, 0x54u, 0x00u); /* HDMA4 */
    /* The delay: B = (d >> 2) + 1 and HL = SLED_END - (d & 3). */
    db16(a, 0xFAu, VARS); /* LD A,(d) */
    db(a, 0x4Fu);         /* LD C,A */
    db2(a, 0xE6u, 0x03u); /* AND 3 */
    db(a, 0x5Fu);         /* LD E,A */
    db2(a, 0x3Eu, (uint8_t)(SLED_END & 0xFFu));
    db(a, 0x93u);                            /* SUB E */
    db(a, 0x6Fu);                            /* LD L,A */
    db2(a, 0x26u, (uint8_t)(SLED_END >> 8)); /* LD H,page */
    db(a, 0x79u);                            /* LD A,C */
    db2(a, 0xCBu, 0x3Fu);                    /* SRL A */
    db2(a, 0xCBu, 0x3Fu);                    /* SRL A */
    db(a, 0x3Cu);                            /* INC A */
    db(a, 0x47u);                            /* LD B,A */
    db2(a, 0x16u, r->hdma5);                 /* LD D,HDMA5 */
    db2(a, 0x0Eu, 0x55u);                    /* LD C,$55 */
    ldh_write(a, 0xFFu, r->ie);              /* IE */
    db(a, 0xAFu);
    db2(a, 0xE0u, 0x0Fu); /* IF = 0 */
    if (r->body == BODY_DMA)
        ldh_write(a, 0x46u, 0xC1u); /* DMA from $C100 */
    if (r->body == BODY_DMA_VRAM)
        ldh_write(a, 0x46u, 0x80u); /* DMA from $8000 */
    db16(a, 0xCDu, ROUTINE);        /* CALL routine */

    if (r->line != 144u && r->body != BODY_LCD_OFF)
        halt_until(a, 144u);
    /* An HBlank transfer still armed is stopped: LDH A,(C); RLCA;
     * JR C,+2; XOR A; LDH (C),A. */
    db2(a, 0x0Eu, 0x55u);
    db(a, 0xF2u);
    db(a, 0x07u);
    db2(a, 0x38u, 0x02u);
    db(a, 0xAFu);
    db(a, 0xE2u);
    if (r->body != BODY_GDMA_LINE && r->body != BODY_HALT
        && r->body != BODY_HALT_IME) {
        db16(a, 0xCDu, READ);
        ldh_write(a, 0x4Fu, 0x01u); /* VBK */
        db16(a, 0xCDu, READ);
        ldh_write(a, 0x4Fu, 0x00u);
    }
    if (r->body == BODY_DMA || r->body == BODY_DMA_VRAM)
        db16(a, 0xCDu, READ_OAM);
    if (r->body == BODY_LCD_OFF)
        ldh_write(a, 0x40u, 0x91u); /* LCDC: on */
    /* d = (d + 1) modulo the delays, 128 or 256 */
    db16(a, 0x21u, VARS);                       /* LD HL,d */
    db(a, 0x7Eu);                               /* LD A,(HL) */
    db(a, 0x3Cu);                               /* INC A */
    db2(a, 0xE6u, r->ds != 0u ? 0xFFu : 0x7Fu); /* modulo the delays */
    db(a, 0x77u);                               /* LD (HL),A */
    db16(a, 0xC3u, loop);
    if (a->pc > READ)
        abort();
}

const char *gbsc_hdma_rom_name(unsigned i)
{
    return i < GBSC_HDMA_ROM_COUNT ? roms[i].name : NULL;
}

int gbsc_make_hdma_rom(uint8_t *rom, const char *name)
{
    unsigned i;
    as a;

    for (i = 0; i < GBSC_HDMA_ROM_COUNT; i++)
        if (strcmp(roms[i].name, name) == 0)
            break;
    if (i == GBSC_HDMA_ROM_COUNT)
        return -1;
    memset(rom, 0x00, GBSC_ROM_SIZE);
    a.rom = rom;
    make(&a, &roms[i]);
    a.pc = 0x0048u; /* the STAT and timer vectors: RET, IME left clear */
    db(&a, 0xC9u);
    a.pc = 0x0050u;
    db(&a, 0xC9u);
    a.pc = 0x0100u; /* entry point: NOP; JP $0150 */
    db(&a, 0x00u);
    db16(&a, 0xC3u, 0x0150u);
    rom[0x0143u] = 0x80u; /* CGB mode */
    gbsc_rom_finish(rom, "GB-C HDMA");
    return 0;
}
