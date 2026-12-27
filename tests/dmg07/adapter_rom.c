/*
 * adapter_rom.c - the synthetic ROM of the Four Player Adapter's tests.
 * See adapter_rom.h. SM83 opcodes from Pan Docs ("CPU Instruction Set"),
 * the protocol from Pan Docs ("4-Player Adapter") and
 * docs/research/phase-17.md, M5.
 */
#include "adapter_rom.h"

#include "rom.h"

#include <string.h>

/* The settings, which the program reads at P_RATE and on. */
#define SETTINGS 0x0300u
/* Where the program jumps to arm as the transmission starts. */
#define STARTED  0x01EDu

/* At $0150. It polls SC, with no interrupts and no stack. In high RAM:
 *   $80 port     its number, 1 to 4, as the adapter gives it
 *   $81 tag      port - 1 in bits 6-7, for its data
 *   $82 state    0 in the ping, 4 in the transmission
 *   $83 pos      the place in its packet of the byte to come; in the
 *                ping, 0 also before the first header
 *   $84 pings    headers of this ping
 *   $85 packets  whole packets of this transmission
 *   $86 count    $CC in a row in the ping; then data bytes sent
 *   $87 ask      not 0 while it asks for the transmission
 *   $88 ones     not 0 once a byte of the packet was not $FF
 *   $89 rounds   transmissions that have ended */
