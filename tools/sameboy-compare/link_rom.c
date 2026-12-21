/*
 * link_rom.c - the synthetic ROM pairs of two linked consoles. See
 * link_rom.h. SM83 opcodes from Pan Docs ("CPU Instruction Set"); SB, SC
 * and IF from Pan Docs ("Serial Data Transfer (Link Cable)",
 * "Interrupts"); STOP and JOYP as stop_rom.c; KEY1 and the CGB flag from
 * Pan Docs ("FF4D - KEY1/SPD", "0143 - CGB flag").
 */
#include "link_rom.h"

#include "rom.h"

#include <string.h>

/* Where a round's write goes: SB, SC, or a byte of high RAM, so that a
 * round with nothing to write takes the same time. */
#define SB   0x01u
#define SC   0x02u
#define NONE 0x80u

/* One round of one console. */
typedef struct link_round {
    uint8_t sb, sc;   /* written as the round starts */
    uint8_t nops;     /* NOPs run after them */
    uint8_t reg1, v1; /* the first write */
    uint8_t reg2, v2; /* the second, in the middle of the byte */
    uint8_t stop;     /* 1: STOP right before the second write; 2: HALT
                       * after SB and SC, and a short round (halted) */
} link_round;

/* With a type, the cartridge has that mapper and 8 KiB of RAM, and each
 * round sends the RAM's first byte in place of sb. The CGB's pairs set
 * the header's CGB flag, and each of their consoles may switch speed
 * before its first round. */
typedef struct link_pair {
    const char *name;
    unsigned rounds;
    uint8_t type; /* header byte $0147; 0: no mapper */
    link_round console[2][8];
    uint8_t cgb;      /* header byte $0143: $80 for CGB mode */
    uint8_t speed[2]; /* 0: single speed; 1: double; 2: double and back */
} link_pair;

/* A master's round: SB = sb, and SC = $81 as the first write. */
#define MASTER(sb)                {(sb), 0x00, 0, SC, 0x81, NONE, 0, 0}
/* The same on the CGB's fast clock, SC = $83 (phase-15.md, M12). */
#define FAST(sb)                  {(sb), 0x00, 0, SC, 0x83, NONE, 0, 0}
#define MASTER_MID(sb, reg, v)    {(sb), 0x00, 0, SC, 0x81, (reg), (v), 0}
/* A slave's round: SB = sb and SC = sc at once. */
#define SLAVE(sb, sc, nops)       {(sb), (sc), (nops), NONE, 0, NONE, 0, 0}
#define SLAVE_MID(sb, sc, reg, v) {(sb), (sc), 0, NONE, 0, (reg), (v), 0}
/* A slave that halts until its byte has come. */
#define HALTED(sb)                {(sb), 0x80, 0, NONE, 0, NONE, 0, 2}

