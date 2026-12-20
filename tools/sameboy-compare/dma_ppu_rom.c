/*
 * dma_ppu_rom.c - synthetic ROMs of OAM DMA against the PPU. See
 * dma_ppu_rom.h. SM83 opcodes from Pan Docs ("CPU Instruction Set");
 * memory map, registers, OAM and OAM DMA from Pan Docs.
 *
 * Setup, with the LCD off: VRAM $8000-$9FFF holds L ^ H of each address,
 * so every tile and both maps differ; an OAM image of 40 objects, held in
 * the ROM at $4000, is copied to WRAM $C000, VRAM $8800 and OAM. Object k
 * has Y = 75 + (k & 7), covering lines 59 + (k & 7) to 66 + (k & 7), X =
 * 8 + 4k, tile $10 + k and attributes (k << 4) & $F0 (palette, flips,
 * behind the background), so lines 62-66 hold the ten-object maximum and
 * a word of OAM read in place of another shows. BGP = $E4, OBP0 = $D2,
 * OBP1 = $1E, LYC = 62 with STAT's LYC interrupt as the only one, IE =
 * STAT, IME clear, and the LCD on with tiles from $8000, objects and the
 * background (LCDC = $93). A routine is copied to HRAM, which no DMA
 * source shares a bus with.
 *
 * Every frame: HALT until line 62 starts (LY = LYC); then, d M-cycles
 * later (a loop of 4 M-cycles per step, then 0-3 NOPs), the routine
 * starts a DMA from the ROM's source page. d is the frame number modulo
 * 128, more than the 114 M-cycles of a line, so the transfer's 162
 * M-cycles start at every M-cycle of line 62 and cover its OAM scan and
 * mode 3 and those of line 63 at every phase. The routine's body:
 *   - dma-ppu-rom, -wram, -vram: STAT = $48 from the wake to the next
 *     frame's HALT (make()), and it waits 176 M-cycles, past the transfer.
 *     Sources $40 (ROM), $C0 (WRAM) and $88 (VRAM, whose bus the PPU's
 *     own reads share in mode 3).
 *   - dma-ppu-halt, -halt-vram: HALT right after the write to DMA, with
 *     LYC = 64, so the transfer stays frozen (SameBoy GB_dma_run,
 *     Core/memory.c:1882) through the rest of line 62 and line 63; then it
 *     waits 176 M-cycles. Sources $C0 and $88.
 *   - dma-ppu-halt-ime: the same with EI before the HALT, so the wake
 *     dispatches the STAT interrupt (SameBoy GB_cpu_run,
 *     Core/sm83_cpu.c:1653-1661) to $0048, which returns with RET, leaving
 *     IME clear. Source $88 only: the vector's fetch from ROM would meet a
 *     transfer on the external bus (rung 6) and run its bytes.
 *   - dma-stat: reads STAT 90 times, every 2 M-cycles (LDH A,(C)), over
 *     the whole transfer; compared instruction by instruction, A shows
 *     the mode STAT reads, which a transfer during the OAM scan changes.
 *     Source $C0.
 *   - dma-stat-ds: the same on a CGB in double speed (the header's CGB
 *     flag set; KEY1 and STOP once, with the LCD off): the delays are
 *     128 of a line's 228 M-cycles, enough for the transfer to meet the
 *     scan and mode 3 of lines 62 and 63 at every phase.
 *   - dma-ppu-rom-ds, -wram-ds, -vram-ds and -halt-ds: the ROMs they
 *     name in double speed the same way, judged by their frames: the
 *     transfer's 162 M-cycles are 324 dots there, so it runs through the
 *     scan and mode 3 of line 62 or 63 at twice the bytes a dot
 *     (docs/research/phase-15.md, step 13).
 */
#include "dma_ppu_rom.h"

#include "rom.h"

#include <stdlib.h>
#include <string.h>

enum body { BODY_WAIT, BODY_HALT, BODY_HALT_IME, BODY_STAT };

