/*
 * sgb.c - the Super Game Boy library: the packet wire, the header
 * packets, the players, the picture and its colours (include/gb/gb_sgb.h;
 * docs/research/phase-13.md, M4-M8, D8, D9, D20).
 *
 * Rewritten from SameBoy's Core/sgb.c function by function in standard C
 * (D8): GB_sgb_write() is gb_sgb_joyp_write(), command_ready() is
 * command_ready(), GB_update_joyp()'s SGB rows (Core/joypad.c) are
 * gb_sgb_lines(), and GB_sgb_render() is gb_sgb_frame().
 */
#include "gb/gb_sgb.h"

#include <string.h>

#define PACKET_BITS (GB_SGB_PACKET_SIZE * 8u)
#define P15         2u /* JOYP bit 5 among the two select bits */

/* The first byte is the command times 8 plus its packets (Pan Docs,
 * "Command Packet Transfers"). */
#define PAL01    0x00u
#define PAL23    0x01u
#define PAL03    0x02u
#define PAL12    0x03u
#define ATTR_BLK 0x04u
#define ATTR_LIN 0x05u
#define ATTR_DIV 0x06u
#define ATTR_CHR 0x07u
#define MLT_REQ  0x11u
#define MASK_EN  0x17u

/* MASK_EN's modes (Pan Docs, "MASK_EN"; mask_mode_t, Core/sgb.c:31-36). */
#define MASK_FREEZE  1u
#define MASK_BLACK   2u
#define MASK_COLOR_0 3u

#define CELLS_W GB_SGB_CELLS_WIDTH
#define CELLS_H GB_SGB_CELLS_HEIGHT

/* The boot ROM's header packets: $F1, $F3 ... $FB, bits 3-1 the packet's
 * number (Core/sgb.c:146-152). */
#define HEADER_MASK 0xF1u
#define HEADER_LAST 0xFBu
#define HEADER_PART 14u /* header bytes a packet carries */

/* The start (M8, D20; SameBoy counts from -10, Core/gb.c:1755): the CPU
 * is held for 106 frames (:1197, intro_animation < 96), and the picture is
 * hidden until the 210th (GB_SGB_INTRO_ANIMATION_LENGTH, Core/sgb.c:588,
 * 667), black where SameBoy draws its own animation. */
#define START_HELD  106u
#define START_SHOWN 210u

/* The palette the Super NES program starts with, the first of its
 * built-in ones (built_in_palettes, Core/sgb.c:75-78, 816-819). */
static const uint16_t start_palette[4] = {0x67BFu, 0x265Bu, 0x10B5u, 0x2866u};

void gb_sgb_reset(gb_sgb_t *s)
{
    memset(s, 0, sizeof *s);
    s->players = 1u;
    memcpy(s->palettes, start_palette, sizeof start_palette);
}

/* The header is complete (Core/sgb.c:169-172): a cartridge that does not
 * declare SGB functions, $03 at $0146 and $33 at $014B, gets no commands
 * (Pan Docs, "Unlocking and Detecting SGB Functions"). */
static void header_ready(gb_sgb_t *s)
{
    s->header_done = 1u;
    if (s->header[0x42] != 0x03u || s->header[0x47] != 0x33u)
        s->off = 1u;
}

void gb_sgb_set_header(gb_sgb_t *s, const uint8_t *header)
{
    memset(s->header, 0, sizeof s->header);
    memcpy(s->header, header, GB_SGB_HEADER_SIZE);
    s->select = 3u; /* the boot ROM's last write, $30 (its $00AD) */
    header_ready(s);
}

/* A header packet (Core/sgb.c:152-185): byte 1 is the sum of the fourteen
 * bytes after it, and a wrong sum turns the commands off. SameBoy takes
 * these packets while its boot ROM is mapped, which a host cannot see: the
 * library takes them until the last one, $FB, which the boot ROM sends
 * right before it unmaps itself, or until gb_sgb_set_header(). */
static void header_packet(gb_sgb_t *s)
{
    unsigned index = ((unsigned)s->command[0] >> 1) & 7u, sum = 0u, i;

    if (s->header_done)
        return;
    for (i = 2u; i < GB_SGB_PACKET_SIZE; i++)
        sum += s->command[i];
    if ((sum & 0xFFu) != s->command[1]) {
        s->off = 1u;
        return;
    }
    if (index > 5u)
        return;
    memcpy(&s->header[index * HEADER_PART], &s->command[2], HEADER_PART);
    if (s->command[0] == HEADER_LAST)
        header_ready(s);
}