/* clang-format off */
static const link_pair pairs[] = {
    {"link-basic", 8, 0, {
        {MASTER(0xA5), MASTER(0x3C), MASTER(0x00), MASTER(0xFF),
         MASTER(0x81), MASTER(0x7E), MASTER(0x12), MASTER(0xED)},
        {SLAVE(0x5A, 0x80, 0), SLAVE(0xC3, 0x80, 1), SLAVE(0xFF, 0x80, 2),
         SLAVE(0x00, 0x80, 3), SLAVE(0x18, 0x80, 4), SLAVE(0xE7, 0x80, 5),
         SLAVE(0x34, 0x80, 6), SLAVE(0xCB, 0x80, 7)}},
     0x00, {0, 0}},
    {"link-dropped", 2, 0, {
        {MASTER(0xA5), MASTER(0x3C)},
        {SLAVE(0x5A, 0x00, 0), SLAVE(0xC3, 0x01, 0)}},
     0x00, {0, 0}},
    {"link-late", 2, 0, {
        {MASTER(0xA5), MASTER(0x3C)},
        {SLAVE_MID(0x5A, 0x00, SC, 0x80), SLAVE_MID(0xC3, 0x00, SC, 0x80)}},
     0x00, {0, 0}},
    {"link-sb-master", 2, 0, {
        {MASTER_MID(0xA5, SB, 0x00), MASTER_MID(0x00, SB, 0xFF)},
        {SLAVE(0x5A, 0x80, 0), SLAVE(0xC3, 0x80, 0)}},
     0x00, {0, 0}},
    {"link-sb-slave", 2, 0, {
        {MASTER(0xA5), MASTER(0x3C)},
        {SLAVE_MID(0xFF, 0x80, SB, 0x00), SLAVE_MID(0x00, 0x80, SB, 0xFF)}},
     0x00, {0, 0}},
    {"link-sc-master", 4, 0, {
        {MASTER_MID(0xA5, SC, 0x81), MASTER_MID(0x3C, SC, 0x80),
         MASTER_MID(0x96, SC, 0x01), MASTER_MID(0x69, SC, 0x00)},
        {SLAVE(0x5A, 0x80, 0), SLAVE(0xC3, 0x80, 0), SLAVE(0x0F, 0x80, 0),
         SLAVE(0xF0, 0x80, 0)}},
     0x00, {0, 0}},
    {"link-sc-slave", 3, 0, {
        {MASTER(0xA5), MASTER(0x3C), MASTER(0x96)},
        {SLAVE_MID(0x5A, 0x80, SC, 0x80), SLAVE_MID(0xC3, 0x80, SC, 0x00),
         SLAVE_MID(0x0F, 0x80, SC, 0x81)}},
     0x00, {0, 0}},
    {"link-masters", 2, 0, {
        {MASTER(0xA5), MASTER(0x3C)},
        {MASTER(0x5A), MASTER(0xC3)}},
     0x00, {0, 0}},
    {"link-slaves", 2, 0, {
        {SLAVE(0xA5, 0x80, 0), SLAVE(0x3C, 0x80, 0)},
        {SLAVE(0x5A, 0x80, 0), SLAVE(0xC3, 0x80, 0)}},
     0x00, {0, 0}},
    {"link-halt", 8, 0, {
        {HALTED(0x5A), HALTED(0xC3), HALTED(0xFF), HALTED(0x00),
         HALTED(0x18), HALTED(0xE7), HALTED(0x34), HALTED(0xCB)},
        {MASTER(0xA5), MASTER(0x3C), MASTER(0x00), MASTER(0xFF),
         MASTER(0x81), MASTER(0x7E), MASTER(0x12), MASTER(0xED)}},
     0x00, {0, 0}},
    {"link-stop-master", 1, 0, {
        {{0xA5, 0x00, 0, SC, 0x81, NONE, 0, 1}},
        {SLAVE(0x5A, 0x80, 0)}},
     0x00, {0, 0}},
    {"link-stop-slave", 1, 0, {
        {MASTER(0xA5)},
        {{0x5A, 0x80, 0, NONE, 0, NONE, 0, 1}}},
     0x00, {0, 0}},
    {"link-battery", 2, 0x03, {
        {MASTER(0x00), MASTER(0x00)},
        {SLAVE(0x00, 0x80, 0), SLAVE(0x00, 0x80, 0)}},
     0x00, {0, 0}},
    {"link-clock", 1, 0x10, {
        {MASTER(0x00)},
        {SLAVE(0x00, 0x80, 0)}},
     0x00, {0, 0}},
    {"link-cgb-normal", 8, 0, {
        {MASTER(0xA5), MASTER(0x3C), MASTER(0x00), MASTER(0xFF),
         MASTER(0x81), MASTER(0x7E), MASTER_MID(0x12, SC, 0x83),
         MASTER_MID(0xED, SC, 0x82)},
        {SLAVE(0x5A, 0x80, 0), SLAVE(0xC3, 0x80, 1), SLAVE(0xFF, 0x82, 2),
         SLAVE(0x00, 0x80, 3), SLAVE(0x18, 0x80, 4), SLAVE(0xE7, 0x82, 5),
         SLAVE(0x34, 0x80, 6), SLAVE(0xCB, 0x80, 7)}},
     0x80, {0, 0}},
    {"link-cgb-fast", 8, 0, {
        {FAST(0xA5), FAST(0x3C), FAST(0x00), FAST(0xFF),
         FAST(0x81), FAST(0x7E), FAST(0x12), FAST(0xED)},
        {SLAVE(0x5A, 0x80, 0), SLAVE(0xC3, 0x80, 1), SLAVE(0xFF, 0x82, 2),
         SLAVE(0x00, 0x80, 3), SLAVE(0x18, 0x80, 4), SLAVE(0xE7, 0x82, 5),
         SLAVE(0x34, 0x80, 6), SLAVE(0xCB, 0x80, 7)}},
     0x80, {0, 0}},
    {"link-cgb-ds-normal", 8, 0, {
        {MASTER(0xA5), MASTER(0x3C), MASTER(0x00), MASTER(0xFF),
         MASTER(0x81), MASTER(0x7E), MASTER_MID(0x12, SC, 0x83),
         MASTER_MID(0xED, SC, 0x82)},
        {SLAVE(0x5A, 0x80, 0), SLAVE(0xC3, 0x80, 1), SLAVE(0xFF, 0x82, 2),
         SLAVE(0x00, 0x80, 3), SLAVE(0x18, 0x80, 4), SLAVE(0xE7, 0x82, 5),
         SLAVE(0x34, 0x80, 6), SLAVE(0xCB, 0x80, 7)}},
     0x80, {1, 1}},
    {"link-cgb-ds-fast", 8, 0, {
        {FAST(0xA5), FAST(0x3C), FAST(0x00), FAST(0xFF),
         FAST(0x81), FAST(0x7E), FAST(0x12), FAST(0xED)},
        {SLAVE(0x5A, 0x80, 0), SLAVE(0xC3, 0x80, 1), SLAVE(0xFF, 0x82, 2),
         SLAVE(0x00, 0x80, 3), SLAVE(0x18, 0x80, 4), SLAVE(0xE7, 0x82, 5),
         SLAVE(0x34, 0x80, 6), SLAVE(0xCB, 0x80, 7)}},
     0x80, {1, 1}},
    {"link-cgb-mixed", 8, 0, {
        {FAST(0xA5), MASTER(0x3C), FAST(0x00), MASTER(0xFF),
         FAST(0x81), MASTER(0x7E), FAST(0x12), MASTER(0xED)},
        {HALTED(0x5A), HALTED(0xC3), HALTED(0xFF), HALTED(0x00),
         HALTED(0x18), HALTED(0xE7), HALTED(0x34), HALTED(0xCB)}},
     0x80, {1, 0}},
    {"link-cgb-mixed-slave", 8, 0, {
        {FAST(0xA5), MASTER(0x3C), FAST(0x00), MASTER(0xFF),
         FAST(0x81), MASTER(0x7E), FAST(0x12), MASTER(0xED)},
        {HALTED(0x5A), HALTED(0xC3), HALTED(0xFF), HALTED(0x00),
         HALTED(0x18), HALTED(0xE7), HALTED(0x34), HALTED(0xCB)}},
     0x80, {2, 1}},
    {"link-cgb-compat", 4, 0, {
        {FAST(0xA5), MASTER(0x3C), FAST(0x00), MASTER_MID(0xFF, SC, 0x83)},
        {SLAVE(0x5A, 0x80, 0), SLAVE(0xC3, 0x82, 1), SLAVE(0xFF, 0x80, 2),
         SLAVE(0x00, 0x80, 3)}},
     0x00, {0, 0}},
};

