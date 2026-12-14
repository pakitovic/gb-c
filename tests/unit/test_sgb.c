/*
 * The Super Game Boy library's first half (include/gb/gb_sgb.h;
 * docs/research/phase-13.md, M4, M6, D8, D9): the packet wire, the header
 * packets and the players, fed by hand with the JOYP writes a game makes.
 *
 * The sources are Pan Docs ("Command Packet Transfers", "MLT_REQ",
 * "Unlocking and Detecting SGB Functions") and SameBoy's HLE, the oracle
 * of the SGB (D19): GB_sgb_write() (Core/sgb.c:428-502), command_ready()
 * (:144-185, :383-390) and GB_update_joyp() (Core/joypad.c:85-134).
 */
#include "gb/gb_sgb.h"

#include <string.h>

#include "gb/gb.h"
#include "gbt.h"

/* JOYP writes (Pan Docs, "Command Packet Transfers"): both lines low is
 * the reset pulse, P14 low a 0, P15 low a 1, both high between them. */
#define RESET 0x00u
#define ZERO  0x20u
#define ONE   0x10u
#define IDLE  0x30u

#define MLT_REQ 0x89u /* command $11, one packet */

/* A bit, then both lines high. Returns the lines after the second write. */
static uint8_t send_bit(gb_sgb_t *s, unsigned bit)
{
    gb_sgb_joyp_write(s, bit ? ONE : ZERO);
    return gb_sgb_joyp_write(s, IDLE);
}

/* A packet's 128 bits, least significant bit of each byte first, with no
 * reset pulse before and no stop bit after. */
static void send_bits(gb_sgb_t *s, const uint8_t *packet)
{
    unsigned i;

    for (i = 0; i < GB_SGB_PACKET_SIZE * 8u; i++)
        send_bit(s, ((unsigned)packet[i / 8u] >> (i & 7u)) & 1u);
}

/* A whole packet: the reset pulse, the bits and the stop bit, a 0. */
static void send_packet(gb_sgb_t *s, const uint8_t *packet)
{
    gb_sgb_joyp_write(s, RESET);
    gb_sgb_joyp_write(s, IDLE);
    send_bits(s, packet);
    send_bit(s, 0u);
}

/* A one-packet command with one parameter byte. */
static void send_command(gb_sgb_t *s, uint8_t command, uint8_t param)
{
    uint8_t packet[GB_SGB_PACKET_SIZE] = {0};

    packet[0] = command;
    packet[1] = param;
    send_packet(s, packet);
}

/* The boot ROM's packet index of a header, with its checksum off by
 * wrong. */
static void send_header_packet(gb_sgb_t *s, const uint8_t *header,
                               unsigned index, unsigned wrong)
{
    uint8_t packet[GB_SGB_PACKET_SIZE] = {0};
    unsigned count = index == 5u ? 6u : 14u, i;

    packet[0] = (uint8_t)(0xF1u + 2u * index);
    for (i = 0; i < count; i++) {
        packet[2u + i] = header[14u * index + i];
        packet[1] = (uint8_t)(packet[1] + packet[2u + i]);
    }
    packet[1] = (uint8_t)(packet[1] + wrong);
    send_packet(s, packet);
}

/* A header from $0104 whose every byte is nonzero, asking for SGB
 * functions or not. */
static void make_header(uint8_t *header, int sgb)
{
    unsigned i;

    for (i = 0; i < GB_SGB_HEADER_SIZE; i++)
        header[i] = (uint8_t)(0x41u + i);
    header[0x42] = sgb ? 0x03u : 0x00u; /* $0146 */
    header[0x47] = 0x33u;               /* $014B */
}

/* The lines with no row selected, where the current player shows. */
static uint8_t idle_lines(gb_sgb_t *s)
{
    return gb_sgb_joyp_write(s, IDLE);
}

/* Takes the library's own border away, as the black the tests of a
 * game's border start from: every map entry one that is not drawn
 * (Core/sgb.c:755). */
static void no_border(gb_sgb_t *s)
{
    unsigned i;

    memset(&s->border, 0, sizeof s->border);
    for (i = 1u; i < 0x800u; i += 2u)
        s->border.data[i] = 0x03u;
}

/* After a reset one controller answers: all lines high with no row or no
 * button (Core/joypad.c:98-105; Core/gb.c:1757, player_count = 1). */
static void test_reset(gbt_ctx *t)
{
    gb_sgb_t s;

    memset(&s, 0xA5, sizeof s);
    gb_sgb_reset(&s);
    GBT_CHECK(t, gb_sgb_players(&s) == 1u);
    GBT_CHECK(t, gb_sgb_lines(&s) == 0x0Fu);
    GBT_CHECK(t, idle_lines(&s) == 0x0Fu);
}

/* MLT_REQ's parameter 1 asks for two players and 3 for four; then the
 * lines with no row read $F minus the current player, which each rise of
 * P15 steps (Pan Docs, "MLT_REQ"; Core/sgb.c:383-390, 443-448;
 * Core/joypad.c:99-101). */
static void test_mlt_req(gbt_ctx *t)
{
    gb_sgb_t s;

    gb_sgb_reset(&s);
    send_command(&s, MLT_REQ, 0x01u);
    GBT_CHECK(t, gb_sgb_players(&s) == 2u);
    GBT_CHECK(t, gb_sgb_lines(&s) == 0x0Fu);
    GBT_CHECK(t, send_bit(&s, 1u) == 0x0Eu); /* P15 low, then high */
    GBT_CHECK(t, send_bit(&s, 0u) == 0x0Eu); /* P14 does not step */
    GBT_CHECK(t, send_bit(&s, 1u) == 0x0Fu);

    /* Four players. The packet's own bits step the two players on the
     * way: its reset pulse and its five 1 bits, six rises of P15. */
    send_command(&s, MLT_REQ, 0x03u);
    GBT_CHECK(t, gb_sgb_players(&s) == 4u);
    GBT_CHECK(t, gb_sgb_lines(&s) == 0x0Fu);
    GBT_CHECK(t, send_bit(&s, 1u) == 0x0Eu);
    GBT_CHECK(t, send_bit(&s, 1u) == 0x0Du);
    GBT_CHECK(t, send_bit(&s, 1u) == 0x0Cu);
    GBT_CHECK(t, send_bit(&s, 1u) == 0x0Fu);
    /* A rise from the reset pulse steps too. */
    gb_sgb_joyp_write(&s, RESET);
    GBT_CHECK(t, idle_lines(&s) == 0x0Eu);

    /* Back to one: the current player is the first again. */
    send_command(&s, MLT_REQ, 0x00u);
    GBT_CHECK(t, gb_sgb_players(&s) == 1u);
    GBT_CHECK(t, idle_lines(&s) == 0x0Fu);
    GBT_CHECK(t, send_bit(&s, 1u) == 0x0Fu);
}

/* The parameter 2: SameBoy's three players, with its "weird glitched
 * increment" (Core/sgb.c:386-389): the current player steps once and
 * keeps only its bit 1, and P15 no longer steps it. */
static void test_mlt_req_three(gbt_ctx *t)
{
    gb_sgb_t s;

    gb_sgb_reset(&s);
    send_command(&s, MLT_REQ, 0x01u);
    /* The reset pulse and four 1 bits: five rises leave player 1, which
     * the increment takes to 2. */
    send_command(&s, MLT_REQ, 0x02u);
    GBT_CHECK(t, gb_sgb_players(&s) == 3u);
    GBT_CHECK(t, gb_sgb_lines(&s) == 0x0Du);
    GBT_CHECK(t, send_bit(&s, 1u) == 0x0Du);
    /* From player 2 again: 3, whose bit 1 is 2. */
    send_command(&s, MLT_REQ, 0x02u);
    GBT_CHECK(t, gb_sgb_lines(&s) == 0x0Du);

    /* From player 0 the increment gives 1, whose bit 1 is 0. */
    gb_sgb_reset(&s);
    send_command(&s, MLT_REQ, 0x02u);
    GBT_CHECK(t, gb_sgb_players(&s) == 3u);
    GBT_CHECK(t, gb_sgb_lines(&s) == 0x0Fu);
}

/* The wire (Core/sgb.c:449-497): bits count only after a reset pulse, a
 * command is taken at its stop bit, and a reset pulse in the middle of a
 * packet drops what came before. */
static void test_wire(gbt_ctx *t)
{
    uint8_t packet[GB_SGB_PACKET_SIZE] = {MLT_REQ, 0x01u};
    gb_sgb_t s;

    /* No command before the stop bit. */
    gb_sgb_reset(&s);
    gb_sgb_joyp_write(&s, RESET);
    gb_sgb_joyp_write(&s, IDLE);
    send_bits(&s, packet);
    GBT_CHECK(t, gb_sgb_players(&s) == 1u);
    send_bit(&s, 0u);
    GBT_CHECK(t, gb_sgb_players(&s) == 2u);

    /* With no reset pulse the bits are not heard. */
    send_command(&s, MLT_REQ, 0x00u);
    packet[1] = 0x03u;
    send_bits(&s, packet);
    send_bit(&s, 0u);
    GBT_CHECK(t, gb_sgb_players(&s) == 1u);

    /* A reset pulse after 40 bits starts the packet again. */
    gb_sgb_joyp_write(&s, RESET);
    gb_sgb_joyp_write(&s, IDLE);
    for (unsigned i = 0; i < 40u; i++)
        send_bit(&s, 1u);
    send_packet(&s, packet);
    GBT_CHECK(t, gb_sgb_players(&s) == 4u);

    /* A reset pulse where the stop bit was due drops the packet. */
    send_command(&s, MLT_REQ, 0x00u);
    gb_sgb_joyp_write(&s, RESET);
    gb_sgb_joyp_write(&s, IDLE);
    send_bits(&s, packet);
    gb_sgb_joyp_write(&s, RESET);
    gb_sgb_joyp_write(&s, IDLE);
    send_bit(&s, 0u);
    GBT_CHECK(t, gb_sgb_players(&s) == 1u);
    /* And the wire still works. */
    send_packet(&s, packet);
    GBT_CHECK(t, gb_sgb_players(&s) == 4u);
}

