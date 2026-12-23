/*
 * sgb_rom.c - the synthetic SGB ROMs. See sgb_rom.h. SM83 opcodes from Pan
 * Docs ("CPU Instruction Set"); the packet's bits from Pan Docs ("Command
 * Packet Transfers"): P14 and P15 low for the reset pulse, P14 low for a
 * 0 and P15 low for a 1, both high between bits, and a 0 for the stop
 * bit; the commands from Pan Docs ("Palette Commands", "Color Attribute
 * Commands", "MASK_EN").
 *
 * The program numbers the screen's 360 cells, 20 to a row, with the
 * tiles 0 to 255 and round again, so that the screen shows the 4 KiB at
 * $8000 as a transfer reads them, and runs a table at $0400 of entries of
 * four kinds: 1, the 16 bytes of a packet to send; 2, a byte for BGP; 3, a
 * count of frames to wait; 4, the address of 4 KiB to copy to $8000 with
 * the LCD off; 0 ends it. $7000 holds a tile of eight columns, two of
 * each shade, 256 times: the picture between transfers.
 */
#include "sgb_rom.h"

#include "rom.h"

#include <string.h>

#define TABLE  0x0400u
#define MAIN   0x0180u
#define PACKET 0x0193u
#define TO_BGP 0x0198u
#define FRAMES 0x019Eu
#define SEND   0x0200u
#define LOAD   0x0240u

#define STRIPES 0x7000u
#define BLOCK   0x1000u

#define PACKET_SIZE 16u

#define LO(a) ((a) & 0xFFu)
#define HI(a) ((a) >> 8)

/* clang-format off */
static const uint8_t start[] = {
    0xF3,                   /* 0150 DI */
    0xF0, 0x44, 0xFE, 0x90, /* 0151 LDH A,(LY); CP 144 */
    0x20, 0xFA,             /* 0155 JR NZ,-6 */
    0xAF, 0xE0, 0x40,       /* 0157 XOR A; LDH (LCDC),A: the LCD off */
    0x21, 0x00, 0x98,       /* 015A LD HL,$9800: the map */
    0x11, 0x0C, 0x00,       /* 015D LD DE,12 */
    0x06, 0x12, 0xAF,       /* 0160 LD B,18; XOR A */
    0x0E, 0x14,             /* 0163 LD C,20: a row */
    0x22, 0x3C, 0x0D,       /* 0165 LD (HL+),A; INC A; DEC C */
    0x20, 0xFB,             /* 0168 JR NZ,-5 */
    0x19, 0x05, 0x20, 0xF5, /* 016A ADD HL,DE; DEC B; JR NZ,-11 */
    0x3E, 0xE4, 0xE0, 0x47, /* 016E LD A,$E4; LDH (BGP),A */
    0x21, LO(TABLE), HI(TABLE), /* 0172 LD HL,the table */
    0xC3, LO(MAIN), HI(MAIN),   /* 0175 JP the next entry */
};

static const uint8_t main_loop[] = {
    0x2A, 0xB7, 0x28, 0xFE, /* 0180 LD A,(HL+); OR A; JR Z,-2: the end */
    0x3D, 0xCA, LO(PACKET), HI(PACKET), /* 0184 DEC A; JP Z,a packet */
    0x3D, 0xCA, LO(TO_BGP), HI(TO_BGP), /* 0188 DEC A; JP Z,BGP */
    0x3D, 0xCA, LO(FRAMES), HI(FRAMES), /* 018C DEC A; JP Z,frames */
    0xC3, LO(LOAD), HI(LOAD),           /* 0190 JP the load */
    0xCD, LO(SEND), HI(SEND),           /* 0193 CALL send */
    0x18, 0xE8,             /* 0196 JR -24: the next entry */
    0x2A, 0xE0, 0x47,       /* 0198 LD A,(HL+); LDH (BGP),A */
    0xC3, LO(MAIN), HI(MAIN), /* 019B JP the next entry */
    0x2A, 0x47,             /* 019E LD A,(HL+); LD B,A: B frames */
    0xF0, 0x44, 0xFE, 0x90, /* 01A0 LDH A,(LY); CP 144 */
    0x20, 0xFA,             /* 01A4 JR NZ,-6 */
    0xF0, 0x44, 0xFE, 0x91, /* 01A6 LDH A,(LY); CP 145 */
    0x20, 0xFA,             /* 01AA JR NZ,-6 */
    0x05, 0x20, 0xF1,       /* 01AC DEC B; JR NZ,-15 */
    0xC3, LO(MAIN), HI(MAIN), /* 01AF JP the next entry */
};

