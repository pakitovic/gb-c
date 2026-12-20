/*
 * speed_rom.c - synthetic ROMs of the CGB's speed switch. See
 * speed_rom.h. SM83 opcodes from Pan Docs ("CPU Instruction Set"); KEY1,
 * STOP, the timer, OAM DMA and HDMA1-HDMA5 from Pan Docs ("FF4D -
 * KEY1/SPD", "Using the STOP Instruction", "Timer and Divider
 * Registers", "OAM DMA Transfer", "LCD VRAM DMA Transfers").
 *
 * Setup, with the LCD off: WRAM $C100-$C1FF holds L | $C0 of each
 * address, a source no two bytes of which are equal next to each other
 * and that puts no object on a line once it is in OAM: with objects on
 * the line and no HBlank interrupt asked for, SameBoy takes mode 3 for
 * 300 dots when nothing makes it catch up sooner (mode3_batching_length,
 * display.c:1471-1505), which an OAM read 300 dots in would see;
 * STAT has the LYC interrupt, IME clear; the timer runs at its fastest
 * (TAC = 5); JOYP selects the buttons, none held; the LCD is turned on
 * with the background alone (LCDC = $91).
 *
 * Every frame: HALT until line 62 starts (LY = LYC); then, d M-cycles
 * later (a loop of 4 M-cycles per step, then 0-3 NOPs), the body runs.
 * d counts the frames modulo 255: more than the 114 M-cycles of a line
 * in single speed and the 228 in double speed, and odd, so that each
 * delay meets both directions of the switch. After the body the ROM
 * waits for line 144. The bodies, each starting with KEY1 = 1 and
 * ending with KEY1, DIV, TIMA, LY and STAT read eight times over:
 *   - speed-switch: IE = 0 and IF = 0, then STOP: the switch with its
 *     pause, which nothing cuts short.
 *   - speed-switch-irq: IE = IF = timer, IME clear: STOP is one byte
 *     long, the NOP after it runs, and there is no pause.
 *   - speed-switch-ime: the same with EI right before STOP, so the
 *     request is dispatched as STOP ends, to $0050.
 *   - speed-switch-wake: IE = timer, IF = 0 and TIMA = $F0: STOP resets
 *     DIV, and the timer's request ends the pause 16 increments later.
 *   - speed-switch-lcd-off: the LCD is turned off first and on again
 *     after the reads; LY and STAT then read an LCD just turned on.
 *   - speed-dma: an OAM DMA from $C100 is started right before STOP, so
 *     the pause freezes it; after the reads a second one runs at the
 *     new speed, and OAM is read back after each.
 *   - speed-dma-irq: the same transfer with IE = IF = timer, so nothing
 *     pauses it: OAM is read back at once, 160 reads that find where
 *     the transfer ends after the T-cycles the switch holds the PPU for.
 *   - speed-gdma: after the switch a general transfer of 2 blocks from
 *     $C100 to $8800, then HDMA5 and the five registers: the time it
 *     holds the CPU at each speed.
 *
 * The line ROMs ("ds-") switch to double speed once, in the setup with
 * the LCD off, and their bodies switch nothing: they write a register
 * the PPU reads at every M-cycle of lines 62 and 63, 2 dots apart, and
 * read IF and STAT back (docs/research/phase-15.md, step 13):
 *   - ds-stat-write: STAT = $08, $20, $10, $40, $00 and $28 in turn,
 *     twice over, IF read and cleared after each: the T-cycle a write
 *     keeps the old bit 3 for, and the line as each write sees it.
 *   - ds-if-write: every select of STAT set, then IF = 0 and IF read 40
 *     times: the request a write to IF meets a T-cycle in.
 *   - ds-lyc-write: LYC = 62 and 63 in turn, STAT and IF read after
 *     each: the comparator as a write at the M-cycle's start moves it.
 */
#include "speed_rom.h"

#include "rom.h"

#include <stdlib.h>
#include <string.h>

enum body {
    BODY_SWITCH,
    BODY_IRQ,
    BODY_IME,
    BODY_WAKE,
    BODY_LCD_OFF,
    BODY_DMA,
    BODY_DMA_IRQ,
    BODY_GDMA,
    BODY_STAT_WRITE,
    BODY_IF_WRITE,
    BODY_LYC_WRITE
};

typedef struct speed_rom {
    const char *name;
    enum body body;
    uint8_t ie; /* IE while the body runs */
    uint8_t ds; /* a line ROM: double speed from the setup on */
} speed_rom;