typedef struct dma_ppu_rom {
    const char *name;
    enum body body;
    uint8_t source;
    uint8_t double_speed;
} dma_ppu_rom;

static const dma_ppu_rom roms[GBSC_DMA_PPU_ROM_COUNT] = {
    {"dma-ppu-rom", BODY_WAIT, 0x40u, 0u},
    {"dma-ppu-wram", BODY_WAIT, 0xC0u, 0u},
    {"dma-ppu-vram", BODY_WAIT, 0x88u, 0u},
    {"dma-ppu-halt", BODY_HALT, 0xC0u, 0u},
    {"dma-ppu-halt-vram", BODY_HALT, 0x88u, 0u},
    {"dma-ppu-halt-ime", BODY_HALT_IME, 0x88u, 0u},
    {"dma-stat", BODY_STAT, 0xC0u, 0u},
    {"dma-stat-ds", BODY_STAT, 0xC0u, 1u},
    {"dma-ppu-rom-ds", BODY_WAIT, 0x40u, 1u},
    {"dma-ppu-wram-ds", BODY_WAIT, 0xC0u, 1u},
    {"dma-ppu-vram-ds", BODY_WAIT, 0x88u, 1u},
    {"dma-ppu-halt-ds", BODY_HALT, 0xC0u, 1u},
};

#define LINE        62u /* the line whose start the delay counts from */
#define ROUTINE     0xFF80u
#define SLED_END    0xFF88u
#define VARS        0xD000u /* d: a WRAM page no DMA reads */
#define DELAYS      128u
#define IMAGE       0x4000u /* the OAM image in the ROM */
#define ROUTINE_ROM 0x0700u
#define STAT_READS  90u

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

/* Copies the OAM image to dst: LD HL,image; LD DE,dst; LD B,160;
 * LD A,(HL+); LD (DE),A; INC DE; DEC B; JR NZ,-6. */
static void copy_image(as *a, unsigned dst)
{
    db16(a, 0x21u, IMAGE);
    db16(a, 0x11u, dst);
    db2(a, 0x06u, 0xA0u);
    db(a, 0x2Au);
    db(a, 0x12u);
    db(a, 0x13u);
    db(a, 0x05u);
    db2(a, 0x20u, 0xFAu);
}

/* Waits 176 M-cycles: LD A,44; DEC A; JR NZ,-3. */
static void wait_176(as *a)
{
    db2(a, 0x3Eu, 0x2Cu);
    db(a, 0x3Du);
    db2(a, 0x20u, 0xFDu);
}

/* The HRAM routine, assembled at ROUTINE_ROM and copied to ROUTINE. On
 * entry: B the delay loop's count, HL the sled entry, D the source page,
 * C $41 (STAT) for dma-stat. */
static unsigned make_routine(as *a, const dma_ppu_rom *r)
{
    unsigned start = a->pc, i;

    db(a, 0x78u);         /* LD A,B */
    db(a, 0x3Du);         /* DEC A */
    db2(a, 0x20u, 0xFDu); /* JR NZ,-3 */
    db(a, 0xE9u);         /* JP HL */
    db(a, 0x00u);         /* the sled */
    db(a, 0x00u);
    db(a, 0x00u);
    if (ROUTINE + (a->pc - start) != SLED_END)
        abort();
    db(a, 0x7Au);         /* LD A,D */
    db2(a, 0xE0u, 0x46u); /* LDH ($46),A: the DMA starts */
    switch (r->body) {
    case BODY_WAIT:
        wait_176(a);
        break;
    case BODY_HALT:
    case BODY_HALT_IME:
        if (r->body == BODY_HALT_IME)
            db(a, 0xFBu);     /* EI */
        db2(a, 0x76u, 0x00u); /* HALT; NOP */
        wait_176(a);
        break;
    case BODY_STAT:
        for (i = 0; i < STAT_READS; i++)
            db(a, 0xF2u); /* LDH A,(C) */
        break;
    }
    db(a, 0xC9u);                            /* RET */
    if (ROUTINE + (a->pc - start) > 0xFFF0u) /* clear of the stack */
        abort();
    return a->pc - start;
}

