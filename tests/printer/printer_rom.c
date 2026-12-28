/*
 * printer_rom.c - the synthetic ROM of the Game Boy Printer's tests. See
 * printer_rom.h. SM83 opcodes from Pan Docs ("CPU Instruction Set"), the
 * packets from docs/research/phase-18.md, M1 and M3.
 */
#include "printer_rom.h"

#include "rom.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define POLL 0x0Fu

/* Where the ROM keeps what the program reads. */
#define SPEED     0x0200u /* not 0: switch to double speed */
#define POLL_AT   0x0210u /* the poll's packet */
#define POLL_SIZE 10u
#define STEPS     0x0300u
#define PACKETS   0x0400u

enum { STEP_END, STEP_SEND, STEP_WAIT, STEP_POLL };

/* At $0150. No interrupts: it polls SC and IF. In high RAM:
 *   $80 end     where the log goes on, low byte first
 *   $82 done
 *   $83 mask    of a poll
 *   $84 value */
/* clang-format off */
static const uint8_t program[] = {
    0xF3,             /* start: DI */
    0x31, 0xFE, 0xFF, /* LD SP,$FFFE */
    0xAF,             /* XOR A */
    0xE0, 0xFF,       /* LDH (IE),A */
    0xE0, 0x80,       /* LDH (end),A */
    0xE0, 0x82,       /* LDH (done),A */
    0x3E, 0xC0,       /* LD A,$C0 */
    0xE0, 0x81,       /* LDH (end+1),A */

    /* The speed switch (Pan Docs, "FF4D - KEY1/SPD"). */
    0xFA, 0x00, 0x02, /* LD A,(SPEED) */
    0xB7,             /* OR A */
    0x28, 0x0A,       /* JR Z,list */
    0x3E, 0x30,       /* LD A,$30 */
    0xE0, 0x00,       /* LDH (JOYP),A */
    0x3E, 0x01,       /* LD A,1 */
    0xE0, 0x4D,       /* LDH (KEY1),A */
    0x10, 0x00,       /* STOP */
    0x21, 0x00, 0x03, /* list: LD HL,STEPS */

    /* A step, at HL. */
    0x2A,             /* step: LD A,(HL+) */
    0xB7,             /* OR A */
    0x28, 0x43,       /* JR Z,finish */
    0x3D,             /* DEC A */
    0x28, 0x2D,       /* JR Z,send */
    0x3D,             /* DEC A */
    0x28, 0x23,       /* JR Z,wait */

    /* Polls: a packet, and a frame between two of them. */
    0x2A,             /* LD A,(HL+) */
    0xE0, 0x83,       /* LDH (mask),A */
    0x2A,             /* LD A,(HL+) */
    0xE0, 0x84,       /* LDH (value),A */
    0xE5,             /* PUSH HL */
    0x21, 0x10, 0x02, /* poll: LD HL,POLL_AT */
    0x01, 0x0A, 0x00, /* LD BC,POLL_SIZE */
    0xCD, 0xBF, 0x01, /* CALL packet */
    0xCD, 0xD5, 0x01, /* CALL note */
    0xF0, 0x84,       /* LDH A,(value) */
    0x47,             /* LD B,A */
    0xF0, 0x83,       /* LDH A,(mask) */
    0xA3,             /* AND E */
    0xB8,             /* CP B */
    0x28, 0x1E,       /* JR Z,next */
    0x06, 0x01,       /* LD B,1 */
    0xCD, 0xF4, 0x01, /* CALL frames */
    0x18, 0xE4,       /* JR poll */

    0x46,             /* wait: LD B,(HL) */
    0x23,             /* INC HL */
    0xCD, 0xF4, 0x01, /* CALL frames */
    0x18, 0xCC,       /* JR step */

    /* A packet: its size and its address. */
    0x2A,             /* send: LD A,(HL+) */
    0x4F,             /* LD C,A */
    0x2A,             /* LD A,(HL+) */
    0x47,             /* LD B,A */
    0x2A,             /* LD A,(HL+) */
    0x5F,             /* LD E,A */
    0x2A,             /* LD A,(HL+) */
    0xE5,             /* PUSH HL */
    0x6B,             /* LD L,E */
    0x67,             /* LD H,A */
    0xCD, 0xBF, 0x01, /* CALL packet */
    0xCD, 0xE3, 0x01, /* CALL write */
    0xE1,             /* next: POP HL */
    0x18, 0xB9,       /* JR step */

    0x3E, 0x01,       /* finish: LD A,1 */
    0xE0, 0x82,       /* LDH (done),A */
    0x18, 0xFE,       /* JR itself */

    /* Sends BC bytes from HL. DE holds the last two answers. */
    0x53,             /* packet: LD D,E */
    0x2A,             /* LD A,(HL+) */
    0xE0, 0x01,       /* LDH (SB),A */
    0x3E, 0x81,       /* LD A,$81 */
    0xE0, 0x02,       /* LDH (SC),A */
    0xF0, 0x02,       /* busy: LDH A,(SC) */
    0x07,             /* RLCA */
    0x38, 0xFB,       /* JR C,busy */
    0xF0, 0x01,       /* LDH A,(SB) */
    0x5F,             /* LD E,A */
    0x0B,             /* DEC BC */
    0x78,             /* LD A,B */
    0xB1,             /* OR C */
    0x20, 0xEB,       /* JR NZ,packet */
    0xC9,             /* RET */

    /* Writes DE to the log, unless its last two bytes are the same. */
    0xF0, 0x80,       /* note: LDH A,(end) */
    0x6F,             /* LD L,A */
    0xF0, 0x81,       /* LDH A,(end+1) */
    0x67,             /* LD H,A */
    0x2B,             /* DEC HL */
    0x3A,             /* LD A,(HL-) */
    0xBB,             /* CP E */
    0x20, 0x03,       /* JR NZ,write */
    0x7E,             /* LD A,(HL) */
    0xBA,             /* CP D */
    0xC8,             /* RET Z */
    0xF0, 0x80,       /* write: LDH A,(end) */
    0x6F,             /* LD L,A */
    0xF0, 0x81,       /* LDH A,(end+1) */
    0x67,             /* LD H,A */
    0x7A,             /* LD A,D */
    0x22,             /* LD (HL+),A */
    0x73,             /* LD (HL),E */
    0x23,             /* INC HL */
    0x7D,             /* LD A,L */
    0xE0, 0x80,       /* LDH (end),A */
    0x7C,             /* LD A,H */
    0xE0, 0x81,       /* LDH (end+1),A */
    0xC9,             /* RET */

    /* Waits for B VBlanks. */
    0xAF,             /* frames: XOR A */
    0xE0, 0x0F,       /* LDH (IF),A */
    0xF0, 0x0F,       /* line: LDH A,(IF) */
    0x0F,             /* RRCA */
    0x30, 0xFB,       /* JR NC,line */
    0x05,             /* DEC B */
    0x20, 0xF5,       /* JR NZ,frames */
    0xC9,             /* RET */
};
/* clang-format on */

