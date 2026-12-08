/*
 * dma_rom.c - synthetic OAM DMA ROMs. See dma_rom.h. SM83 opcodes from Pan
 * Docs ("CPU Instruction Set"); memory map, registers, OAM DMA and the
 * timer from Pan Docs.
 *
 * Every ROM turns the LCD off in VBlank, so the PPU locks nothing, fills
 * VRAM $8000-$80FF with i ^ $5A, WRAM $C000-$C0FF with i ^ $A5 and
 * $DE00-$DEFF with i ^ $3C ($4000-$40FF holds i ^ $C3 in the ROM image),
 * so that a byte read on a DMA's bus tells where the DMA is; then it
 * copies its routine to HRAM, which no DMA source shares a bus with, and
 * loops. Iteration (delay d, source s):
 *   - the routine starts a DMA from the source page s (LDH ($46),A);
 *   - d + 4 M-cycles later (a loop of 4 M-cycles per step, then 0-3 NOPs),
 *     the ROM's body runs; d sweeps 0-179, past the 162 M-cycles of a
 *     transfer, then s moves to the next source;
 *   - a wait of 176 M-cycles lets the transfer end before RET fetches from
 *     ROM again.
 *
 * The ROMs' bodies:
 *   - dma-read: reads $4050 (ROM), $8050 (VRAM), $C050 (WRAM), $DE50
 *     (WRAM, the echo source $FE's page), $FE00 (OAM) and DMA into B, C,
 *     D, E, H and L. Sources $40, $80, $C0 and $FE; $A0, with no
 *     cartridge RAM, reads the external data bus, which dma-bus covers.
 *   - dma-write: writes $C050, $8051, $FE10 and $DE52 during the transfer;
 *     afterwards the ROM sums and XORs OAM and VRAM $8000-$809F into B and
 *     C, reads $C050 and $DE52 back, and restores them and VRAM. Same
 *     sources.
 *   - dma-restart: writes DMA again with a second source in D, then reads
 *     $FE00, $4050, $C050 and $FE00; afterwards OAM is summed as above.
 *     Sources $40, $80, $C0 and $FE, restarted from $80, $C0, $40 and $C0.
 *   - dma-halt: the timer, at 16 clocks with TIMA = $E8 before the
 *     routine, requests an interrupt with IE = timer and IME clear while
 *     the routine halts (HALT; NOP) after the delay: before the request,
 *     on it, or after it (the HALT bug). Then it reads $4050, $C050 and
 *     $8050, where the DMA is after the CPU woke. Sources $40, $C0, $80.
 *   - dma-halt-ime: as dma-halt with IME set, so the request is
 *     dispatched, to RET at $0050; the source is VRAM only ($80), which
 *     leaves the ROM's bus free for the handler.
 *   - dma-fetch: as dma-read, but the DMA is started from WRAM ($D100:
 *     LDH ($46),A; RET), so the M-cycle after the write fetches RET from
 *     the bus a ROM source ($40) uses. No byte is copied yet then, so the
 *     fetch is not the DMA's (SameBoy is_addr_in_dma_use, dest 0,
 *     Core/memory.c:253-269); RET then pops from HRAM the routine's address
 *     past its write, and the routine goes on from HRAM with the body 4
 *     M-cycles later than in dma-read.
 *   - dma-bus: writes $C050 the byte it holds, which drives the external
 *     data bus even where the DMA takes the write, then reads $A000 twice,
 *     4 M-cycles apart, into B and C; with no cartridge RAM nothing
 *     answers there, so each read returns the bus, which the DMA's own
 *     reads drive too and which decays 6 clocks after (SameBoy GB_dma_run
 *     reads through GB_read_memory, Core/memory.c:1899-1906, and that sets
 *     data_bus, :805-818; phase-8.md, D30). Afterwards OAM is summed as in
 *     dma-write. Sources $40 and $C0 drive the bus; $A0 copies it to OAM,
 *     the write's value among it; $80 (VRAM) leaves it be.
 */
#include "dma_rom.h"

#include "rom.h"

#include <stdlib.h>
#include <string.h>

enum body { BODY_READ, BODY_WRITE, BODY_RESTART, BODY_HALT, BODY_BUS };

typedef struct dma_rom {
    const char *name;
    enum body body;
    int ime;
    unsigned sources;
    uint8_t source[4];
    uint8_t second[4]; /* dma-restart's second source */
    int wram;          /* the DMA started from WRAM (dma-fetch) */
} dma_rom;

