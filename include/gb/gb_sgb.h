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
 *   - the picture (M7, M8, D8, D20; SameBoy GB_sgb_render(),
 *     Core/sgb.c:584-770): the Game Boy's pixels as the ICD hands them
 *     over, coloured with four palettes and composed in the middle of a
 *     256x224 picture of RGB555 colours, behind a logo while it starts;
 *   - the colours (M5; Pan Docs, "Palette Commands", "Color Attribute
 *     Commands", "MASK_EN"; Core/sgb.c:190-349, 416-418): PAL01, PAL23,
 *     PAL03 and PAL12 set the four palettes, ATTR_BLK, ATTR_LIN, ATTR_DIV
 *     and ATTR_CHR give each 8x8 cell of the screen one of them, and
 *     MASK_EN freezes or blanks the screen;
 *   - the transfers (M5, M7, D11; Pan Docs, "PAL_TRN", "ATTR_TRN",
 *     "CHR_TRN", "PCT_TRN"; Core/sgb.c:592-640): three frames after the
 *     command, the screen's pixels are read as data, for PAL_SET's
 *     palettes, ATTR_SET's attribute files and the border, which fades
 *     in around the screen;
 *   - the palette a game that asks for no SGB functions gets by its
 *     title (D21; Core/sgb.c:75-142, 169-180).
 *
 * It follows the core's rules (AGENTS.md): C17, integer arithmetic, no
 * malloc, no clock, no global state, and it never looks at the ROM. The
 * caller allocates gb_sgb_t, whose members are private.
 */
#ifndef GB_SGB_H
#define GB_SGB_H

#include <stddef.h>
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

/* The composed picture: 256x224 colours, red in bits 4-0, green in bits
 * 9-5 and blue in bits 14-10, the Game Boy's 160x144 at column 48 and row
 * 40 of it. */
#define GB_SGB_WIDTH  256u
#define GB_SGB_HEIGHT 224u
#define GB_SGB_LEFT   48u
#define GB_SGB_TOP    40u

/* The Game Boy's own picture, as include/gb/gb.h's GB_SCREEN_*. */
#define GB_SGB_SCREEN_WIDTH  160u
#define GB_SGB_SCREEN_HEIGHT 144u
#define GB_SGB_SCREEN        (GB_SGB_SCREEN_WIDTH * GB_SGB_SCREEN_HEIGHT)
/* The screen's cells of 8x8 pixels, each with a palette of its own. */
#define GB_SGB_CELLS_WIDTH   20u
#define GB_SGB_CELLS_HEIGHT  18u
#define GB_SGB_CELLS         (GB_SGB_CELLS_WIDTH * GB_SGB_CELLS_HEIGHT)

/* A border: 256 tiles of 8x8 pixels in four bit planes, then a map of
 * 32x32 entries and four palettes of 16 colours, as PCT_TRN carries them
 * (Pan Docs, "CHR_TRN", "PCT_TRN"). */
typedef struct gb_sgb_border {
    uint8_t tiles[0x2000];
    uint8_t data[0x880];
} gb_sgb_border;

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
    uint8_t x, line;                     /* where the ICD's next pixel goes */
    uint8_t whole;         /* the 144th line ended since the last frame */
    uint8_t start;         /* frames since the reset, up to the 210th */
    uint32_t jingle[11];   /* the start's sound (src/sgb/start.c) */
    uint16_t palettes[16]; /* four palettes of four colours */
    uint8_t mask;          /* MASK_EN's mode */
    uint8_t attributes[GB_SGB_CELLS]; /* each cell's palette */
    uint8_t transfer;                 /* frames until a transfer is read */
    uint8_t dest;                     /* where to: 0-4 (sgb.c, transfer()) */
    uint8_t fade;                     /* frames left of a border's change */
    uint8_t ram_palettes[0x1000];     /* PAL_TRN's 512 palettes */
    uint8_t files[0xFE0];             /* ATTR_TRN's 45 attribute files */
    gb_sgb_border border, pending;    /* the one shown, the one coming */
    uint8_t screen[GB_SGB_SCREEN];    /* the ICD's pixels as they arrive */
    uint8_t shown[GB_SGB_SCREEN];     /* the last whole picture */
} gb_sgb_t;