static const speed_rom roms[GBSC_SPEED_ROM_COUNT] = {
    {"speed-switch", BODY_SWITCH, 0x00u, 0u},
    {"speed-switch-irq", BODY_IRQ, 0x04u, 0u},
    {"speed-switch-ime", BODY_IME, 0x04u, 0u},
    {"speed-switch-wake", BODY_WAKE, 0x04u, 0u},
    {"speed-switch-lcd-off", BODY_LCD_OFF, 0x00u, 0u},
    {"speed-dma", BODY_DMA, 0x00u, 0u},
    {"speed-dma-irq", BODY_DMA_IRQ, 0x04u, 0u},
    {"speed-gdma", BODY_GDMA, 0x00u, 0u},
    {"ds-stat-write", BODY_STAT_WRITE, 0x00u, 1u},
    {"ds-if-write", BODY_IF_WRITE, 0x00u, 1u},
    {"ds-lyc-write", BODY_LYC_WRITE, 0x00u, 1u},
};

#define ROUTINE  0x0700u
#define SLED_END 0x0708u
#define READ_OAM 0x0600u /* reads OAM back */
#define VARS     0xD000u /* d */
#define DELAYS   255u
#define READS    8u
#define LINE     62u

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

/* KEY1, DIV, TIMA, LY and STAT, READS times over. */
static void reads(as *a)
{
    static const uint8_t regs[5] = {0x4Du, 0x04u, 0x05u, 0x44u, 0x41u};
    unsigned i;

    for (i = 0; i < READS * 5u; i++)
        db2(a, 0xF0u, regs[i % 5u]);
}

/* LD A,n; DEC A; JR NZ,-3: 4n M-cycles, for a transfer to end. */
static void wait_m(as *a, uint8_t n)
{
    db2(a, 0x3Eu, n);
    db(a, 0x3Du);
    db2(a, 0x20u, 0xFDu);
}

/* The line ROMs' bodies, which run in double speed and switch nothing.
 * Each write lands on a different M-cycle of the line every frame. */
static void line_body(as *a, const speed_rom *r)
{
    static const uint8_t selects[6] = {0x08u, 0x20u, 0x10u,
                                       0x40u, 0x00u, 0x28u};
    unsigned i;

    switch (r->body) {
    case BODY_STAT_WRITE:
        /* STAT = each select in turn; IF read, then cleared. */
        for (i = 0; i < 12u; i++) {
            ldh_write(a, 0x41u, selects[i % 6u]);
            db2(a, 0xF0u, 0x0Fu); /* LDH A,(IF) */
            db(a, 0xAFu);         /* XOR A */
            db2(a, 0xE0u, 0x0Fu); /* LDH (IF),A */
        }
        break;
    case BODY_IF_WRITE:
        /* Every mode's request and LYC's: IF = 0 and IF read, 7 M-cycles
         * a round, so the writes meet every request of the line. */
        ldh_write(a, 0x41u, 0x78u);
        for (i = 0; i < 40u; i++) {
            db(a, 0xAFu);
            db2(a, 0xE0u, 0x0Fu);
            db2(a, 0xF0u, 0x0Fu);
        }
        break;
    default:
        /* LYC = this line, the next, this one: STAT and IF after each. */
        for (i = 0; i < 12u; i++) {
            ldh_write(a, 0x45u, (uint8_t)(LINE + (i & 1u)));
            db2(a, 0xF0u, 0x41u);
            db2(a, 0xF0u, 0x0Fu);
            db(a, 0xAFu);
            db2(a, 0xE0u, 0x0Fu);
        }
        break;
    }
    ldh_write(a, 0x41u, 0x40u); /* STAT: the LYC interrupt again */
    reads(a);
    db(a, 0xC9u); /* RET */
}

/* The routine: the delay, then the body. On entry: B the delay loop's
 * count, HL the sled entry. */
static void make_routine(as *a, const speed_rom *r)
{
    a->pc = ROUTINE;
    db(a, 0x78u);         /* LD A,B */
    db(a, 0x3Du);         /* DEC A */
    db2(a, 0x20u, 0xFDu); /* JR NZ,-3 */
    db(a, 0xE9u);         /* JP HL */
    db(a, 0x00u);         /* the sled */
    db2(a, 0x00u, 0x00u);
    if (a->pc != SLED_END)
        abort();
    if (r->ds != 0u) {
        line_body(a, r);
        return;
    }
    if (r->body == BODY_LCD_OFF)
        ldh_write(a, 0x40u, 0x11u); /* LCDC: off */
    if (r->body == BODY_WAKE)
        ldh_write(a, 0x05u, 0xF0u); /* TIMA */
    ldh_write(a, 0x0Fu, r->ie != 0u && r->body != BODY_WAKE ? 0x04u : 0x00u);
    ldh_write(a, 0x4Du, 0x01u); /* KEY1: armed */
    if (r->body == BODY_DMA || r->body == BODY_DMA_IRQ)
        ldh_write(a, 0x46u, 0xC1u); /* DMA from $C100 */
    if (r->body == BODY_IME)
        db(a, 0xFBu);     /* EI */
    db2(a, 0x10u, 0x00u); /* STOP */
    if (r->body == BODY_DMA_IRQ)
        db16(a, 0xCDu, READ_OAM);
    if (r->body == BODY_GDMA) {
        ldh_write(a, 0x55u, 0x01u); /* HDMA5: 2 blocks, at once */
        db2(a, 0xF0u, 0x55u);       /* LDH A,(HDMA5) */
    }
    reads(a);
    if (r->body == BODY_DMA) {
        wait_m(a, 45u); /* the first transfer ends */
        db16(a, 0xCDu, READ_OAM);
        ldh_write(a, 0x46u, 0xC1u);
        reads(a);
        wait_m(a, 45u);
        db16(a, 0xCDu, READ_OAM);
    }
    if (r->body == BODY_LCD_OFF)
        ldh_write(a, 0x40u, 0x91u); /* LCDC: on */
    db(a, 0xC9u);                   /* RET */
    if (a->pc > 0x0800u)
        abort();
}

