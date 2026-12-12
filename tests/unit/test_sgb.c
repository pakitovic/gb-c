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
    };
    return gbt_run(cases, GBT_COUNT(cases));
}
