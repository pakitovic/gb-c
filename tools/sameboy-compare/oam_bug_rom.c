/*
 * oam_bug_rom.c - synthetic OAM corruption bug ROMs. See oam_bug_rom.h.
 * SM83 opcodes from Pan Docs ("CPU Instruction Set"); memory map,
 * registers, OAM DMA and interrupts from Pan Docs.
 *
 * The ROM runs one loop, IME clear, one iteration per frame; DE counts
 * the iterations. Iteration DE:
 *   - HALT until VBlank (IE = VBlank, IF = 0);
 *   - read the 160 bytes of OAM into A with 160 LD A,(HL+): every byte
 *     the previous access left there passes through the registers;
 *   - fill OAM by OAM DMA from ROM page $40 + ((DE >> 5) & 63), 64 pages
 *     of pseudo-random bytes, so every formula meets varied bits;
 *   - HALT until line 0's mode 0 (STAT selects mode 0, IE = STAT), then
 *     PAD + 31 - (E & 31) NOPs, a 16-bit load of the access's address and
 *     the access itself. Line 1's mode 2 starts 51 M-cycles after line
 *     0's mode 0 (204 dots, objects off), and PAD puts the 32 steps of the
 *     sweep around its 20 M-cycles, so the access runs from before the
 *     scan to after it, one M-cycle at a time, through every row;
 *     ITERATIONS iterations run each step on ITERATIONS / 32 patterns.
 * Objects stay off (LCDC = $91, the post-boot value), so the random OAM
 * does not lengthen mode 3.
 *
 * The ROMs, by access:
 *   - oam-bug-read: LD A,(HL) with HL = $FEC4, a read (D7);
 *   - oam-bug-read-inc: LD A,(HL+) with HL = $FEF0, a read with an IDU
 *     step in its M-cycle, which D6 reads as a plain read;
 *   - oam-bug-inc-bc: INC BC with BC = $FEDF, Alleyway's IDU cycle (D10);
 *   - oam-bug-read-edge: LD A,(HL) with HL = $FE13, a read below $FEA0,
 *     and, on every other sweep of 32 iterations (bit 5 of E), with
 *     HL = $FE50, whose bits 2-1 are 00: the row $A0 read that tells the
 *     MGB from the DMG (memory.c:579-590; phase-12.md, M3, e);
 *   - oam-bug-write-edge: LD (HL),A with HL = $FE5E, a write below $FEA0,
 *     and, on every other sweep, with HL = $FEA5, a write past the 160
 *     bytes, which SameBoy lands in row $00 at byte addr & 7 when the scan
 *     reports row $00 (memory.c:1416-1418; phase-12.md, step 2's review).
 * The first two reads use addresses past the 160 bytes of OAM, which
 * trigger the bug as any other in $FE00-$FEFF (Pan Docs; M6) but reach
 * none of SameBoy's mode 2 edge cases, which hang on the address and
 * exist only below $FEA0 (read_high_memory, memory.c:561-614): they
 * compare the row's patterns alone. The two edge ROMs take addresses below
 * $FEA0, so the steps at the scan's edges also run SameBoy's edge cases
 * (memory.c:561-614, 1390-1417; M5, D11): $FE13 takes the row $00 read and
 * the row $A0 read whose bits 2-1 are 01, $FE5E the row $00 and row $A0
 * writes whose bits 2-1 are 11. None dispatches an interrupt or takes a
 * JR cc with an OAM address (D9).
 */
#include "oam_bug_rom.h"

#include "rom.h"

#include <stdlib.h>
#include <string.h>

typedef struct oam_bug_rom {
    const char *name;
    uint8_t load;     /* LD rr,nn: $21 (HL) or $01 (BC) */
    uint16_t address; /* the value it loads */
    uint8_t access;   /* the one-byte instruction that accesses it */
    uint16_t other;   /* 0, or the address of every other sweep */
} oam_bug_rom;

