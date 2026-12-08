/*
 * apu_rom.c - the synthetic APU ROMs. See apu_rom.h. SM83 opcodes from Pan
 * Docs ("CPU Instruction Set"); the audio registers from Pan Docs ("Audio
 * Registers").
 */
#include "apu_rom.h"

#include "rom.h"

#include <stddef.h>
#include <string.h>

#define NR11 0x11u
#define NR12 0x12u
#define NR13 0x13u
#define NR14 0x14u
#define NR21 0x16u
#define NR22 0x17u
#define NR23 0x18u
#define NR24 0x19u
#define NR30 0x1Au
#define NR31 0x1Bu
#define NR32 0x1Cu
#define NR33 0x1Du
#define NR34 0x1Eu
#define NR50 0x24u
#define NR51 0x25u

/* LD A,value; LDH (reg),A: 4 M-cycles. */
static size_t write_reg(uint8_t *rom, size_t at, uint8_t reg, uint8_t value)
{
    rom[at++] = 0x3E;
    rom[at++] = value;
    rom[at++] = 0xE0;
    rom[at++] = reg;
    return at;
}

/* About m M-cycles: LD BC,n then DEC BC; LD A,B; OR C; JR NZ, 7 M-cycles a
 * turn, the rest in NOPs. */
static size_t delay(uint8_t *rom, size_t at, unsigned m)
{
    unsigned turns = m / 7u;

    if (turns > 1u) {
        rom[at++] = 0x01; /* LD BC,turns - 1 */
        rom[at++] = (uint8_t)((turns - 1u) & 0xFFu);
        rom[at++] = (uint8_t)((turns - 1u) >> 8);
        rom[at++] = 0x0B; /* DEC BC */
        rom[at++] = 0x78; /* LD A,B */
        rom[at++] = 0xB1; /* OR C */
        rom[at++] = 0x20; /* JR NZ,-5 */
        rom[at++] = 0xFB;
        m -= 7u * turns;
    }
    while (m-- > 0u)
        rom[at++] = 0x00; /* NOP */
    return at;
}

/* NR22 values: DAC on, volumes 0, 1, 8 and 15, both directions, paces 0, 1
 * and 7. None is $00, the table's end. */
static const uint8_t envelopes[] = {0x08, 0x09, 0x0F, 0x10, 0x11, 0x17,
                                    0x18, 0x1F, 0x80, 0x87, 0x88, 0xF0,
                                    0xF1, 0xF8, 0xF9, 0xFF};
/* Delays from the trigger to the write, in turns of 7 M-cycles: around the
 * first envelope step, and across the 64 Hz period (16,384 M-cycles). */
static const unsigned delays[] = {1u, 700u, 1600u};

/* clang-format off */
/* The loop over the zombie table at $4000: records of the old NR22, the
 * new NR22 and the delay in turns (16 bits, little-endian), ended by
 * $00. */
static const uint8_t zombie_loop[] = {
    0x21, 0x00, 0x40,       /* LD HL,$4000 */
    0x2A, 0xE0, NR22,       /* loop: LD A,(HL+); LDH (NR22),A */
    0x3E, 0x87, 0xE0, NR24, /* LD A,$87; LDH (NR24),A: trigger */
    0x2A, 0x57,             /* LD A,(HL+); LD D,A */
    0x2A, 0x4F, 0x2A, 0x47, /* LD A,(HL+); LD C,A; LD A,(HL+); LD B,A */
    0x0B, 0x78, 0xB1,       /* DEC BC; LD A,B; OR C */
    0x20, 0xFB,             /* JR NZ,-5 */
    0x7A, 0xE0, NR22,       /* LD A,D; LDH (NR22),A */
    0x01, 0x2B, 0x00,       /* LD BC,43 */
    0x0B, 0x78, 0xB1,       /* DEC BC; LD A,B; OR C */
    0x20, 0xFB,             /* JR NZ,-5 */
    0x7A, 0xEE, 0x08,       /* LD A,D; XOR $08: back the other way */
    0xE0, NR22,             /* LDH (NR22),A */
    0x01, 0x2B, 0x00,       /* LD BC,43 */
    0x0B, 0x78, 0xB1,       /* DEC BC; LD A,B; OR C */
    0x20, 0xFB,             /* JR NZ,-5 */
    0x7E, 0xB7,             /* LD A,(HL); OR A */
    0x20, 0xD2,             /* JR NZ,loop */
};
/* clang-format on */

