/*
 * gb-romtest: runs one test ROM on the core it is linked with and prints
 * the verdict (docs/research/phase-1.md, D1-D4).
 *
 *   gb-romtest --rom FILE [--rom-sha256 HEX] [--boot-rom FILE]
 *              [--model dmg-0|dmg-a|dmg-b|dmg-c|mgb|mgl|sgb|sgb-ntsc|sgb-pal
 *                       |sgb2|cgb-0|cgb-a|cgb-b|cgb-c|cgb-d|cgb-e|agb-a]
 *              --budget-frames N
 *              --detector serial|mooneye-registers|memory-byte|framebuffer
 *                         |outaudio|gambatte-hex|battery-ram
 *              --stop serial|ld-b-b|ed|memory-result|frame
 *              [--frames-after-stop N]
 *              [--memory-address ADDR --memory-pass V [--memory-running V]
 *               [--memory-fail V,V...] [--memory-signature ADDR=V,V...]]
 *              [--reference PNG (--palette RRGGBB,RRGGBB,RRGGBB,RRGGBB
 *                                | --colours replicate)]
 *              [--sound 0|1] [--hex DIGITS]
 *              [--battery DUMP [--battery-bytes N]]
 *              [--input WHEN:BUTTON:press|release]...
 *              [--expect pass|fail|timeout|hang|skipped] [--hashes]
 *              [--state-every N [--scramble V,V...]] [--state-sha256]
 *              [--rom2 FILE [the second console's options]]
 *
 * --rom2 names the ROM of a second console (docs/research/phase-14.md,
 * D10). The options that describe a console and come after it are the
 * second console's: --rom-sha256, --boot-rom, --model, --detector, --stop,
 * --frames-after-stop, the --memory-* ones, --reference, --palette,
 * --colours, --sound, --hex, --battery, --battery-bytes and --input. It
 * declares its own detector and stop condition, as the first does.
 * --budget-frames and --expect are the run's, wherever they stand, as
 * --hashes, --state-every, --scramble and --state-sha256 are. Each console
 * is judged as it would be alone and prints its own verdict; the run's verdict
 * is pass when both pass, and otherwise the first console's if it is not pass,
 * else the second's. The two consoles are joined by the link library, its cable
 * and its session (gb/gb_link.h; D6, D7): the console that is behind runs
 * one instruction. A console is judged where its own run ends and stays
 * plugged in, running on, until the other's ends too, as a console left
 * switched on does; the consoles print in the order they end. Two
 * models the library does not link are an error (D8).
 *
 * With two consoles (phase-14.md, D9, "Step 4 as built") --hashes prints
 * each console's two lines where its own run ends, with "console-1-" or
 * "console-2-" before each. --state-every N cuts the session after every
 * N-th turn of either console, an instruction or a hold: it saves both
 * cores' states and the cable's block (gb_link_save_state()), scrambles
 * the two cores and the link, and loads the three back; it also prints
 * how many cuts fell with a byte in flight, a console's SC reading bits
 * 7 and 0 set. --state-sha256 prints the digest of the three, in that
 * order, where the session ends, once both runs have. With any of the
 * three an SGB2 has its host (gb/gb_sgb.h), whose state follows its
 * core's in a cut and in the digest, and a line "cores-sha256: " follows
 * with the digest of the two cores' states and the cable's block alone. The
 * host holds the CPU for its first 106 frames: the session counts them in steps
 * of 114 clocks with no instruction run (gb_link_hold(); "Step 4b as built"),
 * the other console runs meanwhile, and they are outside the SGB2's budget, as
 * they are for an SGB alone.
 *
 * Stop conditions (D2), checked together with the budget, which always
 * applies and is counted in emulated frames, never in wall-clock time:
 *   serial         the serial output has received "Passed" or "Failed"
 *   ld-b-b         the CPU fetched LD B,B ($40)
 *   ed             the CPU fetched $ED, the exit of wilbertpol's Mooneye
 *                  fork (detect.h)
 *   memory-result  the memory-byte signature is present and the result
 *                  byte announces completion; checked after every frame
 *   frame          the budget itself is the stop point: demos and
 *                  commercial ROMs are judged at a fixed, documented frame
 * Fetching any other illegal opcode stops the run with the verdict hang,
 * except with gambatte-hex and the stop frame: it locks the CPU, the PPU
 * draws on, and Gambatte's undef_ops ROMs show their result that way.
 *
 * --frames-after-stop N, with the stop ed only, lets the run go on for N
 * whole frames after $ED is fetched, and stops at the N-th VBlank after
 * it (detect.h). $ED locks the CPU, as on hardware, and the PPU draws on,
 * so a test that ends before its picture is complete is judged on the
 * picture a console is left showing. The budget still applies: a run that
 * ends it first is a timeout.
 *
 * --input adds one input to the run's script (script.h; docs/research/
 * phase-6.md, D7 and D12): a button pressed or released at a clock count
 * from the $0100 handoff, or right after the next LD B,B or LD C,C. The
 * run steps the core one instruction at a time (gb_step), so an input
 * lands at the instruction boundary the script names, the point where
 * tools/sameboy-compare feeds the same script to SameBoy. A frame ends at
 * the vblank callback, the point where gb_run_frame() would return.
 *
 * outaudio (--sound 0 or 1) judges whether the core's mix changed over
 * the last frame of the budget, Gambatte's *_outaudio0 and *_outaudio1;
 * gambatte-hex (--hex DIGITS) whether the last complete frame starts with
 * those digits in Gambatte's font, its *_out<hex> (detect.h;
 * docs/research/phase-8.md, D21). Both are judged at the stop point, as
 * every detector is; Gambatte's tests run a fixed number of frames, so
 * they stop at frame.
 *
 * battery-ram compares the cartridge's battery RAM with DUMP, that RAM as
 * read back from the cartridge after a run on a real console, over the
 * dump's length, or over its first N bytes with --battery-bytes, for a
 * dump of the whole chip that holds more than the test writes (detect.h;
 * docs/research/phase-16.md, D6). gbc-hw-tests' ROMs do not say that they
 * have ended, so they stop at frame.
 *
 * --hashes, a flag with no value, also prints two SHA-256 digests of the
 * run (hashes.h; docs/research/phase-9.md, D20): every complete frame
 * handed over at VBlank, in order, and every change reported through the
 * audio callback, in order, up to the point where the run ends. The SDL3
 * frontend's headless mode prints the same two lines for the same run, so
 * a test can compare them. It changes neither the run nor the verdict.
 * The run is the one described above: its budget is counted in clocks
 * from the reset and checked where a frame ends, so the first VBlank
 * after the handoff, which comes before a whole frame, can make the
 * frames digest cover one frame more than --budget-frames. The frames
 * digest ends at the last VBlank; the audio digest at the instruction
 * where the run stops, which an opcode stop, a hang or the budget's
 * one-frame overrun can place within a frame.
 *
 * --state-every N cuts the run after every N-th instruction: it saves the
 * core's state (gb_save_state), scrambles the core (tests/harness/
 * scramble.h) and loads the state back, then runs on (docs/research/
 * phase-11.md, D22). --scramble lists the byte patterns poured in, one
 * per cut in turn ($A5 when not given). A state that forgets a field
 * leaves it scrambled, so the run's --hashes differ from those of the run
 * that was never cut; a core that refuses its own state ends the run with
 * an error. The empty core has no layout to scramble and refuses it.
 *
 * --state-sha256, a flag with no value, prints the SHA-256 of the core's
 * state where the run ends (gb_save_state). A state holds the same bytes
 * on every target (phase-11.md, M3), so the gate commits the digest of
 * each listed ROM and every CI target checks it.
 *
 * The detector judges once, at the stop point. A run that ends its budget
 * without its stop condition is a timeout, whatever the detector would
 * say (D2: the framebuffer is never polled until it matches). The
 * framebuffer detector judges the last complete frame, the one drawn up to
 * the last VBlank, not the frame in progress at the stop point
 * (docs/research/phase-4.md, D3).
 *
 * Exit status, read by CTest:
 *   0   pass (with --expect: the verdict is the expected one)
 *   1   fail (with --expect: any other verdict)
 *   2   usage or configuration error: never a verdict
 *   3   timeout
 *   4   hang
 *   77  skipped: the ROM, boot ROM or reference is missing
 *       (SKIP_RETURN_CODE; with --expect skipped, 0)
 *
 * --expect was added for phase 1, where gb-romtest is linked with an empty
 * core: it proves that each detector reports fail or timeout instead of
 * passing what it cannot have checked. Since phase 4 closed it also
 * registers the held-out failures kept by the maintainer's decision
 * (EXPECT fail, cmake/GbRomTest.cmake).
 */
