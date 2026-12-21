/*
 * gb_link.h - the link library: two consoles joined by a DMG-04 cable,
 * outside the core (docs/research/phase-14.md, M1, M4, M10, D6-D8).
 *
 * It holds two things, as SameBoy's frontends for two consoles do
 * (libretro/libretro.c, Cocoa/Document.m):
 *
 *   - the cable (libretro.c:336-359). It is passive: it crosses the data
 *     lines and joins the clocks (Pan Docs, "External Connectors"). The
 *     core meets it bit by bit (gb/gb.h, gb_callbacks.serial_bit_start
 *     and serial_bit_end): the frontend's two callbacks of each core call
 *     gb_link_bit_start() and gb_link_bit_end(). At a start the cable
 *     keeps the bit the console on its internal clock puts on its data
 *     out line. At that console's end, the clock's edge, it reads the
 *     other console's bit (gb_serial_out()) and then gives it one pulse
 *     with the bit kept (gb_serial_clock()). The kept bit is the cable's
 *     only state;
 *   - the session (libretro.c:1484-1492): which console runs next. The
 *     one that has run fewer clocks runs one instruction, the first when
 *     they are level, so the two never stand more than one instruction
 *     apart and a pulse reaches a console that is between two
 *     instructions (gb/gb.h, "Link port, the far side").
 *
 * Only the models that have the port are linked: the DMG-0, DMG-B, DMG-C,
 * MGB and SGB2, which all run at GB_CLOCK_HZ, so the session compares
 * plain clock counts. An SGB on the NTSC or PAL clock has no connector
 * and is refused (D8).
 *
 * It follows the core's rules (AGENTS.md): C17, integer arithmetic, no
 * malloc, no clock, no global state. The caller allocates gb_link_t,
 * whose members are private, and owns the two cores.
 */
#ifndef GB_LINK_H
#define GB_LINK_H

#include "gb/gb.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The consoles a cable joins: console 0, the first, and console 1. */
#define GB_LINK_CONSOLES 2u

typedef struct gb_link {
    gb_core_t *console[GB_LINK_CONSOLES];
    /* The bit each console put on its data out line at its last start
     * (SameBoy's frontend: bit_to_send1, bit_to_send2). */
    uint8_t bit[GB_LINK_CONSOLES];
    /* Clocks console 1 has run past console 0 since the session began
     * (libretro.c's delta), negative while console 0 is ahead. */
    int32_t lead;
    /* Clocks each console has been held for in its frame in progress
     * (gb_link_hold()). */
    uint32_t held[GB_LINK_CONSOLES];
} gb_link_t;

/* Joins first, console 0, and second, console 1: both level, and each
 * data line high, as with nothing sent yet (libretro.c:336). The cores
 * stay the caller's, which sets their callbacks (below) and keeps them
 * alive while the link is used. GB_ERR_UNSUPPORTED when either model has
 * no link port, GB_ERR_INVALID_ARGUMENT for a NULL pointer or one core
 * given twice; *link is then not changed. */
gb_status gb_link_init(gb_link_t *link, gb_core_t *first, gb_core_t *second);

/* The cable, called from the two serial callbacks of each core, console
 * being the core that calls: 0 or 1.
 *
 * gb_link_bit_start() from serial_bit_start: keeps bit, 0 or not 0.
 *
 * gb_link_bit_end() from serial_bit_end: returns the other console's bit,
 * 0 or 1, read before that console gets its pulse with the bit kept at
 * the start. The other console takes the pulse only while it waits on
 * the external clock; otherwise it is dropped and the bit read is 0 with
 * its SC bit 7 clear, or 1 while it clocks itself (gb_serial_out(),
 * gb_serial_clock()). */
void gb_link_bit_start(gb_link_t *link, unsigned console, int bit);
int gb_link_bit_end(gb_link_t *link, unsigned console);

/* The session. gb_link_next() is the console that runs next, 0 or 1: the
 * one behind, or console 0 when they are level. gb_link_step() runs one
 * instruction of it (gb_step()) and returns the clocks it ran. A caller
 * that feeds a console its input between two instructions asks
 * gb_link_next() first. */
unsigned gb_link_next(const gb_link_t *link);
uint32_t gb_link_step(gb_link_t *link);

/* A console whose host holds its CPU, as the Super Game Boy library does
 * an SGB2's for its first 106 frames (gb_sgb_holds_cpu(), gb_sgb.h): the
 * host runs no instruction of it, yet its time passes. gb_link_hold()
 * takes the place of gb_link_step() for the console that runs next while
 * it is held, and counts GB_LINK_HELD_CLOCKS for it without running it:
 * SameBoy's GB_run() returns 228 of its ticks, 114 clocks, for a console
 * held so (Core/gb.c:1197-1210). It returns nonzero when those clocks
 * complete a frame of that console, GB_CLOCKS_PER_FRAME held clocks
 * since the last one, which the host counts as it does a frame it runs
 * no core for. */
#define GB_LINK_HELD_CLOCKS 114u
int gb_link_hold(gb_link_t *link);

/* The host has reset console, 0 or 1, or loaded another moment of it:
 * the frame it was held in is gone, so its held clocks start again. The
 * cable's bits and the lead stay, as the other console and the cable do
 * when one of two real consoles is switched off and on. */
void gb_link_restart(gb_link_t *link, unsigned console);

/* The link's save state (docs/research/phase-14.md, D9, "Step 3 as
 * built", "Step 4b as built"): GB_LINK_STATE_SIZE bytes, the same on
 * every target, which a host keeps beside the two cores' (gb_save_state();
 * gb_persist.h's session carries the three). It is a version, the bit
 * each console latched, the session's lead and the clocks each console
 * has been held for in its frame, each number low byte first: without
 * the lead, two consoles up to one step apart would come back level, and
 * without the held clocks a held console's frames would end elsewhere,
 * so the run after a load would not be the run that was never cut. A
 * session's state is taken between two calls of gb_link_step() or
 * gb_link_hold(), with the two cores' at the same moment. Each call
 * returns nonzero on success. A save needs at least that many bytes. A
 * load takes exactly that many and refuses, leaving the link untouched,
 * a state of another version or with a value the link never holds: a bit
 * that is not 0 or 1, a lead past one step, or held clocks that are a
 * frame or more or no whole number of held steps. The link does not know
 * which console has a host or runs a CGB's general transfer, so the
 * bounds are those of the longest step any session takes, a transfer of
 * 2,048 bytes (phase-15.md, "Step 15 as built"): a load takes a lead two
 * DMGs never reach. The two cores stay the ones gb_link_init() joined. */
#define GB_LINK_STATE_SIZE 15u
int gb_link_save_state(const gb_link_t *link, uint8_t *buffer, size_t size);
int gb_link_load_state(gb_link_t *link, const uint8_t *buffer, size_t size);

#ifdef __cplusplus
}
#endif

#endif /* GB_LINK_H */
