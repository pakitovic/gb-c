/*
 * pair.h - two linked consoles in the frontend (docs/research/phase-14.md,
 * D6, D7, D9, "Step 4 as built"; the addendum of D12): a gbf_pair joins
 * two loops (loop.h), each with its own core, host and output module, by
 * the link library (include/gb/gb_link.h). The cores' serial callbacks
 * call the cable, and the session, not either loop, says which console
 * runs its next instruction, so a pair is run with gbf_pair_step() and
 * never with gbf_loop_frame() or gbf_loop_pace().
 *
 * A file and a budget row of its own (AGENTS.md; maintainer's decision,
 * 2026-12-15). C17 under the core's rules, as the loop.
 */
#ifndef GBF_PAIR_H
#define GBF_PAIR_H

#include "loop.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Two loops joined by a cable. Private, as gbf_loop. */
typedef struct gbf_pair {
    gbf_loop *loop[GB_LINK_CONSOLES];
    gb_link_t link;
} gbf_pair;

/* Joins first, console 0, and second, console 1, each with its ROM
 * loaded, by a cable: both level and each data line high
 * (gb_link_init()). The loops stay the host's and must outlive the pair.
 * A loop that rewinds stops doing so and loses its history: a pair has
 * no rewind, as the linked branch of SameBoy's run has none
 * (Cocoa/Document.m; phase-14.md, the addendum of D12, A5). Returns 0,
 * or -1, with nothing changed, for a model the link library does not
 * link (D8). */
int gbf_pair_init(gbf_pair *p, gbf_loop *first, gbf_loop *second);

/* Unplugs the cable: each loop runs alone again, with nothing on its
 * port and its rewind back, empty. */
void gbf_pair_end(gbf_pair *p);

/* The host has reset console, 0 or 1, loaded another ROM or model into
 * it or loaded a state of it, by its loop's own calls: the cable stays
 * plugged, as SameBoy's reset: and loadState: act on their own
 * document's console (A4, A6). Its port stays plugged, its frame and an
 * SGB2's hold start anew (gb_link_restart()), and the player's pause is
 * copied from it to the other console: lifted for the session after a
 * reset, which lifts it, and kept after a state is loaded, which does
 * not, as SameBoy's reset: starts the session again and its loadState:
 * does not. Returns 0,
 * or -1 when its model is now one the library does not link: the host
 * then ends the pair. */
int gbf_pair_restart(gbf_pair *p, unsigned console);

/* The pause and fast forward are the session's (A4): both loops', as
 * gbf_loop_set_paused() and gbf_loop_set_fast_forward() set one's. A
 * pause either loop holds, the menu's of either window among them,
 * holds the pair. */
void gbf_pair_set_paused(gbf_pair *p, uint8_t reason, int on);
void gbf_pair_set_fast_forward(gbf_pair *p, uint8_t speed);

/* The pair's gbf_loop_pace(): runs turns while the first console's
 * queue holds less than its target and it has ended fewer than
 * max_frames frames in this call, as SameBoy paces the master and
 * leaves the slave in turbo behind it (connectLinkCable:; A3). The
 * second console's queue is only capped, as any loop's. Returns the
 * frames the first console ended, and in frames those of each. */
unsigned gbf_pair_pace(gbf_pair *p, unsigned max_frames,
                       unsigned frames[GB_LINK_CONSOLES]);

/* Runs one instruction of the console that is behind (gb_link_next()),
 * after its host's boundary hook, when it has one, as a loop that runs
 * alone calls it. Returns that console, 0 or 1, and sets *frame_ended
 * when the instruction ended one of its frames: its samples were handed
 * over and its hooks called, as gbf_loop_frame() does for a console
 * alone. An SGB2 whose host holds its CPU, its first 106 frames, runs no
 * instruction and calls no boundary hook: its turn counts
 * GB_LINK_HELD_CLOCKS (gb_link_hold(); phase-14.md, "Step 4b as built"),
 * and 616 such turns end one of its frames. */
unsigned gbf_pair_step(gbf_pair *p, int *frame_ended);

/* The link, for a save state (gb_link_save_state()). */
gb_link_t *gbf_pair_link(gbf_pair *p);

/* Loads the state of a session as one (gb_persist_session_open(),
 * gb_persist.h): each console's core state and, for an SGB2, its host's
 * block (NULL and 0 for the others), as gbf_loop_load_state() loads
 * them, and the cable's block. Returns GB_OK, or the first refusal:
 * GB_ERR_BAD_STATE for a cable block the link library refuses. The
 * cable's block is tried first, on a copy, and console 0's state before
 * console 1's, so only console 1's refusal leaves the pair changed, with
 * console 0 loaded; a host that must keep a running session keeps a
 * state to go back to. */
gb_status gbf_pair_load_state(gbf_pair *p,
                              const uint8_t *const state[GB_LINK_CONSOLES],
                              const size_t size[GB_LINK_CONSOLES],
                              const uint8_t *const host[GB_LINK_CONSOLES],
                              const size_t host_size[GB_LINK_CONSOLES],
                              const uint8_t *cable, size_t cable_size);

#ifdef __cplusplus
}
#endif

#endif /* GBF_PAIR_H */
