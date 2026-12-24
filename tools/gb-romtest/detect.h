/*
 * detect.h - verdict detectors and stop conditions of gb-romtest
 * (docs/research/phase-1.md, D1 and D2).
 *
 * Everything here is a pure function of its inputs: no file, no core. The
 * unit tests (tests/romtest/test_detect.c) feed each detector synthetic
 * inputs that must yield pass and inputs that must yield fail; main.c
 * feeds them what the core produced.
 *
 * Stopping and judging are separate (D2): a stop condition says that the
 * test has finished, a detector judges the result at that point, once.
 */
#ifndef GB_ROMTEST_DETECT_H
#define GB_ROMTEST_DETECT_H

#include <stddef.h>
#include <stdint.h>

#include "gb/gb.h"

/* Verdicts (D2). */
typedef enum rt_verdict {
    RT_PASS,
    RT_FAIL,
    RT_TIMEOUT,
    RT_HANG,
    RT_SKIPPED
} rt_verdict;

const char *rt_verdict_name(rt_verdict v);

/* Returns 1 and stores the verdict named name in *out, or returns 0. */
int rt_verdict_parse(const char *name, rt_verdict *out);

/* --- Illegal opcodes (hang) ----------------------------------------------
 * The eleven opcodes that lock up the SM83 (Pan Docs, "CPU Instruction
 * Set": $D3 $DB $DD $E3 $E4 $EB $EC $ED $F4 $FC $FD). Seen through the
 * instruction callback, they end the run with the verdict hang. */
int rt_is_illegal_opcode(uint8_t opcode);

/* --- LD B,B (Mooneye's "done" signal) -------------------------------------
 * Mooneye, SameSuite, AGE, dmg-acid2 and Mealybug execute LD B,B ($40), a
 * no-op, when the test has finished: a software breakpoint for emulators
 * (Mooneye test suite README, "Pass/fail reporting"). */
#define RT_OPCODE_LD_B_B 0x40u

/* --- $ED (Mooneye's 2016 "done" signal) -----------------------------------
 * wilbertpol's fork of the Mooneye suite predates LD B,B: its tests end by
 * fetching the illegal opcode $ED (c-sp game-boy-test-roms v7.0,
 * mooneye-test-suite-wilbertpol/game-boy-test-roms-howto.md, "Exit
 * Condition"; mooneye-gb commit 8a7f68b3, tests/common/common.s:51). With
 * that stop signal, $ED ends the test instead of hanging the run. */
#define RT_OPCODE_ED 0xEDu

/* --- What a fetched opcode means for the run --------------------------------
 * stop_opcode is the opcode that ends the test (RT_OPCODE_LD_B_B or
 * RT_OPCODE_ED), or RT_NO_STOP_OPCODE when the test stops another way. The
 * stop opcode is checked first, so $ED can be a stop signal; any other
 * illegal opcode hangs the run. */
#define RT_NO_STOP_OPCODE (-1)

typedef enum rt_event { RT_EVENT_NONE, RT_EVENT_STOP, RT_EVENT_HANG } rt_event;

rt_event rt_opcode_event(uint8_t opcode, int stop_opcode);

/* --- Frames drawn after the stop opcode -------------------------------------
 * A test may fetch its stop opcode before the frame that shows its result
 * is complete: wilbertpol's manual-only/sprite_priority turns the LCD on
 * and fetches $ED at once. On hardware $ED locks the CPU (Pan Docs, "CPU
 * Instruction Set") and the PPU draws on, so the picture stays to be
 * seen; the run follows it for a number of whole frames, counted at the
 * VBlanks after the opcode, and stops at the last of them
 * (--frames-after-stop). With no frames asked for, the opcode itself ends
 * the run. */
typedef struct rt_after_stop {
    unsigned long frames; /* VBlanks still to come once the opcode is seen */
    int seen;
} rt_after_stop;

