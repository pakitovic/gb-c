/*
 * sameboy_side.h - SameBoy as one side of tools/sameboy-compare
 * (docs/research/phase-1.md, D5 and "D5 refined for gate criteria 4 and 5").
 *
 * Plain C: callers never include SameBoy's headers. Only sameboy_side.c
 * builds as GNU C, against SameBoy's Core at the pinned commit.
 */
#ifndef GBSC_SAMEBOY_SIDE_H
#define GBSC_SAMEBOY_SIDE_H

#include "audio.h"
#include "colour.h"
#include "compare.h"
#include "model.h"

#include <stddef.h>
#include <stdint.h>

/* The SameBoy commit the side is built from (set by CMake). */
extern const char gbsc_sameboy_commit[];

typedef struct gbsc_sameboy gbsc_sameboy;
typedef struct rt_script rt_script;

/* SameBoy's state at the $0100 handoff, sampled at the execution callback
 * of the opcode there, as every trace entry is. */
typedef struct gbsc_post_boot {
    gbsc_entry cpu; /* cy: T-cycles since power-on, boot ROM included */
    uint8_t ime;
    uint16_t div_counter; /* internal 16-bit DIV counter (GB_INTERNAL) */
    uint8_t io[0x80];     /* $FF00-$FF7F as the CPU would read them */
    uint8_t ie;           /* $FFFF */
    /* A CGB model's palette memories, BGPD's then OBPD's 64 bytes
     * (background_palettes_data, object_palettes_data); unused, and not
     * written to a dump, on any other model (docs/research/phase-15.md,
     * step 4). */
    uint8_t cgb;
    uint8_t bg_palettes[64], obj_palettes[64];
    /* A CGB model's VRAM DMA, which HDMA1-HDMA4 do not read back
     * (hdma_current_src, hdma_current_dest, hdma_steps_left; step 5). */
    uint16_t hdma_src, hdma_dest;
    uint8_t hdma_steps;
    /* With gbsc_sameboy_capture_apu(): every field of SameBoy's APU
     * state, one "APU <field> <hex>" line each, NUL-terminated; empty
     * otherwise (docs/research/phase-8.md, D15). */
    char apu[4096];
} gbsc_post_boot;

/* Called before each entry is recorded, with the entry's index (0 at the
 * handoff) and SameBoy's GB_gameboy_t. For tests that alter SameBoy's state
 * through its own API; the tool itself never sets one. */
typedef void (*gbsc_sameboy_hook)(void *user, uint64_t index, void *gameboy);

/* A DMG-B SameBoy with the given boot ROM and ROM (both copied), at power-on,
 * its MBC3 real-time clock counting emulated clocks (GB_RTC_MODE_ACCURATE),
 * as gb-c's does (docs/research/phase-7.md, D3). NULL if out of memory. */
gbsc_sameboy *gbsc_sameboy_new(const uint8_t *boot_rom, size_t boot_size,
                               const uint8_t *rom, size_t rom_size);

/* Whether SameBoy emulates the model: the DMG-B, the MGB, the three SGBs,
 * as its _NO_SFC models (the Game Boy side alone, as gb-c's core), and
 * the six CGBs (docs/research/phase-15.md, D3). It has no DMG-0 and no DMG-C
 * (docs/research/phase-12.md, D4; phase-13.md, D12). */
int gbsc_sameboy_has_model(rt_model model);

/* The same as model, with that model's boot ROM. NULL too for a model
 * SameBoy does not emulate. */
gbsc_sameboy *gbsc_sameboy_new_model(rt_model model, const uint8_t *boot_rom,
                                     size_t boot_size, const uint8_t *rom,
                                     size_t rom_size);
void gbsc_sameboy_free(gbsc_sameboy *s);

/* For a test of the HuC3 clock: every later SameBoy takes the given host
 * second (0-59) as the second of the minute its clock starts from, at
 * power-on and when a .sav is loaded; -1, the default, keeps time()'s. */
void gbsc_sameboy_set_host_second(int second);

void gbsc_sameboy_set_hook(gbsc_sameboy *s, gbsc_sameboy_hook hook, void *user);

/* At most budget T-cycles may pass without an entry before next() reports
 * GBSC_NEXT_END. The default (10 s of emulated time) covers the boot ROM. */
/* Records every entry from the first opcode at $0000, CY counted from
 * power-on, instead of starting at the $0100 handoff. Call before the
 * first next(). */
void gbsc_sameboy_set_from_power_on(gbsc_sameboy *s);

void gbsc_sameboy_set_budget(gbsc_sameboy *s, uint64_t budget);