#include "detect.h"
#include "hashes.h"
#include "model.h"
#include "png.h"
#include "script.h"
#include "serial_bits.h"
#include "sha256.h"

#include "gb/gb.h"
#include "gb/gb_link.h"
#include "gb/gb_sgb.h"

#ifndef GB_ROMTEST_EMPTY_CORE
#include "scramble.h"
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define EXIT_FAIL    1
#define EXIT_ERROR   2
#define EXIT_TIMEOUT 3
#define EXIT_HANG    4
#define EXIT_SKIPPED 77

/* Largest file read: the largest cartridge ROM (MBC5, 8 MiB). */
#define MAX_FILE_SIZE (8ul * 1024ul * 1024ul)

enum detector {
    DET_NONE,
    DET_SERIAL,
    DET_MOONEYE,
    DET_MEMORY,
    DET_FRAMEBUFFER,
    DET_OUTAUDIO,
    DET_HEX,
    DET_BATTERY
};
enum stop {
    STOP_NONE,
    STOP_SERIAL,
    STOP_LD_B_B,
    STOP_ED,
    STOP_MEMORY,
    STOP_FRAME
};

typedef struct options {
    const char *rom;
    const char *rom_sha256;
    const char *boot_rom;
    const char *reference;
    rt_model model; /* --model; the DMG-B when not given */
    unsigned long budget_frames;
    unsigned long frames_after_stop; /* 0: the stop opcode ends the run */
    enum detector detector;
    enum stop stop;
    int has_memory_address, has_memory_pass, has_palette, has_expect;
    int hashes;       /* --hashes given */
    int state_sha256; /* --state-sha256 given */
    int sound;        /* outaudio: 1 expects sound, 0 silence, -1 not given */
    const char *hex;
    const char *battery;         /* the console's dump of the battery RAM */
    unsigned long battery_bytes; /* 0: the whole dump */
    rt_memory_spec memory;
    uint32_t palette[4];
    rt_colour_rule colours; /* --colours: the reference is in colours */
    rt_verdict expect;
    rt_script script;
    unsigned long state_every; /* 0: the run is never cut */
    uint8_t scramble[8];       /* patterns, one per cut in turn */
    size_t scramble_count;
} options;

/* State the callbacks reach through their user pointer. gb-romtest is a
 * tool, not the core: one run per process, so it may live in a static. */
typedef struct run {
    gb_core_t *gb;
    enum stop stop;
    int stop_opcode; /* RT_NO_STOP_OPCODE unless the stop is an opcode */
    rt_after_stop after_stop;
    int stopped;
    int frame_ended; /* the vblank callback ran since the last check */
    int locks;       /* an illegal opcode locks the CPU and the run goes on */
    int hang;
    uint16_t hang_pc;
    uint8_t hang_opcode;
    rt_serial serial;
    rt_serial_bits serial_bits;
    /* --rom2: the cable and the session, and which end this console is. */
    gb_link_t *link;
    unsigned console;
    rt_script script;
    rt_outaudio outaudio;
    int hashing; /* --hashes: feed every frame and change to hashes */
    rt_hashes hashes;
    gb_sgb_t sgb; /* an SGB model's host (gb/gb_sgb.h) */
    /* The model is an SGB and the run prints hashes or takes states: the
     * host also gets the ICD's picture, and its state goes with the
     * core's (docs/research/phase-13.md, D15). */
    int sgb_picture;
    rt_frames frames;
    uint8_t reference[GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT];
    /* --colours: the reference as 15-bit colours instead. */
    uint16_t reference_colours[GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT];
    const uint8_t *battery; /* --battery's dump, the bytes judged */
    size_t battery_len;
    uint64_t budget, elapsed; /* clocks: the run's budget, and run so far */
    /* --state-every: instructions since the last cut, cuts made, and the
     * size of the core's state. */
    unsigned long since_cut, cuts;
    size_t state_size;
} run;

/* One for each console: the first, and --rom2's. */
static run consoles[2];
/* --state-every: the buffer of the state, allocated at the first cut. */
static uint8_t *state_buffer;
/* --state-every with two consoles: instructions of the session since the
 * last cut, cuts made, and those that fell with a byte in flight. */
static unsigned long session_since_cut, session_cuts, session_in_flight;

/* --state-sha256: the digest of the state where the run ends, which the
 * gate commits for each ROM and checks on every CI target
 * (docs/research/phase-11.md, M3; docs/ROADMAP.md, phase 11). */
static int print_state_sha256(run *r)
{
    size_t core = gb_state_size(r->gb);
    /* An SGB's state is the core's and then its host's, as the envelope
     * keeps them (gb_persist.h). */
    size_t host = r->sgb_picture ? gb_sgb_state_size(&r->sgb) : 0u;
    size_t size = core + host;
    uint8_t *buffer = malloc(size > 0u ? size : 1u);
    char hex[65];

    if (buffer == NULL || gb_save_state(r->gb, buffer, core) != GB_OK
        || (host != 0u && !gb_sgb_save_state(&r->sgb, buffer + core, host))) {
        free(buffer);
        fprintf(stderr, "gb-romtest: cannot save the state\n");
        return -1;
    }
    sha256_hex(buffer, size, hex);
    printf("state-sha256: %s (%lu bytes)\n", hex, (unsigned long)size);
    free(buffer);
    return 0;
}

/* --- Arguments ------------------------------------------------------------ */

static void usage_message(void)
{
    fprintf(stderr,
            "usage: gb-romtest --rom FILE [--rom-sha256 HEX] "
            "[--boot-rom FILE]\n"
            "         [--model " RT_MODEL_NAMES "]\n"
            "         --budget-frames N --detector NAME --stop NAME\n"
            "         [--frames-after-stop N]\n"
            "         [--memory-address ADDR --memory-pass V "
            "[--memory-running V] [--memory-fail V,...]\n"
            "          [--memory-signature ADDR=V,...]]\n"
            "         [--reference PNG (--palette RRGGBB,RRGGBB,RRGGBB,RRGGBB\n"
            "                           | --colours " RT_COLOUR_RULE_NAMES
            ")]\n"
            "         [--sound 0|1] [--hex DIGITS]\n"
            "         [--battery DUMP [--battery-bytes N]]\n"
            "         [--input WHEN:BUTTON:press|release]... "
            "[--expect VERDICT] [--hashes]\n"
            "         [--state-every N [--scramble V,V...]] "
            "[--state-sha256]\n"
            "         [--rom2 FILE [the second console's options]]\n");
}