/* The first byte's low three bits are the command's packets (Pan Docs,
 * "Command Packet Transfers"; Core/sgb.c:437, 458): a command of two is
 * taken at the second one's stop bit. */
static void test_two_packets(gbt_ctx *t)
{
    uint8_t first[GB_SGB_PACKET_SIZE] = {0x8Au, 0x01u};
    uint8_t second[GB_SGB_PACKET_SIZE] = {0};
    gb_sgb_t s;

    gb_sgb_reset(&s);
    send_packet(&s, first);
    GBT_CHECK(t, gb_sgb_players(&s) == 1u);
    send_packet(&s, second);
    GBT_CHECK(t, gb_sgb_players(&s) == 2u);
}

/* A first byte that asks for no packets is one packet long and is no
 * command (Core/sgb.c:437, 188). */
static void test_no_packets(gbt_ctx *t)
{
    gb_sgb_t s;

    gb_sgb_reset(&s);
    send_command(&s, MLT_REQ & 0xF8u, 0x01u);
    GBT_CHECK(t, gb_sgb_players(&s) == 1u);
    send_command(&s, MLT_REQ, 0x01u);
    GBT_CHECK(t, gb_sgb_players(&s) == 2u);
}

/* The boot ROM's six header packets (Core/sgb.c:152-185): a header with
 * $03 at $0146 and $33 at $014B leaves the commands on. */
static void test_header_unlocks(gbt_ctx *t)
{
    uint8_t header[6u * 14u] = {0};
    gb_sgb_t s;
    unsigned i;

    make_header(header, 1);
    gb_sgb_reset(&s);
    for (i = 0; i < 6u; i++)
        send_header_packet(&s, header, i, 0u);
    send_command(&s, MLT_REQ, 0x01u);
    GBT_CHECK(t, gb_sgb_players(&s) == 2u);

    /* Once the header is in, a game's command $1E or $1F, which looks
     * like a header packet, is dropped whatever its second byte
     * (Core/sgb.c:153: the boot ROM is over). */
    send_command(&s, 0xF1u, 0x55u);
    send_command(&s, MLT_REQ, 0x03u);
    GBT_CHECK(t, gb_sgb_players(&s) == 4u);
}

/* The header has six parts: a packet numbered 6 or 7, $FD or $FF, is
 * checked and dropped (Core/sgb.c:164-167), and does not end the header. */
static void test_header_part_out_of_range(gbt_ctx *t)
{
    /* What a write past the six parts would reach. */
    struct {
        gb_sgb_t s;
        uint8_t guard[32];
    } box;
    uint8_t header[8u * 14u];
    unsigned i, stray = 0u;

    memset(header, 0x5A, sizeof header);
    memset(box.guard, 0, sizeof box.guard);
    gb_sgb_reset(&box.s);
    send_header_packet(&box.s, header, 6u, 0u);
    send_header_packet(&box.s, header, 7u, 0u);
    for (i = 0; i < sizeof box.guard; i++)
        stray += box.guard[i];
    GBT_CHECK(t, stray == 0u);
    /* Still waiting for the header: one that locks is heard. */
    make_header(header, 0);
    for (i = 0; i < 6u; i++)
        send_header_packet(&box.s, header, i, 0u);
    send_command(&box.s, MLT_REQ, 0x01u);
    GBT_CHECK(t, gb_sgb_players(&box.s) == 1u);
}

/* A cartridge that does not ask for SGB functions, or a header packet
 * with a wrong checksum, turns every later command off (Pan Docs,
 * "Unlocking and Detecting SGB Functions"; Core/sgb.c:159-163, 169-171).
 * The lines still answer as one controller. */
static void test_header_locks(gbt_ctx *t)
{
    uint8_t header[6u * 14u] = {0};
    gb_sgb_t s;
    unsigned i, wrong;

    for (wrong = 0; wrong < 3u; wrong++) {
        make_header(header, wrong != 0u);
        if (wrong == 2u)
            header[0x47] = 0x01u; /* an old licensee code */
        gb_sgb_reset(&s);
        for (i = 0; i < 6u; i++)
            send_header_packet(&s, header, i, wrong == 1u && i == 2u);
        send_command(&s, MLT_REQ, 0x01u);
        GBT_CHECK(t, gb_sgb_players(&s) == 1u);
        gb_sgb_set_buttons(&s, 0u, GB_BUTTON_A);
        GBT_CHECK(t, gb_sgb_joyp_write(&s, 0x10u) == 0x0Eu);
        GBT_CHECK(t, idle_lines(&s) == 0x0Fu);
    }
}

/* The header by hand, for a start with no boot ROM (D9): the same check,
 * and the wire as the boot ROM leaves it, both lines high and no packet
 * open. */
static void test_set_header(gbt_ctx *t)
{
    uint8_t header[GB_SGB_HEADER_SIZE];
    uint8_t packet[GB_SGB_PACKET_SIZE] = {MLT_REQ, 0x01u};
    gb_sgb_t s;

    make_header(header, 1);
    gb_sgb_reset(&s);
    gb_sgb_set_header(&s, header);
    GBT_CHECK(t, gb_sgb_lines(&s) == 0x0Fu);
    /* Bits with no reset pulse are not heard: $30 after $30 opens none. */
    gb_sgb_joyp_write(&s, IDLE);
    send_bits(&s, packet);
    send_bit(&s, 0u);
    GBT_CHECK(t, gb_sgb_players(&s) == 1u);
    send_packet(&s, packet);
    GBT_CHECK(t, gb_sgb_players(&s) == 2u);

    make_header(header, 0);
    gb_sgb_reset(&s);
    gb_sgb_set_header(&s, header);
    send_packet(&s, packet);
    GBT_CHECK(t, gb_sgb_players(&s) == 1u);
}

/* The rows (Core/joypad.c:107-131): bit 4 low reads the current player's
 * d-pad, bit 5 low its buttons, both low either, active low. */
static void test_lines(gbt_ctx *t)
{
    gb_sgb_t s;

    gb_sgb_reset(&s);
    gb_sgb_set_buttons(&s, 0u, GB_BUTTON_LEFT | GB_BUTTON_START);
    gb_sgb_set_buttons(&s, 1u, GB_BUTTON_DOWN | GB_BUTTON_A);
    gb_sgb_set_buttons(&s, 4u, 0xFFu); /* no such player */
    GBT_CHECK(t, gb_sgb_joyp_write(&s, 0x20u) == 0x0Du);
    GBT_CHECK(t, gb_sgb_joyp_write(&s, 0x10u) == 0x07u);
    GBT_CHECK(t, gb_sgb_joyp_write(&s, 0x00u) == 0x05u);
    GBT_CHECK(t, gb_sgb_joyp_write(&s, 0x30u) == 0x0Fu);
    /* Bits 7-6 and 3-0 of the write do not matter. */
    GBT_CHECK(t, gb_sgb_joyp_write(&s, 0xEFu) == 0x0Du);
    /* A button released shows at once. */
    gb_sgb_set_buttons(&s, 0u, 0u);
    GBT_CHECK(t, gb_sgb_lines(&s) == 0x0Fu);

    /* The second player's buttons once it is the current one. */
    gb_sgb_reset(&s);
    gb_sgb_set_buttons(&s, 0u, GB_BUTTON_LEFT | GB_BUTTON_START);
    gb_sgb_set_buttons(&s, 1u, GB_BUTTON_DOWN | GB_BUTTON_A);
    send_command(&s, MLT_REQ, 0x01u);
    GBT_CHECK(t, send_bit(&s, 1u) == 0x0Eu);
    GBT_CHECK(t, gb_sgb_joyp_write(&s, 0x20u) == 0x07u);
    /* Selecting the buttons after the d-pad lets P15 fall, not rise. */
    GBT_CHECK(t, gb_sgb_joyp_write(&s, 0x10u) == 0x0Eu);
    /* And the rise back steps to the first player. */
    GBT_CHECK(t, gb_sgb_joyp_write(&s, 0x20u) == 0x0Du);
}

/* --- The picture (M7, M8, D20) -------------------------------------------- */

#define PICTURE (GB_SGB_WIDTH * GB_SGB_HEIGHT)

static uint16_t picture[PICTURE];

/* The colour at a column and line of the Game Boy's part. */
static uint16_t at(unsigned x, unsigned y)
{
    return picture[(GB_SGB_TOP + y) * GB_SGB_WIDTH + GB_SGB_LEFT + x];
}

/* A line of 160 pixels of one shade, and its horizontal reset. */
static void send_line(gb_sgb_t *s, uint8_t shade)
{
    unsigned x;

    for (x = 0; x < GB_SGB_SCREEN_WIDTH; x++)
        gb_sgb_pixel(s, shade);
    gb_sgb_hreset(s);
}