static const uint8_t start[] = {
    0xF3,             /* DI */
    0x31, 0xFE, 0xDF, /* LD SP,$DFFE */
    0xAF, 0xE0, 0xFF, /* XOR A; LDH (IE),A */
    0xC3, 0x80, 0x01, /* JP $0180 */
};

/* At $0160: SB, SC and IF into B, C and D, E times. PUSH and POP make
 * the loop's instructions 1 to 4 M-cycles long. */
static const uint8_t observe[] = {
    0xF0, 0x01, 0x47, /* LDH A,(SB); LD B,A */
    0xF0, 0x02, 0x4F, /* LDH A,(SC); LD C,A */
    0xF0, 0x0F, 0x57, /* LDH A,(IF); LD D,A */
    0xC5, 0xE1,       /* PUSH BC; POP HL */
    0x1D,             /* DEC E */
    0x20, 0xF2,       /* JR NZ,-14 */
    0xC9,             /* RET */
};

/* Selects the buttons and enters STOP mode: with no button held the CPU
 * stops until a press (docs/research/phase-6.md, M5, M7). */
static const uint8_t stop[] = {
    0x3E, 0x10, 0xE0, 0x00, /* LD A,$10; LDH (JOYP),A */
    0x10, 0x00,             /* STOP */
};

/* The slave of link-halt: with the serial interrupt enabled and IME
 * clear, HALT ends when the eighth pulse sets IF bit 3, and no handler
 * runs (Pan Docs, "HALT"). */
static const uint8_t halt[] = {
    0x3E, 0x08, 0xE0, 0xFF, /* LD A,$08; LDH (IE),A */
    0x76, 0x00,             /* HALT; NOP */
};

/* KEY1 = 1 and STOP: a CGB switches speed (Pan Docs, "FF4D - KEY1/SPD"). */
static const uint8_t switch_speed[] = {
    0x3E, 0x01, 0xE0, 0x4D, /* LD A,$01; LDH (KEY1),A */
    0x10, 0x00,             /* STOP */
};