static int error(const char *what, const char *arg)
{
    fprintf(stderr, "gb-romtest: %s%s%s\n", what, arg ? ": " : "",
            arg ? arg : "");
    return EXIT_ERROR;
}

/* Parses a number in C syntax (decimal, or 0x hexadecimal) up to max. */
static int parse_number(const char *text, unsigned long max, unsigned long *out,
                        const char **end)
{
    char *endp;
    unsigned long v;

    if (*text < '0' || *text > '9')
        return 0;
    v = strtoul(text, &endp, 0);
    if (endp == text || v > max)
        return 0;
    if (end != NULL)
        *end = endp;
    else if (*endp != '\0')
        return 0;
    *out = v;
    return 1;
}

/* Parses "V,V,..." into at most max bytes. */
static int parse_bytes(const char *text, uint8_t *out, size_t max,
                       size_t *count)
{
    size_t n = 0;

    for (;;) {
        unsigned long v;
        const char *end;
        if (n == max || !parse_number(text, 0xFFu, &v, &end))
            return 0;
        out[n++] = (uint8_t)v;
        if (*end == '\0')
            break;
        if (*end != ',')
            return 0;
        text = end + 1;
    }
    *count = n;
    return 1;
}

static int parse_palette(const char *text, uint32_t palette[4])
{
    unsigned i;

    for (i = 0; i < 4u; i++) {
        char *end;
        unsigned j;
        for (j = 0; j < 6u; j++) {
            char c = text[j];
            if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f')
                  || (c >= 'A' && c <= 'F')))
                return 0;
        }
        palette[i] = (uint32_t)strtoul(text, &end, 16);
        if (end != text + 6)
            return 0;
        if (i < 3u && *end != ',')
            return 0;
        if (i == 3u && *end != '\0')
            return 0;
        text = end + 1;
    }
    return 1;
}

/* What a console must declare: the tool never guesses (D1, D2). Returns
 * 0, or an exit code after reporting the error. */
static int check_console(const options *o)
{
    if (o->detector == DET_NONE || o->stop == STOP_NONE) {
        usage_message();
        return EXIT_ERROR;
    }
    if ((o->detector == DET_MEMORY || o->stop == STOP_MEMORY)
        && !(o->has_memory_address && o->has_memory_pass))
        return error("memory-byte needs --memory-address and --memory-pass",
                     NULL);
    /* Shades or colours, and the model says which: a CGB's picture is in
     * colours and any other console's in shades, so a reference of one
     * kind never judges a console of the other (docs/research/phase-15.md,
     * D10). */
    if (o->detector == DET_FRAMEBUFFER) {
        int cgb = rt_model_is_cgb(o->model);

        if (o->reference == NULL
            || o->has_palette == (o->colours != RT_COLOURS_NONE))
            return error("framebuffer needs --reference and one of "
                         "--palette and --colours",
                         NULL);
        if (cgb && o->has_palette)
            return error("a CGB model's picture is in colours: it takes "
                         "--colours, not --palette",
                         NULL);
        if (!cgb && !o->has_palette)
            return error("--colours needs a CGB model: this model's picture "
                         "is in shades and takes --palette",
                         NULL);
    }
    if (o->detector == DET_OUTAUDIO && o->sound < 0)
        return error("outaudio needs --sound", NULL);
    if (o->detector == DET_HEX && o->hex == NULL)
        return error("gambatte-hex needs --hex", NULL);
    if ((o->detector == DET_BATTERY) != (o->battery != NULL))
        return error("battery-ram and --battery need each other", NULL);
    if (o->battery_bytes != 0 && o->battery == NULL)
        return error("--battery-bytes needs --battery", NULL);
    if (o->frames_after_stop != 0 && o->stop != STOP_ED)
        return error("--frames-after-stop needs --stop ed", NULL);
    return 0;
}

/* Parses the command line into run, the first console's options and the
 * run's own, and second, --rom2's console; *count is 1 or 2. The options
 * that describe a console go to the one last named: c. */
