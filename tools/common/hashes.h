/*
 * hashes.h - the frame and audio hashes of the test benches
 * (docs/research/phase-9.md, D20).
 *
 * Two SHA-256 digests sum up a run, so that two runs of the same ROM with
 * the same boot ROM, budget and input script can be compared with a line
 * of text: gb-romtest --hashes and, from phase 9's fifth step, the SDL3
 * frontend's headless mode print them, and a test compares the lines.
 *
 *   frames  every complete frame the core hands over at VBlank, in order;
 *           each pixel (a gb_pixel, 16 bits) as two bytes, low byte first
 *   audio   every change the core reports through gb_callbacks.audio, in
 *           order; each as its clock in eight bytes, low byte first, then
 *           what (a gb_audio_what) and value in one byte each
 *
 * The bytes are spelt out so the digests do not depend on the host's byte
 * order or on the size of an enum (AGENTS.md, rules 2 and 4).
 *
 * Pure code: no core, no file. Like script.h it does not include gb/gb.h,
 * whose names clash with SameBoy's in tools/sameboy-compare: pixels are
 * taken as uint16_t (gb_pixel's type) and what as a byte.
 */
#ifndef GB_BENCH_HASHES_H
#define GB_BENCH_HASHES_H

#include "sha256.h"

#include <stddef.h>
#include <stdint.h>

typedef struct rt_hashes {
    sha256_ctx frames;
    sha256_ctx audio;
    uint64_t frame_count;
    uint64_t change_count;
} rt_hashes;

/* Size of the text rt_hashes_format() writes, with its NUL: two lines of
 * a label, 64 hex digits and a count of up to 20 digits. */
#define RT_HASHES_TEXT_SIZE 256u

void rt_hashes_init(rt_hashes *h);

/* Adds one complete frame of count pixels. */
void rt_hashes_frame(rt_hashes *h, const uint16_t *pixels, size_t count);

/* Adds one audio change. */
void rt_hashes_audio(rt_hashes *h, uint64_t clock, uint8_t what, uint8_t value);

/* Writes the two lines the benches print, without changing h, so more
 * frames and changes may still be added:
 *
 *   frames-sha256: <64 hex digits> (<n> frames)
 *   audio-sha256: <64 hex digits> (<n> changes)
 *
 * text must hold RT_HASHES_TEXT_SIZE bytes. */
void rt_hashes_format(const rt_hashes *h, char text[RT_HASHES_TEXT_SIZE]);

/* Prints the two lines on stdout, each with prefix before it: "state-"
 * for what followed a state, "console-1-" and "console-2-" for each of
 * two linked consoles (docs/research/phase-14.md, "Step 4 as built"). */
void rt_hashes_print(const rt_hashes *h, const char *prefix);

#endif /* GB_BENCH_HASHES_H */
