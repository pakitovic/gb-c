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

int gbsc_make_apu_rom(uint8_t *rom, const char *name)
{
    static const uint8_t entry[] = {0x00, 0xC3, 0x50, 0x01}; /* JP $0150 */
    size_t at = 0x0150u;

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
