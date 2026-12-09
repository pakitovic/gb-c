/*
 * gb-headless: the SDL3 frontend's loop with no window and no audio device
 * (docs/research/phase-9.md, D12, D15, D20, D21).
 *
 *   gb-headless --rom FILE [--boot-rom FILE] --budget-frames N
 *               [--input WHEN:BUTTON:press|release]...
 *               [--rewind-at F --rewind-frames N]
 *
 * It runs the ROM through the frontend's own loop (loop/loop.h), paced
 * against an audio queue that never fills, and prints the same two lines
 * as gb-romtest --hashes (tools/common/hashes.h): the SHA-256 of every
 * complete frame and of every audio change the core reports. The run is
 * gb-romtest's: the budget is counted in clocks from the reset and checked
 * where a frame ends, so a test can compare the two programs' lines for
 * the same ROM, boot ROM, budget and input script (D20). It has no stop
 * condition and no detector: it is a player that hashes. The .sav policy
 * is off (D22): nothing is read or written but the ROM and the boot ROM.
 *
 * --input adds one input to the run's input script (tools/common/
 * script.h), which the loop lands at instruction boundaries, as gb-romtest
 * does. --rewind-at F --rewind-frames N goes back N frames once F frames
 * have run, through the loop's rewind buffer, then runs on to the end of
 * the budget: its hashes must equal those of the run without rewind
 * (gate, second criterion). The input script and the hashes are part of
 * each snapshot (gbf_host.extra_size), so a replay goes through the same
 * frames and changes once more and the digests cover the timeline kept.
 * A deterministic core replays to the same digests from any state it
 * once went through, so the rewind is also checked where it lands: the
 * core's clock and the frames hashed must be those it had after the frame
 * it went back to, or the run fails.
 *
 * Exit status: 0 the run ended, 2 usage or configuration error, 77 a ROM
 * or boot ROM is missing (CTest's SKIP_RETURN_CODE).
 */
#include "loop/loop.h"

#include "hashes.h"
#include "script.h"

#include "gb/gb.h"
#include "gb/gb_persist.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define EXIT_ERROR   2
#define EXIT_SKIPPED 77

/* The largest cartridge ROM (MBC5, 8 MiB). */
#define MAX_ROM_SIZE (8ul * 1024ul * 1024ul)

/* The rewind buffer of the headless runs: SameBoy's 120 s of frames
 * (SDL/configuration.c:45) in 64 MiB, plenty for a test's budget. */
#define REWIND_FRAMES 7200u
#define REWIND_MEMORY (64ul * 1024ul * 1024ul)

typedef struct options {
    const char *rom;
    const char *boot_rom;
    unsigned long budget_frames;
    unsigned long rewind_at;
    unsigned long rewind_frames;
} options;

/* What a snapshot keeps besides the core: the script and the digests. */
typedef struct bench {
    rt_script script;
    rt_hashes hashes;
} bench;

static bench state;

static int error(const char *what, const char *arg)
{
    fprintf(stderr, "gb-headless: %s%s%s\n", what, arg ? ": " : "",
            arg ? arg : "");
    return EXIT_ERROR;
}

static int parse_count(const char *text, unsigned long *out)
{
    char *end;
    unsigned long v;

    if (*text < '0' || *text > '9')
        return 0;
    v = strtoul(text, &end, 10);
    if (*end != '\0' || v == 0 || v > 0xFFFFFFFFul)
        return 0;
    *out = v;
    return 1;
}

