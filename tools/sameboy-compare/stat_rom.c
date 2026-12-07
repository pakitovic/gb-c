/*
 * stat_rom.c - the synthetic STAT write ROM. See stat_rom.h. SM83 opcodes
 * from Pan Docs ("CPU Instruction Set"); registers from Pan Docs.
 *
 * IME stays clear. E counts the iterations; iteration E:
 *   - LYC = $9A, a value LY never takes, so the LYC condition stays low;
 *   - STAT selects mode 2 and IE = STAT; IF = 0; HALT, which wakes as a
 *     visible line's mode 2 starts, at a fixed point of the M-cycle;
 *   - STAT = $08 (mode 0) for even E >> 5, $28 (modes 0 and 2) for odd;
 *     IF = 0;
 *   - 31 - (E & 31) NOPs, then a fixed run of NOPs, then STAT = $40: the
 *     write moves one M-cycle per step across the start of the next line,
 *     the clock where LY has changed and STAT still reads mode 0;
 *   - IF is read into A and copied to B.
 * A DMG STAT write is $FF for one clock (Pan Docs, "Spurious STAT
 * interrupts"), so with the mode 0 select alone the mode 2 select rises
 * for that clock; SameBoy leaves it clear at that edge
 * (sm83_cpu.c:153-159), and so does F-1 Race's attract mode.
 */
#include "stat_rom.h"

#include "rom.h"

#include <stdlib.h>
#include <string.h>

/* The sled of 31 NOPs and the fixed run after it, which puts the sweep's
 * middle at the next line's start (measured on both cores). */
#define SLED     0x0200u
#define SLED_LEN 31u
#define RUN      60u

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

static void make(as *a)
{
    unsigned loop, i;

    a->pc = 0x0150u;
    db16(a, 0x31u, 0xDFFEu);    /* LD SP,$DFFE */
    db(a, 0xF3u);               /* DI */
    ldh_write(a, 0x45u, 0x9Au); /* LYC: never matched */
    db2(a, 0x1Eu, 0x00u);       /* LD E,0 */
    loop = a->pc;
    ldh_write(a, 0x41u, 0x20u); /* STAT: mode 2 */
    ldh_write(a, 0xFFu, 0x02u); /* IE: STAT */
    db(a, 0xAFu);               /* XOR A */
    db2(a, 0xE0u, 0x0Fu);       /* LDH (IF),A */
    db2(a, 0x76u, 0x00u);       /* HALT; NOP */
    db(a, 0x7Bu);               /* LD A,E */
    db2(a, 0xE6u, 0x20u);       /* AND $20 */
    db2(a, 0xF6u, 0x08u);       /* OR $08 */
    db2(a, 0xE0u, 0x41u);       /* LDH (STAT),A */
    /* JP SLED + 31 - (E & 31): 31 - (E & 31) NOPs. */
    db(a, 0x7Bu);                           /* LD A,E */
    db2(a, 0xE6u, 0x1Fu);                   /* AND 31 */
    db(a, 0x2Fu);                           /* CPL */
    db2(a, 0xE6u, 0x1Fu);                   /* AND 31 */
    db2(a, 0xC6u, (uint8_t)(SLED & 0xFFu)); /* ADD A,low(SLED) */
    db(a, 0x6Fu);                           /* LD L,A */
    db2(a, 0x3Eu, (uint8_t)(SLED >> 8));    /* LD A,high(SLED) */
    db2(a, 0xCEu, 0x00u);                   /* ADC A,0 */
    db(a, 0x67u);                           /* LD H,A */
    db(a, 0xE9u);                           /* JP HL */
    if (a->pc > SLED)
        abort();
    a->pc = SLED;
    for (i = 0; i < SLED_LEN + RUN; i++)
        db(a, 0x00u);
    db(a, 0xAFu);               /* XOR A */
    db2(a, 0xE0u, 0x0Fu);       /* LDH (IF),A: after HBlank's request */
    ldh_write(a, 0x41u, 0x40u); /* STAT = $40 */
    db2(a, 0xF0u, 0x0Fu);       /* LDH A,(IF) */
    db(a, 0x47u);               /* LD B,A */
    db(a, 0x1Cu);               /* INC E */
    db16(a, 0xC3u, loop);       /* JP loop */
}

int gbsc_make_stat_rom(uint8_t *rom, const char *name)
{
    static const uint8_t entry[] = {0x00, 0xC3, 0x50, 0x01}; /* JP $0150 */
    as a;

    if (strcmp(name, "stat-write-edge") != 0)
        return -1;
    memset(rom, 0x00, GBSC_ROM_SIZE);
    memcpy(rom + 0x0100u, entry, sizeof entry);
    a.rom = rom;
    make(&a);
    gbsc_rom_finish(rom, "GB-C STAT");
    return 0;
}