static const dma_rom roms[GBSC_DMA_ROM_COUNT] = {
    {"dma-read", BODY_READ, 0, 4u, {0x40u, 0x80u, 0xC0u, 0xFEu}, {0}, 0},
    {"dma-write", BODY_WRITE, 0, 4u, {0x40u, 0x80u, 0xC0u, 0xFEu}, {0}, 0},
    {"dma-restart",
     BODY_RESTART,
     0,
     4u,
     {0x40u, 0x80u, 0xC0u, 0xFEu},
     {0x80u, 0xC0u, 0x40u, 0xC0u},
     0},
    {"dma-halt", BODY_HALT, 0, 3u, {0x40u, 0xC0u, 0x80u}, {0}, 0},
    {"dma-halt-ime", BODY_HALT, 1, 1u, {0x80u}, {0}, 0},
    {"dma-fetch", BODY_READ, 0, 1u, {0x40u}, {0}, 1},
    {"dma-bus", BODY_BUS, 0, 4u, {0x40u, 0xC0u, 0xA0u, 0x80u}, {0}, 0},
};

/* The routine's place in HRAM, its sled of NOPs and where the ROM keeps
 * its loop state (WRAM $D000, a page no DMA reads): d, s, the source page
 * and the second source page. */
#define ROUTINE      0xFF80u
#define SLED_END     0xFF8Au
#define VARS         0xD000u
#define DELAYS       180u
#define SOURCE_TABLE 0x0700u
#define SECOND_TABLE 0x0710u
#define ROUTINE_ROM  0x0720u
#define TRAMPOLINE   0x0780u /* dma-fetch: from ROM to the WRAM stub */
#define STUB         0xD100u /* dma-fetch: LDH ($46),A; RET */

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

/* LD A,(nn); LD r,A */
static void read_to(as *a, unsigned addr, uint8_t ld_r_a)
{
    db16(a, 0xFAu, addr);
    db(a, ld_r_a);
}

/* LD A,value; LD (nn),A */
static void write_at(as *a, unsigned addr, uint8_t value)
{
    db2(a, 0x3Eu, value);
    db16(a, 0xEAu, addr);
}

/* Fills the page at addr with i ^ x: LD HL,addr; LD B,0; LD A,B; XOR x;
 * LD (HL+),A; INC B; JR NZ,-7. */
static void fill_page(as *a, unsigned addr, uint8_t x)
{
    db16(a, 0x21u, addr);
    db2(a, 0x06u, 0x00u);
    db(a, 0x78u);
    db2(a, 0xEEu, x);
    db(a, 0x22u);
    db(a, 0x04u);
    db2(a, 0x20u, 0xF9u);
}

/* Sums (C) and XORs (B) the n bytes from addr: LD HL,addr; LD BC,0;
 * LD E,n; LD A,(HL+); LD D,A; XOR B; LD B,A; LD A,D; ADD C; LD C,A;
 * DEC E; JR NZ,-10. */
static void checksum(as *a, unsigned addr, uint8_t n)
{
    db16(a, 0x21u, addr);
    db16(a, 0x01u, 0x0000u);
    db2(a, 0x1Eu, n);
    db(a, 0x2Au);
    db(a, 0x57u);
    db(a, 0xA8u);
    db(a, 0x47u);
    db(a, 0x7Au);
    db(a, 0x81u);
    db(a, 0x4Fu);
    db(a, 0x1Du);
    db2(a, 0x20u, 0xF6u);
}

/* The HRAM routine, assembled at ROUTINE_ROM and copied to ROUTINE. On
 * entry: A the source page, B the delay loop's count, HL the sled entry,
 * D the second source page. */
static unsigned make_routine(as *a, const dma_rom *r)
{
    unsigned start = a->pc;

    db2(a, 0xE0u, 0x46u); /* LDH ($46),A: the DMA starts */
    db(a, 0x78u);         /* LD A,B */
    db(a, 0x3Du);         /* DEC A */
    db2(a, 0x20u, 0xFDu); /* JR NZ,-3 */
    db(a, 0xE9u);         /* JP HL */
    db(a, 0x00u);         /* the sled */
    db(a, 0x00u);
    db(a, 0x00u);
    if (ROUTINE + (a->pc - start) != SLED_END)
        abort();
    switch (r->body) {
    case BODY_READ:
        read_to(a, 0x4050u, 0x47u); /* B */
        read_to(a, 0x8050u, 0x4Fu); /* C */
        read_to(a, 0xC050u, 0x57u); /* D */
        read_to(a, 0xDE50u, 0x5Fu); /* E */
        read_to(a, 0xFE00u, 0x67u); /* H */
        db2(a, 0xF0u, 0x46u);       /* LDH A,($46) */
        db(a, 0x6Fu);               /* LD L,A */
        break;
    case BODY_WRITE:
        write_at(a, 0xC050u, 0x11u);
        write_at(a, 0x8051u, 0x22u);
        write_at(a, 0xFE10u, 0x33u);
        write_at(a, 0xDE52u, 0x0Fu);
        break;
    case BODY_RESTART:
        db(a, 0x7Au);               /* LD A,D */
        db2(a, 0xE0u, 0x46u);       /* LDH ($46),A: the DMA restarts */
        read_to(a, 0xFE00u, 0x47u); /* B */
        read_to(a, 0x4050u, 0x4Fu); /* C */
        read_to(a, 0xC050u, 0x57u); /* D */
        read_to(a, 0xFE00u, 0x5Fu); /* E */
        break;
    case BODY_HALT:
        db2(a, 0x76u, 0x00u);       /* HALT; NOP */
        read_to(a, 0x4050u, 0x47u); /* B */
        read_to(a, 0xC050u, 0x4Fu); /* C */
        read_to(a, 0x8050u, 0x57u); /* D */
        break;
    case BODY_BUS:
        write_at(a, 0xC050u, 0x50u ^ 0xA5u); /* the byte already there */
        read_to(a, 0xA000u, 0x47u);          /* B */
        read_to(a, 0xA000u, 0x4Fu);          /* C */
        break;
    }
    db2(a, 0x3Eu, 0x2Cu);      /* LD A,44: 176 M-cycles */
    db(a, 0x3Du);              /* DEC A */
    db2(a, 0x20u, 0xFDu);      /* JR NZ,-3 */
    db(a, 0xC9u);              /* RET */
    if (a->pc - start > 0x50u) /* clear of the stack below $FFFE */
        abort();
    return a->pc - start;
}