/* Sends the packet at HL, bit 0 of each byte first. */
static const uint8_t send[] = {
    0xAF, 0xE0, 0x00,       /* 0200 XOR A; LDH (P1),A: the reset pulse */
    0x3E, 0x30, 0xE0, 0x00, /* 0203 LD A,$30; LDH (P1),A */
    0x06, 0x10,             /* 0207 LD B,16 */
    0x1E, 0x08, 0x2A, 0x57, /* 0209 LD E,8; LD A,(HL+); LD D,A */
    0xCB, 0x42,             /* 020D BIT 0,D */
    0x3E, 0x10, 0x20, 0x02, /* 020F LD A,$10; JR NZ,+2: a 1 */
    0x3E, 0x20,             /* 0213 LD A,$20: a 0 */
    0xE0, 0x00,             /* 0215 LDH (P1),A */
    0x3E, 0x30, 0xE0, 0x00, /* 0217 LD A,$30; LDH (P1),A */
    0xCB, 0x3A, 0x1D,       /* 021B SRL D; DEC E */
    0x20, 0xED,             /* 021E JR NZ,-19: the next bit */
    0x05, 0x20, 0xE6,       /* 0220 DEC B; JR NZ,-26: the next byte */
    0x3E, 0x20, 0xE0, 0x00, /* 0223 LD A,$20; LDH (P1),A: the stop bit */
    0x3E, 0x30, 0xE0, 0x00, /* 0227 LD A,$30; LDH (P1),A */
    0xC9,                   /* 022B RET */
};

/* Copies the 4 KiB the entry names to $8000, the LCD off from line 144,
 * unless it is off already, until they are in, and waits for line 145 of
 * the frame the LCD starts. The SGB counts the lines it is handed and
 * starts again only after line 153 (SameBoy, Core/display.c:2142, 2246),
 * so that frame's lines are counted from 145 on and no picture is whole
 * until the next one; a second load in that frame would turn the LCD off
 * with the count at 32, and from then on the lines land 32 rows down.
 * There SameBoy's two ways of drawing a line disagree: its batched one
 * goes to the row LY names (render_line_sgb(), Core/display.c:1386-1388)
 * and its pixel by pixel one to the row counted (752, 776). */
static const uint8_t load[] = {
    0xF0, 0x40, 0x07,       /* 0240 LDH A,(LCDC); RLCA */
    0x30, 0x06,             /* 0243 JR NC,+6: the LCD is off */
    0xF0, 0x44, 0xFE, 0x90, /* 0245 LDH A,(LY); CP 144 */
    0x20, 0xFA,             /* 0249 JR NZ,-6 */
    0xAF, 0xE0, 0x40,       /* 024B XOR A; LDH (LCDC),A */
    0x2A, 0x5F, 0x2A, 0x57, /* 024E LD A,(HL+); LD E,A; LD A,(HL+); LD D,A */
    0xE5,                   /* 0252 PUSH HL */
    0x21, 0x00, 0x80,       /* 0253 LD HL,$8000 */
    0x01, 0x00, 0x10,       /* 0256 LD BC,$1000 */
    0x1A, 0x13, 0x22, 0x0B, /* 0259 LD A,(DE); INC DE; LD (HL+),A; DEC BC */
    0x78, 0xB1, 0x20, 0xF8, /* 025D LD A,B; OR C; JR NZ,-8 */
    0xE1,                   /* 0261 POP HL */
    0x3E, 0x91, 0xE0, 0x40, /* 0262 LD A,$91; LDH (LCDC),A: the LCD on */
    0xF0, 0x44, 0xFE, 0x90, /* 0266 LDH A,(LY); CP 144 */
    0x20, 0xFA,             /* 026A JR NZ,-6 */
    0xF0, 0x44, 0xFE, 0x91, /* 026C LDH A,(LY); CP 145 */
    0x20, 0xFA,             /* 0270 JR NZ,-6 */
    0xC3, LO(MAIN), HI(MAIN), /* 0272 JP the next entry */
};
/* clang-format on */