static int parse_args(int argc, char **argv, options *run, options *second,
                      unsigned *count)
{
    options *o = run, *c = run;
    int i;

    memset(run, 0, sizeof *run);
    memset(second, 0, sizeof *second);
    run->sound = second->sound = -1;
    run->model = second->model = RT_MODEL_DMG_B;
    rt_script_init(&run->script);
    rt_script_init(&second->script);
    *count = 1u;
    for (i = 1; i < argc; i++) {
        const char *opt = argv[i];
        const char *val;
        unsigned long v;

        /* The only options without a value. */
        if (strcmp(opt, "--hashes") == 0) {
            o->hashes = 1;
            continue;
        }
        if (strcmp(opt, "--state-sha256") == 0) {
            o->state_sha256 = 1;
            continue;
        }
        if (i + 1 >= argc || strncmp(opt, "--", 2) != 0)
            return error("unexpected argument", opt);
        val = argv[++i];

        if (strcmp(opt, "--rom") == 0) {
            c->rom = val;
        } else if (strcmp(opt, "--rom2") == 0) {
            if (*count == 2u)
                return error("--rom2 given twice", val);
            *count = 2u;
            c = second;
            c->rom = val;
        } else if (strcmp(opt, "--rom-sha256") == 0) {
            c->rom_sha256 = val;
        } else if (strcmp(opt, "--boot-rom") == 0) {
            c->boot_rom = val;
        } else if (strcmp(opt, "--model") == 0) {
            c->model = rt_model_parse(val);
            if (c->model == RT_MODEL_NONE)
                return error("unknown model", val);
        } else if (strcmp(opt, "--budget-frames") == 0) {
            if (!parse_number(val, 0xFFFFFFFFul, &v, NULL) || v == 0)
                return error("--budget-frames needs a number above 0", val);
            o->budget_frames = v;
        } else if (strcmp(opt, "--frames-after-stop") == 0) {
            if (!parse_number(val, 0xFFFFFFFFul, &v, NULL) || v == 0)
                return error("--frames-after-stop needs a number above 0", val);
            c->frames_after_stop = v;
        } else if (strcmp(opt, "--detector") == 0) {
            if (strcmp(val, "serial") == 0)
                c->detector = DET_SERIAL;
            else if (strcmp(val, "mooneye-registers") == 0)
                c->detector = DET_MOONEYE;
            else if (strcmp(val, "memory-byte") == 0)
                c->detector = DET_MEMORY;
            else if (strcmp(val, "framebuffer") == 0)
                c->detector = DET_FRAMEBUFFER;
            else if (strcmp(val, "outaudio") == 0)
                c->detector = DET_OUTAUDIO;
            else if (strcmp(val, "gambatte-hex") == 0)
                c->detector = DET_HEX;
            else if (strcmp(val, "battery-ram") == 0)
                c->detector = DET_BATTERY;
            else
                return error("unknown detector", val);
        } else if (strcmp(opt, "--stop") == 0) {
            if (strcmp(val, "serial") == 0)
                c->stop = STOP_SERIAL;
            else if (strcmp(val, "ld-b-b") == 0)
                c->stop = STOP_LD_B_B;
            else if (strcmp(val, "ed") == 0)
                c->stop = STOP_ED;
            else if (strcmp(val, "memory-result") == 0)
                c->stop = STOP_MEMORY;
            else if (strcmp(val, "frame") == 0)
                c->stop = STOP_FRAME;
            else
                return error("unknown stop condition", val);
        } else if (strcmp(opt, "--memory-address") == 0) {
            if (!parse_number(val, 0xFFFFu, &v, NULL))
                return error("bad --memory-address", val);
            c->memory.address = (uint16_t)v;
            c->has_memory_address = 1;
        } else if (strcmp(opt, "--memory-pass") == 0) {
            if (!parse_number(val, 0xFFu, &v, NULL))
                return error("bad --memory-pass", val);
            c->memory.pass = (uint8_t)v;
            c->has_memory_pass = 1;
        } else if (strcmp(opt, "--memory-running") == 0) {
            if (!parse_number(val, 0xFFu, &v, NULL))
                return error("bad --memory-running", val);
            c->memory.running = (uint8_t)v;
            c->memory.has_running = 1;
        } else if (strcmp(opt, "--memory-fail") == 0) {
            if (!parse_bytes(val, c->memory.fail, RT_MEMORY_MAX_FAIL,
                             &c->memory.fail_count))
                return error("bad --memory-fail", val);
        } else if (strcmp(opt, "--memory-signature") == 0) {
            const char *end;
            if (!parse_number(val, 0xFFFFu, &v, &end) || *end != '='
                || !parse_bytes(end + 1, c->memory.signature,
                                RT_MEMORY_MAX_SIGNATURE,
                                &c->memory.signature_len))
                return error("bad --memory-signature", val);
            c->memory.signature_address = (uint16_t)v;
        } else if (strcmp(opt, "--reference") == 0) {
            c->reference = val;
        } else if (strcmp(opt, "--palette") == 0) {
            if (!parse_palette(val, c->palette))
                return error("bad --palette", val);
            c->has_palette = 1;
        } else if (strcmp(opt, "--colours") == 0) {
            c->colours = rt_colour_rule_parse(val);
            if (c->colours == RT_COLOURS_NONE)
                return error("bad --colours", val);
        } else if (strcmp(opt, "--sound") == 0) {
            if (strcmp(val, "0") != 0 && strcmp(val, "1") != 0)
                return error("--sound needs 0 or 1", val);
            c->sound = val[0] - '0';
        } else if (strcmp(opt, "--hex") == 0) {
            if (!rt_hex_digits_valid(val)) {
                char what[64];

                snprintf(what, sizeof what,
                         "--hex needs 1 to %u hexadecimal digits",
                         RT_HEX_MAX_DIGITS);
                return error(what, val);
            }
            c->hex = val;
        } else if (strcmp(opt, "--battery") == 0) {
            c->battery = val;
        } else if (strcmp(opt, "--battery-bytes") == 0) {
            if (!parse_number(val, 0xFFFFFFFFul, &v, NULL) || v == 0)
                return error("--battery-bytes needs a number above 0", val);
            c->battery_bytes = v;
        } else if (strcmp(opt, "--input") == 0) {
            if (!rt_script_add(&c->script, val))
                return error("bad --input", val);
        } else if (strcmp(opt, "--expect") == 0) {
            if (!rt_verdict_parse(val, &o->expect))
                return error("unknown verdict", val);
            o->has_expect = 1;
        } else if (strcmp(opt, "--state-every") == 0) {
            if (!parse_number(val, 0xFFFFFFFFul, &v, NULL) || v == 0)
                return error("--state-every needs a number above 0", val);
            o->state_every = v;
        } else if (strcmp(opt, "--scramble") == 0) {
            if (!parse_bytes(val, o->scramble, sizeof o->scramble,
                             &o->scramble_count))
                return error("--scramble needs 1 to 8 bytes", val);
        } else {
            return error("unknown option", opt);
        }
    }

    if (o->rom == NULL || o->budget_frames == 0) {
        usage_message();
        return EXIT_ERROR;
    }
    if (check_console(run) != 0 || (*count == 2u && check_console(second) != 0))
        return EXIT_ERROR;
    second->budget_frames = run->budget_frames;
    second->hashes = run->hashes;
    if (o->scramble_count > 0u && o->state_every == 0)
        return error("--scramble needs --state-every", NULL);
#ifdef GB_ROMTEST_EMPTY_CORE
    if (o->state_every != 0 || o->state_sha256)
        return error("the empty core has no state", NULL);
#endif
    if (o->scramble_count == 0u) {
        o->scramble[0] = 0xA5u;
        o->scramble_count = 1u;
    }
    return 0;
}

/* --- Files ---------------------------------------------------------------- */

/* Reads a whole file. Returns 1 on success, 0 if it cannot be opened (the
 * caller reports skipped), -1 on a read error or an oversized file. */
static int read_file(const char *path, uint8_t **data, size_t *len)
{
    FILE *f = fopen(path, "rb");
    uint8_t *buf = NULL;
    size_t size = 0, cap = 0;

    if (f == NULL)
        return 0;
    for (;;) {
        size_t n, want;
        if (size == cap) {
            uint8_t *grown;
            cap = cap == 0 ? 65536u : cap * 2u;
            if (cap > MAX_FILE_SIZE + 1u)
                cap = MAX_FILE_SIZE + 1u;
            if (size == cap)
                break; /* larger than MAX_FILE_SIZE */
            grown = realloc(buf, cap);
            if (grown == NULL)
                break;
            buf = grown;
        }
        want = cap - size;
        n = fread(buf + size, 1, want, f);
        size += n;
        /* A short read means end of file or an error (C17 7.21.8.1):
         * reading again would only hit that state a second time. */
        if (n < want)
            break;
    }
    if (ferror(f) || size > MAX_FILE_SIZE || !feof(f)) {
        fclose(f);
        free(buf);
        fprintf(stderr,
                "gb-romtest: %s: unreadable or larger than %lu "
                "bytes\n",
                path, MAX_FILE_SIZE);
        return -1;
    }
    fclose(f);
    *data = buf;
    *len = size;
    return 1;
}

static int hex_equal(const char *a, const char *b)
{
    size_t i;

    for (i = 0; a[i] != '\0' && b[i] != '\0'; i++) {
        char x = a[i], y = b[i];
        if (x >= 'A' && x <= 'F')
            x = (char)(x - 'A' + 'a');
        if (y >= 'A' && y <= 'F')
            y = (char)(y - 'A' + 'a');
        if (x != y)
            return 0;
    }
    return a[i] == '\0' && b[i] == '\0';
}

/* --- Callbacks ------------------------------------------------------------ */

static void stop_now(run *r)
{
    r->stopped = 1;
    gb_request_stop(r->gb);
}

static void on_instruction(void *user, uint16_t pc, uint8_t opcode)
{
    run *r = user;

    if (r->stopped)
        return;
    rt_script_fetched(&r->script, opcode);
    switch (rt_opcode_event(opcode, r->stop_opcode)) {
    case RT_EVENT_HANG:
        if (r->locks)
            break;
        r->hang = 1;
        r->hang_pc = pc;
        r->hang_opcode = opcode;
        stop_now(r);
        break;
    case RT_EVENT_STOP:
        if (rt_after_stop_signal(&r->after_stop))
            stop_now(r);
        break;
    default:
        break;
    }
}

/* The frame just drawn is complete: keep it, lend the other buffer (D3). */
static void on_vblank(void *user)
{
    run *r = user;

    const gb_pixel *drawn = rt_frames_drawing(&r->frames);

    r->frame_ended = 1;
    /* A repeat keeps the last picture as the complete one, and its digest is
     * of what the core drew, blank, as no state holds that picture. */
    if (!gb_frame_repeated(r->gb))
        gb_set_framebuffer(r->gb, rt_frames_vblank(&r->frames));
    if (r->hashing && !r->sgb_picture) /* an SGB's: sgb_frame() */
        rt_hashes_frame(&r->hashes, drawn,
                        (size_t)GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT);
    if (!r->stopped && rt_after_stop_vblank(&r->after_stop))
        stop_now(r);
}

