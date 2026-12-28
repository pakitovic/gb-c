/*
 * printer.h - a Game Boy Printer on a console's link port, in the frontend
 * (docs/research/phase-18.md, D2, D3, D6, "Step 3 as built", "Step 4 as
 * built"): joins a loop
 * (loop.h) to the printer library (include/gb/gb_printer.h). The paper goes
 * to the host's callback, 16 rows at a time, as it leaves the printer: the
 * loop lets its time pass where each frame ends. From then on the printer is
 * in the loop's snapshots and in its save states (loop.h).
 *
 * The paper is the host's, and going back does not take it in. While the
 * rewind key is held (gbf_loop_set_rewinding()) each frame shown is run
 * again, and paper of it that comes out has come out before.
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

#ifdef __cplusplus
}
#endif

#endif /* GBF_PRINTER_H */
