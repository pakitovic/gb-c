/*
 * hub.h - one to four consoles on a Four Player Adapter in the frontend
 * (docs/research/phase-17.md, D3, D8, "Step 4 as built"): a gbf_hub joins
 * up to four loops (loop.h), each with its own core, host and output
 * module, by the adapter's library (include/gb/gb_dmg07.h). As in a pair
 * (pair.h), the session says which console runs its next instruction, so a
 * hub is run with gbf_hub_pace() or gbf_hub_step() and never with
 * gbf_loop_frame() or gbf_loop_pace().
 *
 * What the player does to a session is in the same dossier, "Addendum: the
 * SDL3 player with the adapter", B2, B4 and B5. A budget row of its own
 * (B8; maintainer's decision, 2026-12-27).
 *
 * C17 under the core's rules, as the loop.
 */
#ifndef GBF_HUB_H
#define GBF_HUB_H

#include "loop.h"

#include "gb/gb_dmg07.h"

#ifdef __cplusplus
extern "C" {
#endif

/* The loops on the adapter's ports. Private, as gbf_loop. */
typedef struct gbf_hub {
    gbf_loop *loop[GB_DMG07_PORTS]; /* NULL: an empty port */
    gb_dmg07_t adapter;
} gbf_hub;

/* Plugs each loop, with its ROM loaded, into its port, all at the moment
 * the adapter is switched on; NULL leaves a port empty. The loops stay the
 * host's and must outlive the hub, and one that rewinds stops doing so and
 * loses its history, as in a pair. The player's pause and the fast forward of
 * the first loop become the session's. Returns 0, or -1, with no loop and no
 * hub changed, for a model with no link port. */
int gbf_hub_init(gbf_hub *h, gbf_loop *const loop[GB_DMG07_PORTS]);

/* Plugs l, with its ROM loaded, into port of a running session, or empties
 * the port with NULL (B2). The console joins at the moment the others are
 * at, with the player's pause and the fast forward of the session, and the
 * adapter runs on, but on port 0, whose console switches it on afresh
 * (gb_dmg07_plug()). One that leaves runs alone again, with its rewind back,
 * empty. Returns 0, or -1, with nothing changed, for a model with no link port,
 * a loop that is on another port or a port past the last. */
int gbf_hub_plug(gbf_hub *h, unsigned port, gbf_loop *l);

/* The host has reset every console, or loaded another ROM or model into
 * them all, by their loops' own calls: the adapter starts afresh with
 * them, and so do their frames and an SGB2's hold (B5: a reset is the
 * whole session's). Returns 0, or -1 when a model now has no link port:
 * the host then ends the hub. */
int gbf_hub_restart(gbf_hub *h);

/* Empties every port. */
void gbf_hub_end(gbf_hub *h);

/* The pause and the fast forward are the session's (B4), as a pair's
 * (gbf_pair_set_paused()): a pause any loop holds holds them all.
 * The menu's and the dialog's may be set on the loop that opened them
 * alone: no other takes them, not at a plug nor at a restart. */
void gbf_hub_set_paused(gbf_hub *h, uint8_t reason, int on);
void gbf_hub_set_fast_forward(gbf_hub *h, uint8_t speed);

/* The hub's gbf_loop_pace(): runs turns while the queue of the console on
 * port active, the one heard, holds less than its target and it has ended
 * fewer than max_frames frames in this call (B4). The others' queues are
 * only capped. Returns the frames it ended, 0 for an empty port or none, and in
 * frames those of each. */
unsigned gbf_hub_pace(gbf_hub *h, unsigned active, unsigned max_frames,
                      unsigned frames[GB_DMG07_PORTS]);

/* Runs the turn of the console that runs next (gb_dmg07_next()): one
 * instruction, after its host's boundary hook, or GB_DMG07_HELD_CLOCKS of
 * an SGB2 whose host holds its CPU (gb_dmg07_hold()). Returns its port,
 * and sets *frame_ended when one of its frames ended, as
 * gbf_pair_step(). At least one port must have a console. */
unsigned gbf_hub_step(gbf_hub *h, int *frame_ended);

/* The adapter, for a save state (gb_dmg07_save_state()). */
const gb_dmg07_t *gbf_hub_adapter(const gbf_hub *h);

/* Loads the state of a session as one (gb_persist_session_open(),
 * gb_persist.h): each console's core state and, for an SGB2, its host's
 * block, as gbf_loop_load_state() loads them, and the adapter's block. An
 * empty port's are not read. Returns GB_OK, or the first refusal:
 * GB_ERR_BAD_STATE for a block the library refuses. The adapter's block is
 * tried first, on a copy, and then the consoles in the order of the
 * ports, so a later console's refusal leaves those before it loaded; a
 * host that must keep a running session keeps a state to go back to. */
gb_status gbf_hub_load_state(gbf_hub *h,
                             const uint8_t *const state[GB_DMG07_PORTS],
                             const size_t size[GB_DMG07_PORTS],
                             const uint8_t *const host[GB_DMG07_PORTS],
                             const size_t host_size[GB_DMG07_PORTS],
                             const uint8_t *block, size_t block_size);

#ifdef __cplusplus
}
#endif

#endif /* GBF_HUB_H */
