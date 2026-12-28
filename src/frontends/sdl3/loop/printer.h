/*
 * printer.h - a Game Boy Printer on a console's link port, in the frontend
 * (docs/research/phase-18.md, D2, D3, D6, "Step 3 as built"): joins a loop
 * (loop.h) to the printer library (include/gb/gb_printer.h). The paper goes
 * to the host's callback, 16 rows at a time, as it leaves the printer.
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
 * ROM loaded, and both stay the host's. A loop that rewinds stops doing so
 * and loses its history: no snapshot holds the printer yet. Returns 0, or
 * -1, with nothing changed, for an SGB on the NTSC or PAL clock, which has
 * no port (docs/research/phase-14.md, D8). */
int gbf_printer_plug(gbf_loop *l, gb_printer_t *printer);

/* gbf_loop_pace() for a loop with a printer, whose paper comes out while
 * the port is silent too. */
unsigned gbf_printer_pace(gbf_loop *l, unsigned max_frames);

#ifdef __cplusplus
}
#endif

#endif /* GBF_PRINTER_H */
