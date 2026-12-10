/*
 * docboy_side.h - docboy as one side of tools/docboy-compare.
 *
 * A C interface over docboy's C++ core, so main.c stays C17 and shares
 * sameboy-compare's trace entries and comparator (compare.h).
 *
 * An entry is taken at the same point as SameBoy's execution callback and
 * gb-c's instruction callback: once the opcode fetch M-cycle has ended,
 * with CY the T-cycles completed then (docs/research/phase-1.md, D5). See
 * docboy_side.cpp for how that point is found in docboy.
 */
#ifndef GBDC_DOCBOY_SIDE_H
#define GBDC_DOCBOY_SIDE_H

#include "compare.h"
#include "script.h"

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

extern const char gbdc_docboy_commit[];

typedef struct gbdc_docboy gbdc_docboy;

/* Powers on a DMG with the boot ROM and the cartridge ROM read from these
 * files. Returns NULL, after printing why, if docboy rejects them. */
gbdc_docboy *gbdc_docboy_new(const char *boot_rom_path, const char *rom_path);
void gbdc_docboy_free(gbdc_docboy *d);

/* Records the boot ROM's entries too, CY counted from power-on. By default
 * the first entry is the fetch at $0100 and CY counts from its start, as
 * sameboy-compare does. */
void gbdc_docboy_set_from_power_on(gbdc_docboy *d);

/* T-cycles allowed between two entries (or two frames) before the side
 * reports GBSC_NEXT_END. */
void gbdc_docboy_set_budget(gbdc_docboy *d, uint64_t budget);

/* Feeds docboy the input script (copied), clock inputs only
 * (tools/common/script.h). An input lands when the first opcode fetch at
 * or after its time is issued, through Core::set_key(): docboy fetches in
 * the last M-cycle of the instruction before, so that is one M-cycle after
 * gb-c's instruction boundary. While docboy is halted or stopped, inputs
 * land at every M-cycle. */
void gbdc_docboy_set_script(gbdc_docboy *d, const rt_script *script);

/* gbsc_side.next. */
int gbdc_docboy_next(void *ctx, gbsc_entry *out);

/* Runs to the next frame boundary, gb_run_frame()'s: the PPU entering
 * VBlank, or GB_CLOCKS_PER_FRAME T-cycles while the LCD is off. Writes
 * 160x144 shades (0 white to 3 black). Returns 0, or -1 if the budget ran
 * out. */
int gbdc_docboy_frame(gbdc_docboy *d, uint8_t *shades);

#ifdef __cplusplus
}
#endif

#endif /* GBDC_DOCBOY_SIDE_H */