/* Feeds SameBoy the input script (copied) from the next next() on: each
 * input lands at the instruction boundary it names, between two GB_run()
 * calls, through GB_set_key_state() (tools/common/script.h;
 * docs/research/phase-6.md, D7). */
void gbsc_sameboy_set_script(gbsc_sameboy *s, const rt_script *script);

/* SameBoy's two debug layer switches (Core/display.h:118-119): its
 * background takes in the window (docs/research/debug-layers.md). */
void gbsc_sameboy_hide_layers(gbsc_sameboy *s, int background, int objects);

/* gbsc_side.next: the first entry is the opcode at the $0100 handoff, after
 * the boot ROM, and CY is counted as if power-on had been at the handoff:
 * 4 at the first entry, as gb-c's core started at $0100 without a boot ROM
 * reports it. */
int gbsc_sameboy_next(void *ctx, gbsc_entry *out);

/* Frame comparison (main.c, frames): runs to SameBoy's next vblank
 * callback, of any kind (a real frame or one pushed with the LCD off), and
 * writes its 160x144 shades, 0 (white) to 3 (black), or 4 where its
 * screen shows the LCD-off colour (GB_PIXEL_LCD_OFF), into shades. The
 * comparison runs the boot ROM from power-on; once frame() is called,
 * next() must not be. Returns 0, or -1 if no frame comes within the
 * budget. */
int gbsc_sameboy_frame(gbsc_sameboy *s, uint8_t *shades);

/* Two consoles and a cable (link_main.c; docs/research/phase-14.md, M10,
 * D7, D10). link() joins a and b with the cable of SameBoy's own frontend
 * for two consoles (libretro/libretro.c:336-359). pair_step() runs one
 * GB_run() of the console that is behind, a when neither is, which is
 * that frontend's rule (libretro.c:1484-1492) with the clocks compared
 * since power-on, where libretro starts its difference anew at each
 * frame; it works the same on two consoles that were never joined, which
 * then run as two consoles with nothing plugged in. *console is the one
 * that ran, 0 for a. Returns the events of that run, GBSC_PAIR_ENTRY with
 * the entry in *out and GBSC_PAIR_FRAME when its vblank callback ran, or
 * -1 on an error. The input scripts are fed as next() feeds them. */
void gbsc_sameboy_link(gbsc_sameboy *a, gbsc_sameboy *b);
int gbsc_sameboy_pair_step(gbsc_sameboy *a, gbsc_sameboy *b, unsigned *console,
                           gbsc_entry *out);

/* The picture as it stands, as frame() writes it. */
void gbsc_sameboy_shades(const gbsc_sameboy *s, uint8_t *shades);

/* On a CGB model, the picture as it stands as GBSC_FRAME_PIXELS 15-bit
 * colours, red in the low bits (colour.h; docs/research/phase-15.md,
 * D10); frame() runs to the next one, and the shades it writes mean
 * nothing there. Returns 0, or -1 if a pixel is not a 15-bit colour
 * widened, which would mean the colour correction was left on. */
int gbsc_sameboy_colours(const gbsc_sameboy *s, uint16_t *colours);

/* The comparison of an SGB's composed picture (main.c, picture;
 * docs/research/phase-13.md, D12): SameBoy's HLE model of model, an SGB,
 * with border, gb-c's default one, in place of its own default border
 * (D20, D37) and no colour correction. NULL for another model or if out
 * of memory. */
gbsc_sameboy *gbsc_sameboy_new_sgb(rt_model model, const uint8_t *boot_rom,
                                   size_t boot_size, const uint8_t *rom,
                                   size_t rom_size, const uint8_t *border);

/* The border SameBoy borrows for rom on model, a DMG-B or a CGB, with its
 * border mode "always" (GB_borrow_sgb_border(), Core/gb.c:276-314, drawn by
 * Core/display.c:277-303), with sgb_boot_rom for the SGB it runs to find
 * it and no colour correction: the 256x224 picture as RGB555 colours, red
 * in the low bits, whose middle 160x144 is the model's own screen.
 * Returns 1 with a border, 0 when SameBoy found none, -1 on an error. */
int gbsc_sameboy_borrowed_border(rt_model model, const uint8_t *sgb_boot_rom,
                                 size_t boot_size, const uint8_t *rom,
                                 size_t rom_size, uint16_t *colours);

/* The screen colours, 0xRRGGBB, SameBoy gives the 32,768 RGB555 colours
 * in its colour correction mode (GB_color_correction_mode_t's number):
 * GB_convert_rgb15() (Core/display.c:355-475) for the picture of a CGB-E,
 * for an AGB-A's, for an SGB's, or for a borrowed border on a DMG-B. */
