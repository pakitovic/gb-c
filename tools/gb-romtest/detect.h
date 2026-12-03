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

typedef enum rt_event {
    RT_EVENT_NONE,
    RT_EVENT_STOP,
    RT_EVENT_HANG
} rt_event;

rt_event rt_opcode_event(uint8_t opcode, int stop_opcode);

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
#define RT_MEMORY_MAX_FAIL 16u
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
 * four declared colours as 0xRRGGBB. Returns 1 on success; returns 0 and
 * writes a message into err if the size is not 160x144, if a pixel has no
 * shade within the tolerance, or if two shades are equally near. */
int rt_reference_to_shades(const uint8_t *rgba, uint32_t width,
                           uint32_t height, const uint32_t palette[4],
                           uint8_t shades[GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT],
                           char *err, size_t errlen);

typedef struct rt_framebuffer_diff {
    unsigned long mismatches;
    unsigned x, y;      /* first mismatching pixel */
    gb_pixel actual;    /* its value in the framebuffer */
    uint8_t expected;   /* its shade in the reference */
} rt_framebuffer_diff;

/* Exact comparison, shade by shade (D1). A pixel the core never wrote
 * holds a value above 3 (main.c fills the buffer with RT_UNWRITTEN_PIXEL
 * first) and can never match. diff may be NULL. */
#define RT_UNWRITTEN_PIXEL ((gb_pixel)0xFFFFu)

rt_verdict rt_framebuffer_verdict(const gb_pixel *actual,
                                  const uint8_t *expected,
                                  rt_framebuffer_diff *diff);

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

#endif /* GB_ROMTEST_DETECT_H */