_Static_assert(0x0150u + sizeof program <= SPEED, "the program fits");

/* A place in the ROM for size bytes, up to limit; stops the program if there
 * is none. */
static uint8_t *take(printer_rom *p, unsigned *at, size_t size, unsigned limit)
{
    uint8_t *place = p->rom + *at;

    if (size > limit - *at) {
        fprintf(stderr, "printer_rom: out of room at $%04X\n", *at);
        exit(2);
    }
    *at += (unsigned)size;
    return place;
}

/* The packet with room for its answer: two bytes of 0. */
static void make_packet(uint8_t *out, uint8_t command, uint8_t compression,
                        const uint8_t *data, size_t length)
{
    unsigned sum = 0;
    size_t i;

    out[0] = 0x88u;
    out[1] = 0x33u;
    out[2] = command;
    out[3] = compression;
    out[4] = (uint8_t)(length & 0xFFu);
    out[5] = (uint8_t)(length >> 8);
    if (length != 0u)
        memcpy(out + 6u, data, length);
    for (i = 2; i < 6u + length; i++)
        sum += out[i];
    out[6u + length] = (uint8_t)(sum & 0xFFu);
    out[7u + length] = (uint8_t)(sum >> 8 & 0xFFu);
    out[8u + length] = out[9u + length] = 0u;
}

void printer_rom_begin(printer_rom *p, uint8_t *rom, int double_speed)
{
    static const uint8_t entry[] = {0x00, 0xC3, 0x50, 0x01}; /* JP $0150 */

    memset(rom, 0x00, GBSC_ROM_SIZE);
    memcpy(rom + 0x0100u, entry, sizeof entry);
    memcpy(rom + 0x0150u, program, sizeof program);
    make_packet(rom + POLL_AT, POLL, 0u, NULL, 0u);
    rom[SPEED] = double_speed ? 1u : 0u;
    rom[0x0143] = double_speed ? 0x80u : 0x00u; /* Pan Docs, "CGB flag" */
    p->rom = rom;
    p->step = STEPS;
    p->packet = PACKETS;
}

void printer_rom_send(printer_rom *p, uint8_t command, uint8_t compression,
                      const uint8_t *data, size_t length)
{
    size_t size = length + 10u;
    unsigned at = p->packet;
    uint8_t *packet = take(p, &p->packet, size, GBSC_ROM_SIZE);
    uint8_t *step = take(p, &p->step, 5u, PACKETS);

    make_packet(packet, command, compression, data, length);
    step[0] = STEP_SEND;
    step[1] = (uint8_t)(size & 0xFFu);
    step[2] = (uint8_t)(size >> 8);
    step[3] = (uint8_t)(at & 0xFFu);
    step[4] = (uint8_t)(at >> 8);
}

void printer_rom_wait(printer_rom *p, uint8_t frames)
{
    uint8_t *step = take(p, &p->step, 2u, PACKETS);

    step[0] = STEP_WAIT;
    step[1] = frames;
}

void printer_rom_poll(printer_rom *p, uint8_t mask, uint8_t value)
{
    uint8_t *step = take(p, &p->step, 3u, PACKETS);

    step[0] = STEP_POLL;
    step[1] = mask;
    step[2] = value;
}

void printer_rom_finish(printer_rom *p)
{
    *take(p, &p->step, 1u, PACKETS) = STEP_END;
    gbsc_rom_finish(p->rom, "GB-C PRINTER");
}

/* How many bytes from data on are equal to the first, up to most. */
static size_t run_at(const uint8_t *data, size_t length, size_t most)
{
    size_t n = 1;

    while (n < length && n < most && data[n] == data[0])
        n++;
    return n;
}

size_t printer_rom_compress(uint8_t *out, size_t size, const uint8_t *data,
                            size_t length)
{
    size_t from = 0, to = 0;

    while (from < length) {
        size_t n = run_at(data + from, length - from, 129u);

        if (to + 129u > size) {
            fprintf(stderr, "printer_rom: no room to compress\n");
            exit(2);
        }
        if (n >= 2u) {
            out[to++] = (uint8_t)(0x80u + n - 2u);
            out[to++] = data[from];
        } else {
            while (from + n < length && n < 128u
                   && run_at(data + from + n, length - from - n, 2u) == 1u)
                n++;
            out[to++] = (uint8_t)(n - 1u);
            memcpy(out + to, data + from, n);
            to += n;
        }
        from += n;
    }
    return to;
}