/* The table under way. */
typedef struct {
    uint8_t *rom;
    size_t at;
} table;

static void entry(table *t, uint8_t kind, uint8_t value)
{
    t->rom[t->at++] = kind;
    t->rom[t->at++] = value;
}

#define BGP(t, value) entry((t), 2u, (value))
#define WAIT(t, n)    entry((t), 3u, (n))

/* The 4 KiB at address become the screen. */
static void show(table *t, unsigned address)
{
    entry(t, 4u, (uint8_t)LO(address));
    t->rom[t->at++] = (uint8_t)HI(address);
}

/* A command of n bytes after its first, in as many packets as its first
 * byte's low three bits say, and wait frames after it. */
static void command_wait(table *t, uint8_t first, const uint8_t *bytes,
                         size_t n, uint8_t wait)
{
    uint8_t all[7u * PACKET_SIZE] = {0};
    unsigned i, packets = first & 7u;

    all[0] = first;
    memcpy(all + 1, bytes, n);
    for (i = 0; i < packets; i++) {
        t->rom[t->at++] = 1u;
        memcpy(t->rom + t->at, all + i * PACKET_SIZE, PACKET_SIZE);
        t->at += PACKET_SIZE;
    }
    if (wait != 0u)
        WAIT(t, wait);
}

static void command(table *t, uint8_t first, const uint8_t *bytes, size_t n)
{
    command_wait(t, first, bytes, n, 3u);
}

#define COMMAND(t, first, ...)                                                 \
    do {                                                                       \
        static const uint8_t bytes_[] = {__VA_ARGS__};                         \
        command((t), (first), bytes_, sizeof bytes_);                          \
    } while (0)

/* Four palettes told apart: PAL01 and PAL23. */
static void four_palettes(table *t)
{
    COMMAND(t, 0x01u, 0xFFu, 0x7Fu, 0x1Fu, 0x00u, 0x10u, 0x00u, 0x08u, 0x00u,
            0xE0u, 0x03u, 0x00u, 0x02u, 0x00u, 0x01u);
    COMMAND(t, 0x09u, 0xFFu, 0x7Fu, 0x00u, 0x7Cu, 0x00u, 0x40u, 0x00u, 0x20u,
            0xFFu, 0x03u, 0x10u, 0x02u, 0x08u, 0x01u);
}

