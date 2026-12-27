/*
 * gb_dmg07.h - the Four Player Adapter library: the DMG-07 with one to
 * four consoles, outside the core (docs/research/phase-17.md, M4-M7,
 * D2-D6).
 *
 * It holds two things:
 *
 *   - the adapter, a microcontroller with a clock of its own. It clocks
 *     the four ports at once, so every console waits on the external
 *     clock (Pan Docs, "4-Player Adapter"). The core meets it bit by bit
 *     (gb/gb.h, "Link port, the far side"). Its bytes travel in packets:
 *     in the ping phase it asks who is there, in the transmission phase
 *     it sends to every console what the four sent in the packet before.
 *     Its times are those of four captures of a real adapter, in clocks
 *     of GB_CLOCK_HZ (M6, D4);
 *   - the session (D3): which console runs next. Between two pulses no
 *     console can affect another, so each one, in the order of the ports,
 *     runs until it reaches the next pulse, and then the four get theirs.
 *     A pulse reaches a console between two instructions, late by one at
 *     most, as in gb/gb_link.h.
 *
 * It follows the core's rules (AGENTS.md): C17, integer arithmetic, no
 * malloc, no clock, no global state. The caller allocates gb_dmg07_t,
 * whose members are private, and owns the cores.
 */
#ifndef GB_DMG07_H
#define GB_DMG07_H

#include "gb/gb.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The adapter's ports. Port 0 here is the one marked 1: its cable feeds
 * the adapter, and its console sets the rate and the size. */
#define GB_DMG07_PORTS     4u
/* The most bytes a console sends in a packet of the transmission. */
#define GB_DMG07_MAX_BYTES 4u

typedef struct gb_dmg07 {
    gb_core_t *console[GB_DMG07_PORTS]; /* NULL: an empty port */
    /* Clocks each console has left to run to the next pulse; 0 or less
     * once it has reached it. */
    int32_t left[GB_DMG07_PORTS];
    /* Clocks each console has been held for in its frame in progress
     * (gb_dmg07_hold()). */
    uint32_t held[GB_DMG07_PORTS];
    /* The bits of each port's byte in progress. */
    uint8_t in[GB_DMG07_PORTS];
    /* The receive buffer, which both phases fill, and the copy of it that
     * the packet in progress sends. */
    uint8_t received[GB_DMG07_PORTS][GB_DMG07_MAX_BYTES];
    uint8_t sending[GB_DMG07_PORTS][GB_DMG07_MAX_BYTES];
    /* Command bytes in a row from each port. */
    uint8_t run[GB_DMG07_PORTS];
    uint8_t phase;
    uint8_t position;  /* the byte in progress, in its packet */
    uint8_t bit;       /* the bit in progress, in its byte */
    uint8_t answered;  /* bit n: port n's first $88 of this packet came */
    uint8_t connected; /* bit n: port n is connected */
    uint8_t change;    /* packets left before the phase asked for; 0: none */
    uint8_t next_rate; /* the rate as it stands in port 0's buffer */
    uint8_t rate;      /* the rate in force */
    uint8_t size;      /* bytes a console sends in a packet, 1 to 4 */
} gb_dmg07_t;

/* An adapter with nothing plugged in. */
void gb_dmg07_init(gb_dmg07_t *hub);

/* Plugs gb into port, 0 to 3, or empties the port with NULL. The core
 * stays the caller's, which keeps it alive while it is plugged in and
 * needs no serial callback for it.
 *
 * Port 0 feeds the adapter (Pan Docs, "Power"): plugging a console there,
 * the same one included, switches the adapter on afresh, so a host that
 * resets that console plugs it in again (D6). Without it the other
 * consoles run with no pulse. A console on another port may be reset, or
 * plugged in and out, with the adapter running: it joins at the moment
 * the others are at.
 *
 * GB_ERR_UNSUPPORTED when the model has no link port;
 * GB_ERR_INVALID_ARGUMENT for a NULL hub, a port past 3 or a core that is
 * on another port. *hub is then not changed. */
gb_status gb_dmg07_plug(gb_dmg07_t *hub, unsigned port, gb_core_t *gb);

/* The session. gb_dmg07_next() is the port of the console that runs next:
 * the first that has not reached the next pulse, or GB_DMG07_PORTS with
 * nothing plugged in. gb_dmg07_step() runs one instruction of it
 * (gb_step()), gives the pulse once every console has reached it, and
 * returns the clocks run, 0 with nothing plugged in. A caller that feeds
 * a console its input between two instructions asks gb_dmg07_next()
 * first. */
unsigned gb_dmg07_next(const gb_dmg07_t *hub);
uint32_t gb_dmg07_step(gb_dmg07_t *hub);

/* The turn of a console whose host holds its CPU, an SGB2's for its first
 * 106 frames: as gb_link_hold() (gb/gb_link.h), it takes the place of
 * gb_dmg07_step() for the console that runs next, counts
 * GB_DMG07_HELD_CLOCKS for it without running it, and returns nonzero
 * when they complete a frame of that console. The adapter's pulses reach
 * its port all the same. gb_dmg07_plug() starts its held frame anew. */
#define GB_DMG07_HELD_CLOCKS 114u
int gb_dmg07_hold(gb_dmg07_t *hub);

/* The save state of the adapter and its session (src/dmg07/state.c;
 * phase-17.md, D8): GB_DMG07_STATE_SIZE bytes, the same on every target,
 * which a host keeps beside its consoles' (gb_save_state()), all taken
 * between two turns. Each call returns nonzero on success. A save needs
 * at least that many bytes. A load takes exactly that many into an
 * adapter with consoles on the same ports, which stay the ones plugged
 * in, and refuses, leaving *hub untouched, a state of another version,
 * of other ports or with a value the adapter never holds. */
#define GB_DMG07_STATE_SIZE 83u
int gb_dmg07_save_state(const gb_dmg07_t *hub, uint8_t *buffer, size_t size);
int gb_dmg07_load_state(gb_dmg07_t *hub, const uint8_t *buffer, size_t size);

#ifdef __cplusplus
}
#endif

#endif /* GB_DMG07_H */