static int parse_args(int argc, char **argv, options *o)
{
    int i;

    memset(o, 0, sizeof *o);
    for (i = 1; i < argc; i++) {
        const char *opt = argv[i];
        const char *val;

        if (i + 1 >= argc)
            return error("missing value", opt);
        val = argv[++i];
        if (strcmp(opt, "--rom") == 0) {
            o->rom = val;
        } else if (strcmp(opt, "--boot-rom") == 0) {
            o->boot_rom = val;
        } else if (strcmp(opt, "--budget-frames") == 0) {
            if (!parse_count(val, &o->budget_frames))
                return error("--budget-frames needs a number above 0", val);
        } else if (strcmp(opt, "--rewind-at") == 0) {
            if (!parse_count(val, &o->rewind_at))
                return error("--rewind-at needs a number above 0", val);
        } else if (strcmp(opt, "--rewind-frames") == 0) {
            if (!parse_count(val, &o->rewind_frames))
                return error("--rewind-frames needs a number above 0", val);
        } else if (strcmp(opt, "--input") == 0) {
            if (!rt_script_add(&state.script, val))
                return error("bad --input", val);
        } else {
            return error("unknown option", opt);
        }
    }
    if (o->rom == NULL || o->budget_frames == 0) {
        fprintf(stderr, "usage: gb-headless --rom FILE [--boot-rom FILE] "
                        "--budget-frames N\n"
                        "         [--input WHEN:BUTTON:press|release]... "
                        "[--rewind-at F --rewind-frames N]\n");
        return EXIT_ERROR;
    }
    if ((o->rewind_at == 0) != (o->rewind_frames == 0))
        return error("--rewind-at and --rewind-frames go together", NULL);
    return 0;
}

/* Reads a file: 1 read, 0 missing (reported), -1 error (reported). */
static int read_asset(const char *what, const char *path, uint8_t *buffer,
                      size_t capacity, size_t *size)
{
    gb_persist_status s = gb_persist_read_file(path, buffer, capacity, size);

    if (s == GB_PERSIST_NOT_FOUND) {
        printf("skipped: %s %s is missing\n", what, path);
        return 0;
    }
    if (s != GB_PERSIST_OK) {
        error("unreadable or too large", path);
        return -1;
    }
    return 1;
}

/* --- The host ------------------------------------------------------------- */

static size_t queue_never_fills(void *user)
{
    (void)user;
    return 0;
}

static void on_frame(void *user, const gb_pixel *pixels)
{
    bench *b = user;

    rt_hashes_frame(&b->hashes, pixels,
                    (size_t)GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT);
}

static void on_audio_change(void *user, uint64_t clock, gb_audio_what what,
                            uint8_t value)
{
    bench *b = user;

    rt_hashes_audio(&b->hashes, clock, (uint8_t)what, value);
}

static void on_instruction(void *user, uint16_t pc, uint8_t opcode)
{
    bench *b = user;

    (void)pc;
    rt_script_fetched(&b->script, opcode);
}

static int on_boundary(void *user, uint16_t pc, uint64_t clock,
                       uint8_t *pressed)
{
    bench *b = user;

    if (!rt_script_boundary(&b->script, pc, clock))
        return 0;
    *pressed = b->script.pressed;
    return 1;
}

static void save_extra(void *user, uint8_t *bytes)
{
    memcpy(bytes, user, sizeof(bench));
}

static void load_extra(void *user, const uint8_t *bytes)
{
    memcpy(user, bytes, sizeof(bench));
}

/* --- Main ----------------------------------------------------------------- */

