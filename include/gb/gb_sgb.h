/*
 * gb_sgb.h - the Super Game Boy library: the Super NES side of an SGB, in
 * HLE, outside the core (docs/research/phase-13.md, M4, M6, D8, D9, D18).
 *
 * The core's SGB models meet their host only through the ICD interface
 * (include/gb/gb.h, gb_callbacks.joyp_write, gb_icd_set_joyp()). This
 * library is one such host. It does what SameBoy's Core/sgb.c does:
 *
 *   - the packet wire (Pan Docs, "Command Packet Transfers"; SameBoy
 *     GB_sgb_write(), Core/sgb.c:428-502): each JOYP write is fed to
 *     gb_sgb_joyp_write(), which follows P14 and P15 bit by bit;
 *   - the header packets the boot ROM sends before the handoff (SameBoy
 *     command_ready(), Core/sgb.c:144-185), or the same header bytes handed
 *     over by gb_sgb_set_header() for a start with no boot ROM (D9). A
 *     header that does not ask for SGB functions turns every later
 *     command off (Pan Docs, "Unlocking and Detecting SGB Functions");
 *   - the players (Pan Docs, "MLT_REQ"; Core/sgb.c:383-390, 443-448): the
 *     count MLT_REQ sets, the current one, stepped when P15 rises, and the
 *     four lines P10-P13 the host answers with (SameBoy GB_update_joyp(),
 *     Core/joypad.c:85-134).
 *
 * It follows the core's rules (AGENTS.md): C17, integer arithmetic, no
 * malloc, no clock, no global state, and it never looks at the ROM. The
 * caller allocates gb_sgb_t, whose members are private.
 */
#ifndef GB_SGB_H
#define GB_SGB_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The header bytes the boot ROM sends: $0104-$014F, in six packets. */
#define GB_SGB_HEADER_SIZE 0x4Cu

/* A command's longest run of packets and a packet's bytes (Pan Docs,
 * "Command Packet Transfers"). */
#define GB_SGB_PACKET_SIZE 16u
#define GB_SGB_PACKETS_MAX 7u

/* The controllers MLT_REQ can ask for. */
#define GB_SGB_PLAYERS_MAX 4u

/* Private: of known size so that the caller allocates it. */
typedef struct gb_sgb {
    uint8_t command[GB_SGB_PACKETS_MAX * GB_SGB_PACKET_SIZE];
    uint16_t bits;       /* bits of the command taken so far */
    uint8_t select;      /* JOYP bits 5-4 of the last write, as bits 1-0 */
    uint8_t armed;       /* a reset pulse opened a packet */
    uint8_t stop;        /* the packet's 128 bits are in: its stop bit next */
    uint8_t off;         /* commands turned off by the header */
    uint8_t header_done; /* the boot ROM's header packets are over */
    uint8_t players;     /* 1, 2 or 4; 3 as SameBoy keeps MLT_REQ's 2 */
    uint8_t player;      /* the current one, from 0 */
    uint8_t buttons[GB_SGB_PLAYERS_MAX]; /* GB_BUTTON_* bits, set = pressed */
    uint8_t header[6u * 14u];            /* $0104 on, as the packets carry it */
} gb_sgb_t;

/* Power-on: no packet under way, one player, no button pressed, the
 * header still to come over the wire, JOYP's bits 5-4 low as the core
 * resets them (SameBoy GB_reset(), Core/gb.c:1725, 1745-1758). */
void gb_sgb_reset(gb_sgb_t *s);

/* For a start with no boot ROM, after gb_sgb_reset() (D9): takes
 * GB_SGB_HEADER_SIZE bytes of the cartridge's header from $0104 as the
 * payload of the boot ROM's six packets, and leaves the wire as the boot
 * ROM does, P14 and P15 high after its last stop bit. */
void gb_sgb_set_header(gb_sgb_t *s, const uint8_t *header);

/* A write to JOYP, as gb_callbacks.joyp_write reports it. Returns the
 * lines P10-P13 the host now drives, for gb_icd_set_joyp(). */
uint8_t gb_sgb_joyp_write(gb_sgb_t *s, uint8_t value);

/* The buttons player holds (0 to GB_SGB_PLAYERS_MAX - 1), GB_BUTTON_*
 * bits of include/gb/gb.h. Another player is ignored. The lines change
 * with them: read gb_sgb_lines() again. */
void gb_sgb_set_buttons(gb_sgb_t *s, unsigned player, uint8_t pressed);

/* The lines P10-P13 the host drives now, 0 = low, in bits 3-0: the
 * current player's buttons of the selected rows, or with no row selected
 * $F minus the current player once MLT_REQ asked for more than one. */
uint8_t gb_sgb_lines(const gb_sgb_t *s);

/* The controllers the last MLT_REQ asked for: 1, 2 or 4 (1 after a
 * reset; 3 for the value 2, as SameBoy's GB_get_player_count()). */
unsigned gb_sgb_players(const gb_sgb_t *s);

#ifdef __cplusplus
}
#endif

#endif /* GB_SGB_H */