void rt_after_stop_init(rt_after_stop *a, unsigned long frames);
/* The stop opcode was fetched. Returns 1 when the run ends now. */
int rt_after_stop_signal(rt_after_stop *a);
/* A frame ended. Returns 1 when the run ends now. */
int rt_after_stop_vblank(rt_after_stop *a);

/* --- serial ---------------------------------------------------------------
 * Blargg's serial tests print their text output over the serial port too.
 * Their shell ends it with "Passed" (tests_passed in common/testing.s) or
 * with "Failed" / "Failed #n" (exit in common/runtime.s). The first of the
 * two words ends the test (stop condition serial). */
#define RT_SERIAL_CAPACITY 16384u

typedef struct rt_serial {
    char text[RT_SERIAL_CAPACITY + 1u]; /* always NUL-terminated */
    size_t len;
    unsigned long dropped; /* bytes beyond the capacity, not kept */
    int finished;          /* "Passed" or "Failed" has been received */
} rt_serial;

void rt_serial_init(rt_serial *s);
void rt_serial_push(rt_serial *s, uint8_t byte);

/* pass if the text contains "Passed" and not "Failed"; fail otherwise. */
rt_verdict rt_serial_verdict(const rt_serial *s);

/* --- mooneye-registers ------------------------------------------------------
 * At LD B,B, a passing Mooneye test holds the Fibonacci numbers 3, 5, 8,
 * 13, 21, 34 in B, C, D, E, H, L; a failing one holds $42 in each (Mooneye
 * test suite README). Anything but the pass pattern is a fail. */
rt_verdict rt_mooneye_verdict(const gb_cpu_regs *regs);

/* --- memory-byte ------------------------------------------------------------
 * A result byte in memory, with optional "running" and "fail" values and an
 * optional signature that must be present before the byte is trusted (D1;
 * Blargg, mem_timing-2/readme.txt, "Output to memory": $A001-$A003 hold
 * $DE $B0 $61, $A000 holds $80 while running and the result code after). */
#define RT_MEMORY_MAX_FAIL      16u
#define RT_MEMORY_MAX_SIGNATURE 16u

typedef struct rt_memory_spec {
    uint16_t address;
    uint8_t pass;
    int has_running;
    uint8_t running;
    size_t fail_count; /* 0: any value but pass and running is a fail */
    uint8_t fail[RT_MEMORY_MAX_FAIL];
    size_t signature_len; /* 0: no signature */
    uint16_t signature_address;
    uint8_t signature[RT_MEMORY_MAX_SIGNATURE];
} rt_memory_spec;

/* Reads one byte as the CPU would see it, without side effects. main.c
 * passes gb_peek(); the unit tests pass a flat array. */
typedef uint8_t (*rt_read_fn)(const void *memory, uint16_t addr);

/* Stop condition memory-result: the signature is present and the result
 * byte announces completion, i.e. it holds the pass value or a declared
 * fail value, or, with no fail values declared, anything but running. The
 * test declares it has finished, whatever its outcome. */
int rt_memory_finished(const rt_memory_spec *spec, rt_read_fn read,
                       const void *memory);

/* pass only if the signature is present and the byte holds the pass value. */
rt_verdict rt_memory_verdict(const rt_memory_spec *spec, rt_read_fn read,
                             const void *memory);

/* --- framebuffer ------------------------------------------------------------
 * References are RGB images; each suite declares the four colours of its
 * references, shade 0 to 3 (D1). Every reference pixel is mapped to the
 * declared shade with the nearest greyscale value, which must be at most
 * RT_GREY_TOLERANCE away; anything else is a configuration error. The
 * greyscale value is Pillow's convert("L"), ITU-R 601-2 luma in 16-bit
 * fixed point, the conversion GBEmulatorShootout compares in. */
#define RT_GREY_TOLERANCE 50u

/* Pillow's L = (R * 19595 + G * 38470 + B * 7471 + 0x8000) >> 16. */
uint8_t rt_grey(uint8_t r, uint8_t g, uint8_t b);