static void make(as *a, const speed_rom *r)
{
    unsigned loop;

    make_routine(a, r);
    a->pc = READ_OAM;
    db16(a, 0x21u, 0xFE00u); /* LD HL,$FE00 */
    for (loop = 0; loop < 160u; loop++)
        db(a, 0x2Au); /* LD A,(HL+) */
    db(a, 0xC9u);

    a->pc = 0x0150u;
    db(a, 0xF3u);            /* DI */
    db16(a, 0x31u, 0xFFFEu); /* LD SP,$FFFE */
    db2(a, 0xF0u, 0x44u);    /* LDH A,(LY) */
    db2(a, 0xFEu, 0x90u);    /* CP 144 */
    db2(a, 0x20u, 0xFAu);    /* JR NZ,-6 */
    db(a, 0xAFu);            /* XOR A */
    db2(a, 0xE0u, 0x40u);    /* LDH (LCDC),A: the LCD off */
    if (r->ds != 0u) {
        ldh_write(a, 0x4Du, 0x01u); /* KEY1 and STOP: double speed */
        db2(a, 0x10u, 0x00u);
    }
    /* WRAM: L | $C0. LD HL,$C100; LD A,L; OR $C0; NOP; LD (HL+),A;
     * LD A,H; CP $C2; JR NZ,-10. */
    db16(a, 0x21u, 0xC100u);
    db(a, 0x7Du);
    db2(a, 0xF6u, 0xC0u);
    db(a, 0x00u);
    db(a, 0x22u);
    db(a, 0x7Cu);
    db2(a, 0xFEu, 0xC2u);
    db2(a, 0x20u, 0xF6u);
    ldh_write(a, 0x51u, 0xC1u); /* HDMA1-HDMA4: $C100 to $8800 */
    ldh_write(a, 0x52u, 0x00u);
    ldh_write(a, 0x53u, 0x88u);
    ldh_write(a, 0x54u, 0x00u);
    ldh_write(a, 0x41u, 0x40u); /* STAT: the LYC interrupt */
    ldh_write(a, 0x07u, 0x05u); /* TAC */
    ldh_write(a, 0x00u, 0x10u); /* JOYP: the buttons */
    db(a, 0xAFu);               /* XOR A */
    db16(a, 0xEAu, VARS);       /* d = 0 */
    ldh_write(a, 0x40u, 0x91u); /* LCDC: on */

    loop = a->pc;
    halt_until(a, LINE);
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
    ldh_write(a, 0xFFu, r->ie);              /* IE */
    db16(a, 0xCDu, ROUTINE);                 /* CALL routine */

    halt_until(a, 144u);
    /* d = (d + 1) % DELAYS: LD HL,d; LD A,(HL); INC A; CP DELAYS;
     * JR NZ,+1; XOR A; LD (HL),A. */
    db16(a, 0x21u, VARS);
    db(a, 0x7Eu);
    db(a, 0x3Cu);
    db2(a, 0xFEu, (uint8_t)DELAYS);
    db2(a, 0x20u, 0x01u);
    db(a, 0xAFu);
    db(a, 0x77u);
    db16(a, 0xC3u, loop);
    if (a->pc > READ_OAM)
        abort();
}

const char *gbsc_speed_rom_name(unsigned i)
{
    return i < GBSC_SPEED_ROM_COUNT ? roms[i].name : NULL;
}

int gbsc_make_speed_rom(uint8_t *rom, const char *name)
{
    unsigned i;
    as a;

    for (i = 0; i < GBSC_SPEED_ROM_COUNT; i++)
        if (strcmp(roms[i].name, name) == 0)
            break;
    if (i == GBSC_SPEED_ROM_COUNT)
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
    gbsc_rom_finish(rom, "GB-C SPEED");
    return 0;
}