static size_t zombie_cases(uint8_t *rom, size_t at)
{
    size_t o, n, d, t = 0x4000u;

    for (o = 0; o < sizeof envelopes; o++)
        for (n = 0; n < sizeof envelopes; n++)
            for (d = 0; d < sizeof delays / sizeof delays[0]; d++) {
                unsigned turns = delays[d] + (unsigned)n;

                rom[t++] = envelopes[o];
                rom[t++] = envelopes[n];
                rom[t++] = (uint8_t)(turns & 0xFFu);
                rom[t++] = (uint8_t)(turns >> 8);
            }
    rom[t] = 0x00;
    memcpy(rom + at, zombie_loop, sizeof zombie_loop);
    return at + sizeof zombie_loop;
}

/* For each channel and each delay of 0-31 M-cycles after a trigger with
 * period $7F0 (a duty step every 16 M-cycles): a period write, a retrigger
 * and a duty write land at every M-cycle of a step. */
static size_t timing_cases(uint8_t *rom, size_t at)
{
    static const uint8_t regs[2][4] = {{NR11, NR12, NR13, NR14},
                                       {NR21, NR22, NR23, NR24}};
    unsigned ch, d, kind;

    for (ch = 0; ch < 2u; ch++)
        for (kind = 0; kind < 4u; kind++)
            for (d = 0; d < 32u; d++) {
                const uint8_t *r = regs[ch];

                at = write_reg(rom, at, r[0], 0x80); /* duty 50% */
                at = write_reg(rom, at, r[1], 0xF0); /* volume 15 */
                at = write_reg(rom, at, r[2], 0xF0); /* period $7F0 */
                at = write_reg(rom, at, r[3], 0x87);
                at = delay(rom, at, d);
                if (kind == 0u)
                    at = write_reg(rom, at, r[2], 0xE0);
                else if (kind == 1u)
                    at = write_reg(rom, at, r[3], 0x86);
                else if (kind == 2u)
                    at = write_reg(rom, at, r[3], 0x87);
                else
                    at = write_reg(rom, at, r[0], 0xC0);
                at = delay(rom, at, 120u);
            }
    return at;
}

/* For each delay d of 0-23: CH2 is played with length 1 until its length
 * runs out, which leaves its duty clock running (PR #790, "GEXU/BUTA"),
 * then retriggered after a wait that grows by 3 M-cycles a case, so the
 * duty position it restarts from moves; d % 8 M-cycles after the
 * retrigger, before the first duty step, NR22 is written, which feeds the
 * DAC only once a step has come (sample_surpressed). */
static size_t restart_cases(uint8_t *rom, size_t at)
{
    unsigned d;

    for (d = 0; d < 24u; d++) {
        at = write_reg(rom, at, NR21, 0xBF); /* duty 50%, length 1 */
        at = write_reg(rom, at, NR22, 0x80); /* volume 8, down, pace 0 */
        at = write_reg(rom, at, NR24, 0xC7); /* trigger, length on */
        at = delay(rom, at, 4200u + 3u * d);
        at = write_reg(rom, at, NR24, 0x87); /* trigger, length off */
        at = delay(rom, at, d % 8u);
        /* $80 -> $FF -> $87 leaves volume 9 (nrx2_glitch()). */
        at = write_reg(rom, at, NR22, 0x87);
        at = delay(rom, at, 120u);
    }
    return at;
}

/* NR22 written while CH2's envelope step is armed: from the secondary
 * event that finds the countdown run out (set_envelope_clock()) to the
 * DIV-APU tick, about 4,096 clocks once per 64 Hz period. nrx2_glitch()
 * then reloads the countdown from the new pace, which moves the next
 * step a period or more away. Pace 1 envelopes are triggered and written
 * every 500 M-cycles across one period, then left to run for 20,000
 * M-cycles (80,000 clocks), past the next step. */
static size_t armed_cases(uint8_t *rom, size_t at)
{
    static const uint8_t pairs[][2] = {{0xF1, 0xF3}, {0x11, 0x1A}};
    unsigned p, d;

    for (p = 0; p < sizeof pairs / sizeof pairs[0]; p++)
        for (d = 0; d < 18000u; d += 500u) {
            at = write_reg(rom, at, NR22, pairs[p][0]);
            at = write_reg(rom, at, NR24, 0x87); /* trigger */
            at = delay(rom, at, d + 1u);
            at = write_reg(rom, at, NR22, pairs[p][1]);
            at = delay(rom, at, 20000u);
        }
    return at;
}