/* PAL01, PAL23, PAL03 and PAL12 (pal_command(), Core/sgb.c:47-60): colour
 * 0, which the four palettes share, then colours 1 to 3 of two of them. */
static void pal_command(gb_sgb_t *s, unsigned first, unsigned second)
{
    const uint8_t *c = s->command;
    unsigned i;

    for (i = 0; i < 4u; i++)
        s->palettes[i * 4u] = (uint16_t)(c[1] | (unsigned)c[2] << 8);
    for (i = 0; i < 3u; i++) {
        const uint8_t *a = c + 3u + i * 2u, *b = c + 9u + i * 2u;

        s->palettes[first * 4u + i + 1u] =
            (uint16_t)(a[0] | (unsigned)a[1] << 8);
        s->palettes[second * 4u + i + 1u] =
            (uint16_t)(b[0] | (unsigned)b[1] << 8);
    }
}

/* ATTR_BLK (Core/sgb.c:202-256): up to 18 rectangles, each giving a
 * palette to its inside, its border and its outside as its control bits
 * 0, 1 and 2 ask. With only the inside or only the outside asked for, the
 * border takes that palette too. */
static void attr_blk(gb_sgb_t *s)
{
    unsigned i, x, y;

    if (s->command[1] > 0x12u)
        return;
    for (i = 0; i < s->command[1]; i++) {
        const uint8_t *d = s->command + 2u + i * 6u;
        unsigned in = d[0] & 1u, mid = d[0] & 2u, out = d[0] & 4u;
        uint8_t pal_in = d[1] & 3u, pal_out = (d[1] >> 4) & 3u;
        uint8_t pal_mid = (d[1] >> 2) & 3u;
        unsigned l = d[2] & 0x1Fu, t = d[3] & 0x1Fu;
        unsigned r = d[4] & 0x1Fu, b = d[5] & 0x1Fu;

        if (in && !mid && !out) {
            mid = 1u;
            pal_mid = pal_in;
        } else if (out && !mid && !in) {
            mid = 1u;
            pal_mid = pal_out;
        }
        for (y = 0; y < CELLS_H; y++) {
            for (x = 0; x < CELLS_W; x++) {
                uint8_t *cell = &s->attributes[x + CELLS_W * y];

                if (x < l || x > r || y < t || y > b) {
                    if (out)
                        *cell = pal_out;
                } else if (x > l && x < r && y > t && y < b) {
                    if (in)
                        *cell = pal_in;
                } else if (mid) {
                    *cell = pal_mid;
                }
            }
        }
    }
}

/* ATTR_LIN (Core/sgb.c:298-323): a palette for each whole row (bit 7) or
 * column named. SameBoy takes row 18 and column 20 too, one past each
 * end, and writes at its flat index: column 20 is column 0 of the rows 1
 * to 17. The cells past the map's end are not written (phase-13.md,
 * D32). */
static void attr_lin(gb_sgb_t *s)
{
    unsigned i, n;

    if (s->command[1] > sizeof s->command - 2u)
        return;
    for (i = 0; i < s->command[1]; i++) {
        uint8_t d = s->command[2u + i], palette = (d >> 5) & 3u;
        unsigned line = d & 0x1Fu, row = d & 0x80u;

        if (line > (row ? CELLS_H : CELLS_W))
            continue;
        for (n = 0; n < (row ? CELLS_W : CELLS_H); n++) {
            unsigned at = row ? n + CELLS_W * line : line + CELLS_W * n;

            if (at < GB_SGB_CELLS)
                s->attributes[at] = palette;
        }
    }
}

/* ATTR_DIV (Core/sgb.c:324-346): the screen split at a row (bit 6) or a
 * column, with a palette before it, on it and after it. */
static void attr_div(gb_sgb_t *s)
{
    uint8_t c = s->command[1];
    unsigned line = s->command[2] & 0x1Fu, x, y;

    for (y = 0; y < CELLS_H; y++) {
        for (x = 0; x < CELLS_W; x++) {
            unsigned at = (c & 0x40u) ? y : x;

            s->attributes[x + CELLS_W * y] = (at < line    ? c >> 2
                                              : at == line ? c >> 4
                                                           : c)
                                             & 3u;
        }
    }
}