/* Maps a width x height RGBA reference to shade indices. palette holds the
 * four declared colours as 0xRRGGBB. The reference is 160x144 or a whole
 * multiple of it on both axes, a screenshot an emulator saved at 2x, as
 * the pictures of nitro2k01's READMEs (tests/roms/nitro2k01.cmake): each
 * screen pixel is then a block whose pixels all map to one shade. Returns
 * 1 on success; returns 0 and writes a message into err if the size is
 * neither, if a pixel has no shade within the tolerance, if two shades
 * are equally near, or if a block holds more than one shade. */
int rt_reference_to_shades(const uint8_t *rgba, uint32_t width, uint32_t height,
                           const uint32_t palette[4],
                           uint8_t shades[GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT],
                           char *err, size_t errlen);

typedef struct rt_framebuffer_diff {
    unsigned long mismatches;
    unsigned x, y;    /* first mismatching pixel */
    gb_pixel actual;  /* its value in the framebuffer */
    uint8_t expected; /* its shade in the reference */
} rt_framebuffer_diff;

/* Exact comparison, shade by shade (D1). GB_PIXEL_LCD_OFF is judged as
 * shade 0, the white of every declared palette, as SameBoy's grey palette
 * repeats white in its LCD-off entry (docs/research/phase-9.md, D29). A
 * pixel the core never wrote holds a value above 4 (main.c fills the
 * buffer with RT_UNWRITTEN_PIXEL first) and can never match. diff may be
 * NULL. */
#define RT_UNWRITTEN_PIXEL ((gb_pixel)0xFFFFu)

rt_verdict rt_framebuffer_verdict(const gb_pixel *actual,
                                  const uint8_t *expected,
                                  rt_framebuffer_diff *diff);

/* --- framebuffer, in colours (docs/research/phase-15.md, D10) --------------
 * A CGB's pixel is a 15-bit colour, 5 bits a channel, red in the low bits
 * (gb/gb.h, gb_pixel), and its references are RGB pictures of them, so a
 * suite declares the rule that widened each channel to 8 bits instead of
 * four shades. The rule is undone and the comparison is exact, colour by
 * colour: no nearest match and no tolerance, since a level of one channel
 * is a different palette entry.
 *
 * RT_COLOURS_REPLICATE: each channel is (X << 3) | (X >> 2), its top bits
 * repeated in the low ones. It is the rule cgb-acid2 and Mealybug state
 * for their pictures (cgb-acid2 README.md; mealybug-tearoom-tests
 * README.md, "Usage") and c-sp's collection for its own (c-sp
 * game-boy-test-roms v7.0, game-boy-test-roms-howto.md of blargg,
 * age-test-roms, cgb-acid-hell, mealybug-tearoom-tests and
 * mooneye-test-suite-wilbertpol), and SameBoy's with its colour correction
 * disabled (scale_channel(), Core/display.c:334-337). The colours those
 * how-tos list for a DMG cartridge on a CGB (#0063C6, #7BFF31, #943939,
 * #FF8484 beside black and white) are 15-bit colours widened this way, so
 * compatibility mode needs no rule of its own.
 *
 * "gambatte" is the formula of Gambatte's own pictures, *_cgb04c.png
 * (gambatte-core d819bad196, test/testrunner.cpp:313, the table its colour
 * conversion reads; phase-15.md, D21), which mixes the channels as the CGB's
 * screen does: for the levels r, g and b, red is (13r + 2g + b) / 2, green (3g
 * + b) * 2 and blue (3r + 2g + 11b) / 2, rounded down. No two of the 32,768
 * colours share a result, so it is undone exactly. */
typedef enum rt_colour_rule {
    RT_COLOURS_NONE = 0, /* not a rule: an unknown name */
    RT_COLOURS_REPLICATE,
    RT_COLOURS_GAMBATTE
} rt_colour_rule;