/* The bytes the ROM prints over the link port, gathered from the port's
 * two moments (serial_bits.h; docs/research/phase-14.md, D5): a byte ends
 * at the edge that finds SC bit 7 clear. With nothing connected the bit
 * that comes in is 1; with a second console both moments are the cable's
 * too (gb/gb_link.h). */
static void on_serial_bit_start(void *user, int bit)
{
    run *r = user;

    rt_serial_bits_start(&r->serial_bits, bit);
    if (r->link != NULL)
        gb_link_bit_start(r->link, r->console, bit);
}

static int on_serial_bit_end(void *user)
{
    run *r = user;
    uint8_t sent;
    int ended = (gb_peek(r->gb, 0xFF02u) & 0x80u) == 0u;

    if (rt_serial_bits_end(&r->serial_bits, ended, &sent)) {
        rt_serial_push(&r->serial, sent);
        if (!r->stopped && r->stop == STOP_SERIAL && r->serial.finished)
            stop_now(r);
    }
    return r->link != NULL ? gb_link_bit_end(r->link, r->console) : 1;
}

static void on_audio(void *user, uint64_t clock, gb_audio_what what,
                     uint8_t value)
{
    run *r = user;

    rt_outaudio_change(&r->outaudio, clock, what, value);
    if (r->hashing)
        rt_hashes_audio(&r->hashes, clock, (uint8_t)what, value);
}

static uint8_t peek(const void *gb, uint16_t addr)
{
    return gb_peek(gb, addr);
}

/* --- Main ----------------------------------------------------------------- */

static int finish(const options *o, rt_verdict v)
{
    printf("verdict: %s\n", rt_verdict_name(v));
    if (o->has_expect) {
        if (v == o->expect)
            return EXIT_SUCCESS;
        if (v == RT_SKIPPED)
            return EXIT_SKIPPED;
        printf("expected %s\n", rt_verdict_name(o->expect));
        return EXIT_FAIL;
    }
    switch (v) {
    case RT_PASS:
        return EXIT_SUCCESS;
    case RT_FAIL:
        return EXIT_FAIL;
    case RT_TIMEOUT:
        return EXIT_TIMEOUT;
    case RT_HANG:
        return EXIT_HANG;
    default:
        return EXIT_SKIPPED;
    }
}

/* Reads an asset: 1 loaded, 0 missing (already reported), -1 error. */
static int load_asset(const char *what, const char *path, uint8_t **data,
                      size_t *len)
{
    int ok = read_file(path, data, len);

    if (ok == 0)
        printf("skipped: %s %s is missing\n", what, path);
    return ok;
}

static void print_details(const options *o, const run *r)
{
    if (r->serial.len > 0 || o->detector == DET_SERIAL) {
        printf("serial output (%lu bytes%s):\n%s\n",
               (unsigned long)r->serial.len,
               r->serial.dropped ? ", truncated" : "", r->serial.text);
    }
    if (o->detector == DET_MOONEYE) {
        gb_cpu_regs regs;
        gb_get_cpu_regs(r->gb, &regs);
        printf("registers: B=%u C=%u D=%u E=%u H=%u L=%u "
               "(pass: 3 5 8 13 21 34)\n",
               regs.b, regs.c, regs.d, regs.e, regs.h, regs.l);
    }
    if (o->detector == DET_MEMORY || o->stop == STOP_MEMORY) {
        size_t i;
        printf("memory: [$%04X] = $%02X (pass $%02X)", o->memory.address,
               gb_peek(r->gb, o->memory.address), o->memory.pass);
        if (o->memory.signature_len > 0) {
            printf(", signature at $%04X:", o->memory.signature_address);
            for (i = 0; i < o->memory.signature_len; i++) {
                uint16_t a =
                    (uint16_t)((o->memory.signature_address + i) & 0xFFFFu);
                printf(" $%02X", gb_peek(r->gb, a));
            }
        }
        printf("\n");
    }
}

/* Loads the reference and maps it to shades, or to 15-bit colours with
 * --colours. Returns 0 or an exit code. */
static int load_reference(const options *o, run *r, const uint8_t *data,
                          size_t len)
{
    png_image img;
    char err[160];
    int ok;

    if (!png_decode(data, len, &img, err, sizeof err))
        return error(o->reference, err);
    if (o->colours != RT_COLOURS_NONE)
        ok =
            rt_reference_to_colours(img.rgba, img.width, img.height, o->colours,
                                    r->reference_colours, err, sizeof err);
    else
        ok = rt_reference_to_shades(img.rgba, img.width, img.height, o->palette,
                                    r->reference, err, sizeof err);
    png_free(&img);
    return ok ? 0 : error(o->reference, err);
}

static int run_error(const char *what, const char *arg)
{
    error(what, arg);
    return -1;
}

/* An SGB model's host is the Super Game Boy library (gb/gb_sgb.h;
 * docs/research/phase-13.md, D8): it hears every JOYP write and answers
 * on the four lines, inside the write, as SameBoy's HLE does
 * (GB_sgb_write() then GB_update_joyp(), Core/memory.c). */
static void on_joyp_write(void *user, uint8_t value)
{
    run *r = user;

    gb_icd_set_joyp(r->gb, gb_sgb_joyp_write(&r->sgb, value));
}

static void on_icd_pixel(void *user, uint8_t pixel)
{
    run *r = user;

    gb_sgb_pixel(&r->sgb, pixel);
}

static void on_icd_hreset(void *user)
{
    run *r = user;

    gb_sgb_hreset(&r->sgb);
}

static void on_icd_vreset(void *user)
{
    run *r = user;

    gb_sgb_vreset(&r->sgb);
}

/* An SGB's frame ended, after the step in which the vblank callback ran
 * (gb_sgb.h): the host composes its picture, and the frame the hashes
 * take is the core's and then that picture. */
static void sgb_frame(run *r)
{
    static uint16_t both[GB_SGB_SCREEN + GB_SGB_WIDTH * GB_SGB_HEIGHT];

    gb_sgb_frame(&r->sgb, both + GB_SGB_SCREEN);
    if (!r->hashing)
        return;
    memcpy(both, rt_frames_complete(&r->frames),
           GB_SGB_SCREEN * sizeof both[0]);
    rt_hashes_frame(&r->hashes, both, sizeof both / sizeof both[0]);
}

/* The script's buttons: the matrix on a Game Boy, the first controller
 * of the host on an SGB, where gb_set_joypad() has no effect and
 * gb_icd_set_joyp() none on the other models (gb.h). */
static void set_buttons(run *r, uint8_t pressed)
{
    gb_set_joypad(r->gb, pressed);
    gb_sgb_set_buttons(&r->sgb, 0u, pressed);
    gb_icd_set_joyp(r->gb, gb_sgb_lines(&r->sgb));
}

/* Cuts the run (--state-every): saves the state, scrambles the core with
 * the next pattern and loads the state back; an SGB's host the same way,
 * its state after the core's. Returns 0, or -1 after reporting an error.
 * buffer holds gb_state_size() bytes, and gb_sgb_state_size() more. */