static void palettes(table *t)
{
    /* Columns 0-5 in palette 1, 6 in 2, the rest in 3; rows 0-3 in 0. */
    COMMAND(t, 0x31u, 0x27u, 0x06u);
    COMMAND(t, 0x29u, 0x04u, 0x80u, 0x81u, 0x82u, 0x83u);
    four_palettes(t);
    /* PAL03 and PAL12, bit 15 set in some colours. */
    COMMAND(t, 0x11u, 0x1Fu, 0x80u, 0x45u, 0x23u, 0xCDu, 0xABu, 0x01u, 0xEFu,
            0x10u, 0x32u, 0x54u, 0x76u, 0x98u, 0xBAu);
    COMMAND(t, 0x19u, 0xE0u, 0x83u, 0x11u, 0x11u, 0x22u, 0x22u, 0x33u, 0x33u,
            0x44u, 0x44u, 0x55u, 0x55u, 0x66u, 0x66u);
    /* Not commands of the library: DATA_SND, a mute SOUND, an unknown
     * one, and a first byte that asks for no packets, sent as one. */
    COMMAND(t, 0x79u, 0x00u, 0x08u, 0x00u, 0x0Bu, 0xA9u, 0xE7u, 0x9Fu);
    COMMAND(t, 0x41u, 0x80u, 0x80u, 0x00u, 0x00u);
    COMMAND(t, 0xE1u, 0x12u, 0x34u);
    t->rom[t->at++] = 1u;
    t->rom[t->at] = 0x08u; /* PAL23 with no packets */
    t->rom[t->at + 1u] = 0x1Fu;
    t->at += PACKET_SIZE;
    WAIT(t, 3u);
    COMMAND(t, 0x01u, 0x00u, 0x7Cu, 0xFFu, 0xFFu, 0x00u, 0x00u, 0xE0u, 0x7Fu,
            0x1Fu, 0x7Cu, 0xFFu, 0x03u, 0x00u, 0x00u);
}

static void attr_blk(table *t)
{
    unsigned control;
    uint8_t many[1u + 19u * 6u];
    size_t i;

    /* Every mix of the control bits, the rectangle moving. */
    for (control = 0; control < 8u; control++) {
        uint8_t set[7] = {0x01u, 0x00u, 0x39u, 0x00u, 0x00u, 0x00u, 0x00u};

        set[1] = (uint8_t)control;
        set[3] = (uint8_t)(1u + control);
        set[4] = (uint8_t)(control * 2u);
        set[5] = (uint8_t)(6u + control * 2u);
        set[6] = (uint8_t)(3u + control * 2u);
        command(t, 0x21u, set, sizeof set);
        set[2] = 0x1Bu;
        set[3] |= 0xE0u; /* bits 7-5 of a coordinate are not read */
        set[4] |= 0x20u;
        set[5] |= 0x40u;
        set[6] |= 0x80u;
        command(t, 0x21u, set, sizeof set);
    }
    /* On the edges, one cell, a line, inside out, off the screen. */
    COMMAND(t, 0x21u, 0x01u, 0x07u, 0x24u, 0x00u, 0x00u, 0x13u, 0x11u);
    COMMAND(t, 0x21u, 0x01u, 0x07u, 0x1Bu, 0x05u, 0x05u, 0x05u, 0x05u);
    COMMAND(t, 0x21u, 0x01u, 0x03u, 0x0Eu, 0x02u, 0x09u, 0x11u, 0x09u);
    COMMAND(t, 0x21u, 0x01u, 0x07u, 0x39u, 0x0Cu, 0x0Cu, 0x04u, 0x04u);
    COMMAND(t, 0x21u, 0x01u, 0x07u, 0x06u, 0x12u, 0x10u, 0x1Fu, 0x1Fu);
    COMMAND(t, 0x21u, 0x01u, 0x02u, 0x0Cu, 0x14u, 0x12u, 0x1Fu, 0x1Fu);
    /* Two sets in one packet and three in two. */
    COMMAND(t, 0x21u, 0x02u, 0x01u, 0x01u, 0x01u, 0x01u, 0x08u, 0x08u, 0x04u,
            0x20u, 0x03u, 0x03u, 0x0Au, 0x0Au);
    COMMAND(t, 0x22u, 0x03u, 0x02u, 0x04u, 0x00u, 0x00u, 0x13u, 0x11u, 0x02u,
            0x08u, 0x02u, 0x02u, 0x11u, 0x0Fu, 0x02u, 0x0Cu, 0x04u, 0x04u,
            0x0Fu, 0x0Du);
    /* 18 sets are the most a command holds; 19 are no command. */
    many[0] = 0x12u;
    for (i = 0; i < 19u; i++) {
        uint8_t *set = many + 1u + i * 6u;

        set[0] = 0x02u;
        set[1] = (uint8_t)((i % 3u + 1u) << 2);
        set[2] = set[3] = (uint8_t)(i / 2u);
        set[4] = (uint8_t)(19u - i / 2u);
        set[5] = (uint8_t)(17u - i / 2u);
    }
    command(t, 0x27u, many, sizeof many - 6u);
    many[0] = 0x13u;
    for (i = 0; i < 19u; i++)
        many[1u + i * 6u] = 0x07u;
    command(t, 0x27u, many, 7u * PACKET_SIZE - 1u); /* the 19th cut short */
}

