/*
 * apu_rom.c - the synthetic APU ROMs. See apu_rom.h. SM83 opcodes from Pan
 * Docs ("CPU Instruction Set"); the audio registers from Pan Docs ("Audio
 * Registers").
 */
#include "apu_rom.h"

#include "rom.h"

#include <stddef.h>
#include <string.h>

#define NR10 0x10u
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
#define NR41 0x20u
#define NR42 0x21u
#define NR43 0x22u
#define NR44 0x23u
#define NR50 0x24u
#define NR51 0x25u
#define NR52 0x26u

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

/* DIV written around the frame sequencer's event with CH2's envelope at
 * pace 1: a train of DIV writes a little under and over one event apart
 * (2,048 M-cycles in single speed, 4,096 in double), every spacing in a
 * window of 17 M-cycles, 24 writes at each, so that three envelope steps
 * fall in it. A write with the counter's bit set is the event itself; a
 * write after it finds, in double speed, the envelope's step put off
 * (GB_apu_div_event(), 736-738) and starts the counter's steps over
 * (memory.c:1583-1589). */
static size_t div_cases(uint8_t *rom, size_t at)
{
    static const unsigned periods[] = {2048u, 4096u};
    unsigned p, d, n;

    for (p = 0; p < 2u; p++)
        for (d = 0; d < 17u; d++) {
            at = write_reg(rom, at, NR22, 0xF1);
            at = write_reg(rom, at, NR24, 0x87); /* trigger */
            for (n = 0; n < 24u; n++) {
                rom[at++] = 0xE0; /* LDH (DIV),A */
                rom[at++] = 0x04;
                at = delay(rom, at, periods[p] - 12u + d);
            }
        }
    return at;
}

/* An NRx4 write with no trigger that takes a fast period from $7xx to
 * $0xx, at each M-cycle of 32 after the trigger, for each pulse channel
 * and three periods: beside a duty step the write moves the duty
 * position (SameBoy GB_apu_write(), 1913-1929), which shows in the long
 * steps that follow. */
static size_t nrx4_cases(uint8_t *rom, size_t at)
{
    static const uint8_t regs[2][4] = {{NR11, NR12, NR13, NR14},
                                       {NR21, NR22, NR23, NR24}};
    static const uint8_t periods[] = {0xFC, 0xFE, 0xF9};
    unsigned ch, p, d;

    for (ch = 0; ch < 2u; ch++)
        for (p = 0; p < 3u; p++)
            for (d = 0; d < 32u; d++) {
                const uint8_t *r = regs[ch];

                at = write_reg(rom, at, r[0], 0x80); /* duty 50% */
                at = write_reg(rom, at, r[1], 0xF0);
                at = write_reg(rom, at, r[2], periods[p]);
                at = write_reg(rom, at, r[3], 0x87);
                at = delay(rom, at, d);
                at = write_reg(rom, at, r[3], 0x00);
                at = delay(rom, at, 9000u);
                at = write_reg(rom, at, r[1], 0x00);
            }
    return at;
}

/* CH1's sweep: a trigger, then at each M-cycle of 16 a retrigger, a
 * period write or an NR10 write, so each meets the calculation the
 * trigger starts and the hold after it (GB_apu_run(), 885-960), with
 * NR52 read 16 times for a trace to see CH1 stop; then two sweep steps
 * at pace 1. */