/* clang-format off */
static const uint8_t start[] = {
    0xF3,                   /* DI */
    0x3E, 0x77, 0xE0, NR50, /* LD A,$77; LDH (NR50),A */
    0x3E, 0xFF, 0xE0, NR51, /* LD A,$FF; LDH (NR51),A */
    0x3E, 0x80, 0xE0, NR21, /* LD A,$80; LDH (NR21),A: duty 50% */
    0x3E, 0xF0, 0xE0, NR23, /* LD A,$F0; LDH (NR23),A: period $7F0 */
};
/* clang-format on */

/* --- apu-wave -------------------------------------------------------- */

/* Fixed routines of apu-wave: a sled of 64 NOPs ending in RET, entered
 * through JP (HL) for an exact delay of 0-63 M-cycles; and a fill of wave
 * RAM from the table at DE. */
#define WAVE_JP_HL  0x01F0u
#define WAVE_SLED   0x0200u
#define WAVE_FILL   0x0250u
#define WAVE_TABLE  0x0300u
#define WAVE_MAIN   0x0400u
#define WAVE_DELAYS 24u

/* Wave RAM bytes whose bits 6-5, read back into NR32, select every volume
 * code, and whose nibbles all differ from their neighbours. */
static const uint8_t wave_table[16] = {0x1F, 0x2E, 0x4D, 0x7C, 0x8B, 0xBA,
                                       0xC9, 0xF8, 0x07, 0x36, 0x55, 0x64,
                                       0x93, 0xA2, 0xD1, 0xE0};

/* Periods: a read every APU cycle, every 2 (one an M-cycle), and every 7,
 * whose phase against the M-cycle moves from read to read. */
static const uint16_t wave_periods[] = {0x7FFu, 0x7FEu, 0x7F9u};

static void wave_routines(uint8_t *rom)
{
    /* clang-format off */
    static const uint8_t fill[] = {
        0x21, 0x30, 0xFF,       /* LD HL,$FF30 */
        0x06, 0x10,             /* LD B,16 */
        0x1A, 0x13, 0x22,       /* loop: LD A,(DE); INC DE; LD (HL+),A */
        0x05, 0x20, 0xFA,       /* DEC B; JR NZ,loop */
        0xC9,                   /* RET */
    };
    /* clang-format on */

    rom[WAVE_JP_HL] = 0xE9; /* JP (HL) */
    memset(rom + WAVE_SLED, 0x00, 64u);
    rom[WAVE_SLED + 64u] = 0xC9; /* RET */
    memcpy(rom + WAVE_FILL, fill, sizeof fill);
    memcpy(rom + WAVE_TABLE, wave_table, sizeof wave_table);
}

/* Exactly d M-cycles more than d = 0: LD HL,sled end - d; CALL JP (HL). */
static size_t wave_delay(uint8_t *rom, size_t at, unsigned d)
{
    unsigned entry = WAVE_SLED + 64u - d;

    rom[at++] = 0x21; /* LD HL,entry */
    rom[at++] = (uint8_t)(entry & 0xFFu);
    rom[at++] = (uint8_t)(entry >> 8);
    rom[at++] = 0xCD; /* CALL WAVE_JP_HL */
    rom[at++] = (uint8_t)(WAVE_JP_HL & 0xFFu);
    rom[at++] = (uint8_t)(WAVE_JP_HL >> 8);
    return at;
}

/* CH3 off, wave RAM filled from the table, CH3 at 100% with period p
 * triggered, length off (or on, with length 2). */
static size_t wave_start(uint8_t *rom, size_t at, uint16_t p, int length)
{
    at = write_reg(rom, at, NR30, 0x00);
    rom[at++] = 0x11; /* LD DE,WAVE_TABLE */
    rom[at++] = (uint8_t)(WAVE_TABLE & 0xFFu);
    rom[at++] = (uint8_t)(WAVE_TABLE >> 8);
    rom[at++] = 0xCD; /* CALL WAVE_FILL */
    rom[at++] = (uint8_t)(WAVE_FILL & 0xFFu);
    rom[at++] = (uint8_t)(WAVE_FILL >> 8);
    at = write_reg(rom, at, NR30, 0x80);
    at = write_reg(rom, at, NR32, 0x20);
    at = write_reg(rom, at, NR31, 0xFE);
    at = write_reg(rom, at, NR33, (uint8_t)(p & 0xFFu));
    return write_reg(rom, at, NR34,
                     (uint8_t)((length ? 0xC0u : 0x80u) | (p >> 8)));
}

/* What each case does d M-cycles after its trigger (SameBoy Core/apu.c,
 * NR30 2045-2061, NR33 2071-2078, NR34 2082-2133, GB_apu_read() and
 * GB_apu_write() on wave RAM, read_wave_sample_bus() 873-883). */