static void make(as *a, const dma_rom *r)
{
    unsigned len, loop, i;

    a->pc = ROUTINE_ROM;
    len = make_routine(a, r);
    for (i = 0; i < r->sources; i++) {
        a->rom[SOURCE_TABLE + i] = r->source[i];
        a->rom[SECOND_TABLE + i] = r->second[i];
    }
    for (i = 0; i < 0x100u; i++)
        a->rom[0x4000u + i] = (uint8_t)(i ^ 0xC3u);
    if (r->ime) {
        a->pc = 0x0050u; /* the timer's vector */
        db(a, 0xC9u);    /* RET, IME left clear */
    }
    if (r->wram) {
        /* The routine's address past its write, for the stub's RET to
         * pop, under the return address of the CALL (D is unused by
         * BODY_READ): LD DE,routine + 2; PUSH DE; JP stub. */
        if (r->body != BODY_READ)
            abort();
        a->pc = TRAMPOLINE;
        db16(a, 0x11u, ROUTINE + 2u);
        db(a, 0xD5u);
        db16(a, 0xC3u, STUB);
    }

    a->pc = 0x0150u;
    db16(a, 0x31u, 0xFFFEu); /* LD SP,$FFFE */
    db2(a, 0xF0u, 0x44u);    /* LDH A,(LY) */
    db2(a, 0xFEu, 0x90u);    /* CP 144 */
    db2(a, 0x20u, 0xFAu);    /* JR NZ,-6 */
    db(a, 0xAFu);            /* XOR A */
    db2(a, 0xE0u, 0x40u);    /* LDH (LCDC),A: the LCD off */
    fill_page(a, 0x8000u, 0x5Au);
    fill_page(a, 0xC000u, 0xA5u);
    fill_page(a, 0xDE00u, 0x3Cu);
    db16(a, 0x21u, ROUTINE_ROM);               /* LD HL,routine */
    db2(a, 0x0Eu, (uint8_t)(ROUTINE & 0xFFu)); /* LD C,$80 */
    db2(a, 0x06u, (uint8_t)len);               /* LD B,len */
    db(a, 0x2Au);                              /* LD A,(HL+) */
    db(a, 0xE2u);                              /* LDH (C),A */
    db(a, 0x0Cu);                              /* INC C */
    db(a, 0x05u);                              /* DEC B */
    db2(a, 0x20u, 0xFAu);                      /* JR NZ,-6 */
    if (r->wram) {
        write_at(a, STUB, 0xE0u); /* LDH ($46),A */
        write_at(a, STUB + 1u, 0x46u);
        write_at(a, STUB + 2u, 0xC9u); /* RET */
    }
    db(a, 0xAFu);              /* XOR A */
    db16(a, 0xEAu, VARS);      /* d = 0 */
    db16(a, 0xEAu, VARS + 1u); /* s = 0 */
    if (r->body == BODY_HALT) {
        db2(a, 0x3Eu, 0x05u);
        db2(a, 0xE0u, 0x07u); /* TAC: on, 16 clocks */
        db2(a, 0x3Eu, 0x04u);
        db2(a, 0xE0u, 0xFFu); /* IE: timer */
    }
    loop = a->pc;
    /* The source pages: DE = s; HL = table + s. */
    db16(a, 0xFAu, VARS + 1u); /* LD A,(s) */
    db(a, 0x5Fu);              /* LD E,A */
    db2(a, 0x16u, 0x00u);      /* LD D,0 */
    db16(a, 0x21u, SOURCE_TABLE);
    db(a, 0x19u); /* ADD HL,DE */
    db(a, 0x7Eu); /* LD A,(HL) */
    db16(a, 0xEAu, VARS + 2u);
    db16(a, 0x21u, SECOND_TABLE);
    db(a, 0x19u);
    db(a, 0x7Eu);
    db16(a, 0xEAu, VARS + 3u);
    /* The delay: B = (d >> 2) + 1 and HL = SLED_END - (d & 3). */
    db16(a, 0xFAu, VARS); /* LD A,(d) */
    db(a, 0x4Fu);         /* LD C,A */
    db2(a, 0xE6u, 0x03u); /* AND 3 */
    db(a, 0x5Fu);         /* LD E,A */
    db2(a, 0x3Eu, (uint8_t)(SLED_END & 0xFFu));
    db(a, 0x93u);         /* SUB E */
    db(a, 0x6Fu);         /* LD L,A */
    db2(a, 0x26u, 0xFFu); /* LD H,$FF */
    db(a, 0x79u);         /* LD A,C */
    db2(a, 0xCBu, 0x3Fu); /* SRL A */
    db2(a, 0xCBu, 0x3Fu); /* SRL A */
    db(a, 0x3Cu);         /* INC A */
    db(a, 0x47u);         /* LD B,A */
    if (r->body == BODY_HALT) {
        db2(a, 0x3Eu, 0xE8u);
        db2(a, 0xE0u, 0x05u); /* TIMA = $E8 */
        db(a, 0xAFu);
        db2(a, 0xE0u, 0x0Fu); /* IF = 0 */
        if (r->ime)
            db(a, 0xFBu); /* EI */
    }
    db16(a, 0xFAu, VARS + 3u);                      /* LD A,(second) */
    db(a, 0x57u);                                   /* LD D,A */
    db16(a, 0xFAu, VARS + 2u);                      /* LD A,(source) */
    db16(a, 0xCDu, r->wram ? TRAMPOLINE : ROUTINE); /* CALL routine */
    switch (r->body) {
    case BODY_WRITE:
        checksum(a, 0xFE00u, 0xA0u);
        checksum(a, 0x8000u, 0xA0u);
        read_to(a, 0xC050u, 0x47u);
        read_to(a, 0xDE52u, 0x4Fu);
        fill_page(a, 0x8000u, 0x5Au);
        write_at(a, 0xC050u, 0x50u ^ 0xA5u);
        write_at(a, 0xDE52u, 0x52u ^ 0x3Cu);
        break;
    case BODY_RESTART:
    case BODY_BUS:
        checksum(a, 0xFE00u, 0xA0u);
        break;
    case BODY_HALT:
        db(a, 0xF3u); /* DI */
        db(a, 0xAFu);
        db2(a, 0xE0u, 0x0Fu); /* IF = 0 */
        break;
    case BODY_READ:
        break;
    }
    /* d + 1; at DELAYS, d = 0 and s + 1; at the last source, s = 0. */
    db16(a, 0x21u, VARS); /* LD HL,d */
    db(a, 0x34u);         /* INC (HL) */
    db(a, 0x7Eu);         /* LD A,(HL) */
    db2(a, 0xFEu, (uint8_t)DELAYS);
    db16(a, 0xC2u, loop); /* JP NZ,loop */
    db2(a, 0x36u, 0x00u); /* LD (HL),0 */
    db(a, 0x23u);         /* INC HL */
    db(a, 0x34u);         /* INC (HL) */
    db(a, 0x7Eu);         /* LD A,(HL) */
    db2(a, 0xFEu, (uint8_t)r->sources);
    db16(a, 0xC2u, loop); /* JP NZ,loop */
    db2(a, 0x36u, 0x00u); /* LD (HL),0 */
    db16(a, 0xC3u, loop);
    if (a->pc > SOURCE_TABLE)
        abort();
}

const char *gbsc_dma_rom_name(unsigned i)
{
    return i < GBSC_DMA_ROM_COUNT ? roms[i].name : NULL;
}

int gbsc_make_dma_rom(uint8_t *rom, const char *name)
{
    unsigned i;
    as a;

    for (i = 0; i < GBSC_DMA_ROM_COUNT; i++)
        if (strcmp(roms[i].name, name) == 0)
            break;
    if (i == GBSC_DMA_ROM_COUNT)
        return -1;
    memset(rom, 0x00, GBSC_ROM_SIZE);
    a.rom = rom;
    make(&a, &roms[i]);
    a.pc = 0x0100u; /* entry point: NOP; JP $0150 */
    db(&a, 0x00u);
    db16(&a, 0xC3u, 0x0150u);
    gbsc_rom_finish(rom, "GB-C DMA");
    return 0;
}