static int run(const options *o, const uint8_t *rom, size_t rom_size,
               const uint8_t *boot, size_t boot_size, void *core_memory,
               void *rewind_memory, gbf_loop *loop)
{
    gbf_host host;
    uint64_t budget = (uint64_t)o->budget_frames * GB_CLOCKS_PER_FRAME;
    unsigned long frames = 0;
    char text[RT_HASHES_TEXT_SIZE];
    /* After each frame up to --rewind-at: the core's clock and the frames
     * hashed, to check where the rewind lands. */
    uint64_t *clock_at = NULL, *hashed_at = NULL;
    int status = 0;

    memset(&host, 0, sizeof host);
    host.user = &state;
    host.audio_queued = queue_never_fills;
    host.frame = on_frame;
    host.audio_change = on_audio_change;
    host.instruction = on_instruction;
    /* Instruction by instruction only with a script (D20). */
    if (state.script.count > 0u)
        host.boundary = on_boundary;
    host.extra_size = sizeof(bench);
    host.save_extra = save_extra;
    host.load_extra = load_extra;
    if (gbf_loop_init(loop, core_memory, &host, rewind_memory, REWIND_MEMORY,
                      REWIND_FRAMES)
        != 0)
        return error("the loop did not start", NULL);
    rt_hashes_init(&state.hashes);
    if (gbf_loop_load(loop, rom, rom_size, boot, boot_size) != GB_OK)
        return error("the core rejected the ROM or boot ROM", o->rom);

    if (o->rewind_at > 0) {
        clock_at = calloc(o->rewind_at + 1u, sizeof *clock_at);
        hashed_at = calloc(o->rewind_at + 1u, sizeof *hashed_at);
        if (clock_at == NULL || hashed_at == NULL) {
            free(clock_at);
            free(hashed_at);
            return error("out of memory", NULL);
        }
    }

    printf("rom: %s\n", o->rom);
    while (status == 0 && gb_clock_count(gbf_loop_core(loop)) < budget) {
        if (gbf_loop_pace(loop, 1u) == 0u) {
            status = error("the loop ran no frame", NULL);
            break;
        }
        if (++frames > o->rewind_at)
            continue;
        clock_at[frames] = gb_clock_count(gbf_loop_core(loop));
        hashed_at[frames] = state.hashes.frame_count;
        if (frames == o->rewind_at) {
            unsigned gone = gbf_loop_rewind(loop, (unsigned)o->rewind_frames);
            unsigned long back = frames - gone;
            printf("rewound %u frames after frame %lu\n", gone, frames);
            if (gone == 0u
                || gb_clock_count(gbf_loop_core(loop)) != clock_at[back]
                || state.hashes.frame_count != hashed_at[back])
                status = error("the rewind landed on the wrong frame", NULL);
        }
    }
    free(clock_at);
    free(hashed_at);
    if (status != 0)
        return status;
    printf("ran %lu clocks (%lu frames)\n",
           (unsigned long)gb_clock_count(gbf_loop_core(loop)),
           (unsigned long)(gb_clock_count(gbf_loop_core(loop))
                           / GB_CLOCKS_PER_FRAME));
    rt_hashes_format(&state.hashes, text);
    fputs(text, stdout);
    return 0;
}

int main(int argc, char **argv)
{
    options o;
    uint8_t *rom = NULL, *boot = NULL;
    size_t rom_size = 0, boot_size = 0;
    void *core_memory = NULL, *rewind_memory = NULL;
    gbf_loop *loop = NULL;
    int status;

    rt_script_init(&state.script);
    status = parse_args(argc, argv, &o);
    if (status != 0)
        return status;

    status = EXIT_ERROR;
    rom = malloc(MAX_ROM_SIZE);
    boot = malloc(GB_DMG_BOOT_ROM_SIZE);
    core_memory = malloc(gb_core_size());
    rewind_memory = malloc(REWIND_MEMORY);
    loop = malloc(sizeof *loop);
    if (rom == NULL || boot == NULL || core_memory == NULL
        || rewind_memory == NULL || loop == NULL) {
        error("out of memory", NULL);
        goto done;
    }
    status = read_asset("ROM", o.rom, rom, MAX_ROM_SIZE, &rom_size);
    if (status == 1 && o.boot_rom != NULL)
        status = read_asset("boot ROM", o.boot_rom, boot, GB_DMG_BOOT_ROM_SIZE,
                            &boot_size);
    if (status <= 0) {
        status = status == 0 ? EXIT_SKIPPED : EXIT_ERROR;
        goto done;
    }
    status = run(&o, rom, rom_size, o.boot_rom != NULL ? boot : NULL, boot_size,
                 core_memory, rewind_memory, loop);

done:
    free(loop);
    free(rewind_memory);
    free(core_memory);
    free(boot);
    free(rom);
    return status;
}
