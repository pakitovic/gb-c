/*
 * dispatch_rom.c - synthetic interrupt dispatch ROMs. See dispatch_rom.h.
 * SM83 opcodes from Pan Docs ("CPU Instruction Set"); memory map,
 * registers and interrupts from Pan Docs.
 *
 * Every ROM runs one loop with IME clear but for the dispatch it tests.
 * E counts the iterations; iteration E:
 *   - STAT selects mode 2 and IE = STAT; IF = 0; HALT, which wakes as a
 *     visible line's mode 2 starts, at a fixed point of the M-cycle.
 *   - SCX = E & 7 and STAT selects mode 0: the line's mode 3 lasts SCX % 8
 *     more dots, so its mode 0 request lands one clock later per unit of
 *     SCX, at every clock of the M-cycle.
 *   - IE and IF are set to the ROM's values, SP to the ROM's, then
 *     (E >> 3) & 15 NOPs, so the dispatch moves one M-cycle per step
 *     against that request; then EI, NOP and the dispatch.
 *   - Each vector's handler reads IF into A, loads its vector into B, and
 *     goes back to the loop with SP = $DFFE.
 * 128 iterations sweep the request across the five dispatch M-cycles at
 * each clock; the next 128 repeat them.
 *
 * The ROMs:
 *   - dispatch-vector: the timer's request is dispatched (IE = STAT and
 *     timer) while STAT's request lands: a request that lands during the
 *     last M-cycle is not seen by the vector, one before it is.
 *   - dispatch-same-source: STAT's request is dispatched while a second
 *     one lands: lost or kept depending on when IF is cleared.
 *   - dispatch-pcl-if: as dispatch-vector with SP = $FF11, so PCL ($09) is
 *     pushed onto IF ($FF0F) in the last M-cycle: which IF picks the
 *     vector, and where in that M-cycle the push lands against STAT's
 *     request (IE = every source but VBlank).
 *   - dispatch-timer: the timer's request is dispatched while the timer,
 *     running at 16 clocks with TMA = $FE, raises the next one at every
 *     M-cycle of the dispatch.
 *   - dispatch-vector-cgb: dispatch-vector as a CGB cartridge, so a CGB's
 *     or AGB's boot ROM hands over by its other path, on another line.
 */
#include "dispatch_rom.h"

#include "rom.h"

#include <stdlib.h>
#include <string.h>

typedef struct dispatch_rom {
    const char *name;
    uint8_t ie;    /* IE for the dispatch */
    uint8_t iflag; /* IF set before EI */
    uint16_t sp;   /* SP for the dispatch */
    int timer;     /* the timer runs at 16 clocks, TMA = $FE */
    uint8_t cgb;   /* header byte $0143: $80 for CGB mode */
} dispatch_rom;

static const dispatch_rom roms[GBSC_DISPATCH_ROM_COUNT] = {
    {"dispatch-vector", 0x06u, 0x04u, 0xDFFEu, 0, 0x00u},
    {"dispatch-same-source", 0x02u, 0x02u, 0xDFFEu, 0, 0x00u},
    {"dispatch-pcl-if", 0x1Eu, 0x04u, 0xFF11u, 0, 0x00u},
    {"dispatch-timer", 0x04u, 0x04u, 0xDFFEu, 1, 0x00u},
    {"dispatch-vector-cgb", 0x06u, 0x04u, 0xDFFEu, 0, 0x80u},
};

/* NOPs before the sweep, so that its 16 steps straddle the mode 0
 * request of the line HALT woke on. */
#define PAD 8u

/* The sled of 15 NOPs, then EI at $0407, NOP at $0408: the dispatch
 * pushes $0409, so dispatch-pcl-if writes $09 to IF. */
#define SLED  0x03F8u
#define EI_AT 0x0407u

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