static void attributes(table *t)
{
    uint8_t run[1u + 111u];
    unsigned line;
    size_t i;

    four_palettes(t);
    attr_blk(t);
    /* ATTR_DIV at every row and column, past the edges too. */
    for (line = 0; line < 32u; line += 3u) {
        uint8_t div[2] = {0x6Cu, 0x00u};

        div[1] = (uint8_t)(line | 0xE0u);
        command(t, 0x31u, div, sizeof div);
        div[0] = 0x39u;
        command(t, 0x31u, div, sizeof div);
    }
    /* ATTR_LIN: rows and columns, the last of each, the ones past them
     * that SameBoy skips (rows 19-31, columns 21-31), and row 18 and
     * column 20, which it takes: column 20 is column 0 of the rows 1 to
     * 17. */
    COMMAND(t, 0x29u, 0x01u, 0x34u);
    COMMAND(t, 0x29u, 0x02u, 0xD2u, 0x54u);
    COMMAND(t, 0x29u, 0x05u, 0x80u, 0xB1u, 0x45u, 0x73u, 0xE0u);
    COMMAND(t, 0x29u, 0x06u, 0x93u, 0xBFu, 0x35u, 0x5Fu, 0xC8u, 0x28u);
    COMMAND(t, 0x2Au, 0x14u, 0x00u, 0x21u, 0x42u, 0x63u, 0x04u, 0x25u, 0x46u,
            0x67u, 0x08u, 0x29u, 0x4Au, 0x6Bu, 0x0Cu, 0x2Du, 0x4Eu, 0x6Fu,
            0x10u, 0x31u, 0x52u, 0x73u);
    /* 110 sets are the most a command holds; 111 are no command. */
    run[0] = 110u;
    for (i = 0; i < 110u; i++)
        run[1u + i] = (uint8_t)((i & 1u) << 7 | (i % 3u + 1u) << 5
                                | (i & 1u ? i % 18u : i % 20u));
    command(t, 0x2Fu, run, 111u);
    run[0] = 111u;
    for (i = 0; i < 110u; i++)
        run[1u + i] &= 0x9Fu;
    command(t, 0x2Fu, run, 111u);
    /* ATTR_CHR: across and down, over an edge, to the last cell and
     * past it, from off the screen, and the whole screen. */
    COMMAND(t, 0x39u, 0x12u, 0x00u, 0x05u, 0x00u, 0x00u, 0x6Cu, 0x40u);
    COMMAND(t, 0x39u, 0x00u, 0x10u, 0x04u, 0x00u, 0x01u, 0xE7u);
    COMMAND(t, 0x39u, 0x11u, 0x11u, 0x10u, 0x00u, 0x00u, 0x1Bu, 0x1Bu, 0xFFu,
            0xFFu);
    COMMAND(t, 0x39u, 0x13u, 0x0Fu, 0x10u, 0x00u, 0x01u, 0xB1u, 0xB1u, 0xFFu,
            0xFFu);
    COMMAND(t, 0x39u, 0x14u, 0x00u, 0x04u, 0x00u, 0x00u, 0xFFu);
    COMMAND(t, 0x39u, 0x00u, 0x12u, 0x04u, 0x00u, 0x01u, 0xFFu);
    run[0] = run[1] = 0x00u;
    run[2] = 0x68u; /* 360 cells */
    run[3] = 0x01u;
    run[4] = 0x00u;
    for (i = 0; i < 90u; i++)
        run[5u + i] = (uint8_t)(0x1Bu + i * 0x47u);
    command(t, 0x3Eu, run, 5u + 90u);
    run[0] = 0x07u;
    run[1] = 0x05u;
    run[2] = 0xFFu; /* 65,535 cells from (7,5), down */
    run[3] = 0xFFu;
    run[4] = 0x01u;
    command(t, 0x3Eu, run, 5u + 90u);
}