/* clang-format off */
static const uint8_t program[] = {
    /* HRAM and the reply at 0, HL at the log. */
    0xF3,             /* start: DI */
    0x21, 0x00, 0xC0, /* LD HL,$C000 */
    0xAF,             /* XOR A */
    0x57,             /* LD D,A */
    0xE0, 0xFF,       /* LDH (IE),A */
    0x0E, 0x80,       /* LD C,$80 */
    0xE2,             /* clear: LDH (C),A */
    0x0C,             /* INC C */
    0xCB, 0x61,       /* BIT 4,C */
    0x28, 0xFA,       /* JR Z,clear */

    /* Sends D and waits for the byte: it goes to the log and to E. B is its
     * place in its packet, and the next reply is $00 until set below. */
    0x7A,             /* arm: LD A,D */
    0xE0, 0x01,       /* LDH (SB),A */
    0x3E, 0x80,       /* LD A,$80 */
    0xE0, 0x02,       /* LDH (SC),A */
    0xF0, 0x02,       /* wait: LDH A,(SC) */
    0x07,             /* RLCA */
    0x38, 0xFB,       /* JR C,wait */
    0xF0, 0x01,       /* LDH A,(SB) */
    0x22,             /* LD (HL+),A */
    0x5F,             /* LD E,A */
    0xF0, 0x83,       /* LDH A,(pos) */
    0x47,             /* LD B,A */
    0x16, 0x00,       /* LD D,0 */
    0xF0, 0x82,       /* LDH A,(state) */
    0xB7,             /* OR A */
    0x20, 0x76,       /* JR NZ,data */

    /* The ping. Any byte but $CC ends a run of them. */
    0x7B,             /* LD A,E */
    0xFE, 0xCC,       /* CP $CC */
    0x28, 0x58,       /* JR Z,indicator */
    0xAF,             /* XOR A */
    0xE0, 0x86,       /* LDH (count),A */
    0x7B,             /* LD A,E */
    0xFE, 0xFE,       /* CP $FE */
    0x20, 0x1D,       /* JR NZ,noheader */

    /* The header. At the PINGS-th, the console of port START asks. */
    0xF0, 0x84,       /* LDH A,(pings) */
    0x3C,             /* INC A */
    0xE0, 0x84,       /* LDH (pings),A */
    0x47,             /* LD B,A */
    0xFA, 0x02, 0x03, /* LD A,(P_PINGS) */
    0xB8,             /* CP B */
    0x20, 0x0B,       /* JR NZ,first */
    0xFA, 0x04, 0x03, /* LD A,(P_START) */
    0x4F,             /* LD C,A */
    0xF0, 0x80,       /* LDH A,(port) */
    0xB9,             /* CP C */
    0x20, 0x02,       /* JR NZ,first */
    0xE0, 0x87,       /* LDH (ask),A */
    0x06, 0x00,       /* first: LD B,0 */
    0x16, 0x88,       /* LD D,$88 */
    0x18, 0x26,       /* JR reply */

    /* A status byte, or a stray one before the first header. */
    0x78,             /* noheader: LD A,B */
    0xB7,             /* OR A */
    0x28, 0xB8,       /* JR Z,arm */
    0xFE, 0x03,       /* CP 3 */
    0x28, 0x18,       /* JR Z,last */
    0xFE, 0x01,       /* CP 1 */
    0x20, 0x0E,       /* JR NZ,second */
    0x7B,             /* LD A,E */
    0xE6, 0x07,       /* AND 7 */
    0xE0, 0x80,       /* LDH (port),A */
    0x3D,             /* DEC A */
    0x0F,             /* RRCA */
    0x0F,             /* RRCA */
    0xE0, 0x81,       /* LDH (tag),A */
    0x16, 0x88,       /* LD D,$88 */
    0x18, 0x0C,       /* JR reply */
    0xFA, 0x00, 0x03, /* second: LD A,(P_RATE) */
    0x57,             /* LD D,A */
    0x18, 0x06,       /* JR reply */
    0xFA, 0x01, 0x03, /* last: LD A,(P_SIZE) */
    0x57,             /* LD D,A */
    0x06, 0xFF,       /* LD B,$FF */

    /* While it asks, every reply is $AA. */
    0xF0, 0x87,       /* reply: LDH A,(ask) */
    0xB7,             /* OR A */
    0x28, 0x02,       /* JR Z,step */
    0x16, 0xAA,       /* LD D,$AA */
    0x78,             /* step: LD A,B */
    0x3C,             /* INC A */
    0xE0, 0x83,       /* LDH (pos),A */
    0x18, 0x89,       /* JR arm */

    /* The fourth $CC starts the transmission. */
    0xF0, 0x86,       /* indicator: LDH A,(count) */
    0x3C,             /* INC A */
    0xE0, 0x86,       /* LDH (count),A */
    0xFE, 0x04,       /* CP 4 */
    0x20, 0x80,       /* JR NZ,arm */
    0xE0, 0x82,       /* LDH (state),A */
    0xAF,             /* XOR A */
    0xE0, 0x86,       /* LDH (count),A */
    0xE0, 0x87,       /* LDH (ask),A */
    0xE0, 0x83,       /* LDH (pos),A */
    0xE0, 0x85,       /* LDH (packets),A */
    0xE0, 0x88,       /* LDH (ones),A */
    0xC3, 0x60, 0x01, /* JP arm (STARTED) */

    /* The transmission. ones stays 0 while the packet is all $FF. */
    0x7B,             /* data: LD A,E */
    0x3C,             /* INC A */
    0x28, 0x02,       /* JR Z,ones */
    0xE0, 0x88,       /* LDH (ones),A */
    0xFA, 0x05, 0x03, /* ones: LD A,(P_RETURN) */
    0x4F,             /* LD C,A */
    0xF0, 0x80,       /* LDH A,(port) */
    0xB9,             /* CP C */
    0x20, 0x12,       /* JR NZ,mine */
    0xFA, 0x03, 0x03, /* LD A,(P_PACKETS) */
    0x4F,             /* LD C,A */
    0xF0, 0x85,       /* LDH A,(packets) */
    0xB9,             /* CP C */
    0x20, 0x09,       /* JR NZ,mine */
    0x78,             /* LD A,B */
    0xFE, 0x04,       /* CP 4 */
    0x30, 0x1A,       /* JR NC,next */
    0x16, 0xFF,       /* LD D,$FF */
    0x18, 0x16,       /* JR next */

    /* The other replies: SIZE bytes of data, then $00. */
    0xFA, 0x01, 0x03, /* mine: LD A,(P_SIZE) */
    0x4F,             /* LD C,A */
    0x78,             /* LD A,B */
    0xB9,             /* CP C */
    0x30, 0x0E,       /* JR NC,next */
    0xF0, 0x86,       /* LDH A,(count) */
    0x4F,             /* LD C,A */
    0x3C,             /* INC A */
    0xE0, 0x86,       /* LDH (count),A */
    0x79,             /* LD A,C */
    0xE6, 0x1F,       /* AND $1F */
    0x4F,             /* LD C,A */
    0xF0, 0x81,       /* LDH A,(tag) */
    0xB1,             /* OR C */
    0x57,             /* LD D,A */

    /* The end of a packet; one of nothing but $FF is the way back. */
    0x04,             /* next: INC B */
    0xFA, 0x01, 0x03, /* LD A,(P_SIZE) */
    0x87,             /* ADD A,A */
    0x87,             /* ADD A,A */
    0xB8,             /* CP B */
    0x78,             /* LD A,B */
    0x20, 0x19,       /* JR NZ,same */
    0xF0, 0x85,       /* LDH A,(packets) */
    0x3C,             /* INC A */
    0xE0, 0x85,       /* LDH (packets),A */
    0xF0, 0x88,       /* LDH A,(ones) */
    0xB7,             /* OR A */
    0x20, 0x0C,       /* JR NZ,again */
    0xE0, 0x82,       /* LDH (state),A */
    0xE0, 0x84,       /* LDH (pings),A */
    0xE0, 0x86,       /* LDH (count),A */
    0x57,             /* LD D,A */
    0xF0, 0x89,       /* LDH A,(rounds) */
    0x3C,             /* INC A */
    0xE0, 0x89,       /* LDH (rounds),A */
    0xAF,             /* again: XOR A */
    0xE0, 0x88,       /* LDH (ones),A */
    0xE0, 0x83,       /* same: LDH (pos),A */
    0xC3, 0x60, 0x01, /* JP arm */
};
/* clang-format on */