static const oam_bug_rom roms[GBSC_OAM_BUG_ROM_COUNT] = {
    {"oam-bug-read", 0x21u, 0xFEC4u, 0x7Eu, 0u},
    {"oam-bug-read-inc", 0x21u, 0xFEF0u, 0x2Au, 0u},
    {"oam-bug-inc-bc", 0x01u, 0xFEDFu, 0x03u, 0u},
    {"oam-bug-read-edge", 0x21u, 0xFE13u, 0x7Eu, 0xFE50u},
    {"oam-bug-write-edge", 0x21u, 0xFE5Eu, 0x77u, 0xFEA5u},
};

#define STEPS     32u     /* the sweep, in M-cycles */
#define PAD       28u     /* NOPs before it */
#define SLED      0x1000u /* PAD + STEPS - 1 NOPs, then the access */
#define SLED_2    0x1100u /* the same, with the access at r->other */
#define PATTERNS  0x4000u /* 64 pages, 160 random bytes each */
#define PAGES     64u
#define DMA_HRAM  0xFF80u
#define OAM_BYTES 160u
#define ROUTINE   0x0F00u /* the DMA routine, copied to HRAM */

/* The HRAM routine: LDH ($46),A; LD A,40; DEC A; JR NZ,-3; RET. The CPU
 * waits in HRAM for the 160 M-cycles of the transfer. */
static const uint8_t dma_routine[] = {0xE0u, 0x46u, 0x3Eu, 0x28u,
                                      0x3Du, 0x20u, 0xFDu, 0xC9u};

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

/* IE = ie, IF = 0, HALT; NOP. */
static void halt_on(as *a, uint8_t ie)
{
    ldh_write(a, 0xFFu, ie);
    db(a, 0xAFu);         /* XOR A */
    db2(a, 0xE0u, 0x0Fu); /* LDH (IF),A */
    db2(a, 0x76u, 0x00u); /* HALT; NOP */
}

/* PAGES pages of bytes from a 32-bit linear congruential generator
 * (Numerical Recipes' constants), deterministic on every host. */
static void patterns(uint8_t *rom)
{
    uint32_t x = 0x12345678u;
    unsigned page, i;

    for (page = 0; page < PAGES; page++)
        for (i = 0; i < OAM_BYTES; i++) {
            x = (uint32_t)(x * 1664525u + 1013904223u);
            rom[PATTERNS + page * 0x100u + i] = (uint8_t)(x >> 24);
        }
}

/* At `at`: PAD + STEPS - 1 NOPs, the 16-bit load of `address`, the
 * access, and the jump back to the loop. */
static void sled(as *a, unsigned at, const oam_bug_rom *r, unsigned address,
                 unsigned loop)
{
    unsigned i;

    a->pc = at;
    for (i = 0; i < PAD + STEPS - 1u; i++)
        db(a, 0x00u);
    db16(a, r->load, address);
    db(a, r->access);
    db16(a, 0xC3u, loop);
}