/* ATTR_CHR (Core/sgb.c:257-297): a run of cells from (x, y), two bits
 * each from bit 7 down, left to right or, with the direction set, top to
 * bottom, ending at the screen's last cell. */
static void attr_chr(gb_sgb_t *s)
{
    const uint8_t *c = s->command;
    unsigned x = c[1], y = c[2], i;
    unsigned count = c[3] | (unsigned)c[4] << 8;

    if (x >= CELLS_W || y >= CELLS_H)
        return;
    for (i = 0; i < count; i++) {
        s->attributes[x + CELLS_W * y] =
            (c[6u + i / 4u] >> ((~i & 3u) << 1)) & 3u;
        if (c[5]) {
            if (++y == CELLS_H) {
                y = 0u;
                if (++x == CELLS_W)
                    break;
            }
        } else if (++x == CELLS_W) {
            x = 0u;
            if (++y == CELLS_H)
                break;
        }
    }
}

/* A whole command arrived (Core/sgb.c:144-426). */
static void command_ready(gb_sgb_t *s)
{
    static const uint8_t pal_pair[4][2] = {{0, 1}, {2, 3}, {0, 3}, {1, 2}};
    unsigned c = (unsigned)s->command[0] >> 3;

    if ((s->command[0] & HEADER_MASK) == HEADER_MASK) {
        header_packet(s);
        return;
    }
    if ((s->command[0] & 7u) == 0u) /* no packets: nothing (sgb.c:188) */
        return;
    switch (c) {
    case MLT_REQ:
        /* One, two or four players; the value 2 gives three and steps the
         * current player first, SameBoy's "weird glitched increment"
         * (Core/sgb.c:383-390), which SameSuite's
         * command_mlt_req_1_incrementing reads. */
        s->players = (uint8_t)((s->command[1] & 3u) + 1u);
        if (s->players == 3u)
            s->player++;
        s->player = (uint8_t)(s->player & (s->players - 1u));
        break;
    case PAL01:
    case PAL23:
    case PAL03:
    case PAL12: /* sgb.c:190-201 */
        pal_command(s, pal_pair[c][0], pal_pair[c][1]);
        break;
    case ATTR_BLK:
        attr_blk(s);
        break;
    case ATTR_LIN:
        attr_lin(s);
        break;
    case ATTR_DIV:
        attr_div(s);
        break;
    case ATTR_CHR:
        attr_chr(s);
        break;
    case MASK_EN:
        s->mask = s->command[1] & 3u;
        break;
    default: /* the transfers and their commands (M5) */
        break;
    }
}

static void clear_command(gb_sgb_t *s)
{
    s->bits = 0u;
    memset(s->command, 0, sizeof s->command);
}

/* Both lines back high after one of them was low: a bit, or the stop bit
 * that ends a packet (Core/sgb.c:455-477). bit is 1 when P15 was the low
 * one. size is the command's length in bits. */
static void commit(gb_sgb_t *s, unsigned bit, unsigned size)
{
    if (!s->armed)
        return;
    if (s->stop) {
        if (s->bits == size) {
            command_ready(s);
            clear_command(s);
        }
        s->armed = 0u;
        s->stop = 0u;
    } else if (s->bits < sizeof s->command * 8u) {
        uint8_t *byte = &s->command[s->bits / 8u];

        if (bit) /* least significant bit first */
            *byte = (uint8_t)(*byte | (1u << (s->bits & 7u)));
        s->bits++;
        if (s->bits % PACKET_BITS == 0u)
            s->stop = 1u;
    }
}

uint8_t gb_sgb_joyp_write(gb_sgb_t *s, uint8_t value)
{
    unsigned now = ((unsigned)value >> 4) & 3u, old = s->select;
    /* The length the first byte asks for, one packet when it asks for
     * none and always one for a header packet (Core/sgb.c:437-440). */
    unsigned packets = s->command[0] & 7u, size;

    s->select = (uint8_t)now;
    if (s->off)
        return gb_sgb_lines(s);
    if (packets == 0u || (s->command[0] & HEADER_MASK) == HEADER_MASK)
        packets = 1u;
    size = packets * PACKET_BITS;

    /* P15 rising steps the current player once MLT_REQ asked for two or
     * four (Core/sgb.c:443-448; Pan Docs, "MLT_REQ"). */
    if ((now & P15) && !(old & P15) && (s->players & 1u) == 0u)
        s->player = (uint8_t)((s->player + 1u) & (s->players - 1u));

    if (now == 3u) {
        if (old == 0u)
            s->armed = 1u; /* the reset pulse is over */
        else if (old != 3u)
            commit(s, old == 1u, size);
    } else if (now == 0u) {
        /* A reset pulse: it opens a packet, and in the middle of one, or
         * where a stop bit was due, drops the command (sgb.c:487-495). */
        s->armed = 0u;
        if (s->bits % PACKET_BITS != 0u || s->bits == 0u || s->stop) {
            clear_command(s);
            s->stop = 0u;
        }
    }
    return gb_sgb_lines(s);
}