void adapter_rom_make(uint8_t *rom, const adapter_rom_settings *s)
{
    static const uint8_t entry[] = {0x00, 0xC3, 0x50, 0x01}; /* JP $0150 */

    memset(rom, 0x00, GBSC_ROM_SIZE);
    memcpy(rom + 0x0100u, entry, sizeof entry);
    memcpy(rom + 0x0150u, program, sizeof program);
    rom[SETTINGS] = s->rate;
    rom[SETTINGS + 1u] = s->size;
    rom[SETTINGS + 2u] = s->pings;
    rom[SETTINGS + 3u] = s->packets;
    rom[SETTINGS + 4u] = s->start;
    rom[SETTINGS + 5u] = s->back;
    gbsc_rom_finish(rom, "GB-C ADAPTER");
}

void adapter_rom_wait(uint8_t *rom, uint16_t turns)
{
    static const uint8_t entry[] = {0x00, 0xC3, 0x10, 0x03}; /* JP $0310 */
    const uint8_t loop[] = {
        0x01, (uint8_t)turns, (uint8_t)(turns >> 8), /* LD BC,turns */
        0x0B,                                        /* wait: DEC BC */
        0x78,                                        /* LD A,B */
        0xB1,                                        /* OR C */
        0x20, 0xFB,                                  /* JR NZ,wait */
        0xC3, 0x50,           0x01,                  /* JP $0150 */
    };

    memcpy(rom + 0x0100u, entry, sizeof entry);
    memcpy(rom + 0x0310u, loop, sizeof loop);
    gbsc_rom_finish(rom, "GB-C ADAPTER");
}

void adapter_rom_hang(uint8_t *rom, uint8_t port)
{
    static const uint8_t entry[] = {0xC3, 0x30, 0x03}; /* JP $0330 */
    const uint8_t jr = port == 0u ? 0x18u : 0x28u;     /* JR or JR Z, itself */
    const uint8_t stop[] = {
        0xF0, 0x80,       /* LDH A,(port) */
        0xFE, port,       /* CP port */
        jr,   0xFE,       /* the stop */
        0xC3, 0x60, 0x01, /* JP arm */
    };

    memcpy(rom + STARTED, entry, sizeof entry);
    memcpy(rom + 0x0330u, stop, sizeof stop);
    gbsc_rom_finish(rom, "GB-C ADAPTER");
}

uint8_t adapter_rom_data(unsigned port, unsigned n)
{
    return (uint8_t)(port << 6 | (n & 0x1Fu));
}