/* Power-on: no packet under way, one player, no button pressed, the
 * header still to come over the wire, JOYP's bits 5-4 low as the core
 * resets them (SameBoy GB_reset(), Core/gb.c:1725, 1745-1758), and the
 * library's own border shown until the game sends one (D37). The host
 * calls it with every gb_reset(), so that a reset starts the console
 * again, its 106 held frames included (gb.c:1755). */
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

/* The ICD interface's picture, straight from gb_callbacks.icd_pixel,
 * icd_hreset and icd_vreset: a pixel goes to the column and line the two
 * resets count, as SameBoy's own SGB keeps its screen (Core/display.c:
 * 750-753, 2143-2150, 2245). */
void gb_sgb_pixel(gb_sgb_t *s, uint8_t pixel);
void gb_sgb_hreset(gb_sgb_t *s);
void gb_sgb_vreset(gb_sgb_t *s);

/* Nonzero while the console holds the Game Boy's CPU, the first 106
 * frames after gb_sgb_reset() (SameBoy GB_run(), Core/gb.c:1197; D20).
 * The host then runs no core and calls gb_sgb_frame() once per frame's
 * time (GB_CLOCKS_PER_FRAME). */
int gb_sgb_holds_cpu(const gb_sgb_t *s);

/* Nonzero once the console lets the Game Boy's picture and sound
 * through: after the gb_sgb_frame() of the 210th frame, the first whose
 * screen is the Game Boy's inside the border (D20). Until then a host
 * plays none of the APU's samples, as SameBoy (Core/apu.c:384). */
int gb_sgb_shows(const gb_sgb_t *s);

/* The next sample of the jingle the console plays while it starts, for
 * both channels, at rate samples a second: what a host plays in place of
 * the Game Boy's sound until gb_sgb_shows() (SameBoy render_jingle(),
 * Core/sgb.c:870-945). Silence in the first ten frames. */
int16_t gb_sgb_jingle(gb_sgb_t *s, uint32_t rate);

/* A frame ended: call it once each time gb_run_frame() returns, or after
 * the gb_step() in which the vblank callback ran, not from inside that
 * callback, since a whole picture's last horizontal reset follows it.
 * Composes the picture into picture, GB_SGB_WIDTH x GB_SGB_HEIGHT
 * colours. A frame with no whole picture, as with the LCD off, shows the
 * last whole one again; the first 209 show the start's logo (start.c). */
void gb_sgb_frame(gb_sgb_t *s, uint16_t *picture);

/* The border apart from the picture, for a host that shows it around
 * another model's picture (D25; SameBoy's GB_borrow_sgb_border(),
 * Core/gb.c:276-314). gb_sgb_border_changing() is nonzero from the
 * gb_sgb_frame() that reads a PCT_TRN's transfer and for the 104 frames
 * the change then takes, as SameBoy's border_animation.
 * gb_sgb_border_picture() draws the border last sent into picture,
 * without waiting, as SameBoy draws a borrowed one (Core/display.c:
 * 277-303): what gb_sgb_frame() shows around the screen once it has faded
 * in, but that an entry it does not draw is drawn here by its low byte;
 * the screen's 160x144 is left as it was. */
int gb_sgb_border_changing(const gb_sgb_t *s);
void gb_sgb_border_picture(const gb_sgb_t *s, uint16_t *picture);

/* The library's save state (src/sgb/state.c; D15): gb_sgb_state_size()
 * bytes, the same on every target, which a host keeps beside the core's
 * (gb_save_state(); gb_persist.h's envelope carries both). Each returns
 * nonzero on success. A save needs at least that many bytes. A load
 * takes exactly that many and refuses, leaving the library untouched,
 * a state of another version or with a value the library never holds;
 * the buttons held come back as they were saved. */
size_t gb_sgb_state_size(const gb_sgb_t *s);
int gb_sgb_save_state(const gb_sgb_t *s, uint8_t *buffer, size_t size);
int gb_sgb_load_state(gb_sgb_t *s, const uint8_t *buffer, size_t size);

#ifdef __cplusplus
}
#endif

#endif /* GB_SGB_H */