/* The names --colours takes, for a usage line. */
#define RT_COLOUR_RULE_NAMES "replicate, gambatte"

/* The rule a name stands for, or RT_COLOURS_NONE. */
rt_colour_rule rt_colour_rule_parse(const char *name);

/* Maps a width x height RGBA reference to 15-bit colours through rule.
 * The reference is 160x144 or a whole multiple of it on both axes, as for
 * rt_reference_to_shades(), each block then holding one colour. Returns 1
 * on success; returns 0 and writes a message into err if the size is
 * neither, if a pixel is not a colour the rule gives, or if a
 * block holds more than one colour. */
int rt_reference_to_colours(
    const uint8_t *rgba, uint32_t width, uint32_t height, rt_colour_rule rule,
    uint16_t colours[GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT], char *err,
    size_t errlen);

typedef struct rt_colours_diff {
    unsigned long mismatches;
    unsigned x, y;     /* first mismatching pixel */
    gb_pixel actual;   /* its value in the framebuffer */
    uint16_t expected; /* its colour in the reference */
} rt_colours_diff;

/* Exact comparison, colour by colour. A pixel the core never wrote
 * (RT_UNWRITTEN_PIXEL) has bit 15 set, which no colour has, and can never
 * match. diff may be NULL. */
rt_verdict rt_colours_verdict(const gb_pixel *actual, const uint16_t *expected,
                              rt_colours_diff *diff);

/* --- Last complete frame (docs/research/phase-4.md, D3) --------------------
 * The core writes pixels into the buffer it was lent as the PPU produces
 * them, so the buffer holds a complete frame only at the vblank callback
 * (include/gb/gb.h). A test usually stops mid-frame (Mooneye's LD B,B comes
 * after its wait_vblank), when the LCD still shows the last frame, so that
 * is the frame judged. gb-romtest lends one buffer and keeps the other: at
 * each VBlank the frame just drawn is kept and the other buffer, cleared to
 * RT_UNWRITTEN_PIXEL, is lent for the next one. Before the first VBlank the
 * frame kept holds only unwritten pixels, so it can never pass. */
typedef struct rt_frames {
    gb_pixel buffers[2][GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT];
    unsigned drawing; /* index of the buffer lent to the core */
} rt_frames;

/* Both buffers unwritten; the first one is lent. */
void rt_frames_init(rt_frames *f);

/* The buffer the core is drawing into. */
gb_pixel *rt_frames_drawing(rt_frames *f);

/* Called at VBlank: keeps the frame just drawn and returns the buffer to
 * lend for the next frame, cleared to RT_UNWRITTEN_PIXEL. */
gb_pixel *rt_frames_vblank(rt_frames *f);

/* The last complete frame: the one judged. */
const gb_pixel *rt_frames_complete(const rt_frames *f);

/* --- outaudio (Gambatte's audio tests) --------------------------------------
 * A Gambatte test named *_outaudio0 passes if the sound output stays
 * constant over the last frame of its run, *_outaudio1 if it changes
 * (gambatte-core d819bad196, test/testrunner.cpp, evaluateStrTestResults():
 * every 2 MiHz sample of that frame equal to the first, or not). gb-c
 * judges the core's own mix, with no filter, as Gambatte's raw samples are
 * (docs/research/phase-8.md, D21): the changes the core reports through
 * gb_callbacks.audio (D13) are folded into one stereo pair, SameBoy's DMG
 * mix (Core/apu.c, update_sample_internal()): a channel routed to a side by
 * NR51 adds (15 - 2 * level) * (side volume + 1) there while its DAC is
 * on, nothing while it is off (Pan Docs, "Audio Details", "DAC" and
 * "Mixer"). Changes at the same clock are settled together, so two that
 * cancel out leave the output constant, as a 2 MiHz sample would. */