/* A whole picture, line y of shade (y + first) & 3, then its frame. */
static void send_picture(gb_sgb_t *s, unsigned first)
{
    unsigned y;

    gb_sgb_vreset(s);
    for (y = 0; y < GB_SGB_SCREEN_HEIGHT; y++)
        send_line(s, (uint8_t)((y + first) & 3u));
    gb_sgb_frame(s, picture);
}

/* A library past its start: 210 frames with no picture. */
static void started(gb_sgb_t *s)
{
    unsigned i;

    gb_sgb_reset(s);
    for (i = 0; i < 210u; i++)
        gb_sgb_frame(s, picture);
}

/* The start (SameBoy GB_run(), Core/gb.c:1197, and GB_sgb_render(),
 * Core/sgb.c:588, 667, counting from -10, gb.c:1755): the CPU is held for
 * 106 frames, and the screen is hidden until the 210th, as the sound is
 * silent (Core/apu.c:384): gb_sgb_shows() tells a host when both are let
 * through, the picture of the 210th frame the first. Until then the
 * screen is the start's animation (test_sgb_start.c), black for its first
 * 21 frames and its last 7. The border is there around it from the first
 * frame, as bright as it will be: SameBoy draws it over its animation
 * with no fade (Core/sgb.c:719). */
static void test_start(gbt_ctx *t)
{
    static uint16_t after[PICTURE];
    gb_sgb_t s;
    unsigned i, held = 0u, black = 0u, hidden = 0u, framed = 0u;
    size_t p, lit, off;

    started(&s);
    send_picture(&s, 1u);
    memcpy(after, picture, sizeof after);
    gb_sgb_reset(&s);
    for (i = 0; i < 300u; i++) {
        held += gb_sgb_holds_cpu(&s) != 0;
        memset(picture, 0x55, sizeof picture);
        send_picture(&s, 1u);
        for (p = 0, lit = 0, off = 0; p < PICTURE; p++) {
            unsigned x = (unsigned)(p % GB_SGB_WIDTH);
            unsigned y = (unsigned)(p / GB_SGB_WIDTH);

            if (x < GB_SGB_LEFT || x >= GB_SGB_LEFT + GB_SGB_SCREEN_WIDTH
                || y < GB_SGB_TOP || y >= GB_SGB_TOP + GB_SGB_SCREEN_HEIGHT)
                off += picture[p] != after[p];
            else
                lit += picture[p] != 0u;
        }
        black += lit == 0u;
        framed += off == 0u;
        hidden += !gb_sgb_shows(&s);
        GBT_CHECK(t, lit != 0u || !gb_sgb_shows(&s));
    }
    GBT_CHECK(t, held == 106u);
    GBT_CHECK(t, black == 28u);
    GBT_CHECK(t, hidden == 209u);
    GBT_CHECK(t, framed == 300u);
}

/* The four shades take the colours of the palette the console starts
 * with (built_in_palettes, Core/sgb.c:75-78, 816-819; :676-680), in the
 * middle of a 256x224 picture that is black with the library's border
 * taken away (D20). */
static void test_picture(gbt_ctx *t)
{
    gb_sgb_t s;
    size_t p, outside = 0u;

    started(&s);
    no_border(&s);
    send_picture(&s, 0u);
    GBT_CHECK(t, at(0u, 0u) == 0x67BFu);
    GBT_CHECK(t, at(159u, 1u) == 0x265Bu);
    GBT_CHECK(t, at(80u, 2u) == 0x10B5u);
    GBT_CHECK(t, at(0u, 3u) == 0x2866u);
    GBT_CHECK(t, at(159u, 143u) == 0x2866u);
    for (p = 0; p < PICTURE; p++) {
        unsigned x = (unsigned)(p % GB_SGB_WIDTH);
        unsigned y = (unsigned)(p / GB_SGB_WIDTH);

        if (x < GB_SGB_LEFT || x >= GB_SGB_LEFT + GB_SGB_SCREEN_WIDTH
            || y < GB_SGB_TOP || y >= GB_SGB_TOP + GB_SGB_SCREEN_HEIGHT)
            outside += picture[p] != 0u;
    }
    GBT_CHECK(t, outside == 0u);
}

/* A frame with no whole picture shows the last whole one (Core/sgb.c:
 * 660-664, the incomplete frames of Core/display.c:196): the pixels of
 * the lines that did arrive wait for the 144th. */
static void test_incomplete_frame(gbt_ctx *t)
{
    gb_sgb_t s;
    unsigned y;

    started(&s);
    send_picture(&s, 0u);
    /* 143 lines of another picture, and a frame: the LCD went off. */
    gb_sgb_vreset(&s);
    for (y = 0; y < 143u; y++)
        send_line(&s, 3u);
    gb_sgb_frame(&s, picture);
    GBT_CHECK(t, at(0u, 0u) == 0x67BFu);
    GBT_CHECK(t, at(0u, 1u) == 0x265Bu);
    /* The last line, with no vertical reset between: now it is whole,
     * and its last line is still the first picture's. */
    send_line(&s, 3u);
    gb_sgb_frame(&s, picture);
    GBT_CHECK(t, at(0u, 0u) == 0x2866u);
    GBT_CHECK(t, at(159u, 143u) == 0x2866u);
    /* A frame with nothing new shows it again. */
    gb_sgb_frame(&s, picture);
    GBT_CHECK(t, at(0u, 0u) == 0x2866u);
}

/* The pixels go where the two resets count (Core/display.c:750-753):
 * a line of fewer than 160 leaves the rest as it was, one past 160 and
 * the lines past 144 are dropped, and the count of lines wraps at 256
 * (Core/gb.h:619), so the 144th line comes again 256 lines later. */
static void test_pixels(gbt_ctx *t)
{
    gb_sgb_t s;
    unsigned x, y;

    started(&s);
    send_picture(&s, 0u);
    gb_sgb_vreset(&s);
    for (x = 0; x < 10u; x++) /* a short line */
        gb_sgb_pixel(&s, 3u);
    gb_sgb_hreset(&s);
    for (x = 0; x < 200u; x++) /* a long one: only two bits of each */
        gb_sgb_pixel(&s, 0xFDu);
    gb_sgb_hreset(&s);
    gb_sgb_hreset(&s); /* an empty one: nothing spilt into it */
    for (y = 3u; y < 144u; y++)
        send_line(&s, 0u);
    gb_sgb_frame(&s, picture);
    GBT_CHECK(t, at(9u, 0u) == 0x2866u);
    GBT_CHECK(t, at(10u, 0u) == 0x67BFu); /* the first picture's line 0 */
    GBT_CHECK(t, at(0u, 1u) == 0x265Bu);
    GBT_CHECK(t, at(159u, 1u) == 0x265Bu);
    GBT_CHECK(t, at(0u, 2u) == 0x10B5u); /* the first picture's line 2 */
    GBT_CHECK(t, at(39u, 2u) == 0x10B5u);
    GBT_CHECK(t, at(0u, 3u) == 0x67BFu);
    /* A vertical reset inside a line restarts the column too. */
    for (x = 0; x < 10u; x++)
        gb_sgb_pixel(&s, 3u);
    send_picture(&s, 1u);
    GBT_CHECK(t, at(0u, 0u) == 0x265Bu);
    GBT_CHECK(t, at(159u, 0u) == 0x265Bu);
    gb_sgb_vreset(&s);
    for (y = 0; y < 144u; y++)
        send_line(&s, 0u);
    gb_sgb_frame(&s, picture);
    /* Lines 144 to 255 draw nothing and end no picture. */
    for (y = 144u; y < 256u; y++)
        send_line(&s, 3u);
    gb_sgb_frame(&s, picture);
    GBT_CHECK(t, at(0u, 2u) == 0x67BFu);
    GBT_CHECK(t, at(0u, 143u) == 0x67BFu);
    /* The count is back at 0: 144 more lines are a picture. */
    for (y = 0; y < 143u; y++)
        send_line(&s, 1u);
    gb_sgb_frame(&s, picture);
    GBT_CHECK(t, at(0u, 2u) == 0x67BFu);
    send_line(&s, 1u);
    gb_sgb_frame(&s, picture);
    GBT_CHECK(t, at(0u, 2u) == 0x265Bu);
}

/* --- the colours ---------------------------------------------------------- */

/* A command of packets packets from bytes. */
static void send_long(gb_sgb_t *s, const uint8_t *bytes, unsigned packets)
{
    unsigned i;

    for (i = 0; i < packets; i++)
        send_packet(s, bytes + i * GB_SGB_PACKET_SIZE);
}

/* A whole picture of one shade, and its frame. */
static void send_flat(gb_sgb_t *s, uint8_t shade)
{
    unsigned y;

    gb_sgb_vreset(s);
    for (y = 0; y < GB_SGB_SCREEN_HEIGHT; y++)
        send_line(s, shade);
    gb_sgb_frame(s, picture);
}

/* A started library whose palette p has $p01, $p02 and $p03 for its
 * colours 1 to 3, and $7C00 for the colour 0 they share, showing a
 * picture of shade 1: a cell's colour then names its palette. */
static void coloured(gb_sgb_t *s)
{
    static const uint8_t pal01[GB_SGB_PACKET_SIZE] = {
        0x01u, 0x00u, 0x7Cu, 0x01u, 0x00u, 0x02u, 0x00u, 0x03u,
        0x00u, 0x01u, 0x01u, 0x02u, 0x01u, 0x03u, 0x01u};
    static const uint8_t pal23[GB_SGB_PACKET_SIZE] = {
        0x09u, 0x00u, 0x7Cu, 0x01u, 0x02u, 0x02u, 0x02u, 0x03u,
        0x02u, 0x01u, 0x03u, 0x02u, 0x03u, 0x03u, 0x03u};

    started(s);
    send_packet(s, pal01);
    send_packet(s, pal23);
    send_flat(s, 1u);
}

