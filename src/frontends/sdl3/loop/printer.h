/*
 * printer.h - a Game Boy Printer on a console's link port, in the frontend
 * (docs/research/phase-18.md, D2, D3, D6, "Step 3 as built", "Step 4 as
 * built"): joins a loop
 * (loop.h) to the printer library (include/gb/gb_printer.h). The paper goes
 * to the host's callback, 16 rows at a time, as it leaves the printer: the
 * loop lets its time pass where each frame ends. From then on the printer is
 * in the loop's snapshots and in its save states (loop.h).
 *
 * The paper is the host's (paper.h), and the loop does not take it in when it
 * goes back. While the rewind key is held (gbf_loop_set_rewinding()) each frame
 * shown is run again, and paper of it that comes out has come out before.
 *
 * C17 under the core's rules, as the loop.
 */
#ifndef GBF_PRINTER_H
#define GBF_PRINTER_H

#include "loop.h"

#include "gb/gb_printer.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Plugs printer, switched on by gb_printer_init(), into l's port. l has its
 * ROM loaded, and both stay the host's. The rewind's history is lost: none of
 * its frames holds the printer. Returns 0, or
 * -1, with nothing changed, for an SGB on the NTSC or PAL clock, which has
 * no port (docs/research/phase-14.md, D8). */
int gbf_printer_plug(gbf_loop *l, gb_printer_t *printer);

/* Unplugs it: the port is empty and the rewind's history is lost again.
 * Nothing for a loop with no printer. */
void gbf_printer_unplug(gbf_loop *l);

/* After l loaded a ROM: 0, or -1 with the printer unplugged when the model
 * l now runs has no port. */
int gbf_printer_restarted(gbf_loop *l);

/* gbf_loop_load_state(), but for a state saved with a printer that l has
 * not, or without the one it has: the console's part is loaded as if its
 * cable had been pulled out, or put in, at that moment, and the printer on
 * the port, if any, stays as it is. A printer's part that no printer would
 * load is refused all the same. */
gb_status gbf_printer_load_state(gbf_loop *l, const uint8_t *state, size_t size,
                                 const uint8_t *host, size_t host_size);

/* The clocks of a turn of the motor with the player's fast printing, a
 * sixteenth of a real one's: a page takes a second. It is not less, so that
 * a game that asks a few times a second still sees the printer busy. */
#define GBF_PRINTER_FAST_TURN (GB_PRINTER_TURN / 16u)

#ifdef __cplusplus
}
#endif

#endif /* GBF_PRINTER_H */
