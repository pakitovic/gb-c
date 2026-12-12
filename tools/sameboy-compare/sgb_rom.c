/*
 * sgb_rom.c - the synthetic SGB ROMs. See sgb_rom.h. SM83 opcodes from Pan
 * Docs ("CPU Instruction Set"); the packet's bits from Pan Docs ("Command
 * Packet Transfers"): P14 and P15 low for the reset pulse, P14 low for a
 * 0 and P15 low for a 1, both high between bits, and a 0 for the stop
 * bit; the commands from Pan Docs ("Palette Commands", "Color Attribute
 * Commands", "MASK_EN").
 *
 * The program runs a table at $0400 of entries of three kinds: 1, the 16
 * bytes of a packet to send, followed by three frames; 2, a byte for BGP;
 * 3, a count of frames to wait; 0 ends it.
 */
#include "sgb_rom.h"

#include "rom.h"

#include <string.h>

#define TABLE 0x0400u
#define SEND  0x0200u
#define WAIT  0x01A0u
#define MAIN  0x0180u

#define PACKET 16u

/* clang-format off */
static const uint8_t start[] = {
    0xF3,                   /* 0150 DI */
    0xF0, 0x44, 0xFE, 0x90, /* 0151 LDH A,(LY); CP 144 */
    0x20, 0xFA,             /* 0155 JR NZ,-6 */
    0xAF, 0xE0, 0x40,       /* 0157 XOR A; LDH (LCDC),A: the LCD off */
    0x21, 0x00, 0x80,       /* 015A LD HL,$8000: tile 0 */
    0x06, 0x08,             /* 015D LD B,8 */
    0x3E, 0x33, 0x22,       /* 015F LD A,$33; LD (HL+),A */
    0x3E, 0x0F, 0x22,       /* 0162 LD A,$0F; LD (HL+),A */
    0x05, 0x20, 0xF7,       /* 0165 DEC B; JR NZ,-9 */
    0x21, 0x00, 0x98,       /* 0168 LD HL,$9800: the map, all tile 0 */
    0x01, 0x00, 0x04,       /* 016B LD BC,$0400 */
    0xAF, 0x22, 0x0B,       /* 016E XOR A; LD (HL+),A; DEC BC */
    0x78, 0xB1, 0x20, 0xF9, /* 0171 LD A,B; OR C; JR NZ,-7 */
    0x3E, 0xE4, 0xE0, 0x47, /* 0175 LD A,$E4; LDH (BGP),A */
    0x3E, 0x91, 0xE0, 0x40, /* 0179 LD A,$91; LDH (LCDC),A: the LCD on */
    0x21, TABLE & 0xFFu, TABLE >> 8, /* 017D LD HL,the table */
    /* 0180, the next entry */
    0x2A, 0xB7,             /* 0180 LD A,(HL+); OR A */
    0x28, 0xFE,             /* 0182 JR Z,-2: the end */
    0x3D, 0x28, 0x0D,       /* 0184 DEC A; JR Z,+13: a packet */
    0x3D, 0x28, 0x05,       /* 0187 DEC A; JR Z,+5: BGP */
    0x2A, 0x47,             /* 018A LD A,(HL+); LD B,A: frames to wait */
    0xC3, WAIT & 0xFFu, WAIT >> 8, /* 018C JP the wait */
    0x2A, 0xE0, 0x47,       /* 018F LD A,(HL+); LDH (BGP),A */
    0x18, 0xEC,             /* 0192 JR -20: the next entry */
    0xCD, SEND & 0xFFu, SEND >> 8, /* 0194 CALL send */
    0x06, 0x03,             /* 0197 LD B,3 */
    0xC3, WAIT & 0xFFu, WAIT >> 8, /* 0199 JP the wait */
};