/* The palette of the cell (x, y), after a frame. */
static unsigned cell(gb_sgb_t *s, unsigned x, unsigned y)
{
    gb_sgb_frame(s, picture);
    return (unsigned)at(x * 8u + 7u, y * 8u) >> 8;
}

/* PAL01, PAL23, PAL03 and PAL12 (pal_command(), Core/sgb.c:47-60,
 * 190-201; Pan Docs, "Palette Commands"): colour 0 goes to the four
 * palettes, colours 1 to 3 to the two the command names, and a colour is
 * 15 bits wide (convert_rgb15(), sgb.c:656). */
static void test_palettes(gbt_ctx *t)
{
    static const uint8_t pal03[GB_SGB_PACKET_SIZE] = {
        0x11u, 0x1Fu, 0x80u, 0x11u, 0x10u, 0x12u, 0x10u, 0x13u,
        0x10u, 0x11u, 0x13u, 0x12u, 0x13u, 0x13u, 0x13u};
    static const uint8_t pal12[GB_SGB_PACKET_SIZE] = {
        0x19u, 0xE0u, 0x03u, 0x21u, 0x21u, 0x22u, 0x21u, 0x23u,
        0x21u, 0x21u, 0x22u, 0x22u, 0x22u, 0x23u, 0x22u};
    /* Rows 0 to 3 in the palettes 0 to 3. */
    static const uint8_t rows[GB_SGB_PACKET_SIZE] = {0x29u, 0x04u, 0x80u,
                                                     0xA1u, 0xC2u, 0xE3u};
    gb_sgb_t s;
    unsigned p, y;

    coloured(&s);
    send_packet(&s, rows);
    for (p = 0; p < 4u; p++) {
        send_flat(&s, (uint8_t)p);
        for (y = 0; y < 4u; y++)
            GBT_CHECK(t,
                      at(0u, y * 8u) == (p == 0u ? 0x7C00u : y * 0x100u + p));
    }
    send_packet(&s, pal03);
    send_flat(&s, 3u);
    GBT_CHECK(t, at(0u, 0u) == 0x1013u);
    GBT_CHECK(t, at(0u, 8u) == 0x0103u);
    GBT_CHECK(t, at(0u, 16u) == 0x0203u);
    GBT_CHECK(t, at(0u, 24u) == 0x1313u);
    send_flat(&s, 1u);
    GBT_CHECK(t, at(0u, 0u) == 0x1011u);
    GBT_CHECK(t, at(0u, 24u) == 0x1311u);
    send_flat(&s, 0u);
    for (y = 0; y < 4u; y++)
        GBT_CHECK(t, at(0u, y * 8u) == 0x001Fu); /* $801F: 15 bits */
    send_packet(&s, pal12);
    send_flat(&s, 2u);
    GBT_CHECK(t, at(0u, 0u) == 0x1012u);
    GBT_CHECK(t, at(0u, 8u) == 0x2122u);
    GBT_CHECK(t, at(0u, 16u) == 0x2222u);
    GBT_CHECK(t, at(0u, 24u) == 0x1312u);
    send_flat(&s, 0u);
    GBT_CHECK(t, at(0u, 0u) == 0x03E0u);
    GBT_CHECK(t, at(0u, 24u) == 0x03E0u);
}

/* ATTR_BLK (Core/sgb.c:202-256; Pan Docs, "ATTR_BLK"). */
static void test_attr_blk(gbt_ctx *t)
{
    /* All three areas: inside 1, border 2, outside 3, (2,3)-(5,6). */
    static const uint8_t all[GB_SGB_PACKET_SIZE] = {0x21u, 0x01u, 0x07u, 0x39u,
                                                    0x02u, 0x03u, 0x05u, 0x06u};
    /* Two sets: only the inside (its border follows it), in 2, at
     * (0,0)-(3,3) with bits 7-5 of each coordinate set; then only the
     * border, in 1, at (10,10)-(12,12). */
    static const uint8_t two[GB_SGB_PACKET_SIZE] = {
        0x21u, 0x02u, 0x01u, 0x02u, 0xE0u, 0x20u, 0x43u,
        0x83u, 0x02u, 0x04u, 0x0Au, 0x0Au, 0x0Cu, 0x0Cu};
    /* Only the outside, in 1: the border follows it. */
    static const uint8_t outside[GB_SGB_PACKET_SIZE] = {
        0x21u, 0x01u, 0x04u, 0x10u, 0x08u, 0x08u, 0x0Au, 0x0Au};
    /* The inside in 3 and the outside in 2: the border stays. */
    static const uint8_t no_border[GB_SGB_PACKET_SIZE] = {
        0x21u, 0x01u, 0x05u, 0x23u, 0x08u, 0x08u, 0x0Au, 0x0Au};
    uint8_t many[7u * GB_SGB_PACKET_SIZE] = {0x27u};
    gb_sgb_t s;
    unsigned i;

    coloured(&s);
    send_packet(&s, all);
    GBT_CHECK(t, cell(&s, 3u, 4u) == 1u);
    GBT_CHECK(t, cell(&s, 4u, 5u) == 1u);
    GBT_CHECK(t, cell(&s, 2u, 3u) == 2u);
    GBT_CHECK(t, cell(&s, 5u, 6u) == 2u);
    GBT_CHECK(t, cell(&s, 2u, 5u) == 2u);
    GBT_CHECK(t, cell(&s, 4u, 3u) == 2u);
    GBT_CHECK(t, cell(&s, 1u, 4u) == 3u);
    GBT_CHECK(t, cell(&s, 6u, 4u) == 3u);
    GBT_CHECK(t, cell(&s, 3u, 2u) == 3u);
    GBT_CHECK(t, cell(&s, 3u, 7u) == 3u);
    GBT_CHECK(t, cell(&s, 19u, 17u) == 3u);
    send_packet(&s, two);
    GBT_CHECK(t, cell(&s, 0u, 0u) == 2u);
    GBT_CHECK(t, cell(&s, 1u, 1u) == 2u);
    GBT_CHECK(t, cell(&s, 3u, 3u) == 2u);
    GBT_CHECK(t, cell(&s, 4u, 3u) == 2u); /* the first command's border */
    GBT_CHECK(t, cell(&s, 4u, 0u) == 3u);
    GBT_CHECK(t, cell(&s, 1u, 5u) == 3u);
    GBT_CHECK(t, cell(&s, 10u, 10u) == 1u);
    GBT_CHECK(t, cell(&s, 12u, 11u) == 1u);
    GBT_CHECK(t, cell(&s, 11u, 11u) == 3u);
    GBT_CHECK(t, cell(&s, 13u, 11u) == 3u);
    send_packet(&s, outside);
    GBT_CHECK(t, cell(&s, 0u, 0u) == 1u);
    GBT_CHECK(t, cell(&s, 8u, 8u) == 1u);
    GBT_CHECK(t, cell(&s, 10u, 9u) == 1u);
    GBT_CHECK(t, cell(&s, 9u, 9u) == 3u);
    send_packet(&s, no_border);
    GBT_CHECK(t, cell(&s, 9u, 9u) == 3u);
    GBT_CHECK(t, cell(&s, 8u, 9u) == 1u);
    GBT_CHECK(t, cell(&s, 0u, 0u) == 2u);
    /* 18 sets fill seven packets; 19 are no command at all. */
    many[1] = 0x13u;
    for (i = 0; i < 18u; i++) {
        many[2u + i * 6u] = 0x07u;
        many[4u + i * 6u + 2u] = 0x13u; /* (0,0)-(19,0), the rest 0 */
    }
    send_long(&s, many, 7u);
    GBT_CHECK(t, cell(&s, 0u, 0u) == 2u);
    GBT_CHECK(t, cell(&s, 0u, 5u) == 2u);
    many[1] = 0x12u;
    send_long(&s, many, 7u);
    GBT_CHECK(t, cell(&s, 0u, 0u) == 0u);
    GBT_CHECK(t, cell(&s, 19u, 17u) == 0u);
}

/* ATTR_LIN (Core/sgb.c:298-323; Pan Docs, "ATTR_LIN"): whole rows and
 * columns; one off the screen is skipped (phase-13.md, "Step 6 as
 * built"). */