static void make(as *a, const dispatch_rom *r)
{
    unsigned loop, vec, common, i;

    a->pc = 0x0150u;
    db16(a, 0x31u, 0xDFFEu); /* LD SP,$DFFE */
    if (r->timer) {
        ldh_write(a, 0x06u, 0xFEu); /* TMA */
        ldh_write(a, 0x07u, 0x05u); /* TAC: on, 16 clocks */
    }
    db2(a, 0x1Eu, 0x00u); /* LD E,0 */
    loop = a->pc;
    ldh_write(a, 0x41u, 0x20u); /* STAT: mode 2 */
    ldh_write(a, 0xFFu, 0x02u); /* IE: STAT */
    db(a, 0x1Cu);               /* INC E */
    db(a, 0x7Bu);               /* LD A,E */
    db2(a, 0xE6u, 0x07u);       /* AND 7 */
    db(a, 0x4Fu);               /* LD C,A */
    db(a, 0xAFu);               /* XOR A */
    db2(a, 0xE0u, 0x0Fu);       /* LDH (IF),A */
    db2(a, 0x76u, 0x00u);       /* HALT; NOP */
    db(a, 0x79u);               /* LD A,C */
    db2(a, 0xE0u, 0x43u);       /* LDH (SCX),A */
    ldh_write(a, 0x41u, 0x08u); /* STAT: mode 0 */
    ldh_write(a, 0xFFu, r->ie);
    ldh_write(a, 0x0Fu, r->iflag);
    for (i = 0; i < PAD; i++)
        db(a, 0x00u);
    db16(a, 0x31u, r->sp); /* LD SP,sp */
    /* JP SLED + 15 - ((E >> 3) & 15): (E >> 3) & 15 NOPs. */
    db(a, 0x7Bu); /* LD A,E */
    db(a, 0x0Fu); /* RRCA */
    db(a, 0x0Fu);
    db(a, 0x0Fu);
    db2(a, 0xE6u, 0x0Fu);                   /* AND 15 */
    db(a, 0x2Fu);                           /* CPL */
    db2(a, 0xE6u, 0x0Fu);                   /* AND 15 */
    db2(a, 0xC6u, (uint8_t)(SLED & 0xFFu)); /* ADD A,low(SLED) */
    db(a, 0x6Fu);                           /* LD L,A */
    db2(a, 0x3Eu, (uint8_t)(SLED >> 8));    /* LD A,high(SLED) */
    db2(a, 0xCEu, 0x00u);                   /* ADC A,0 */
    db(a, 0x67u);                           /* LD H,A */
    db(a, 0xE9u);                           /* JP HL */
    if (a->pc > SLED)
        abort();
    a->pc = SLED;
    for (i = 0; i < 15u; i++)
        db(a, 0x00u);
    if (a->pc != EI_AT)
        abort();
    db(a, 0xFBu);         /* EI */
    db(a, 0x00u);         /* NOP; the dispatch pushes the next address */
    db16(a, 0xC3u, loop); /* never run: JP loop */
    common = a->pc;
    db16(a, 0x31u, 0xDFFEu); /* LD SP,$DFFE */
    db16(a, 0xC3u, loop);
    /* The five vectors: LDH A,(IF); LD B,vector; JP common. */
    for (vec = 0x40u; vec <= 0x60u; vec += 8u) {
        a->pc = vec;
        db2(a, 0xF0u, 0x0Fu);
        db2(a, 0x06u, (uint8_t)vec);
        db16(a, 0xC3u, common);
    }
}

const char *gbsc_dispatch_rom_name(unsigned i)
{
    return i < GBSC_DISPATCH_ROM_COUNT ? roms[i].name : NULL;
}

int gbsc_make_dispatch_rom(uint8_t *rom, const char *name)
{
    unsigned i;
    as a;

    for (i = 0; i < GBSC_DISPATCH_ROM_COUNT; i++)
        if (strcmp(roms[i].name, name) == 0)
            break;
    if (i == GBSC_DISPATCH_ROM_COUNT)
        return -1;
    memset(rom, 0x00, GBSC_ROM_SIZE);
    a.rom = rom;
    make(&a, &roms[i]);
    a.pc = 0x0100u; /* entry point: NOP; JP $0150 */
    db(&a, 0x00u);
    db16(&a, 0xC3u, 0x0150u);
    rom[0x0143u] = roms[i].cgb;
    gbsc_rom_finish(rom, "GB-C DISPATCH");
    return 0;
}