/* B frames: line 144, then line 145, B times. */
static const uint8_t wait[] = {
    0xF0, 0x44, 0xFE, 0x90, /* 01A0 LDH A,(LY); CP 144 */
    0x20, 0xFA,             /* 01A4 JR NZ,-6 */
    0xF0, 0x44, 0xFE, 0x91, /* 01A6 LDH A,(LY); CP 145 */
    0x20, 0xFA,             /* 01AA JR NZ,-6 */
    0x05, 0x20, 0xF1,       /* 01AC DEC B; JR NZ,-15 */
    0xC3, MAIN & 0xFFu, MAIN >> 8, /* 01AF JP the next entry */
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
/* clang-format on */

/* The table under way. */
typedef struct {
    uint8_t *rom;
    size_t at;
} table;

/* A command of n bytes after its first, in as many packets as its first
 * byte's low three bits say. */
static void command(table *t, uint8_t first, const uint8_t *bytes, size_t n)
{
    uint8_t all[7u * PACKET] = {0};
    unsigned i, packets = first & 7u;

    all[0] = first;
    memcpy(all + 1, bytes, n);
    for (i = 0; i < packets; i++) {
        t->rom[t->at++] = 1u;
        memcpy(t->rom + t->at, all + i * PACKET, PACKET);
        t->at += PACKET;
    }
}

#define COMMAND(t, first, ...)                                                 \
    do {                                                                       \
        static const uint8_t bytes_[] = {__VA_ARGS__};                         \
        command((t), (first), bytes_, sizeof bytes_);                          \
    } while (0)

static void entry(table *t, uint8_t kind, uint8_t value)
{
    t->rom[t->at++] = kind;
    t->rom[t->at++] = value;
}

#define BGP(t, value) entry((t), 2u, (value))
#define FRAMES(t, n)  entry((t), 3u, (n))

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
    memset(t->rom + t->at, 0x00, PACKET);
    t->rom[t->at] = 0x08u; /* PAL23 with no packets */
    t->rom[t->at + 1u] = 0x1Fu;
    t->at += PACKET;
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
    command(t, 0x27u, many, 7u * PACKET - 1u); /* the 19th cut short */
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
        FRAMES(t, 3u);
        /* The colours and the cells change behind the mask. */
        COMMAND(t, 0x31u, 0x5Bu, 0x09u);
        COMMAND(t, 0x19u, 0x1Fu, 0x00u, 0xFFu, 0x7Fu, 0x00u, 0x7Cu, 0xE0u,
                0x03u, 0x08u, 0x21u, 0x10u, 0x42u, 0x18u, 0x63u);
        BGP(t, 0xD2u);
        FRAMES(t, 3u);
        four_palettes(t);
        COMMAND(t, 0x31u, 0x27u, 0x06u);
    }
    COMMAND(t, 0xB9u, 0x00u);
}

int gbsc_make_sgb_rom(uint8_t *rom, const char *name)
{
    static const uint8_t jump[] = {0x00, 0xC3, 0x50, 0x01}; /* JP $0150 */
    void (*fill)(table *) = strcmp(name, "sgb-palettes") == 0     ? palettes
                            : strcmp(name, "sgb-attributes") == 0 ? attributes
                            : strcmp(name, "sgb-mask") == 0       ? mask
                                                                  : NULL;
    table t;

    if (fill == NULL)
        return -1;
    t.rom = rom;
    t.at = TABLE;
    memset(rom, 0x00, GBSC_ROM_SIZE);
    /* The console shows nothing for 210 frames; the program starts at
     * about the 135th (phase-13.md, D20). */
    FRAMES(&t, 100u);
    fill(&t);
    memcpy(rom + 0x0100u, jump, sizeof jump);
    memcpy(rom + 0x0150u, start, sizeof start);
    memcpy(rom + WAIT, wait, sizeof wait);
    memcpy(rom + SEND, send, sizeof send);
    rom[0x0146] = 0x03u; /* SGB functions */
    rom[0x014B] = 0x33u; /* the new licensee code they need */
    gbsc_rom_finish(rom, "GB-C SGB");
    return 0;
}
