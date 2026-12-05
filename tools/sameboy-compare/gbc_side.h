/*
 * gbc_side.h - gb-c as one side of tools/sameboy-compare
 * (docs/research/phase-1.md, D5). Strict C17, through include/gb/gb.h only.
 */
#ifndef GBSC_GBC_SIDE_H
#define GBSC_GBC_SIDE_H

#include "compare.h"

#include <stddef.h>
#include <stdint.h>

typedef struct gbsc_gbc gbsc_gbc;
typedef struct rt_script rt_script;

/* A DMG-B gb-c core with the given ROM (copied). Without a boot ROM
 * (boot_rom NULL) it starts at $0100 in the post-boot state the core
 * produces itself; with one, at $0000 at power-on (gb.h, gb_reset). NULL
 * if out of memory or if the core refuses either ROM. */
gbsc_gbc *gbsc_gbc_new(const uint8_t *rom, size_t rom_size,
                       const uint8_t *boot_rom, size_t boot_size);
void gbsc_gbc_free(gbsc_gbc *g);

/* At most budget T-cycles may pass without an entry before next() reports
 * GBSC_NEXT_END (the empty core never fetches an opcode). */
void gbsc_gbc_set_budget(gbsc_gbc *g, uint64_t budget);

/* Feeds gb-c the input script (copied) from the next next() on: each input
 * lands at the instruction boundary it names, between two gb_step()
 * calls, through gb_set_joypad() (tools/gb-romtest/script.h;
 * docs/research/phase-6.md, D7). A script with inputs raises the budget
 * to 600 frames, about SameBoy's side's 10 s, so a CPU sleeping until a
 * later input is not cut off at one frame. */
void gbsc_gbc_set_script(gbsc_gbc *g, const rt_script *script);

/* gbsc_side.next: one entry per opcode fetched, at gb-c's instruction
 * callback; CY is gb_clock_count() there. */
int gbsc_gbc_next(void *ctx, gbsc_entry *out);

/* Frame comparison (main.c, frames): runs to the core's next frame
 * boundary (gb_run_frame) and writes its 160x144 shades, 0 (white) to 3
 * (black), into shades. Once frame() is called, next() must not be. */
void gbsc_gbc_frame(gbsc_gbc *g, uint8_t *shades);

#endif /* GBSC_GBC_SIDE_H */