static void test_attr_lin(gbt_ctx *t)
{
    /* Row 3 in 2, column 5 in 1, row 17 in 3, column 19 in 3, row 18 and
     * column 20 in 1: row 18 is past the map, and column 20 is column 0
     * of the rows 1 to 17 (SameBoy's flat index, Core/sgb.c:314-323). */
    static const uint8_t lines[GB_SGB_PACKET_SIZE] = {
        0x29u, 0x06u, 0xC3u, 0x25u, 0xF1u, 0x73u, 0xB2u, 0x34u};
    uint8_t many[7u * GB_SGB_PACKET_SIZE] = {0x2Fu, 0x6Fu};
    gb_sgb_t s;
    unsigned x, y, other = 0u;

    coloured(&s);
    send_packet(&s, lines);
    GBT_CHECK(t, cell(&s, 1u, 3u) == 2u);
    GBT_CHECK(t, cell(&s, 18u, 3u) == 2u);
    GBT_CHECK(t, cell(&s, 0u, 0u) == 0u);
    GBT_CHECK(t, cell(&s, 0u, 1u) == 1u);
    GBT_CHECK(t, cell(&s, 0u, 3u) == 1u);
    GBT_CHECK(t, cell(&s, 0u, 17u) == 1u);
    GBT_CHECK(t, cell(&s, 5u, 3u) == 1u); /* the later one wins */
    GBT_CHECK(t, cell(&s, 5u, 0u) == 1u);
    GBT_CHECK(t, cell(&s, 5u, 16u) == 1u);
    GBT_CHECK(t, cell(&s, 5u, 17u) == 3u);
    GBT_CHECK(t, cell(&s, 1u, 17u) == 3u);
    GBT_CHECK(t, cell(&s, 19u, 0u) == 3u);
    GBT_CHECK(t, cell(&s, 19u, 17u) == 3u);
    gb_sgb_frame(&s, picture);
    for (y = 0; y < 18u; y++)
        for (x = 0; x < 20u; x++)
            if (y != 3u && y != 17u && x != 0u && x != 5u && x != 19u)
                other += at(x * 8u, y * 8u) != 0x0001u;
    GBT_CHECK(t, other == 0u);
    /* 110 lines fill the seven packets; 111 are no command. */
    memset(many + 2, 0xA0u, sizeof many - 2u); /* row 0 in 1 */
    send_long(&s, many, 7u);
    GBT_CHECK(t, cell(&s, 0u, 0u) == 0u);
    many[1] = 0x6Eu;
    send_long(&s, many, 7u);
    GBT_CHECK(t, cell(&s, 0u, 0u) == 1u);
}

/* ATTR_DIV (Core/sgb.c:324-346; Pan Docs, "ATTR_DIV"). */
static void test_attr_div(gbt_ctx *t)
{
    gb_sgb_t s;
    uint8_t div[GB_SGB_PACKET_SIZE] = {0x31u, 0x79u, 0x05u};

    coloured(&s);
    send_packet(&s, div); /* row 5: above 2, on it 3, below 1 */
    GBT_CHECK(t, cell(&s, 0u, 4u) == 2u);
    GBT_CHECK(t, cell(&s, 19u, 0u) == 2u);
    GBT_CHECK(t, cell(&s, 7u, 5u) == 3u);
    GBT_CHECK(t, cell(&s, 0u, 6u) == 1u);
    GBT_CHECK(t, cell(&s, 19u, 17u) == 1u);
    div[1] = 0x1Bu; /* a column: left 2, on it 1, right 3 */
    div[2] = 0xF3u; /* 19, of its low five bits */
    send_packet(&s, div);
    GBT_CHECK(t, cell(&s, 0u, 0u) == 2u);
    GBT_CHECK(t, cell(&s, 18u, 17u) == 2u);
    GBT_CHECK(t, cell(&s, 19u, 9u) == 1u);
    div[2] = 0x00u;
    send_packet(&s, div);
    GBT_CHECK(t, cell(&s, 0u, 9u) == 1u);
    GBT_CHECK(t, cell(&s, 1u, 9u) == 3u);
    div[2] = 0x14u; /* past the last column: all before it */
    send_packet(&s, div);
    GBT_CHECK(t, cell(&s, 19u, 17u) == 2u);
}

/* ATTR_CHR (Core/sgb.c:257-297; Pan Docs, "ATTR_CHR"). */
static void test_attr_chr(gbt_ctx *t)
{
    /* Five cells from (18,0), left to right: 1, 2, 3, 0, 1. */
    static const uint8_t across[GB_SGB_PACKET_SIZE] = {
        0x39u, 0x12u, 0x00u, 0x05u, 0x00u, 0x00u, 0x6Cu, 0x40u};
    /* Four from (0,16), top to bottom: 3, 2, 1, 3. */
    static const uint8_t down[GB_SGB_PACKET_SIZE] = {0x39u, 0x00u, 0x10u, 0x04u,
                                                     0x00u, 0x01u, 0xE7u};
    /* 300 cells of 2 from the last cell, each way: one cell each. */
    uint8_t last[6u * GB_SGB_PACKET_SIZE] = {0x3Eu, 0x13u, 0x11u,
                                             0x2Cu, 0x01u, 0x00u};
    /* From a column or a row off the screen: nothing. */
    static const uint8_t off_x[GB_SGB_PACKET_SIZE] = {
        0x39u, 0x14u, 0x00u, 0x04u, 0x00u, 0x00u, 0x55u};
    static const uint8_t off_y[GB_SGB_PACKET_SIZE] = {
        0x39u, 0x00u, 0x12u, 0x04u, 0x00u, 0x00u, 0xFFu};
    uint8_t wide[6u * GB_SGB_PACKET_SIZE] = {0x3Eu, 0x00u, 0x02u,
                                             0x04u, 0x01u, 0x00u};
    gb_sgb_t s;
    unsigned x, y, set = 0u;

    coloured(&s);
    send_packet(&s, across);
    GBT_CHECK(t, cell(&s, 17u, 0u) == 0u);
    GBT_CHECK(t, cell(&s, 18u, 0u) == 1u);
    GBT_CHECK(t, cell(&s, 19u, 0u) == 2u);
    GBT_CHECK(t, cell(&s, 0u, 1u) == 3u);
    GBT_CHECK(t, cell(&s, 1u, 1u) == 0u);
    GBT_CHECK(t, cell(&s, 2u, 1u) == 1u);
    GBT_CHECK(t, cell(&s, 3u, 1u) == 0u);
    send_packet(&s, down);
    GBT_CHECK(t, cell(&s, 0u, 16u) == 3u);
    GBT_CHECK(t, cell(&s, 0u, 17u) == 2u);
    GBT_CHECK(t, cell(&s, 1u, 0u) == 1u);
    GBT_CHECK(t, cell(&s, 1u, 1u) == 3u);
    GBT_CHECK(t, cell(&s, 1u, 2u) == 0u);
    memset(last + 6, 0xAAu, sizeof last - 6u);
    send_long(&s, last, 6u);
    GBT_CHECK(t, cell(&s, 19u, 17u) == 2u);
    GBT_CHECK(t, cell(&s, 0u, 0u) == 0u);
    last[5] = 0x01u;
    memset(last + 6, 0xFFu, sizeof last - 6u);
    send_long(&s, last, 6u);
    GBT_CHECK(t, cell(&s, 19u, 17u) == 3u);
    GBT_CHECK(t, cell(&s, 0u, 0u) == 0u);
    send_packet(&s, off_x);
    send_packet(&s, off_y);
    gb_sgb_frame(&s, picture);
    for (y = 2u; y < 16u; y++)
        for (x = 0; x < 20u; x++)
            set += at(x * 8u, y * 8u) != 0x0001u;
    GBT_CHECK(t, set == 0u);
    GBT_CHECK(t, cell(&s, 0u, 0u) == 0u);
    GBT_CHECK(t, cell(&s, 0u, 1u) == 3u);
    /* Nor past the cells: the picture's pixels are as they were. */
    gb_sgb_vreset(&s);
    for (y = 0; y < 144u; y++)
        gb_sgb_hreset(&s);
    gb_sgb_frame(&s, picture);
    GBT_CHECK(t, at(0u, 0u) == 0x0001u);
    /* The count is 16 bits wide: 260 cells of 1 from (0,2). */
    memset(wide + 6, 0x55u, sizeof wide - 6u);
    send_long(&s, wide, 6u);
    GBT_CHECK(t, cell(&s, 0u, 2u) == 1u);
    GBT_CHECK(t, cell(&s, 19u, 14u) == 1u);
    GBT_CHECK(t, cell(&s, 0u, 15u) == 0u);
}

/* MASK_EN (Core/sgb.c:416-418, 660-712; Pan Docs, "MASK_EN"): 1 keeps the
 * picture shown, 2 blanks the screen in black, 3 in colour 0, 0 shows
 * the Game Boy's picture again. */
static void test_mask(gbt_ctx *t)
{
    gb_sgb_t s;

    coloured(&s);
    no_border(&s);
    send_command(&s, 0xB9u, 0x01u);
    send_flat(&s, 2u);
    GBT_CHECK(t, at(0u, 0u) == 0x0001u);
    send_command(&s, 0xB9u, 0x02u);
    send_flat(&s, 3u);
    GBT_CHECK(t, at(0u, 0u) == 0x0000u);
    GBT_CHECK(t, at(159u, 143u) == 0x0000u);
    send_command(&s, 0xB9u, 0x03u);
    gb_sgb_frame(&s, picture);
    GBT_CHECK(t, at(0u, 0u) == 0x7C00u);
    GBT_CHECK(t, at(159u, 143u) == 0x7C00u);
    GBT_CHECK(t, picture[0] == 0x0000u);
    GBT_CHECK(t, picture[GB_SGB_TOP * GB_SGB_WIDTH + GB_SGB_LEFT - 1u] == 0u);
    /* Black and colour 0 are not a freeze: the screen went on. */
    send_command(&s, 0xB9u, 0xFEu); /* two bits: mode 2 */
    gb_sgb_frame(&s, picture);
    GBT_CHECK(t, at(0u, 0u) == 0x0000u);
    send_command(&s, 0xB9u, 0xFCu); /* mode 0 */
    gb_sgb_frame(&s, picture);
    GBT_CHECK(t, at(0u, 0u) == 0x0003u);
    /* A frozen screen takes the picture that is whole when it thaws. */
    send_command(&s, 0xB9u, 0x01u);
    send_flat(&s, 2u);
    send_command(&s, 0xB9u, 0x00u);
    gb_sgb_frame(&s, picture);
    GBT_CHECK(t, at(0u, 0u) == 0x0003u);
    send_flat(&s, 2u);
    GBT_CHECK(t, at(0u, 0u) == 0x0002u);
    /* Mode 3 shows colour 0 of palette 0 in every cell, whatever the
     * cell's palette (Core/sgb.c:703-712): after the reset only palette
     * 0 has a colour 0 that is not black. */
    started(&s);
    send_command(&s, 0x31u, 0x27u); /* ATTR_DIV: palettes 1, 2 and 3 */
    send_command(&s, 0xB9u, 0x03u);
    send_flat(&s, 1u);
    GBT_CHECK(t, at(0u, 0u) == 0x67BFu);
    GBT_CHECK(t, at(159u, 143u) == 0x67BFu);
}