typedef struct rt_outaudio {
    uint8_t values[GB_AUDIO_WHAT_COUNT]; /* 0 until reported (gb.h) */
    uint64_t window_start;               /* the judged frame starts here */
    uint64_t window_end;                 /* and ends here, excluded */
    uint64_t clock;                      /* clock of the unsettled changes */
    int unsettled; /* values changed at clock, not compared yet */
    int has_start; /* start_left and start_right hold the window's first */
    int32_t start_left, start_right;
    int changed; /* the mix changed inside the window */
} rt_outaudio;

/* The stereo mix of the values, gb_audio_what-indexed. */
void rt_audio_mix(const uint8_t values[GB_AUDIO_WHAT_COUNT], int32_t *left,
                  int32_t *right);

/* Judges the window [window_start, window_end) (clock counts). The mix at
 * window_start, after the changes at that clock, is the window's first
 * sample, as in Gambatte's frame of 35,112 samples; a change after
 * window_end - 1 is not judged, though the run goes on to the next
 * VBlank. */
void rt_outaudio_init(rt_outaudio *a, uint64_t window_start,
                      uint64_t window_end);

/* One change, as gb_callbacks.audio reports it, in clock order. */
void rt_outaudio_change(rt_outaudio *a, uint64_t clock, gb_audio_what what,
                        uint8_t value);

/* pass if the output changed inside the window and sound is 1, or stayed
 * constant and sound is 0; fail otherwise. */
rt_verdict rt_outaudio_verdict(rt_outaudio *a, int sound);

/* --- Gambatte's hexadecimal result ---------------------------------------- */

/* A Gambatte test named *_out<hex> passes if its screen starts with those
 * digits, drawn in Gambatte's 8x8 font from the top-left corner, one tile
 * per digit (testrunner.cpp, tileFromChar(), frameBufferMatchesOut()). A
 * font pixel is white or black, compared through the mask $F8F8F8. On a
 * console that draws shades Gambatte's DMG palette (shade n as (3 - n) * 85
 * grey) lets only 0 and 3 match; with `colours` set, on a CGB, the font is
 * $0000 on $7FFF, which its colour formula (gbcToRgb32()) takes to 0 and
 * $F8F8F8. That is stricter than the runner, whose mask also takes the few
 * colours a level from black. Judged on the last complete frame.
 * Returns RT_PASS or RT_FAIL; digits holds 1 to RT_HEX_MAX_DIGITS
 * characters 0-9, A-F. */
#define RT_HEX_MAX_DIGITS 20u /* a tile row of the screen */

int rt_hex_digits_valid(const char *digits);

rt_verdict rt_hex_verdict(const gb_pixel *frame, const char *digits,
                          int colours);

/* --- battery-ram -----------------------------------------------------------
 * AntonioND's gbc-hw-tests write what they measure to the cartridge's
 * battery RAM, from $A000 of bank 0 on, and never say that they have
 * ended; their repository holds that RAM as read back from the cartridge
 * after a run on a real console (docs/research/phase-16.md, D6). The dump
 * is compared byte by byte over its own length: what the RAM holds after
 * it was not dumped. A dump of the whole chip also holds what earlier runs
 * left there, so a test may say how many of its bytes the ROM writes. */
typedef struct rt_battery_diff {
    unsigned long mismatches;
    size_t offset;    /* first mismatching byte */
    int actual;       /* its value in the RAM, -1 past the RAM's end */
    uint8_t expected; /* its value in the dump */
} rt_battery_diff;

/* pass if the first dump_len bytes of the RAM are the dump's. A RAM
 * shorter than the dump fails, each byte it lacks a mismatch, and so does
 * an empty dump, which checks nothing. diff may be NULL. */
rt_verdict rt_battery_verdict(const uint8_t *ram, size_t ram_len,
                              const uint8_t *dump, size_t dump_len,
                              rt_battery_diff *diff);

#endif /* GB_ROMTEST_DETECT_H */