static void mask(table *t)
{
    unsigned mode;

    four_palettes(t);
    COMMAND(t, 0x31u, 0x27u, 0x06u);
    for (mode = 0; mode < 8u; mode++) {
        static const uint8_t order[8] = {1u, 0u, 2u, 0u, 3u, 1u, 2u, 3u};
        uint8_t m = order[mode];

        if (mode == 7u)
            m |= 0xFCu; /* two bits are read */
        command(t, 0xB9u, &m, 1u);
        BGP(t, mode & 1u ? 0xE4u : 0x1Bu); /* the picture changes */
        WAIT(t, 3u);
        /* The colours and the cells change behind the mask. */
        COMMAND(t, 0x31u, 0x5Bu, 0x09u);
        COMMAND(t, 0x19u, 0x1Fu, 0x00u, 0xFFu, 0x7Fu, 0x00u, 0x7Cu, 0xE0u,
                0x03u, 0x08u, 0x21u, 0x10u, 0x42u, 0x18u, 0x63u);
        BGP(t, 0xD2u);
        WAIT(t, 3u);
        four_palettes(t);
        COMMAND(t, 0x31u, 0x27u, 0x06u);
    }
    COMMAND(t, 0xB9u, 0x00u);
}

/* Deterministic bytes for a transfer's data. */
static void noise(uint8_t *to, size_t n, uint32_t seed)
{
    size_t i;

    for (i = 0; i < n; i++) {
        seed = (seed * 1664525u + 1013904223u) & 0xFFFFFFFFu;
        to[i] = (uint8_t)(seed >> 24);
    }
}

/* A transfer: the data shown, the command, wait frames, the stripes. */
static void transfer(table *t, unsigned address, uint8_t first, uint8_t param,
                     uint8_t wait)
{
    show(t, address);
    command_wait(t, first, &param, 1u, wait);
    show(t, STRIPES);
}