/* --- the transfers, the border and the titles ----------------------------- */

/* The screen's 360 cells showing data as a transfer reads it: cell n,
 * 20 to a row, is a tile of the 16 bytes at n * 16, two bit planes a row
 * (Pan Docs, "VRAM Transfers"; Core/sgb.c:621-634). Then its frame. */
static uint8_t data[GB_SGB_CELLS * 16u];

static void send_data(gb_sgb_t *s)
{
    unsigned x, y;

    gb_sgb_vreset(s);
    for (y = 0; y < GB_SGB_SCREEN_HEIGHT; y++) {
        for (x = 0; x < GB_SGB_SCREEN_WIDTH; x++) {
            const uint8_t *row =
                &data[(x / 8u + y / 8u * 20u) * 16u + (y & 7u) * 2u];
            unsigned bit = 7u - (x & 7u);

            gb_sgb_pixel(
                s, (uint8_t)((row[0] >> bit & 1u) | (row[1] >> bit & 1u) << 1));
        }
        gb_sgb_hreset(s);
    }
    gb_sgb_frame(s, picture);
}

/* The colour k of palette p, read from the picture: row p is given
 * palette p by coloured()'s caller, and the screen shows shade k. */
static unsigned colour(gb_sgb_t *s, unsigned p, unsigned k)
{
    send_flat(s, (uint8_t)k);
    return at(0u, p * 8u);
}

/* PAL_TRN and PAL_SET (Core/sgb.c:347-375, 592-640; Pan Docs, "PAL_TRN",
 * "PAL_SET"): the screen is read as 512 palettes of four 16-bit colours
 * at the third frame after the command, and PAL_SET takes four of them,
 * colour 0 from the first. */
static void test_pal_set(gbt_ctx *t)
{
    static const uint8_t rows[GB_SGB_PACKET_SIZE] = {0x29u, 0x04u, 0x80u,
                                                     0xA1u, 0xC2u, 0xE3u};
    uint8_t set[GB_SGB_PACKET_SIZE] = {0x51u, 0x00u, 0x00u, 0x01u, 0x00u,
                                       0x02u, 0x00u, 0xFFu, 0xFFu};
    gb_sgb_t s;
    unsigned n, p, k;

    coloured(&s);
    send_packet(&s, rows);
    /* Colour k of palette n is n * 4 + k + $100. */
    for (n = 0; n < 0x800u; n++) {
        data[n * 2u] = (uint8_t)n;
        data[n * 2u + 1u] = (uint8_t)((n >> 8) + 1u);
    }
    send_command(&s, 0x59u, 0x00u);
    send_data(&s);
    send_data(&s);
    send_packet(&s, set); /* two frames: nothing read yet */
    /* The third frame reads what the screen shows then. */
    send_data(&s);
    memset(data, 0, sizeof data);
    send_data(&s);
    GBT_CHECK(t, colour(&s, 0u, 1u) == 0x0000u);
    send_packet(&s, set);
    for (p = 0; p < 4u; p++) {
        static const unsigned from[4] = {0u, 1u, 2u, 0x1FFu};

        for (k = 0; k < 4u; k++)
            GBT_CHECK(t, colour(&s, p, k)
                             == (k ? from[p] * 4u + k + 0x100u : 0x0100u));
    }
    /* Bit 7 of the tenth byte takes an attribute file (none sent yet:
     * all cells 0), bit 6 ends the mask; without them both stay. */
    send_command(&s, 0xB9u, 0x02u);
    send_packet(&s, set);
    GBT_CHECK(t, colour(&s, 0u, 1u) == 0x0000u);
    GBT_CHECK(t, cell(&s, 0u, 1u) == 0u); /* black: the mask is on */
    set[9] = 0x40u;
    send_packet(&s, set);
    GBT_CHECK(t, colour(&s, 1u, 1u) == 0x0105u);
    set[9] = 0x80u;
    send_packet(&s, set);
    GBT_CHECK(t, colour(&s, 1u, 1u) == 0x0101u);
}

/* ATTR_TRN and ATTR_SET (Core/sgb.c:62-73, 403-414, 614-617; Pan Docs,
 * "ATTR_TRN", "ATTR_SET"): 45 files of 90 bytes, four cells a byte from
 * bit 7 down. */
static void test_attr_set(gbt_ctx *t)
{
    gb_sgb_t s;
    unsigned i;

    coloured(&s);
    /* File f: cell 0 is f & 3, cell 1 is 3, the last four 0, 1, 2, 3. */
    memset(data, 0, sizeof data);
    for (i = 0; i < 45u; i++) {
        data[i * 90u] = (uint8_t)((i & 3u) << 6 | 0x30u);
        data[i * 90u + 89u] = 0x1Bu;
    }
    data[45u * 90u] = 0xFFu; /* past the last file */
    send_command(&s, 0xA9u, 0x00u);
    send_data(&s);
    send_data(&s);
    send_data(&s);
    send_flat(&s, 1u);
    send_command(&s, 0xB1u, 0x05u);
    GBT_CHECK(t, cell(&s, 0u, 0u) == 1u);
    GBT_CHECK(t, cell(&s, 1u, 0u) == 3u);
    GBT_CHECK(t, cell(&s, 2u, 0u) == 0u);
    GBT_CHECK(t, cell(&s, 16u, 17u) == 0u);
    GBT_CHECK(t, cell(&s, 17u, 17u) == 1u);
    GBT_CHECK(t, cell(&s, 18u, 17u) == 2u);
    GBT_CHECK(t, cell(&s, 19u, 17u) == 3u);
    send_command(&s, 0xB1u, 0x2Cu); /* the last file */
    GBT_CHECK(t, cell(&s, 0u, 0u) == 0u);
    GBT_CHECK(t, cell(&s, 1u, 0u) == 3u);
    send_command(&s, 0xB1u, 0x2Du); /* there is no file 45 */
    GBT_CHECK(t, cell(&s, 1u, 0u) == 3u);
    GBT_CHECK(t, cell(&s, 0u, 0u) == 0u);
    send_command(&s, 0xB1u, 0x82u); /* bit 7 is not the file's */
    GBT_CHECK(t, cell(&s, 0u, 0u) == 2u);
    /* Bit 6 ends the mask. */
    send_command(&s, 0xB9u, 0x02u);
    send_command(&s, 0xB1u, 0x03u);
    gb_sgb_frame(&s, picture);
    GBT_CHECK(t, at(0u, 0u) == 0x0000u);
    send_command(&s, 0xB1u, 0x43u);
    GBT_CHECK(t, cell(&s, 0u, 0u) == 3u);
    /* A file with PAL_SET. */
    {
        static const uint8_t set[GB_SGB_PACKET_SIZE] = {
            0x51u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0x81u};

        send_packet(&s, set);
        gb_sgb_frame(&s, picture);
        GBT_CHECK(t, cell(&s, 1u, 0u) == 0u); /* PAL_SET's black palettes */
        send_packet(&s, set + 0u);
    }
}

/* Two things about when and what a transfer reads (review of PR #212,
 * S1, S2). It reads the screen as the ICD hands it over, not the
 * picture shown, so a game freezes the screen with MASK_EN, draws its
 * data and transfers it (Pan Docs, "VRAM Transfers"; Core/sgb.c:592-640
 * reads screen_buffer, :660-664 keeps the frozen picture apart). And a
 * second transfer command before the first one's read takes its place,
 * destination and count of frames both (Core/sgb.c:391-414 set
 * vram_transfer_countdown and transfer_dest anew). */