static int cut(const options *o, run *r, uint8_t *buffer, size_t size)
{
#ifdef GB_ROMTEST_EMPTY_CORE
    (void)o;
    (void)r;
    (void)buffer;
    (void)size;
    return run_error("the empty core has no state to cut", NULL);
#else
    uint8_t pattern = o->scramble[r->cuts % o->scramble_count];
    gb_status status = gb_save_state(r->gb, buffer, size);

    if (status != GB_OK) {
        fprintf(stderr, "gb-romtest: cut %lu: gb_save_state returned %d\n",
                r->cuts + 1u, (int)status);
        return -1;
    }
    if (!gbt_scramble_core(r->gb, pattern))
        return run_error("out of memory", NULL);
    status = gb_load_state(r->gb, buffer, size);
    if (status != GB_OK) {
        fprintf(stderr,
                "gb-romtest: cut %lu: the core refused its own state "
                "(gb_load_state returned %d)\n",
                r->cuts + 1u, (int)status);
        return -1;
    }
    if (!r->sgb_picture)
        return 0;
    if (!gb_sgb_save_state(&r->sgb, buffer + size, gb_sgb_state_size(&r->sgb)))
        return run_error("the SGB library did not save its state", NULL);
    memset(&r->sgb, pattern, sizeof r->sgb);
    if (!gb_sgb_load_state(&r->sgb, buffer + size, gb_sgb_state_size(&r->sgb)))
        return run_error("the SGB library refused its own state", NULL);
    return 0;
#endif
}

/* A linked session's state: each console's, its core's and then its
 * host's when it has one, and then the cable's block (gb/gb_link.h;
 * docs/research/phase-14.md, D9, "Step 4b as built"), saved into buffer,
 * which holds session_state_size() bytes. Returns 0, or -1. */
static size_t console_state_size(run *r)
{
    return gb_state_size(r->gb)
           + (r->sgb_picture ? gb_sgb_state_size(&r->sgb) : 0u);
}

static size_t session_state_size(void)
{
    return console_state_size(&consoles[0]) + console_state_size(&consoles[1])
           + GB_LINK_STATE_SIZE;
}

static int save_session(const gb_link_t *cable, uint8_t *buffer)
{
    unsigned i;

    for (i = 0; i < 2u; i++) {
        run *r = &consoles[i];
        size_t core = gb_state_size(r->gb);

        if (gb_save_state(r->gb, buffer, core) != GB_OK
            || (r->sgb_picture
                && !gb_sgb_save_state(&r->sgb, buffer + core,
                                      gb_sgb_state_size(&r->sgb))))
            return -1;
        buffer += console_state_size(r);
    }
    return gb_link_save_state(cable, buffer, GB_LINK_STATE_SIZE) ? 0 : -1;
}

/* Cuts the session (--state-every with two consoles): saves its state,
 * scrambles the two cores, their hosts and the link with the next
 * pattern and loads the state back. Returns 0, or -1 after reporting an
 * error. */
static int cut_session(const options *o, gb_link_t *cable)
{
#ifdef GB_ROMTEST_EMPTY_CORE
    (void)o;
    (void)cable;
    return run_error("the empty core has no state to cut", NULL);
#else
    uint8_t pattern = o->scramble[session_cuts % o->scramble_count];
    gb_link_t joined = *cable;
    const uint8_t *at;
    int ok = 1;
    unsigned i;

    if (state_buffer == NULL) {
        state_buffer = malloc(session_state_size());
        if (state_buffer == NULL)
            return run_error("out of memory", NULL);
    }
    for (i = 0; i < 2u; i++)
        if ((gb_peek(consoles[i].gb, 0xFF02u) & 0x81u) == 0x81u) {
            session_in_flight++;
            break;
        }
    if (save_session(cable, state_buffer) != 0)
        return run_error("the session's state was not saved", NULL);
    if (!gbt_scramble_core(consoles[0].gb, pattern)
        || !gbt_scramble_core(consoles[1].gb, pattern))
        return run_error("out of memory", NULL);
    /* The link too, but for the two cores it joins, which are not state. */
    memset(cable, pattern, sizeof *cable);
    cable->console[0] = joined.console[0];
    cable->console[1] = joined.console[1];
    at = state_buffer;
    for (i = 0; i < 2u && ok; i++) {
        run *r = &consoles[i];
        size_t core = gb_state_size(r->gb);

        ok = gb_load_state(r->gb, at, core) == GB_OK;
        if (ok && r->sgb_picture) {
            memset(&r->sgb, pattern, sizeof r->sgb);
            ok = gb_sgb_load_state(&r->sgb, at + core,
                                   gb_sgb_state_size(&r->sgb));
        }
        at += console_state_size(r);
    }
    if (!ok || !gb_link_load_state(cable, at, GB_LINK_STATE_SIZE)) {
        fprintf(stderr,
                "gb-romtest: cut %lu: the session refused its own state\n",
                session_cuts + 1u);
        return -1;
    }
    session_cuts++;
    return 0;
#endif
}

/* The session's run has ended: what --state-every and --state-sha256
 * print for it. Returns 0, or -1 after reporting an error. */
static int print_session(const options *o, const gb_link_t *cable)
{
    size_t size = session_state_size();
    uint8_t *buffer;
    char hex[65];

    if (o->state_every != 0)
        printf("state: %lu cuts of %lu bytes, one every %lu turns of "
               "the session, %lu with a byte in flight\n",
               session_cuts, (unsigned long)size, o->state_every,
               session_in_flight);
    if (!o->state_sha256)
        return 0;
    buffer = malloc(size);
    if (buffer == NULL || save_session(cable, buffer) != 0) {
        free(buffer);
        return run_error("cannot save the session's state", NULL);
    }
    sha256_hex(buffer, size, hex);
    printf("state-sha256: %s (%lu bytes)\n", hex, (unsigned long)size);
    if (consoles[0].sgb_picture || consoles[1].sgb_picture) {
        /* With a host, the two cores' states and the cable's block once
         * more without it: a host's state holds the phases of its
         * start's jingle, which move with the samples a host renders
         * and gb-romtest renders none of, so only these bytes are the
         * headless mode's too (phase-14.md, "Step 4b as built"). */
        size_t first = gb_state_size(consoles[0].gb);
        size_t second = gb_state_size(consoles[1].gb);

        size = first + second + GB_LINK_STATE_SIZE;
        if (gb_save_state(consoles[0].gb, buffer, first) != GB_OK
            || gb_save_state(consoles[1].gb, buffer + first, second) != GB_OK
            || !gb_link_save_state(cable, buffer + first + second,
                                   GB_LINK_STATE_SIZE)) {
            free(buffer);
            return run_error("cannot save the session's state", NULL);
        }
        sha256_hex(buffer, size, hex);
        printf("cores-sha256: %s (%lu bytes)\n", hex, (unsigned long)size);
    }
    free(buffer);
    return 0;
}

/* Sets a console up at its reset, ready for its first step. Returns 0, or
 * -1 after reporting an error. */