typedef enum gbsc_colour_of {
    GBSC_COLOUR_CGB,
    GBSC_COLOUR_AGB,
    GBSC_COLOUR_SGB,
    GBSC_COLOUR_BORDER
} gbsc_colour_of;
int gbsc_sameboy_correction(gbsc_colour_of of, unsigned mode, uint32_t *out);

/* Runs a side made by gbsc_sameboy_new_sgb() to its next vblank callback
 * and writes its 256x224 picture as RGB555 colours, red in the low bits.
 * Returns 0, or -1 if no frame comes within the budget. */
int gbsc_sameboy_picture(gbsc_sameboy *s, uint16_t *colours);

/* On an SGB model, the vblank callbacks frame() has seen so far
 * (compare.h). */
const gbsc_vblanks *gbsc_sameboy_vblanks(const gbsc_sameboy *s);

/* The battery-backed .sav (docs/research/phase-7.md, D22), through
 * SameBoy's own GB_save_battery_size(), GB_save_battery_to_buffer() and
 * GB_load_battery_from_buffer() (Core/gb.c:827-1072). Saving writes the
 * host clock, time(NULL), into an RTC footer (gb.c:879); loading advances
 * the RTC from the footer's time to time(NULL). save returns 0, or -1 if
 * SameBoy refuses. */
size_t gbsc_sameboy_battery_size(gbsc_sameboy *s);
int gbsc_sameboy_save_battery(gbsc_sameboy *s, uint8_t *buffer, size_t size);
void gbsc_sameboy_load_battery(gbsc_sameboy *s, const uint8_t *buffer,
                               size_t size);

/* What SameBoy's CPU would read at addr now (GB_safe_read_memory). */
uint8_t gbsc_sameboy_peek(gbsc_sameboy *s, uint16_t addr);

/* SameBoy's WRAM, every bank: byte index of gb->ram (ram_size bytes, 8 KiB
 * on a DMG and 32 KiB on a CGB, Core/gb.c), or $FF past its end. */
uint8_t gbsc_sameboy_wram(const gbsc_sameboy *s, size_t index);
/* Byte index of a CGB model's palette memories, 0-63 BGPD's and 64-127
 * OBPD's (background_palettes_data, object_palettes_data). */
uint8_t gbsc_sameboy_palette(const gbsc_sameboy *s, size_t index);

/* At the handoff, also capture SameBoy's APU state into post_boot.apu,
 * caught up to that point as an APU register read would catch it up
 * (GB_apu_run(gb, true), Core/apu.c). Only for the dump: catching up
 * there changes when SameBoy runs its APU afterwards. */
void gbsc_sameboy_capture_apu(gbsc_sameboy *s);

/* Audio comparison (main.c, audio): from now on, SameBoy renders one
 * sample per APU cycle (GB_set_sample_rate_by_clocks(gb, 4), 8 MHz units),
 * which also makes it catch its APU up at every M-cycle; at each sample
 * the four channels' levels (gb->apu.samples, the values update_sample()
 * last took, held while a DAC is off), NR50, NR51 and the DAC mask
 * (GB_apu_is_DAC_enabled()) are recorded in log as changes, at clock 2 *
 * (samples rendered before this one), the start of the APU cycle the
 * sample ends. Writes to $FF10-$FF3F are recorded too, at the clock of
 * the instruction that made them. Changes SameBoy makes and undoes inside
 * one APU cycle are not seen. */
void gbsc_sameboy_set_audio(gbsc_sameboy *s, gbsc_audio_log *log);

/* PCM for listening (docs/research/phase-8.md, D21; main.c, audio
 * --output): from now on SameBoy renders rate samples per second through
 * its own resampler, with its accurate high-pass filter and no
 * interference (decision 10), and hands each to sample(user, ...). Not
 * with set_audio() on the same side, which renders one sample per APU
 * cycle. */
void gbsc_sameboy_set_pcm(gbsc_sameboy *s, unsigned rate,
                          void (*sample)(void *user, int16_t left,
                                         int16_t right),
                          void *user);

/* T-cycles since power-on: the sum of GB_run() results, halved. */
uint64_t gbsc_sameboy_clock(const gbsc_sameboy *s);

/* The state captured at the handoff. Valid once next() has returned the
 * first entry; NULL before. */
const gbsc_post_boot *gbsc_sameboy_post_boot(const gbsc_sameboy *s);

#endif /* GBSC_SAMEBOY_SIDE_H */