/* PAL_TRN and PAL_SET, ATTR_TRN and ATTR_SET. */
static void transfers(table *t)
{
    unsigned i;

    noise(t->rom + 0x1000u, BLOCK, 1u);
    noise(t->rom + 0x2000u, BLOCK, 2u);
    noise(t->rom + 0x3000u, BLOCK, 3u);
    four_palettes(t);
    COMMAND(t, 0x31u, 0x27u, 0x06u);
    COMMAND(t, 0x29u, 0x04u, 0x80u, 0x81u, 0x82u, 0x83u);
    /* PAL_SET before any PAL_TRN: the palettes are all black. */
    COMMAND(t, 0x51u, 0x01u, 0x00u, 0x02u, 0x00u, 0x03u, 0x00u, 0x04u, 0x00u);
    four_palettes(t);
    transfer(t, 0x1000u, 0x59u, 0x00u, 4u);
    COMMAND(t, 0x51u, 0x00u, 0x00u, 0x01u, 0x00u, 0x02u, 0x00u, 0x03u, 0x00u);
    COMMAND(t, 0x51u, 0xFFu, 0x00u, 0x00u, 0x01u, 0xFFu, 0x01u, 0x80u, 0xFEu);
    COMMAND(t, 0x51u, 0x7Fu, 0xFFu, 0x10u, 0x02u, 0x10u, 0x03u, 0x10u, 0x00u);
    /* ATTR_SET before any ATTR_TRN, then the files: the first, the
     * last, the one past it, and bits 7-6 of the number. */
    COMMAND(t, 0xB1u, 0x05u);
    COMMAND(t, 0x31u, 0x27u, 0x06u);
    transfer(t, 0x2000u, 0xA9u, 0x00u, 4u);
    for (i = 0; i < 6u; i++) {
        static const uint8_t files[6] = {0x00u, 0x2Cu, 0x2Du,
                                         0x3Fu, 0x87u, 0x13u};

        command(t, 0xB1u, &files[i], 1u);
    }
    /* A file and the mask's end with PAL_SET, and with ATTR_SET. */
    COMMAND(t, 0xB9u, 0x01u);
    BGP(t, 0x1Bu);
    WAIT(t, 3u);
    COMMAND(t, 0x51u, 0x20u, 0x00u, 0x21u, 0x00u, 0x22u, 0x01u, 0x23u, 0x01u,
            0x8Au);
    COMMAND(t, 0x51u, 0x30u, 0x00u, 0x31u, 0x00u, 0x32u, 0x01u, 0x33u, 0x01u,
            0x4Bu);
    COMMAND(t, 0xB9u, 0x02u);
    COMMAND(t, 0x51u, 0x40u, 0x00u, 0x41u, 0x00u, 0x42u, 0x01u, 0x43u, 0x01u,
            0xECu);
    COMMAND(t, 0xB9u, 0x03u);
    COMMAND(t, 0xB1u, 0x21u);
    COMMAND(t, 0xB1u, 0x62u);
    BGP(t, 0xE4u);
    /* The data are read three frames after the command, whatever the
     * screen shows by then: other data follow the command at once, and
     * one and two frames later; and a second command before the first
     * one's data are read takes its place. */
    for (i = 0; i < 3u; i++) {
        uint8_t zero = 0x00u;

        show(t, 0x3000u);
        command_wait(t, 0x59u, &zero, 1u, (uint8_t)i);
        show(t, 0x1000u);
        WAIT(t, 4u);
        show(t, STRIPES);
        COMMAND(t, 0x51u, 0x05u, 0x00u, 0x06u, 0x00u, 0x07u, 0x00u, 0x08u,
                0x00u);
    }
    show(t, 0x3000u);
    COMMAND(t, 0x59u, 0x00u);
    command_wait(t, 0xA9u, (const uint8_t *)"", 1u, 4u);
    show(t, STRIPES);
    COMMAND(t, 0x51u, 0x09u, 0x00u, 0x0Au, 0x00u, 0x0Bu, 0x00u, 0x0Cu, 0x00u,
            0x83u);
}

/* CHR_TRN and PCT_TRN: a border fades in, a second takes its place,
 * and a third is sent in the middle of the second's fade. */
static void border(table *t)
{
    uint8_t *data;
    unsigned i, n;

    noise(t->rom + 0x1000u, 2u * BLOCK, 4u); /* the tiles */
    for (n = 0; n < 3u; n++) {
        data = t->rom + 0x3000u + n * BLOCK;
        noise(data, BLOCK, 5u + n);
        /* One map entry in eight keeps bits 9-8 and is not drawn, the
         * same ones in the three borders: SameBoy never clears its
         * picture, so where a border draws nothing it shows what an
         * older one drew (Core/sgb.c:755), and the library shows black. */
        for (i = 0; i < 0x400u; i++) {
            if ((i + i / 32u) % 8u != 0u)
                data[i * 2u + 1u] &= 0xFCu;
            else
                data[i * 2u + 1u] |= (uint8_t)(1u + (i + n) % 3u);
        }
    }
    four_palettes(t);
    COMMAND(t, 0x31u, 0x27u, 0x06u);
    transfer(t, 0x1000u, 0x99u, 0x00u, 4u);
    transfer(t, 0x2000u, 0x99u, 0xFFu, 4u); /* bit 0: the high tiles */
    transfer(t, 0x3000u, 0xA1u, 0x00u, 4u);
    WAIT(t, 120u);
    /* Colour 0 around the screen is the Game Boy palettes'; the masks
     * blank the screen and not the border. */
    COMMAND(t, 0x01u, 0x1Fu, 0x80u, 0x1Fu, 0x00u, 0x10u, 0x00u, 0x08u, 0x00u,
            0xE0u, 0x03u, 0x00u, 0x02u, 0x00u, 0x01u);
    COMMAND(t, 0xB9u, 0x02u);
    COMMAND(t, 0xB9u, 0x03u);
    COMMAND(t, 0xB9u, 0x00u);
    transfer(t, 0x2000u, 0x99u, 0x00u, 4u); /* the tiles swapped */
    transfer(t, 0x1000u, 0x99u, 0x01u, 4u);
    transfer(t, 0x4000u, 0xA1u, 0x00u, 4u);
    WAIT(t, 55u);
    transfer(t, 0x5000u, 0xA1u, 0x00u, 4u);
    WAIT(t, 120u);
}