static int start_console(const options *o, run *r, const uint8_t *rom,
                         size_t rom_len, const uint8_t *boot, size_t boot_len,
                         void *core_memory)
{
    gb_callbacks callbacks;

    if (gb_init(core_memory, gb_core_size(), (gb_model)rt_model_core(o->model),
                &r->gb)
        != GB_OK)
        return run_error("the core does not run the model",
                         rt_model_name(o->model));
    if (gb_load_rom(r->gb, rom, rom_len) != GB_OK)
        return run_error("the core rejected the ROM", o->rom);
    if (boot != NULL && gb_load_boot_rom(r->gb, boot, boot_len) != GB_OK)
        return run_error("the core rejected the boot ROM", o->boot_rom);

    /* A pixel the core never writes can never match a shade. */
    rt_frames_init(&r->frames);
    gb_set_framebuffer(r->gb, rt_frames_drawing(&r->frames));

    r->stop = o->stop;
    r->locks = o->detector == DET_HEX && o->stop == STOP_FRAME;
    r->stop_opcode = o->stop == STOP_LD_B_B ? (int)RT_OPCODE_LD_B_B
                     : o->stop == STOP_ED   ? (int)RT_OPCODE_ED
                                            : RT_NO_STOP_OPCODE;
    rt_after_stop_init(&r->after_stop, o->frames_after_stop);
    rt_serial_init(&r->serial);
    rt_serial_bits_init(&r->serial_bits);
    r->script = o->script;
    r->hashing = o->hashes;
    rt_hashes_init(&r->hashes);
    memset(&callbacks, 0, sizeof callbacks);
    callbacks.user = r;
    callbacks.vblank = on_vblank;
    callbacks.instruction = on_instruction;
    callbacks.serial_bit_start = on_serial_bit_start;
    callbacks.serial_bit_end = on_serial_bit_end;
    callbacks.audio = on_audio;
    callbacks.joyp_write = on_joyp_write; /* the SGB models call it */
    r->sgb_picture =
        (o->hashes || o->state_every != 0 || o->state_sha256)
        && (o->model == RT_MODEL_SGB || o->model == RT_MODEL_SGB_PAL
            || o->model == RT_MODEL_SGB2);
    if (r->sgb_picture) {
        callbacks.icd_pixel = on_icd_pixel;
        callbacks.icd_hreset = on_icd_hreset;
        callbacks.icd_vreset = on_icd_vreset;
    }
    r->budget = (uint64_t)o->budget_frames * GB_CLOCKS_PER_FRAME;
    /* The last frame of the budget, counted from the reset (gb.h). */
    rt_outaudio_init(&r->outaudio, r->budget - GB_CLOCKS_PER_FRAME, r->budget);
    gb_set_callbacks(r->gb, &callbacks);
    gb_reset(r->gb);
    /* The SGB's host starts with the console; with no boot ROM to send
     * the header over the wire, it gets it by hand (phase-13.md, D9). */
    gb_sgb_reset(&r->sgb);
    if (boot == NULL && rom_len >= 0x0104u + GB_SGB_HEADER_SIZE)
        gb_sgb_set_header(&r->sgb, rom + 0x0104u);

    return 0;
}

/* Gives a console the inputs its script has for the instruction it is
 * about to run. A console whose run has ended and that runs on, plugged
 * into the other, still takes them, as the headless mode's does
 * (gbf_pair_step()): a button changes what goes down the cable. */
static void feed_script(run *r)
{
    gb_cpu_regs regs;

    if (r->script.count == 0u)
        return;
    gb_get_cpu_regs(r->gb, &regs);
    if (rt_script_boundary(&r->script, regs.pc, gb_clock_count(r->gb)))
        set_buttons(r, r->script.pressed);
}

/* Runs one instruction of a console and checks, where a frame ends, the
 * budget and the memory-result stop, as gb_run_frame() runs whole frames
 * (D2). Of two linked consoles it is the one the session names
 * (gb_link_next()), and the session runs it. Returns 0 while the run goes
 * on, 1 once it has ended, or -1 after reporting an error. */
static int step_console(const options *o, run *r)
{
    uint32_t clocks;

    if (r->stopped)
        return 1;
    feed_script(r);
    clocks = r->link != NULL ? gb_link_step(r->link) : gb_step(r->gb);
    if (clocks == 0)
        return run_error("the core ran no clocks", NULL);
    r->elapsed += clocks;
    if (r->link == NULL && o->state_every != 0
        && ++r->since_cut == o->state_every) {
        r->since_cut = 0;
        if (state_buffer == NULL) {
            r->state_size = gb_state_size(r->gb);
            /* With room for an SGB host's, and one byte at least:
             * malloc(0) may return NULL. */
            state_buffer =
                malloc(r->state_size + gb_sgb_state_size(&r->sgb) + 1u);
            if (state_buffer == NULL)
                return run_error("out of memory", NULL);
        }
        if (cut(o, r, state_buffer, r->state_size) != 0)
            return -1;
        r->cuts++;
    }
    /* A core that ends no frame, such as a PPU frozen in STOP that
     * hands over none, still meets the budget: one frame past it. */
    if (r->elapsed >= r->budget + GB_CLOCKS_PER_FRAME)
        return 1;
    if (!r->frame_ended)
        return r->stopped;
    r->frame_ended = 0;
    if (r->sgb_picture)
        sgb_frame(r);
    if (o->stop == STOP_MEMORY && rt_memory_finished(&o->memory, peek, r->gb))
        r->stopped = 1;
    return r->stopped || r->elapsed >= r->budget;
}

/* Judges the battery RAM where the run ends. Returns the verdict, or -1
 * after reporting an error. */
static int judge_battery(const run *r)
{
    size_t size = gb_battery_size(r->gb);
    uint8_t *ram = malloc(size > 0u ? size : 1u);
    rt_battery_diff diff;
    rt_verdict v;

    /* The RAM comes first in the .sav; the time is the RTC footer's, which
     * no dump holds. A cartridge that keeps nothing fails the dump. */
    if (ram == NULL
        || (size > 0u && gb_save_battery(r->gb, ram, size, 0u) != GB_OK)) {
        free(ram);
        return run_error("cannot read the battery RAM", NULL);
    }
    v = rt_battery_verdict(ram, size, r->battery, r->battery_len, &diff);
    free(ram);
    printf("battery: %lu of %lu bytes differ", diff.mismatches,
           (unsigned long)r->battery_len);
    if (diff.mismatches != 0u && diff.actual < 0)
        printf(", first at $%05lX, past the RAM's end",
               (unsigned long)diff.offset);
    else if (diff.mismatches != 0u)
        printf(", first at $%05lX: $%02X, expected $%02X",
               (unsigned long)diff.offset, (unsigned)diff.actual,
               diff.expected);
    printf("\n");
    return v;
}

/* Judges a console whose run has ended. Returns the verdict, or -1 after
 * reporting an error. */
static int judge_console(const options *o, run *r)
{
    if (o->stop == STOP_FRAME && !r->hang)
        r->stopped = 1;
    printf("ran %lu clocks (%lu frames)\n", (unsigned long)r->elapsed,
           (unsigned long)(r->elapsed / GB_CLOCKS_PER_FRAME));
    if (o->state_every != 0 && r->link == NULL)
        printf("state: %lu cuts of %lu bytes, one every %lu instructions\n",
               r->cuts,
               (unsigned long)(r->state_size
                               + (r->sgb_picture ? gb_sgb_state_size(&r->sgb)
                                                 : 0u)),
               o->state_every);
    if (r->hashing)
        rt_hashes_print(&r->hashes, r->link == NULL    ? ""
                                    : r->console == 0u ? "console-1-"
                                                       : "console-2-");
    if (o->state_sha256 && r->link == NULL && print_state_sha256(r) != 0)
        return -1;
    print_details(o, r);

    if (r->hang) {
        printf("hang: illegal opcode $%02X at $%04X\n", r->hang_opcode,
               r->hang_pc);
        return RT_HANG;
    }
    if (!r->stopped)
        return RT_TIMEOUT;
    switch (o->detector) {
    case DET_SERIAL:
        return rt_serial_verdict(&r->serial);
    case DET_MOONEYE: {
        gb_cpu_regs regs;
        gb_get_cpu_regs(r->gb, &regs);
        return rt_mooneye_verdict(&regs);
    }
    case DET_MEMORY:
        return rt_memory_verdict(&o->memory, peek, r->gb);
    case DET_OUTAUDIO: {
        rt_verdict v = rt_outaudio_verdict(&r->outaudio, o->sound);
        printf("outaudio: the mix %s over the last frame (expected %s)\n",
               r->outaudio.changed ? "changed" : "stayed constant",
               o->sound ? "sound" : "silence");
        return v;
    }
    case DET_HEX:
        return rt_hex_verdict(rt_frames_complete(&r->frames), o->hex,
                              rt_model_is_cgb(o->model));
    case DET_BATTERY:
        return judge_battery(r);
    default: {
        rt_framebuffer_diff diff;
        rt_verdict v;

        if (o->colours != RT_COLOURS_NONE) {
            rt_colours_diff cd;

            v = rt_colours_verdict(rt_frames_complete(&r->frames),
                                   r->reference_colours, &cd);
            if (v != RT_PASS)
                printf("framebuffer: %lu pixels differ, first at (%u,%u): "
                       "$%04X, expected colour $%04X\n",
                       cd.mismatches, cd.x, cd.y, (unsigned)cd.actual,
                       (unsigned)cd.expected);
            return v;
        }
        v = rt_framebuffer_verdict(rt_frames_complete(&r->frames), r->reference,
                                   &diff);
        if (v != RT_PASS)
            printf("framebuffer: %lu pixels differ, first at (%u,%u): %u, "
                   "expected shade %u\n",
                   diff.mismatches, diff.x, diff.y, diff.actual, diff.expected);
        return v;
    }
    }
}