static size_t sweep_cases(uint8_t *rom, size_t at)
{
    static const uint8_t sweeps[] = {0x11, 0x19, 0x12, 0x17};
    unsigned s, kind, d, i;

    for (s = 0; s < sizeof sweeps; s++)
        for (kind = 0; kind < 3u; kind++)
            for (d = 0; d < 16u; d++) {
                at = write_reg(rom, at, NR10, sweeps[s]);
                at = write_reg(rom, at, NR11, 0x80);
                at = write_reg(rom, at, NR12, 0xF0);
                at = write_reg(rom, at, NR13, 0x80);
                at = write_reg(rom, at, NR14, 0x84);
                at = delay(rom, at, d);
                if (kind == 0u)
                    at = write_reg(rom, at, NR14, 0x85);
                else if (kind == 1u)
                    at = write_reg(rom, at, NR13, 0xFF);
                else
                    at = write_reg(rom, at, NR10, 0x13);
                for (i = 0; i < 16u; i++) {
                    rom[at++] = 0xF0; /* LDH A,(NR52) */
                    rom[at++] = NR52;
                }
                at = delay(rom, at, 33000u);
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

/* --- apu-noise ------------------------------------------------------- */

/* apu-noise first runs noise_quick()'s retriggers, then records of 8 bytes from
 * NOISE_TABLE to an $FF: NR42, NR43 and NR44 are written (a trigger), then
 * after a delay of d M-cycles (the sled's entry, $40 - d) one register takes a
 * value, and 7 M-cycles later another one; then CH4 plays for NOISE_PLAY turns
 * of 4 M-cycles. The loop takes the same time for every record but d, so the
 * trigger meets both alignments of CH4's 2 MiHz clock (the DMG delayed start)
 * and the write after it every phase of CH4's counter. */
#define NOISE_MAIN      0x0400u
#define NOISE_QUICK     0x0480u
#define NOISE_TABLE     0x1000u
#define NOISE_PLAY      40u
/* The length sweep's delays after the DIV write: NOISE_LEN_BASE to
 * NOISE_LEN_BASE + 15 M-cycles, across the DIV-APU length step. */
#define NOISE_LEN_BASE  2038u
#define NOISE_LEN_SWEEP 8u

/* NR43 values: every shift class (0-3 the LFSR clocking fast, 7, 8 and
 * 13 slow, 14 and 15 stopped), both widths, divisors 0-7. */
static const uint8_t noise_nr43[] = {0x00, 0x01, 0x12, 0x18, 0x23, 0x37,
                                     0x4A, 0x71, 0x8C, 0xD5, 0xE0, 0xF9};
/* NR42 values: the DAC off ($00, $07), on with volume 0, 1, 8 and 15,
 * both directions, paces 0, 1 and 7. */
static const uint8_t noise_nr42[] = {0x00, 0x07, 0x08, 0x09, 0x10, 0x1F,
                                     0x80, 0x87, 0xF0, 0xF1, 0xF8};
/* NR43 values for retriggers: divisors 0-3 with shift 0, and divisors
 * 0-2 with a shift (prepare_noise_start()'s divisor 1 case). */
static const uint8_t noise_restart[] = {0x00, 0x01, 0x02, 0x03,
                                        0x10, 0x11, 0x21};

static size_t noise_record(uint8_t *rom, size_t t, const uint8_t r[8])
{
    memcpy(rom + t, r, 8u);
    return t + 8u;
}

static size_t noise_cases(uint8_t *rom, size_t t)
{
    size_t a, b, d;

    /* NR43 at every delay after a trigger with another NR43, then NR43
     * $00: the LFSR clocking every 4 APU cycles shows its state. */
    for (a = 0; a < sizeof noise_nr43; a++)
        for (b = 0; b < sizeof noise_nr43; b++)
            for (d = 0; d < 16u && a != b; d++) {
                const uint8_t r[8] = {
                    0xF0, noise_nr43[a], 0x80, (uint8_t)(0x40u - d),
                    NR43, noise_nr43[b], NR43, 0x00};

                t = noise_record(rom, t, r);
            }
    /* NR42 from one value to another while CH4 plays (the DMG zombie
     * writes, a DAC turned off with its counter), then a retrigger, which
     * finds the background counter as the write left it. */
    for (a = 0; a < sizeof noise_nr42; a++)
        for (b = 0; b < sizeof noise_nr42; b++)
            for (d = 0; d < 8u && a != b; d++) {
                const uint8_t r[8] = {
                    noise_nr42[a], 0x00,          0x80, (uint8_t)(0x40u - d),
                    NR42,          noise_nr42[b], NR44, 0x80};

                t = noise_record(rom, t, r);
            }
    /* A retrigger at every delay after a trigger with the DAC on, and
     * the DAC turned on then a retrigger after a trigger with it off. */
    for (a = 0; a < sizeof noise_restart; a++)
        for (d = 0; d < 24u; d++) {
            const uint8_t on[8] = {0xF0, noise_restart[a],
                                   0x80, (uint8_t)(0x40u - d),
                                   NR44, 0x80,
                                   NR51, 0xFF};
            const uint8_t off[8] = {0x00, noise_restart[a],
                                    0x80, (uint8_t)(0x40u - d),
                                    NR42, 0xF0,
                                    NR44, 0x80};

            t = noise_record(rom, t, on);
            t = noise_record(rom, t, off);
        }
    /* Length 1, enabled, with each trigger: the DMG delayed start moves
     * the trigger's length reload (NR44, 2233-2277). */
    for (d = 0; d < 24u; d++) {
        const uint8_t r[8] = {0xF0, 0x00, 0x80, (uint8_t)(0x40u - d),
                              NR41, 0x3F, NR44, 0xC0};

        t = noise_record(rom, t, r);
    }
    return t;
}

/* clang-format off */
/* The record loop (see NOISE_MAIN). */
static const uint8_t noise_loop[] = {
    0x11, NOISE_TABLE & 0xFF, NOISE_TABLE >> 8, /* LD DE,NOISE_TABLE */
    0x1A, 0xFE, 0xFF,       /* loop: LD A,(DE); CP $FF */
    0x28, 0x28,             /* JR Z,end */
    0xE0, NR42, 0x13,       /* LDH (NR42),A; INC DE */
    0x1A, 0xE0, NR43, 0x13, /* LD A,(DE); LDH (NR43),A; INC DE */
    0x1A, 0xE0, NR44, 0x13, /* LD A,(DE); LDH (NR44),A; INC DE */
    0x1A, 0x6F, 0x26, 0x02, /* LD A,(DE); LD L,A; LD H,$02 */
    0x13,                   /* INC DE */
    0x1A, 0x4F, 0x13,       /* LD A,(DE); LD C,A; INC DE */
    0x1A, 0x47, 0x13,       /* LD A,(DE); LD B,A; INC DE */
    0xCD, 0xF0, 0x01,       /* CALL $01F0: JP (HL) into the sled */
    0x78, 0xE2,             /* LD A,B; LD ($FF00+C),A */
    0x1A, 0x4F, 0x13,       /* LD A,(DE); LD C,A; INC DE */
    0x1A, 0xE2, 0x13,       /* LD A,(DE); LD ($FF00+C),A; INC DE */
    0x3E, NOISE_PLAY,       /* LD A,NOISE_PLAY */
    0x3D, 0x20, 0xFD,       /* play: DEC A; JR NZ,play */
    0x18, 0xD3,             /* JR loop */
    0xC3, 0x00, 0x00,       /* end: JP noise_late(), patched */
};
/* clang-format on */

/* Retriggers 0-7 M-cycles after a trigger, too soon for the records,
 * each from both alignments (a NOP before the trigger or not): CH4's
 * first counter step meets the retrigger (prepare_noise_start()'s
 * did_step_counter and divisor 1 cases). Then the records. */
static size_t noise_quick(uint8_t *rom, size_t at)
{
    static const uint8_t nr43[] = {0x00, 0x01, 0x02, 0x03, 0x11};
    unsigned v, gap, nop;

    for (v = 0; v < sizeof nr43; v++)
        for (nop = 0; nop < 2u; nop++)
            for (gap = 0; gap < 8u; gap++) {
                at = write_reg(rom, at, NR43, nr43[v]);
                at = write_reg(rom, at, NR42, 0xF0);
                at = delay(rom, at, nop);
                at = write_reg(rom, at, NR44, 0x80);
                at = delay(rom, at, gap);
                rom[at++] = 0xE0; /* LDH (NR44),A: A is still $80 */
                rom[at++] = NR44;
                at = delay(rom, at, 60u);
            }
    rom[at++] = 0xC3; /* JP NOISE_MAIN */
    rom[at++] = (uint8_t)(NOISE_MAIN & 0xFFu);
    rom[at++] = (uint8_t)(NOISE_MAIN >> 8);
    return at;
}

/* Cases after the records, CH4 at a slow NR43 ($70) so its level is
 * seen. A trigger with the envelope locked at 0 and at 15: the trigger
 * unlocks it (NR44, 2235). A retrigger whose sample, the LFSR's bit 0,
 * may be 1, then an NR42 write before the first shift: the trigger
 * clears the sample (2245), and the write feeds it with the new volume
 * ($A0 to $50, which the DMG glitch leaves nonzero). A length-0
 * retrigger, enabled, swept across a DIV-APU length step from both
 * alignments: the DMG delayed start reloads the length when CH4 starts,
 * not at the write (960-973, 1157-1159), so a step in between counts
 * the reload or not. */
static size_t noise_late(uint8_t *rom, size_t at)
{
    static const uint8_t locks[] = {0x11, 0xE9};
    unsigned i, k, nop;

    for (i = 0; i < sizeof locks; i++) {
        at = write_reg(rom, at, NR43, 0x70);
        at = write_reg(rom, at, NR42, locks[i]);
        at = write_reg(rom, at, NR44, 0x80);
        at = delay(rom, at, 30000u); /* the envelope locks */
        at = write_reg(rom, at, NR44, 0x80);
        at = delay(rom, at, 30000u);
    }
    for (k = 0; k < 8u; k++) {
        at = write_reg(rom, at, NR43, 0x00);
        at = write_reg(rom, at, NR42, 0xA0);
        at = write_reg(rom, at, NR44, 0x80);
        at = delay(rom, at, 200u + 13u * k); /* bit 0 is 0 or 1 */
        at = write_reg(rom, at, NR43, 0x70);
        at = write_reg(rom, at, NR44, 0x80);
        at = delay(rom, at, 4u);             /* past a delayed start */
        at = write_reg(rom, at, NR42, 0x50); /* before the first shift */
        at = delay(rom, at, 2000u);
    }
    at = write_reg(rom, at, NR43, 0x70);
    for (nop = 0; nop < 2u; nop++)
        for (k = 0; k < NOISE_LEN_SWEEP; k++) {
            if (at + 64u > GBSC_ROM_SIZE)
                return GBSC_ROM_SIZE + 1u;
            at = write_reg(rom, at, NR41, 0x3F);
            at = write_reg(rom, at, NR42, 0xF0);
            at = write_reg(rom, at, NR44, 0x80);
            at = write_reg(rom, at, NR44, 0x40); /* length 1 runs out */
            at = delay(rom, at, 9000u);
            at = write_reg(rom, at, 0x04u, 0x00); /* DIV */
            at = delay(rom, at, NOISE_LEN_BASE + nop + 2u * k);
            at = write_reg(rom, at, NR44, 0xC0);
            at = delay(rom, at, 270000u); /* 64 length steps */
            at = write_reg(rom, at, NR42, 0x00);
        }
    rom[at++] = 0x18; /* JR -2: the comparison reaches its bound */
    rom[at++] = 0xFE;
    return at;
}

static int make_noise_rom(uint8_t *rom)
{
    size_t t, end = NOISE_MAIN + sizeof noise_loop;

    wave_routines(rom);
    memcpy(rom + NOISE_MAIN, noise_loop, sizeof noise_loop);
    if (noise_quick(rom, NOISE_QUICK) > NOISE_TABLE)
        return -1;
    t = noise_cases(rom, NOISE_TABLE);
    rom[t++] = 0xFF;
    rom[end - 2u] = (uint8_t)(t & 0xFFu);
    rom[end - 1u] = (uint8_t)(t >> 8);
    if (noise_late(rom, t) > GBSC_ROM_SIZE)
        return -1;
    return 0;
}

/* --- apu-mix --------------------------------------------------------- */

/* Triggers the four channels at full volume: CH1 and CH2 at period $7F0,
 * CH3 from a wave RAM ramp at full level, CH4 at a slow NR43. */
static size_t mix_start_all(uint8_t *rom, size_t at)
{
    unsigned i;

    at = write_reg(rom, at, NR12, 0xF0);
    at = write_reg(rom, at, NR11, 0x80);
    at = write_reg(rom, at, NR13, 0xF0);
    at = write_reg(rom, at, NR14, 0x87);
    at = write_reg(rom, at, NR22, 0xF0);
    at = write_reg(rom, at, NR24, 0x87);
    at = write_reg(rom, at, NR30, 0x00); /* wave RAM written with CH3 off */
    for (i = 0; i < 16u; i++)
        at = write_reg(rom, at, (uint8_t)(0x30u + i), (uint8_t)(i * 0x11u));
    at = write_reg(rom, at, NR30, 0x80);
    at = write_reg(rom, at, NR32, 0x20);
    at = write_reg(rom, at, NR33, 0x00);
    at = write_reg(rom, at, NR34, 0x87);
    at = write_reg(rom, at, NR42, 0xF0);
    at = write_reg(rom, at, NR43, 0x70);
    at = write_reg(rom, at, NR44, 0x80);
    return at;
}

/* Each channel's DAC turned off and on again, then retriggered, with
 * delay m M-cycles between the steps. */
static size_t mix_dacs(uint8_t *rom, size_t at, unsigned m)
{
    static const uint8_t nrx2[4] = {NR12, NR22, NR30, NR42};
    static const uint8_t nrx4[4] = {NR14, NR24, NR34, NR44};
    static const uint8_t on[4] = {0xF0, 0xF0, 0x80, 0xF0};
    unsigned ch;

    for (ch = 0; ch < 4u; ch++) {
        at = write_reg(rom, at, nrx2[ch], 0x00);
        at = delay(rom, at, m);
        at = write_reg(rom, at, nrx2[ch], on[ch]);
        at = delay(rom, at, m);
        at = write_reg(rom, at, nrx4[ch], ch == 3u ? 0x80 : 0x87);
        at = delay(rom, at, m);
    }
    return at;
}

/* NR51 and NR50 written with every value, 20-26 M-cycles apart, while the
 * four channels play (Pan Docs, "NR50", "NR51"); each DAC turned off and
 * on; then the APU powered off with NR50 and NR51 set, written while off
 * (ignored, Pan Docs "NR52"), powered on and written again. */
static size_t mix_cases(uint8_t *rom, size_t at)
{
    unsigned v, m;

    at = mix_start_all(rom, at);
    for (v = 0; v < 256u; v++) {
        at = write_reg(rom, at, NR51, (uint8_t)v);
        at = delay(rom, at, 20u + v % 7u);
    }
    at = write_reg(rom, at, NR51, 0xFF);
    for (v = 0; v < 256u; v++) {
        at = write_reg(rom, at, NR50, (uint8_t)v);
        at = delay(rom, at, 20u + v % 7u);
    }
    for (m = 0; m < 4u; m++)
        at = mix_dacs(rom, at, 3u + 9u * m);
    for (m = 0; m < 4u; m++) {
        at = write_reg(rom, at, NR50, 0x77);
        at = write_reg(rom, at, NR51, 0xFF);
        at = delay(rom, at, 100u);
        at = write_reg(rom, at, NR52, 0x00);
        at = delay(rom, at, m);
        at = write_reg(rom, at, NR50, 0x35);
        at = write_reg(rom, at, NR51, 0x5A);
        at = delay(rom, at, 100u);
        at = write_reg(rom, at, NR52, 0x80);
        at = delay(rom, at, m);
        at = write_reg(rom, at, NR50, 0x53);
        at = write_reg(rom, at, NR51, 0xA5);
        at = mix_start_all(rom, at);
        at = delay(rom, at, 3000u);
    }
    return at;
}

/* --- apu-stop -------------------------------------------------------- */

/* STOP with CH2 and CH4 playing, entered with IME clear and then set
 * (Pan Docs, "Using the STOP Instruction"): the DMG APU stands still in
 * STOP (SameBoy timers_run(), Core/timing.c:297-305) and, with IME
 * clear, 4 clocks more after the wake-up (enter_stop_mode(),
 * Core/sm83_cpu.c:357-362). Each STOP is ended by a press the test's
 * input script gives; then CH2 is retriggered and CH4's NR43 written, so
 * the counters the STOP froze show. JOYP selects both rows, IE is 0, so
 * no interrupt is dispatched. */
static size_t stop_case(uint8_t *rom, size_t at, int ime)
{
    rom[at++] = ime ? 0xFB : 0xF3;       /* EI or DI */
    at = write_reg(rom, at, 0x00, 0x00); /* JOYP: both rows */
    rom[at++] = 0x10;                    /* STOP */
    rom[at++] = 0x00;
    at = delay(rom, at, 3000u);
    at = write_reg(rom, at, NR22, 0xF7);
    at = write_reg(rom, at, NR24, 0x87);
    at = write_reg(rom, at, NR43, 0x60);
    at = delay(rom, at, 3000u);
    rom[at++] = 0xF3; /* DI */
    return at;
}

static size_t stop_cases(uint8_t *rom, size_t at)
{
    at = write_reg(rom, at, 0xFF, 0x00); /* IE */
    at = write_reg(rom, at, NR22, 0xF0);
    at = write_reg(rom, at, NR24, 0x87);
    at = write_reg(rom, at, NR42, 0xF0);
    at = write_reg(rom, at, NR43, 0x70);
    at = write_reg(rom, at, NR44, 0x80);
    at = stop_case(rom, at, 0);
    at = delay(rom, at, 40000u); /* past the first release */
    at = write_reg(rom, at, NR22, 0xF0);
    at = write_reg(rom, at, NR24, 0x87);
    return stop_case(rom, at, 1);
}

/* The ROM's start, at $0150: for a "-ds" ROM a CGB cartridge that
 * switches to double speed first (Pan Docs, "CGB Mode Only": KEY1 and
 * STOP, with IE and IF clear so that the STOP is not skipped), and for
 * a "-rt" ROM one that switches there and back, a round trip (ds is 1
 * or 2, the switches); then the settings every ROM shares. Returns where
 * the ROM's own code goes. */
static size_t begin(uint8_t *rom, int ds)
{
    static const uint8_t entry[] = {0x00, 0xC3, 0x50, 0x01}; /* JP $0150 */
    /* clang-format off */
    static const uint8_t to_double[] = {
        0xAF, 0xE0, 0xFF, 0xE0, 0x0F, /* XOR A; LDH (IE),A; LDH (IF),A */
        0x3E, 0x01, 0xE0, 0x4D,       /* LD A,1; LDH (KEY1),A */
        0x10, 0x00,                   /* STOP */
    };
    /* clang-format on */
    size_t at = 0x0150u;

    memset(rom, 0x00, GBSC_ROM_SIZE);
    memcpy(rom + 0x0100u, entry, sizeof entry);
    for (; ds > 0; ds--) {
        rom[0x0143u] = 0x80u; /* CGB mode */
        memcpy(rom + at, to_double, sizeof to_double);
        at += sizeof to_double;
    }
    memcpy(rom + at, start, sizeof start);
    return at + sizeof start;
}

int gbsc_make_apu_rom(uint8_t *rom, const char *full)
{
    char name[16];
    size_t n = strlen(full), at;
    int ds = n > 3u && strcmp(full + n - 3u, "-ds") == 0;

    if (n > 3u && strcmp(full + n - 3u, "-rt") == 0)
        ds = 2;
    if (ds)
        n -= 3u;
    if (n >= sizeof name)
        return -1;
    memcpy(name, full, n);
    name[n] = '\0';
    if (ds && strcmp(name, "apu-stop") == 0)
        return -1;
    at = begin(rom, ds);

    if (strcmp(name, "apu-stop") == 0) {
        at = stop_cases(rom, at);
        rom[at++] = 0x18; /* JR -2 */
        rom[at] = 0xFE;
        gbsc_rom_finish(rom, "GB-C APU STOP");
        return 0;
    }

    if (strcmp(name, "apu-wave") == 0) {
        rom[at++] = 0xC3; /* JP WAVE_MAIN */
        rom[at++] = (uint8_t)(WAVE_MAIN & 0xFFu);
        rom[at] = (uint8_t)(WAVE_MAIN >> 8);
        if (make_wave_rom(rom) != 0)
            return -1;
        gbsc_rom_finish(rom, "GB-C APU WAVE");
        return 0;
    }
    if (strcmp(name, "apu-noise") == 0) {
        rom[at++] = 0xC3; /* JP NOISE_QUICK */
        rom[at++] = (uint8_t)(NOISE_QUICK & 0xFFu);
        rom[at] = (uint8_t)(NOISE_QUICK >> 8);
        if (make_noise_rom(rom) != 0)
            return -1;
        gbsc_rom_finish(rom, "GB-C APU NOISE");
        return 0;
    }
    if (strcmp(name, "apu-mix") == 0) {
        at = mix_cases(rom, at);
        if (at + 2u > GBSC_ROM_SIZE)
            return -1;
        rom[at++] = 0x18; /* JR -2: the comparison reaches its bound */
        rom[at] = 0xFE;
        gbsc_rom_finish(rom, "GB-C APU MIX");
        return 0;
    }
    if (strcmp(name, "apu-div") == 0) {
        at = div_cases(rom, at);
        if (at + 2u > GBSC_ROM_SIZE)
            return -1;
        rom[at++] = 0x18; /* JR -2: the comparison reaches its bound */
        rom[at] = 0xFE;
        gbsc_rom_finish(rom, "GB-C APU DIV");
        return 0;
    }
    if (strcmp(name, "apu-nrx4") == 0 || strcmp(name, "apu-sweep") == 0) {
        int sweep = strcmp(name, "apu-sweep") == 0;

        at = sweep ? sweep_cases(rom, at) : nrx4_cases(rom, at);
        if (at + 2u > GBSC_ROM_SIZE)
            return -1;
        rom[at++] = 0x18; /* JR -2: the comparison reaches its bound */
        rom[at] = 0xFE;
        gbsc_rom_finish(rom, sweep ? "GB-C APU SWEEP" : "GB-C APU NRX4");
        return 0;
    }
    if (strcmp(name, "apu-pulse") != 0)
        return -1;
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