static void make(as *a, const oam_bug_rom *r)
{
    unsigned loop, i;

    a->pc = 0x0150u;
    db16(a, 0x31u, 0xDFFEu); /* LD SP,$DFFE */
    /* Copy the DMA routine to HRAM: LD HL,routine; LD C,$80; LD B,n;
     * LD A,(HL+); LD ($FF00+C),A; INC C; DEC B; JR NZ,-6. */
    memcpy(a->rom + ROUTINE, dma_routine, sizeof dma_routine);
    db16(a, 0x21u, ROUTINE);
    db2(a, 0x0Eu, (uint8_t)(DMA_HRAM & 0xFFu));
    db2(a, 0x06u, (uint8_t)sizeof dma_routine);
    db(a, 0x2Au);
    db(a, 0xE2u);
    db(a, 0x0Cu);
    db(a, 0x05u);
    db2(a, 0x20u, 0xFAu);
    db16(a, 0x11u, 0x0000u); /* LD DE,0 */
    loop = a->pc;
    ldh_write(a, 0x41u, 0x00u); /* STAT: no source */
    halt_on(a, 0x01u);          /* VBlank */
    db16(a, 0x21u, 0xFE00u);    /* LD HL,$FE00 */
    for (i = 0; i < OAM_BYTES; i++)
        db(a, 0x2Au); /* LD A,(HL+) */
    /* A = $40 + ((DE >> 5) & 63): (E >> 5) | (D << 3); CALL the DMA
     * routine; INC DE. */
    db(a, 0x7Bu);         /* LD A,E */
    db(a, 0x07u);         /* RLCA */
    db(a, 0x07u);         /* RLCA */
    db(a, 0x07u);         /* RLCA */
    db2(a, 0xE6u, 0x07u); /* AND 7 */
    db(a, 0x47u);         /* LD B,A */
    db(a, 0x7Au);         /* LD A,D */
    db(a, 0x87u);         /* ADD A,A */
    db(a, 0x87u);         /* ADD A,A */
    db(a, 0x87u);         /* ADD A,A */
    db(a, 0xB0u);         /* OR B */
    db2(a, 0xE6u, (uint8_t)(PAGES - 1u));
    db2(a, 0xC6u, (uint8_t)(PATTERNS >> 8));
    db16(a, 0xCDu, DMA_HRAM);
    db(a, 0x13u); /* INC DE */
    if (r->other != 0u) {
        /* B = high(SLED) + ((E >> 5) & 1): every other sweep of 32
         * iterations takes the second sled. */
        db(a, 0x7Bu);         /* LD A,E */
        db(a, 0x07u);         /* RLCA */
        db(a, 0x07u);         /* RLCA */
        db(a, 0x07u);         /* RLCA */
        db2(a, 0xE6u, 0x01u); /* AND 1 */
        db2(a, 0xC6u, (uint8_t)(SLED >> 8));
        db(a, 0x47u); /* LD B,A */
    }
    ldh_write(a, 0x41u, 0x08u); /* STAT: mode 0 */
    halt_on(a, 0x02u);          /* line 0's mode 0 */
    /* JP SLED + (E & 31): PAD + 31 - (E & 31) NOPs (SLED is
     * page-aligned). */
    db(a, 0x7Bu);                         /* LD A,E */
    db2(a, 0xE6u, (uint8_t)(STEPS - 1u)); /* AND 31 */
    db(a, 0x6Fu);                         /* LD L,A */
    if (r->other != 0u)
        db2(a, 0x60u, 0x00u); /* LD H,B; NOP: as long as LD H,n */
    else
        db2(a, 0x26u, (uint8_t)(SLED >> 8)); /* LD H,high(SLED) */
    db(a, 0xE9u);                            /* JP HL */
    if (a->pc > SLED)
        abort();
    sled(a, SLED, r, r->address, loop);
    if (r->other != 0u)
        sled(a, SLED_2, r, r->other, loop);
}

const char *gbsc_oam_bug_rom_name(unsigned i)
{
    return i < GBSC_OAM_BUG_ROM_COUNT ? roms[i].name : NULL;
}

int gbsc_make_oam_bug_rom(uint8_t *rom, const char *name)
{
    unsigned i;
    as a;

    for (i = 0; i < GBSC_OAM_BUG_ROM_COUNT; i++)
        if (strcmp(roms[i].name, name) == 0)
            break;
    if (i == GBSC_OAM_BUG_ROM_COUNT)
        return -1;
    memset(rom, 0x00, GBSC_ROM_SIZE);
    patterns(rom);
    a.rom = rom;
    make(&a, &roms[i]);
    a.pc = 0x0100u; /* entry point: NOP; JP $0150 */
    db(&a, 0x00u);
    db16(&a, 0xC3u, 0x0150u);
    gbsc_rom_finish(rom, "GB-C OAM BUG");
    return 0;
}
