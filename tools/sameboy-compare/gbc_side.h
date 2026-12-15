/*
 * gbc_side.h - gb-c as one side of tools/sameboy-compare
 * (docs/research/phase-1.md, D5). Strict C17, through include/gb/gb.h only.
 */
#ifndef GBSC_GBC_SIDE_H
#define GBSC_GBC_SIDE_H

#include "audio.h"
#include "compare.h"
#include "model.h"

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

/* Whether gb_init() takes the model. */
int gbsc_gbc_runs_model(rt_model model);

/* The same as model. NULL too for a model the core does not run. */
gbsc_gbc *gbsc_gbc_new_model(rt_model model, const uint8_t *rom,
                             size_t rom_size, const uint8_t *boot_rom,
                             size_t boot_size);
void gbsc_gbc_free(gbsc_gbc *g);

/* At most budget T-cycles may pass without an entry before next() reports
 * GBSC_NEXT_END (the empty core never fetches an opcode). */
void gbsc_gbc_set_budget(gbsc_gbc *g, uint64_t budget);

/* Feeds gb-c the input script (copied) from the next next() on: each input
 * lands at the instruction boundary it names, between two gb_step()
 * calls, through gb_set_joypad() (tools/common/script.h;
 * docs/research/phase-6.md, D7). A script with inputs raises the budget
 * to 600 frames, about SameBoy's side's 10 s, so a CPU sleeping until a
 * later input is not cut off at one frame. */
void gbsc_gbc_set_script(gbsc_gbc *g, const rt_script *script);

/* Hides the GB_LAYER_* layers in layers (gb_set_hidden_layers). */
void gbsc_gbc_hide_layers(gbsc_gbc *g, uint8_t layers);

/* gbsc_side.next: one entry per opcode fetched, at gb-c's instruction
 * callback; CY is gb_clock_count() there. */
int gbsc_gbc_next(void *ctx, gbsc_entry *out);

/* Frame comparison (main.c, frames): runs to the core's next frame
 * boundary (gb_run_frame) and writes its 160x144 shades, 0 (white) to 3
 * (black), or GB_PIXEL_LCD_OFF, into shades. Once frame() is called,
 * next() must not be. */
void gbsc_gbc_frame(gbsc_gbc *g, uint8_t *shades);

/* Two consoles and a cable (link_main.c; docs/research/phase-14.md, D6,
 * D7, D10), as sameboy_side.h's: link() joins a, console 0, and b with
 * the link library (gb/gb_link.h), the cable and the session the player
 * runs, and gives each its framebuffer. It returns 0, or -1 when the
 * library refuses a model. pair_step() runs one instruction of the
 * console the library's session names, fed its input script first, and
 * returns that run's events, GBSC_PAIR_ENTRY with the entry in *out and
 * GBSC_PAIR_FRAME when its frame ended, or -1 when the core ran no
 * clocks; *console is the one that ran. A console made by new_sgb()
 * whose host holds its CPU runs no instruction: the session counts its
 * turn (gb_link_hold(); phase-14.md, "Step 4b as built"), its entries'
 * CY and clock() include the clocks held, as SameBoy's count of its own
 * does, and each frame held is one of its host's. shades() is the
 * picture as it stands, as frame() writes it. Once linked, next() and
 * frame() must not be called. */
int gbsc_gbc_link(gbsc_gbc *a, gbsc_gbc *b);
int gbsc_gbc_pair_step(gbsc_gbc *a, gbsc_gbc *b, unsigned *console,
                       gbsc_entry *out);
void gbsc_gbc_shades(const gbsc_gbc *g, uint8_t *shades);

/* On a CGB model, the picture as it stands as 160x144 15-bit colours, the
 * core's own pixels (gb/gb.h, gb_pixel; docs/research/phase-15.md, D10),
 * as gbsc_sameboy_colours() gives SameBoy's. */
void gbsc_gbc_colours(const gbsc_gbc *g, uint16_t *colours);

/* The comparison of an SGB's composed picture (main.c, picture): the
 * core as model, an SGB, with the Super Game Boy library as its host
 * (gb/gb_sgb.h). NULL for another model, or as gbsc_gbc_new_model(). */
gbsc_gbc *gbsc_gbc_new_sgb(rt_model model, const uint8_t *rom, size_t rom_size,
                           const uint8_t *boot_rom, size_t boot_size);

/* The border the library of a side made by gbsc_gbc_new_sgb() shows now,
 * its own default one until the game sends one (phase-13.md, D37), as
 * GBSC_BORDER_SIZE bytes: the tiles' bit planes, then the map and the
 * palettes, each entry low byte first (gb/gb_sgb.h, gb_sgb_border). */
void gbsc_gbc_border(const gbsc_gbc *g, uint8_t *border);

/* Runs a side made by gbsc_gbc_new_sgb() to its next frame, one the
 * console holds the CPU in or the core's own, and writes the library's
 * 256x224 picture, GB_SGB_WIDTH x GB_SGB_HEIGHT colours. Returns 0, or
 * -1 when no frame ends within the budget, as gbsc_sameboy_picture(). */
int gbsc_gbc_picture(gbsc_gbc *g, uint16_t *colours);

/* On an SGB model, the vblank callbacks frame() has seen so far
 * (compare.h). */
const gbsc_vblanks *gbsc_gbc_vblanks(const gbsc_gbc *g);

/* Audio comparison (main.c, audio): from now on every change the core
 * reports through gb_callbacks.audio is recorded in log, with its clock
 * (docs/research/phase-8.md, D13, D21). NULL stops recording. */
void gbsc_gbc_set_audio(gbsc_gbc *g, gbsc_audio_log *log);

/* PCM for listening (docs/research/phase-8.md, D21; main.c, audio
 * --output): from now on every change the core reports also goes to the
 * output module a (include/gb/gb_audio.h), which the caller set up and
 * advances. */
struct gb_audio;
void gbsc_gbc_set_pcm(gbsc_gbc *g, struct gb_audio *a);

/* gb_clock_count(): T-cycles since power-on with a boot ROM. */
uint64_t gbsc_gbc_clock(const gbsc_gbc *g);

/* The battery-backed .sav through gb.h (docs/research/phase-7.md, D15,
 * D22): gb_battery_size(), gb_save_battery() and gb_load_battery(), with
 * the Unix time the tool passes. save and load return the core's
 * gb_status, 0 on success. */
size_t gbsc_gbc_battery_size(const gbsc_gbc *g);
int gbsc_gbc_save_battery(const gbsc_gbc *g, uint8_t *buffer, size_t size,
                          uint64_t unix_time);
int gbsc_gbc_load_battery(gbsc_gbc *g, const uint8_t *buffer, size_t size,
                          uint64_t unix_time);

#endif /* GBSC_GBC_SIDE_H */