/* The files of one console and the memory its core lives in. */
typedef struct assets {
    uint8_t *rom, *boot, *png, *battery;
    size_t rom_len, boot_len, png_len, battery_len;
    void *core_memory;
} assets;

/* Reads a console's files. Returns 1, 0 when one is missing (already
 * reported: the run is skipped), or -1 on an error. */
static int load_assets(const options *o, assets *a)
{
    int status = load_asset("ROM", o->rom, &a->rom, &a->rom_len);

    if (status == 1 && o->boot_rom != NULL)
        status = load_asset("boot ROM", o->boot_rom, &a->boot, &a->boot_len);
    if (status == 1 && o->reference != NULL)
        status = load_asset("reference", o->reference, &a->png, &a->png_len);
    if (status == 1 && o->battery != NULL)
        status = load_asset("battery dump", o->battery, &a->battery,
                            &a->battery_len);
    return status;
}

/* Checks a console's ROM against --rom-sha256, decodes its reference and
 * allocates its core. Returns 0, or -1 after reporting an error. */
static int prepare_console(const options *o, run *r, assets *a)
{
    if (o->rom_sha256 != NULL) {
        char hex[65];
        sha256_hex(a->rom, a->rom_len, hex);
        if (!hex_equal(hex, o->rom_sha256)) {
            fprintf(stderr,
                    "gb-romtest: %s has SHA-256 %s, expected %s: "
                    "refusing to use it\n",
                    o->rom, hex, o->rom_sha256);
            return -1;
        }
    }
    if (a->png != NULL && load_reference(o, r, a->png, a->png_len) != 0)
        return -1;
    if (a->battery != NULL) {
        if (a->battery_len == 0u || o->battery_bytes > a->battery_len)
            return run_error("the dump holds fewer bytes than the test judges",
                             o->battery);
        r->battery = a->battery;
        r->battery_len =
            o->battery_bytes != 0 ? (size_t)o->battery_bytes : a->battery_len;
    }
    a->core_memory = malloc(gb_core_size());
    if (a->core_memory == NULL)
        return run_error("out of memory", NULL);
    return 0;
}

int main(int argc, char **argv)
{
    options o[2];
    assets a[2];
    unsigned count, i, left;
    int status, verdict = RT_PASS, judged[2] = {-1, -1};
    static gb_link_t cable;

    memset(a, 0, sizeof a);
    status = parse_args(argc, argv, &o[0], &o[1], &count);
    if (status != 0)
        return status;
    if (count > 2u) /* never: parse_args() counts the consoles it filled */
        return EXIT_ERROR;
    left = count;

    /* Missing assets first: a missing file is skipped, never failed. */
    status = 1;
    for (i = 0; i < count && status == 1; i++)
        status = load_assets(&o[i], &a[i]);
    if (status <= 0) {
        status = status == 0 ? finish(&o[0], RT_SKIPPED) : EXIT_ERROR;
        goto done;
    }

    status = EXIT_ERROR;
    for (i = 0; i < count; i++) {
        if (prepare_console(&o[i], &consoles[i], &a[i]) != 0
            || start_console(&o[i], &consoles[i], a[i].rom, a[i].rom_len,
                             a[i].boot, a[i].boot_len, a[i].core_memory)
                   != 0)
            goto done;
    }
    if (count == 2u) {
        consoles[1].console = 1u;
        if (gb_link_init(&cable, consoles[0].gb, consoles[1].gb) != GB_OK) {
            run_error("the link library does not link these two models: "
                      "one has no link port",
                      NULL);
            goto done;
        }
        consoles[0].link = consoles[1].link = &cable;
    }
    /* The console holds the CPU for its first 106 frames (gb_sgb.h, D20):
     * no core runs, and each is a frame of the host's, as the SDL3
     * player's loop counts them (src/frontends/sdl3/loop/loop.h). A
     * linked one's pass turn by turn in the session, below. */
    while (count == 1u && consoles[0].sgb_picture
           && gb_sgb_holds_cpu(&consoles[0].sgb))
        sgb_frame(&consoles[0]);
    /* One console runs alone to its end. Two run under the session's
     * rule (see the top of this file; phase-14.md, D6, D7): each is
     * judged where its run ends, and runs on, still plugged in, until
     * the other's has ended too. */
    while (left > 0u) {
        int ended, v;

        i = count == 2u ? gb_link_next(&cable) : 0u;
        if (count == 2u && consoles[i].sgb_picture
            && gb_sgb_holds_cpu(&consoles[i].sgb)) {
            /* Its turn passes with no instruction (gb_link_hold()). */
            if (gb_link_hold(&cable))
                sgb_frame(&consoles[i]);
            ended = 0;
        } else if (judged[i] >= 0) {
            feed_script(&consoles[i]);
            if (gb_link_step(&cable) == 0u) {
                run_error("the core ran no clocks", NULL);
                goto done;
            }
            ended = 0;
        } else {
            ended = step_console(&o[i], &consoles[i]);
        }
        /* Between two turns of the session, whichever console took the
         * last one (phase-14.md, D9). */
        if (count == 2u && o[0].state_every != 0 && ended >= 0
            && ++session_since_cut == o[0].state_every) {
            session_since_cut = 0;
            if (cut_session(&o[0], &cable) != 0)
                goto done;
        }
        if (ended == 0)
            continue;
        if (count == 2u)
            printf("console %u\n", i + 1u);
        printf("rom: %s\n", o[i].rom);
        v = ended < 0 ? -1 : judge_console(&o[i], &consoles[i]);
        if (v < 0)
            goto done;
        if (count == 2u)
            printf("console %u verdict: %s\n", i + 1u,
                   rt_verdict_name((rt_verdict)v));
        judged[i] = v;
        left--;
    }
    /* The run's verdict: pass when both pass, else the first console's
     * if it is not pass, else the second's. */
    for (i = 0; i < count; i++)
        if (verdict == RT_PASS)
            verdict = judged[i];
    if (count == 2u && print_session(&o[0], &cable) != 0)
        goto done;
    status = finish(&o[0], (rt_verdict)verdict);

done:
    free(state_buffer);
    for (i = 0; i < 2u; i++) {
        free(a[i].core_memory);
        free(a[i].battery);
        free(a[i].png);
        free(a[i].boot);
        free(a[i].rom);
    }
    return status;
}