enum {
    WAVE_RETRIGGER, /* retrigger: wave RAM corruption, the buffer kept */
    WAVE_READ,      /* read $FF33 into NR32: the read window, audibly */
    WAVE_WRITE,     /* write $FF35: the write window */
    WAVE_DAC_OFF,   /* NR30 off and on, retrigger: the buffer NR30 left */
    WAVE_EXPIRED,   /* after length ran out: NR33, retrigger (late read) */
    WAVE_KINDS
};

static size_t wave_case(uint8_t *rom, size_t at, unsigned kind, uint16_t p,
                        unsigned d)
{
    uint8_t hi = (uint8_t)(0x80u | (p >> 8));

    at = wave_start(rom, at, p, kind == WAVE_EXPIRED);
    if (kind == WAVE_EXPIRED)
        at = delay(rom, at, 13000u); /* past three length clocks */
    at = wave_delay(rom, at, d);
    switch (kind) {
    case WAVE_RETRIGGER:
        at = write_reg(rom, at, NR34, hi);
        break;
    case WAVE_READ:
        rom[at++] = 0xF0; /* LDH A,($33) */
        rom[at++] = 0x33;
        rom[at++] = 0xE0; /* LDH (NR32),A */
        rom[at++] = NR32;
        break;
    case WAVE_WRITE:
        at = write_reg(rom, at, 0x35, 0x99);
        break;
    case WAVE_DAC_OFF:
        at = write_reg(rom, at, NR30, 0x00);
        at = write_reg(rom, at, NR30, 0x80);
        at = write_reg(rom, at, NR34, hi);
        break;
    default:
        /* NR33 $F6 gives reads every 10 APU cycles, the 5 M-cycles to the
         * NR34 write: a countdown NR33 reloads (a read just landed) reads
         * again on the cycle before the trigger, which then meets a late
         * read. */
        at = write_reg(rom, at, NR33, 0xF6);
        at = write_reg(rom, at, NR34, hi);
        break;
    }
    return delay(rom, at, 60u);
}

/* apu-wave: each kind of case at each delay of 0-23 M-cycles after a
 * trigger, for each period, so every action lands at every phase of CH3's
 * reads (D16: the retrigger corruption at each phase of its fetch). */
static int make_wave_rom(uint8_t *rom)
{
    size_t at = WAVE_MAIN;
    unsigned kind, p, d;

    wave_routines(rom);
    for (kind = 0; kind < WAVE_KINDS; kind++)
        for (p = 0; p < sizeof wave_periods / sizeof wave_periods[0]; p++)
            for (d = 0; d < WAVE_DELAYS; d++) {
                at = wave_case(rom, at, kind, wave_periods[p], d);
                if (at + 64u > GBSC_ROM_SIZE)
                    return -1;
            }
    at = write_reg(rom, at, NR30, 0x00);
    rom[at++] = 0x18; /* JR -2: the comparison reaches its bound */
    rom[at] = 0xFE;
    return 0;
}

int gbsc_make_apu_rom(uint8_t *rom, const char *name)
{
    static const uint8_t entry[] = {0x00, 0xC3, 0x50, 0x01}; /* JP $0150 */
    size_t at = 0x0150u;

    if (strcmp(name, "apu-wave") == 0) {
        memset(rom, 0x00, GBSC_ROM_SIZE);
        memcpy(rom + 0x0100u, entry, sizeof entry);
        memcpy(rom + at, start, sizeof start);
        at += sizeof start;
        rom[at++] = 0xC3; /* JP WAVE_MAIN */
        rom[at++] = (uint8_t)(WAVE_MAIN & 0xFFu);
        rom[at] = (uint8_t)(WAVE_MAIN >> 8);
        if (make_wave_rom(rom) != 0)
            return -1;
        gbsc_rom_finish(rom, "GB-C APU WAVE");
        return 0;
    }
    if (strcmp(name, "apu-pulse") != 0)
        return -1;
    memset(rom, 0x00, GBSC_ROM_SIZE);
    memcpy(rom + 0x0100u, entry, sizeof entry);
    memcpy(rom + at, start, sizeof start);
    at += sizeof start;
    at = timing_cases(rom, at);
    at = restart_cases(rom, at);
    at = armed_cases(rom, at);
    at = zombie_cases(rom, at);
    if (at + 2u > 0x4000u) /* the zombie table starts at $4000 */
        return -1;
    rom[at++] = 0x18; /* JR -2: the comparison reaches its bound */
    rom[at] = 0xFE;
    gbsc_rom_finish(rom, "GB-C APU PULSE");
    return 0;
}