/* Opens the cartridge RAM (Pan Docs, "MBC1", "0000-1FFF - RAM Enable"). */
static const uint8_t open_ram[] = {
    0x3E, 0x0A, 0xEA, 0x00, 0x00, /* LD A,$0A; LD ($0000),A */
};

/* SB from the first byte of cartridge RAM. */
static const uint8_t send_ram[] = {
    0xFA, 0x00, 0xA0, 0xE0, 0x01, /* LD A,($A000); LDH (SB),A */
};
/* clang-format on */

static size_t emit_write(uint8_t *rom, size_t at, uint8_t reg, uint8_t value)
{
    rom[at++] = 0x3E; /* LD A,value */
    rom[at++] = value;
    rom[at++] = 0xE0; /* LDH (reg),A */
    rom[at++] = reg;
    return at;
}

static size_t emit_observe(uint8_t *rom, size_t at, uint8_t times)
{
    rom[at++] = 0x1E; /* LD E,times */
    rom[at++] = times;
    rom[at++] = 0xCD; /* CALL $0160 */
    rom[at++] = 0x60;
    rom[at++] = 0x01;
    return at;
}

/* A pass of the loop takes 92 clocks: 4 before the first write, 13 up to
 * the second, about 1,200 clocks into a byte of 4,096, and 60 more. */
static size_t emit_round(uint8_t *rom, size_t at, const link_round *r, int ram)
{
    unsigned i;

    rom[at++] = 0xAF; /* XOR A */
    rom[at++] = 0xE0; /* LDH (IF),A */
    rom[at++] = 0x0F;
    if (ram) {
        memcpy(rom + at, send_ram, sizeof send_ram);
        at += sizeof send_ram;
    } else {
        at = emit_write(rom, at, SB, r->sb);
    }
    at = emit_write(rom, at, SC, r->sc);
    for (i = 0; i < r->nops; i++)
        rom[at++] = 0x00;
    if (r->stop == 2u) {
        /* Ten passes after the wake, so the round ends before the
         * master's does and the slave is armed again in time. */
        memcpy(rom + at, halt, sizeof halt);
        return emit_observe(rom, at + sizeof halt, 10u);
    }
    at = emit_observe(rom, at, 4u);
    at = emit_write(rom, at, r->reg1, r->v1);
    at = emit_observe(rom, at, 13u);
    if (r->stop == 1u) {
        memcpy(rom + at, stop, sizeof stop);
        at += sizeof stop;
    }
    at = emit_write(rom, at, r->reg2, r->v2);
    return emit_observe(rom, at, 60u);
}

int gbsc_make_link_rom(uint8_t *rom, const char *name)
{
    static const uint8_t entry[] = {0x00, 0xC3, 0x50, 0x01}; /* JP $0150 */
    size_t n = strlen(name), at = 0x0180u, p;
    unsigned console, i;

    if (n < 3u || name[n - 2u] != '-'
        || (name[n - 1u] != '1' && name[n - 1u] != '2'))
        return -1;
    console = name[n - 1u] == '2';
    for (p = 0; p < sizeof pairs / sizeof pairs[0]; p++) {
        if (strlen(pairs[p].name) == n - 2u
            && strncmp(pairs[p].name, name, n - 2u) == 0)
            break;
    }
    if (p == sizeof pairs / sizeof pairs[0])
        return -1;
    memset(rom, 0x00, GBSC_ROM_SIZE);
    memcpy(rom + 0x0100u, entry, sizeof entry);
    memcpy(rom + 0x0150u, start, sizeof start);
    memcpy(rom + 0x0160u, observe, sizeof observe);
    for (i = 0; i < pairs[p].speed[console]; i++) {
        memcpy(rom + at, switch_speed, sizeof switch_speed);
        at += sizeof switch_speed;
    }
    if (pairs[p].type != 0u) {
        memcpy(rom + at, open_ram, sizeof open_ram);
        at += sizeof open_ram;
    }
    for (i = 0; i < pairs[p].rounds; i++)
        at = emit_round(rom, at, &pairs[p].console[console][i],
                        pairs[p].type != 0u);
    rom[at++] = 0x18; /* JR -2: the comparison reaches its bound */
    rom[at] = 0xFE;
    rom[0x0147] = pairs[p].type;
    rom[0x0149] = pairs[p].type != 0u ? 0x02u : 0x00u; /* 8 KiB of RAM */
    rom[0x0143] = pairs[p].cgb;
    gbsc_rom_finish(rom, console ? "GB-C LINK 2" : "GB-C LINK 1");
    return 0;
}