void gb_sgb_set_buttons(gb_sgb_t *s, unsigned player, uint8_t pressed)
{
    if (player < GB_SGB_PLAYERS_MAX)
        s->buttons[player] = pressed;
}

/* Core/joypad.c:85-134, with a current player: the d-pad's row with bit 4
 * low, the buttons' with bit 5 low, both, or none, where a host with more
 * than one controller tells which one is current. The opposing-direction
 * mask stays out, as in the core (docs/research/phase-6.md, D3). */
uint8_t gb_sgb_lines(const gb_sgb_t *s)
{
    unsigned pressed = s->buttons[s->player], low = 0u;

    if (s->select == 3u)
        return (uint8_t)(s->players > 1u ? 0x0Fu - s->player : 0x0Fu);
    if (!(s->select & 1u)) /* Right, Left, Up, Down */
        low |= pressed & 0x0Fu;
    if (!(s->select & P15)) /* A, B, Select, Start */
        low |= pressed >> 4;
    return (uint8_t)(~low & 0x0Fu);
}

unsigned gb_sgb_players(const gb_sgb_t *s)
{
    return s->players;
}

void gb_sgb_pixel(gb_sgb_t *s, uint8_t pixel)
{
    if (s->x >= GB_SGB_SCREEN_WIDTH)
        return;
    if (s->line < GB_SGB_SCREEN_HEIGHT)
        s->screen[s->line * GB_SGB_SCREEN_WIDTH + s->x] = pixel & 3u;
    s->x++;
}

/* A line ended. The count is 8 bits wide and wraps, as SameBoy's
 * current_lcd_line (Core/gb.h:619); the picture is whole when it reaches
 * 144, where SameBoy's SGB ends its frame (Core/display.c:2142-2146). */
void gb_sgb_hreset(gb_sgb_t *s)
{
    s->x = 0u;
    s->line++;
    if (s->line == GB_SGB_SCREEN_HEIGHT)
        s->whole = 1u;
}

void gb_sgb_vreset(gb_sgb_t *s)
{
    s->x = 0u;
    s->line = 0u;
}

int gb_sgb_holds_cpu(const gb_sgb_t *s)
{
    return s->start < START_HELD;
}

/* GB_sgb_render() (Core/sgb.c:584-770). */
void gb_sgb_frame(gb_sgb_t *s, uint16_t *picture)
{
    unsigned x, y;

    if (s->start < START_SHOWN)
        s->start++;
    /* sgb.c:660-664: an incomplete frame keeps the last, a frozen
     * screen too. */
    if (s->whole && s->mask != MASK_FREEZE)
        memcpy(s->shown, s->screen, sizeof s->shown);
    s->whole = 0u;
    memset(picture, 0, GB_SGB_WIDTH * GB_SGB_HEIGHT * sizeof *picture);
    if (s->start < START_SHOWN || s->mask == MASK_BLACK)
        return;
    for (y = 0; y < GB_SGB_SCREEN_HEIGHT; y++) {
        uint16_t *out = &picture[(GB_SGB_TOP + y) * GB_SGB_WIDTH + GB_SGB_LEFT];
        const uint8_t *in = &s->shown[y * GB_SGB_SCREEN_WIDTH];
        const uint8_t *cell = &s->attributes[y / 8u * CELLS_W];

        for (x = 0; x < GB_SGB_SCREEN_WIDTH; x++) {
            unsigned c =
                s->mask == MASK_COLOR_0 ? 0u : cell[x / 8u] * 4u + in[x];

            out[x] = s->palettes[c] & 0x7FFFu; /* 15 bits (sgb.c:656) */
        }
    }
}