/* A game that asks for no SGB functions: its commands are not taken, and
 * its title may have a palette. */
static void title(table *t)
{
    COMMAND(t, 0x01u, 0x1Fu, 0x00u, 0x1Fu, 0x00u, 0x10u, 0x00u, 0x08u, 0x00u,
            0xE0u, 0x03u, 0x00u, 0x02u, 0x00u, 0x01u);
    COMMAND(t, 0x31u, 0x27u, 0x06u);
    BGP(t, 0x1Bu);
}

int gbsc_make_sgb_rom(uint8_t *rom, const char *name)
{
    static const uint8_t jump[] = {0x00, 0xC3, 0x50, 0x01}; /* JP $0150 */
    static const struct {
        const char *name, *title;
        void (*fill)(table *);
        uint8_t cgb_flag;
    } roms[] = {
        {"sgb-palettes", NULL, palettes, 0x00u},
        {"sgb-attributes", NULL, attributes, 0x00u},
        {"sgb-mask", NULL, mask, 0x00u},
        {"sgb-transfers", NULL, transfers, 0x00u},
        {"sgb-border", NULL, border, 0x00u},
        {"sgb-border-dual", NULL, border, 0x80u},
        {"sgb-title-zelda", "ZELDA", title, 0x00u},
        {"sgb-title-kirby", "KIRBY DREAM LAND", title, 0x00u},
        {"sgb-title-none", "KIRBY DREAM LANE", title, 0x00u},
    };
    size_t n = 0, i;
    table t;

    while (n < sizeof roms / sizeof roms[0] && strcmp(name, roms[n].name) != 0)
        n++;
    if (n == sizeof roms / sizeof roms[0])
        return -1;
    t.rom = rom;
    t.at = TABLE;
    memset(rom, 0x00, GBSC_ROM_SIZE);
    for (i = 0; i < BLOCK; i += 2u) {
        rom[STRIPES + i] = 0x33u;
        rom[STRIPES + i + 1u] = 0x0Fu;
    }
    /* The console shows nothing for 210 frames; the program starts at
     * about the 135th (phase-13.md, D20). */
    show(&t, STRIPES);
    WAIT(&t, 100u);
    roms[n].fill(&t);
    memcpy(rom + 0x0100u, jump, sizeof jump);
    memcpy(rom + 0x0150u, start, sizeof start);
    memcpy(rom + MAIN, main_loop, sizeof main_loop);
    memcpy(rom + SEND, send, sizeof send);
    memcpy(rom + LOAD, load, sizeof load);
    if (roms[n].title == NULL) {
        rom[0x0143] = roms[n].cgb_flag;
        rom[0x0146] = 0x03u; /* SGB functions */
        rom[0x014B] = 0x33u; /* the new licensee code they need */
        gbsc_rom_finish(rom, "GB-C SGB");
    } else {
        /* 16 bytes of title, the last where the CGB flag is. */
        strncpy((char *)rom + 0x0134u, roms[n].title, 16u);
        gbsc_rom_finish(rom, "");
    }
    return 0;
}