static void make(as *a, const dma_ppu_rom *r)
{
    unsigned len, loop, k;
    /* SameBoy draws a line in one go, from OAM, when nothing can watch
     * its mode 3 (render_line, display.c:1166; mode3_batching_length,
     * :1471-1506). That shortcut puts an object the scan selected with a
     * transfer active at the X of its OAM entry, not at the X the scan's
     * bus held, where its own dot by dot path draws it. The ROMs that
     * wait through the transfer therefore enable mode 0's STAT interrupt
     * while it runs, with IME clear, which keeps SameBoy on the dot by
     * dot path (docs/research/phase-15.md, "Step 13 as built"). */
    int slow = r->body == BODY_WAIT;

    for (k = 0; k < 40u; k++) {
        a->rom[IMAGE + 4u * k] = (uint8_t)(16u + LINE - 3u + (k & 7u));
        a->rom[IMAGE + 4u * k + 1u] = (uint8_t)(8u + 4u * k);
        a->rom[IMAGE + 4u * k + 2u] = (uint8_t)(0x10u + k);
        a->rom[IMAGE + 4u * k + 3u] = (uint8_t)((k << 4) & 0xF0u);
    }
    a->pc = ROUTINE_ROM;
    len = make_routine(a, r);

    a->pc = 0x0150u;
    db16(a, 0x31u, 0xFFFEu); /* LD SP,$FFFE */
    db2(a, 0xF0u, 0x44u);    /* LDH A,(LY) */
    db2(a, 0xFEu, 0x90u);    /* CP 144 */
    db2(a, 0x20u, 0xFAu);    /* JR NZ,-6 */
    db(a, 0xAFu);            /* XOR A */
    db2(a, 0xE0u, 0x40u);    /* LDH (LCDC),A: the LCD off */
    if (r->double_speed) {
        ldh_write(a, 0x4Du, 0x01u); /* KEY1: armed */
        db2(a, 0x10u, 0x00u);       /* STOP: the switch */
    }
    /* VRAM: L ^ H. LD HL,$8000; LD A,L; XOR H; LD (HL+),A; LD A,H;
     * CP $A0; JR NZ,-8. */
    db16(a, 0x21u, 0x8000u);
    db(a, 0x7Du);
    db(a, 0xACu);
    db(a, 0x22u);
    db(a, 0x7Cu);
    db2(a, 0xFEu, 0xA0u);
    db2(a, 0x20u, 0xF8u);
    copy_image(a, 0xC000u);
    copy_image(a, 0x8800u);
    copy_image(a, 0xFE00u);
    db16(a, 0x21u, ROUTINE_ROM);               /* LD HL,routine */
    db2(a, 0x0Eu, (uint8_t)(ROUTINE & 0xFFu)); /* LD C,$80 */
    db2(a, 0x06u, (uint8_t)len);               /* LD B,len */
    db(a, 0x2Au);                              /* LD A,(HL+) */
    db(a, 0xE2u);                              /* LDH (C),A */
    db(a, 0x0Cu);                              /* INC C */
    db(a, 0x05u);                              /* DEC B */
    db2(a, 0x20u, 0xFAu);                      /* JR NZ,-6 */
    ldh_write(a, 0x42u, 0x00u);                /* SCY */
    ldh_write(a, 0x43u, 0x00u);                /* SCX */
    ldh_write(a, 0x47u, 0xE4u);                /* BGP */
    ldh_write(a, 0x48u, 0xD2u);                /* OBP0 */
    ldh_write(a, 0x49u, 0x1Eu);                /* OBP1 */
    ldh_write(a, 0x45u, (uint8_t)LINE);        /* LYC */
    ldh_write(a, 0x41u, 0x40u);                /* STAT: the LYC interrupt */
    ldh_write(a, 0xFFu, 0x02u);                /* IE: STAT */
    db(a, 0xAFu);                              /* XOR A */
    db16(a, 0xEAu, VARS);                      /* d = 0 */
    ldh_write(a, 0x40u, 0x93u);                /* LCDC: on */

    loop = a->pc;
    if (slow)
        ldh_write(a, 0x41u, 0x40u); /* STAT: the LYC interrupt alone */
    db(a, 0xAFu);
    db2(a, 0xE0u, 0x0Fu); /* IF = 0 */
    db2(a, 0x76u, 0x00u); /* HALT; NOP: line 62 starts */
    if (slow)
        ldh_write(a, 0x41u, 0x48u); /* STAT: and mode 0's */
    /* The delay: B = (d >> 2) + 1 and HL = SLED_END - (d & 3). */
    db16(a, 0xFAu, VARS); /* LD A,(d) */
    db(a, 0x4Fu);         /* LD C,A */
    db2(a, 0xE6u, 0x03u); /* AND 3 */
    db(a, 0x5Fu);         /* LD E,A */
    db2(a, 0x3Eu, (uint8_t)(SLED_END & 0xFFu));
    db(a, 0x93u);             /* SUB E */
    db(a, 0x6Fu);             /* LD L,A */
    db2(a, 0x26u, 0xFFu);     /* LD H,$FF */
    db(a, 0x79u);             /* LD A,C */
    db2(a, 0xCBu, 0x3Fu);     /* SRL A */
    db2(a, 0xCBu, 0x3Fu);     /* SRL A */
    db(a, 0x3Cu);             /* INC A */
    db(a, 0x47u);             /* LD B,A */
    db2(a, 0x16u, r->source); /* LD D,source */
    if (r->body == BODY_HALT || r->body == BODY_HALT_IME) {
        ldh_write(a, 0x45u, (uint8_t)(LINE + 2u)); /* LYC: the wake */
        db(a, 0xAFu);
        db2(a, 0xE0u, 0x0Fu); /* IF = 0 */
    }
    if (r->body == BODY_STAT)
        db2(a, 0x0Eu, 0x41u); /* LD C,$41 */
    db16(a, 0xCDu, ROUTINE);  /* CALL routine */
    if (r->body == BODY_HALT || r->body == BODY_HALT_IME)
        ldh_write(a, 0x45u, (uint8_t)LINE);
    /* d = (d + 1) % DELAYS */
    db16(a, 0x21u, VARS);                  /* LD HL,d */
    db(a, 0x7Eu);                          /* LD A,(HL) */
    db(a, 0x3Cu);                          /* INC A */
    db2(a, 0xE6u, (uint8_t)(DELAYS - 1u)); /* AND 127 */
    db(a, 0x77u);                          /* LD (HL),A */
    db16(a, 0xC3u, loop);
    if (a->pc > ROUTINE_ROM)
        abort();
}

const char *gbsc_dma_ppu_rom_name(unsigned i)
{
    return i < GBSC_DMA_PPU_ROM_COUNT ? roms[i].name : NULL;
}

int gbsc_make_dma_ppu_rom(uint8_t *rom, const char *name)
{
    unsigned i;
    as a;

    for (i = 0; i < GBSC_DMA_PPU_ROM_COUNT; i++)
        if (strcmp(roms[i].name, name) == 0)
            break;
    if (i == GBSC_DMA_PPU_ROM_COUNT)
        return -1;
    memset(rom, 0x00, GBSC_ROM_SIZE);
    a.rom = rom;
    make(&a, &roms[i]);
    a.pc = 0x0048u; /* the STAT vector: RET, leaving IME clear */
    db(&a, 0xC9u);
    a.pc = 0x0100u; /* entry point: NOP; JP $0150 */
    db(&a, 0x00u);
    db16(&a, 0xC3u, 0x0150u);
    if (roms[i].double_speed)
        rom[0x0143u] = 0x80u; /* CGB mode, where KEY1 answers */
    gbsc_rom_finish(rom, "GB-C DMA PPU");
    return 0;
}