static void test_transfer_reads(gbt_ctx *t)
{
    static const uint8_t rows[GB_SGB_PACKET_SIZE] = {0x29u, 0x04u, 0x80u,
                                                     0xA1u, 0xC2u, 0xE3u};
    static const uint8_t set[GB_SGB_PACKET_SIZE] = {
        0x51u, 0x00u, 0x00u, 0x01u, 0x00u, 0x02u, 0x00u, 0xFFu, 0xFFu, 0x40u};
    gb_sgb_t s;
    unsigned n, i;

    /* Under a frozen screen: colour k of palette n is n * 4 + k + $100. */
    coloured(&s);
    send_packet(&s, rows);
    send_command(&s, 0xB9u, 0x01u);
    for (n = 0; n < 0x800u; n++) {
        data[n * 2u] = (uint8_t)n;
        data[n * 2u + 1u] = (uint8_t)((n >> 8) + 1u);
    }
    send_command(&s, 0x59u, 0x00u);
    send_data(&s);
    send_data(&s);
    send_data(&s);
    send_packet(&s, set); /* and the mask ends */
    GBT_CHECK(t, colour(&s, 1u, 1u) == 0x0105u);
    GBT_CHECK(t, colour(&s, 3u, 3u) == 0x08FFu);

    /* PAL_TRN, a frame, then ATTR_TRN: the palettes get nothing, and
     * the files what the screen shows at ATTR_TRN's third frame, not
     * at its second, which is PAL_TRN's third. File f: cell 0 is f & 3,
     * cell 1 is 3. */
    coloured(&s);
    send_command(&s, 0x59u, 0x00u);
    send_data(&s);
    send_command(&s, 0xA9u, 0x00u);
    memset(data, 0, sizeof data);
    send_data(&s);
    send_data(&s);
    for (i = 0; i < 45u; i++)
        data[i * 90u] = (uint8_t)((i & 3u) << 6 | 0x30u);
    send_data(&s);
    send_flat(&s, 1u);
    send_command(&s, 0xB1u, 0x05u);
    GBT_CHECK(t, cell(&s, 0u, 0u) == 1u);
    GBT_CHECK(t, cell(&s, 1u, 0u) == 3u);
    send_packet(&s, rows);
    send_packet(&s, set);
    GBT_CHECK(t, colour(&s, 1u, 1u) == 0x0000u);
}

/* A pixel of the whole picture. */
static uint16_t whole_at(unsigned x, unsigned y)
{
    return picture[y * GB_SGB_WIDTH + x];
}

/* CHR_TRN and PCT_TRN (Core/sgb.c:391-398, 592-640, 717-783; Pan Docs,
 * "CHR_TRN", "PCT_TRN"): tiles of four bit planes, a map of 32x32
 * entries and four palettes of 16 colours, shown 72 frames after the
 * transfer and fading in for 32. */
/* Sends test_border()'s tiles and map: the transfer of the map is read
 * by the last frame here, with 105 frames of its change to go. */
static void send_test_border(gb_sgb_t *s)
{
    unsigned i;

    /* Tile 1: row 0 is the colours 15, 14 ... 8 and row 7 is 1, 1 ...;
     * tile $81: all 5. */
    memset(data, 0, sizeof data);
    data[32] = 0xAAu;
    data[33] = 0xCCu;
    data[48] = 0xF0u;
    data[49] = 0xFFu;
    data[32 + 14] = 0xFFu;
    send_command(s, 0x99u, 0x00u);
    send_data(s);
    send_data(s);
    send_data(s);
    memset(data, 0, sizeof data);
    for (i = 0; i < 8u; i++) {
        data[32u + i * 2u] = 0xFFu;
        data[48u + i * 2u] = 0xFFu;
    }
    send_command(s, 0x99u, 0x01u);
    send_data(s);
    send_data(s);
    send_data(s);
    /* The map: (0,0) tile 1 in palette 4; (1,0) flipped across; (2,0)
     * flipped down; (3,0) tile $81 in palette 6; (4,0) not drawn; (6,5),
     * the screen's first cell, tile 1; the rest tile 0, all colour 0.
     * Palette p's colour c is $400 * (p - 4) + c + $20. */
    memset(data, 0, sizeof data);
    data[0] = 0x01u;
    data[2] = 0x01u;
    data[3] = 0x40u;
    data[4] = 0x01u;
    data[5] = 0x80u;
    data[6] = 0x81u;
    data[7] = 0x08u;
    data[8] = 0x81u;
    data[9] = 0x01u;
    data[(6u + 5u * 32u) * 2u] = 0x01u;
    for (i = 0; i < 64u; i++) {
        data[0x800u + i * 2u] = (uint8_t)(0x20u + i % 16u);
        data[0x801u + i * 2u] = (uint8_t)(i / 16u * 4u);
    }
    send_command(s, 0xA1u, 0x00u);
    send_data(s);
    send_data(s);
    send_data(s); /* read: 105 frames to go */
}

/* Until a game sends a border the library shows its own (D20 as amended,
 * D37; SameBoy's GB_sgb_load_default_data(), Core/sgb.c, loads its
 * author's): the tables of src/sgb/default_border.c, held to their
 * digest (FNV-1a, 64 bits, of the tiles and then the map and palettes).
 * It is drawn around the screen and leaves the screen alone; it is not a
 * border the game sent, so nothing is changing and none is there to
 * borrow; and the first border of the game takes its place by the fade
 * of any other. */
static void test_default_border(gbt_ctx *t)
{
    gb_sgb_t s;
    uint64_t h = UINT64_C(0xCBF29CE484222325);
    unsigned i;
    size_t p;

    gb_sgb_reset(&s);
    for (p = 0; p < sizeof s.border.tiles; p++)
        h = (h ^ s.border.tiles[p]) * UINT64_C(0x100000001B3);
    for (p = 0; p < sizeof s.border.data; p++)
        h = (h ^ s.border.data[p]) * UINT64_C(0x100000001B3);
    GBT_CHECK(t, h == UINT64_C(0x9F4BF0A35DAA2546));
    GBT_CHECK(t, !gb_sgb_border_changing(&s));
    /* Not a border the game sent: none is coming, so none to borrow. */
    for (h = 0, p = 0; p < sizeof s.pending.tiles; p++)
        h |= s.pending.tiles[p];
    for (p = 0; p < sizeof s.pending.data; p++)
        h |= s.pending.data[p];
    GBT_CHECK(t, h == 0u);

    coloured(&s);
    gb_sgb_frame(&s, picture);
    GBT_CHECK(t, whole_at(0u, 0u) == 0x62D8u); /* the case */
    GBT_CHECK(t, whole_at(255u, 223u) == 0x62D8u);
    GBT_CHECK(t, whole_at(20u, 60u) == 0x20C6u); /* the bezel */
    GBT_CHECK(t, at(0u, 0u) == 0x0001u);         /* the screen */
    GBT_CHECK(t, at(159u, 143u) == 0x0001u);
    GBT_CHECK(t, !gb_sgb_border_changing(&s));

    send_test_border(&s);
    for (i = 0; i < 40u; i++)
        gb_sgb_frame(&s, picture);
    GBT_CHECK(t, whole_at(0u, 0u) == 0x62D8u); /* still whole */
    for (i = 0; i < 32u; i++)
        gb_sgb_frame(&s, picture);
    GBT_CHECK(t, whole_at(0u, 0u) == 0x0000u); /* faded out, and gone */
    for (i = 0; i < 32u; i++)
        gb_sgb_frame(&s, picture);
    GBT_CHECK(t, whole_at(0u, 0u) == 0x002Fu); /* the game's */
}

/* A border that lands while the console starts takes the place of the
 * one before with no fade, out or in: SameBoy draws the border with its
 * plain colours while its animation runs (Core/sgb.c:719), and still
 * swaps the two at the 73rd frame (:739). */
static void test_border_at_start(gbt_ctx *t)
{
    gb_sgb_t s;
    unsigned i;

    gb_sgb_reset(&s);
    send_test_border(&s);
    for (i = 0; i < 56u; i++)
        gb_sgb_frame(&s, picture);
    GBT_CHECK(t, !gb_sgb_shows(&s));
    GBT_CHECK(t, whole_at(0u, 0u) == 0x62D8u); /* half faded, were it */
    for (i = 0; i < 16u; i++)
        gb_sgb_frame(&s, picture);
    GBT_CHECK(t, whole_at(0u, 0u) == 0x002Fu); /* the game's, at once */
    /* A tile inside the screen is drawn over it (:757-781), on black. */
    GBT_CHECK(t, at(0u, 0u) == 0x002Fu);
    GBT_CHECK(t, at(0u, 1u) == 0x0000u);
    GBT_CHECK(t, !gb_sgb_shows(&s));
}

static void test_border(gbt_ctx *t)
{
    gb_sgb_t s;
    unsigned i, x, y;

    coloured(&s);
    no_border(&s);
    send_test_border(&s);
    send_flat(&s, 1u);
    for (i = 1; i < 71u; i++)
        gb_sgb_frame(&s, picture);
    GBT_CHECK(t, whole_at(0u, 0u) == 0x0000u); /* the old one, none */
    GBT_CHECK(t, whole_at(100u, 0u) == 0x0000u);
    /* The 72nd frame shows the new one, 32 darker: black. */
    gb_sgb_frame(&s, picture);
    GBT_CHECK(t, whole_at(0u, 0u) == 0x0000u);
    GBT_CHECK(t, whole_at(100u, 0u) == 0x7C00u); /* colour 0, outside */
    GBT_CHECK(t, whole_at(24u, 0u) == 0x0000u);
    for (i = 0; i < 31u; i++)
        gb_sgb_frame(&s, picture);
    GBT_CHECK(t, whole_at(0u, 0u) == 0x000Eu); /* $2F, 1 darker */
    gb_sgb_frame(&s, picture);
    for (x = 0; x < 8u; x++) {
        GBT_CHECK(t, whole_at(x, 0u) == 0x002Fu - x);
        GBT_CHECK(t, whole_at(8u + x, 0u) == 0x0028u + x);
        GBT_CHECK(t, whole_at(16u + x, 7u) == 0x002Fu - x);
        GBT_CHECK(t, whole_at(x, 7u) == 0x0021u);
    }
    GBT_CHECK(t, whole_at(0u, 1u) == 0x7C00u);
    GBT_CHECK(t, whole_at(24u, 0u) == 0x0825u);
    GBT_CHECK(t, whole_at(31u, 7u) == 0x0825u);
    GBT_CHECK(t, whole_at(32u, 0u) == 0x0000u); /* not drawn */
    /* Over the screen: colour 0 shows it, another colour covers it. */
    GBT_CHECK(t, at(0u, 0u) == 0x002Fu);
    GBT_CHECK(t, at(0u, 1u) == 0x0001u);
    GBT_CHECK(t, at(8u, 0u) == 0x0001u);
    /* The masks blank the screen under the border, not the border. */
    send_command(&s, 0xB9u, 0x02u);
    gb_sgb_frame(&s, picture);
    GBT_CHECK(t, at(0u, 0u) == 0x002Fu);
    GBT_CHECK(t, at(0u, 1u) == 0x0000u);
    GBT_CHECK(t, whole_at(0u, 1u) == 0x7C00u);
    send_command(&s, 0xB9u, 0x00u);
    /* Colour 0 around the screen is 15 bits wide, as inside it. */
    {
        static const uint8_t pal01[GB_SGB_PACKET_SIZE] = {0x01u, 0x1Fu, 0x80u};

        send_packet(&s, pal01);
        gb_sgb_frame(&s, picture);
        GBT_CHECK(t, whole_at(0u, 1u) == 0x001Fu);
    }
    /* A second border: the first fades out from the 41st frame after
     * the transfer, a step a frame, and is gone at the 72nd. */
    memset(data, 0, sizeof data);
    for (y = 0; y < 0x400u; y++)
        data[y * 2u + 1u] = 0x03u;
    send_command(&s, 0xA1u, 0x00u);
    send_data(&s);
    send_data(&s);
    send_data(&s);
    send_flat(&s, 1u);
    for (i = 1; i < 40u; i++)
        gb_sgb_frame(&s, picture);
    GBT_CHECK(t, whole_at(0u, 0u) == 0x002Fu);
    gb_sgb_frame(&s, picture);
    GBT_CHECK(t, whole_at(0u, 0u) == 0x000Eu);
    GBT_CHECK(t, whole_at(24u, 0u) == 0x0404u);
    for (i = 0; i < 30u; i++)
        gb_sgb_frame(&s, picture);
    GBT_CHECK(t, whole_at(0u, 0u) == 0x0000u);
    GBT_CHECK(t, whole_at(100u, 0u) == 0x001Fu); /* still the first */
    gb_sgb_frame(&s, picture);
    GBT_CHECK(t, whole_at(100u, 0u) == 0x0000u); /* the second: nothing */
}

/* The border apart from the picture, for a host that shows it around a
 * picture of another model (D25; GB_borrow_sgb_border(), Core/gb.c:
 * 276-314): the change is seen from the frame that reads the transfer, as
 * SameBoy's border_animation, and the new border is drawn at once, whole,
 * as the picture shows it around the screen once it has faded in, but for
 * the entries the picture does not draw, which SameBoy's borrowed drawing
 * takes by their low byte (Core/display.c:277-303). */
static void test_border_apart(gbt_ctx *t)
{
    static uint16_t apart[GB_SGB_WIDTH * GB_SGB_HEIGHT];
    gb_sgb_t s;
    unsigned i, x, y, frames = 0, same = 1;

    coloured(&s);
    no_border(&s);
    GBT_CHECK(t, !gb_sgb_border_changing(&s));
    for (i = 0; i < GB_SGB_WIDTH * GB_SGB_HEIGHT; i++)
        apart[i] = 0x8000u; /* no colour: what the border leaves alone */
    send_test_border(&s);
    GBT_CHECK(t, gb_sgb_border_changing(&s));
    GBT_CHECK(t, whole_at(0u, 0u) == 0x0000u); /* not shown yet */
    gb_sgb_border_picture(&s, apart);
    for (x = 0; x < 8u; x++) {
        GBT_CHECK(t, apart[x] == 0x002Fu - x);
        GBT_CHECK(t, apart[8u + x] == 0x0028u + x);
        GBT_CHECK(t, apart[16u + x + 7u * GB_SGB_WIDTH] == 0x002Fu - x);
    }
    GBT_CHECK(t, apart[24u] == 0x0825u);
    /* An entry the picture does not draw, bit 8 set, is drawn here by
     * its low byte, tile $81 in palette 4 (Core/display.c:282-287). */
    GBT_CHECK(t, apart[32u] == 0x0025u);
    GBT_CHECK(t, apart[100u] == 0x7C00u); /* colour 0 around the screen */
    /* The cells of the screen are left alone (Core/display.c:279). */
    GBT_CHECK(t, apart[GB_SGB_TOP * GB_SGB_WIDTH + GB_SGB_LEFT] == 0x8000u);
    GBT_CHECK(t,
              apart[(GB_SGB_TOP + 1u) * GB_SGB_WIDTH + GB_SGB_LEFT] == 0x8000u);
    /* Once the change is over the picture shows that border around the
     * screen. */
    send_flat(&s, 1u);
    while (gb_sgb_border_changing(&s) && frames < 200u) {
        gb_sgb_frame(&s, picture);
        frames++;
    }
    /* 105 in all: the frame that read it and send_flat()'s came first. */
    GBT_CHECK(t, frames == 103u);
    for (y = 0; y < GB_SGB_HEIGHT; y++) {
        for (x = 0; x < GB_SGB_WIDTH; x++) {
            int inside = x >= GB_SGB_LEFT && x < GB_SGB_LEFT + 160u
                         && y >= GB_SGB_TOP && y < GB_SGB_TOP + 144u;
            uint16_t a = apart[y * GB_SGB_WIDTH + x];

            if (!inside && !(x >= 32u && x < 40u && y < 8u)
                && a != whole_at(x, y))
                same = 0;
        }
    }
    GBT_CHECK(t, same);
    /* A second one changes nothing until its transfer is read. */
    send_command(&s, 0xA1u, 0x00u);
    GBT_CHECK(t, !gb_sgb_border_changing(&s));
    send_data(&s);
    send_data(&s);
    GBT_CHECK(t, !gb_sgb_border_changing(&s));
    send_data(&s);
    GBT_CHECK(t, gb_sgb_border_changing(&s));
}

/* The palette by title (Core/sgb.c:75-142, 169-180; D21): a cartridge
 * that does not ask for SGB functions gets the palette the table has for
 * the 16 bytes of its title, by the wire or by gb_sgb_set_header(). */
static void test_titles(gbt_ctx *t)
{
    static const struct {
        const char *title;
        int sgb;
        uint16_t colour0, colour3;
    } cases[] = {
        {"ZELDA", 0, 0x5B7Fu, 0x10EBu},            /* the first: 5 */
        {"GBWARS", 0, 0x63FFu, 0x392Au},           /* the last: $15 */
        {"KIRBY DREAM LAND", 0, 0x7F1Fu, 0x4CA5u}, /* 16 bytes: 11 */
        {"METROID2", 0, 0x0F96u, 0x3200u},         /* $1F */
        {"SUPERMARIOLAND3", 0, 0x637Bu, 0x0000u},  /* 2 */
        {"ZELDA", 1, 0x67BFu, 0x2866u},            /* SGB functions */
        {"ZELDB", 0, 0x67BFu, 0x2866u},
        {"ZELDA2", 0, 0x67BFu, 0x2866u},
        {"KIRBY DREAM LANE", 0, 0x67BFu, 0x2866u}, /* the 16th byte */
        {"", 0, 0x67BFu, 0x2866u},
    };
    uint8_t header[6u * 14u];
    gb_sgb_t s;
    size_t n;
    unsigned i, wire;

    for (n = 0; n < sizeof cases / sizeof cases[0]; n++) {
        for (wire = 0; wire < 2u; wire++) {
            memset(header, 0, sizeof header);
            make_header(header, cases[n].sgb);
            memset(header + 0x30, 0, 16u);
            memcpy(header + 0x30, cases[n].title, strlen(cases[n].title));
            started(&s);
            if (wire)
                for (i = 0; i < 6u; i++)
                    send_header_packet(&s, header, i, 0u);
            else
                gb_sgb_set_header(&s, header);
            send_flat(&s, 0u);
            GBT_CHECK(t, at(0u, 0u) == cases[n].colour0);
            send_flat(&s, 3u);
            GBT_CHECK(t, at(0u, 0u) == cases[n].colour3);
        }
    }
}

int main(void)
{
    static const gbt_case cases[] = {
        {"reset", test_reset},
        {"mlt_req", test_mlt_req},
        {"mlt_req_three", test_mlt_req_three},
        {"wire", test_wire},
        {"two_packets", test_two_packets},
        {"no_packets", test_no_packets},
        {"header_unlocks", test_header_unlocks},
        {"header_part_out_of_range", test_header_part_out_of_range},
        {"header_locks", test_header_locks},
        {"set_header", test_set_header},
        {"lines", test_lines},
        {"start", test_start},
        {"picture", test_picture},
        {"incomplete_frame", test_incomplete_frame},
        {"pixels", test_pixels},
        {"palettes", test_palettes},
        {"attr_blk", test_attr_blk},
        {"attr_lin", test_attr_lin},
        {"attr_div", test_attr_div},
        {"attr_chr", test_attr_chr},
        {"mask", test_mask},
        {"pal_set", test_pal_set},
        {"attr_set", test_attr_set},
        {"transfer_reads", test_transfer_reads},
        {"default border (D37)", test_default_border},
        {"border at the start", test_border_at_start},
        {"border", test_border},
        {"border apart (D25)", test_border_apart},
        {"titles", test_titles},
    };
    return gbt_run(cases, GBT_COUNT(cases));
}
