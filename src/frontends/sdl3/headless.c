/*
 * gb-headless: the SDL3 frontend's loop with no window and no audio device
 * (docs/research/phase-9.md, D12, D15, D20, D21).
 *
 *   gb-headless --rom FILE [--boot-rom FILE] --budget-frames N
 *               [--model dmg-0|dmg-a|dmg-b|dmg-c|mgb|mgl|sgb|sgb-ntsc|sgb-pal
 *                       |sgb2]
 *               [--input WHEN:BUTTON:press|release]...
 *               [--rewind-at F --rewind-frames N]
 *               [--save-state-at F FILE | --state FILE]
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
 * --model names the model the core is set up as, the DMG-B when not given
 * (tools/common/model.h; docs/research/phase-12.md, D7). On an SGB model
 * the loop hosts the core with the Super Game Boy library (loop.h): a
 * frame's digest takes the core's pixels and then the library's 256x224
 * picture, as gb-romtest's, the 106 frames the console holds the CPU
 * included, and a state file carries the library's state after the
 * core's (docs/research/phase-13.md, D15, D20).
 *
 * --border prints one more line, "border-sha256: " and the digest of a
 * 256x224 picture's colours around its middle 160x144: on an SGB model,
 * of the last picture the library composed; on any other, of the border
 * the player would borrow for the ROM (loop/border.h; phase-13.md, D25),
 * looked for on a throwaway SGB with no boot ROM before the run, or
 * "border: none" when the ROM has none. The run's own digests are those
 * of a run without it: the throwaway core is not the running one.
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
 * --save-state-at F FILE saves a state file (the persistence library's
 * envelope around gb_save_state(), include/gb/gb_persist.h) once F frames
 * have run, then runs on and prints, besides the two lines of the whole
 * run, the digests of what followed the save, each line prefixed by
 * "state-". --state FILE starts instead from such a file, loaded with the
 * rewind's protocol (gbf_loop_load_state()) into a new core with the same
 * ROM, and runs on to the end of the budget, which still counts from the
 * reset: its two lines must equal the first run's "state-" lines (gate,
 * first criterion; docs/research/phase-11.md, D22). The input script
 * resumes from the handoff (rt_script_resume()): an input after LD B,B or
 * LD C,C, and a clock input with a boot ROM, whose handoff clock the state
 * does not tell, are refused with --state.
 *
 * Exit status: 0 the run ended, 2 usage or configuration error, 77 a ROM
 * or boot ROM is missing (CTest's SKIP_RETURN_CODE).
 */
#include "loop/border.h"
#include "loop/loop.h"

#include "hashes.h"
#include "model.h"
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
    rt_model model; /* --model; the DMG-B when not given */
    unsigned long budget_frames;
    unsigned long rewind_at;
    unsigned long rewind_frames;
    unsigned long save_at;  /* --save-state-at: the frame */
    const char *save_file;  /* --save-state-at: the file */
    const char *state_file; /* --state */
    int border;             /* --border */
} options;

/* What a snapshot keeps besides the core: the script and the digests, and
 * with --save-state-at those of what follows the save. */
typedef struct bench {
    rt_script script;
    rt_hashes hashes;
    rt_hashes after;
    int after_on;
} bench;

static bench state;
/* The loop, for the frame hook: an SGB's picture is read from it. */
static gbf_loop *hashed_loop;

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
    o->model = RT_MODEL_DMG_B;
    for (i = 1; i < argc; i++) {
        const char *opt = argv[i];
        const char *val;

        if (strcmp(opt, "--border") == 0) { /* the one with no value */
            o->border = 1;
            continue;
        }
        if (i + 1 >= argc)
            return error("missing value", opt);
        val = argv[++i];
        if (strcmp(opt, "--save-state-at") == 0) {
            if (!parse_count(val, &o->save_at))
                return error("--save-state-at needs a number above 0", val);
            if (i + 1 >= argc)
                return error("--save-state-at needs a file", NULL);
            o->save_file = argv[++i];
        } else if (strcmp(opt, "--state") == 0) {
            o->state_file = val;
        } else if (strcmp(opt, "--rom") == 0) {
            o->rom = val;
        } else if (strcmp(opt, "--boot-rom") == 0) {
            o->boot_rom = val;
        } else if (strcmp(opt, "--model") == 0) {
            o->model = rt_model_parse(val);
            if (o->model == RT_MODEL_NONE)
                return error("unknown model", val);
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
                        "         [--model " RT_MODEL_NAMES "]\n"
                        "         [--input WHEN:BUTTON:press|release]... "
                        "[--rewind-at F --rewind-frames N]\n"
                        "         [--save-state-at F FILE | --state FILE] "
                        "[--border]\n");
        return EXIT_ERROR;
    }
    if ((o->rewind_at == 0) != (o->rewind_frames == 0))
        return error("--rewind-at and --rewind-frames go together", NULL);
    if ((o->save_file != NULL) + (o->state_file != NULL) + (o->rewind_at != 0)
        > 1)
        return error("--rewind-at, --save-state-at and --state go apart", NULL);
    if (o->save_at >= o->budget_frames && o->save_file != NULL)
        return error("--save-state-at must be below --budget-frames", NULL);
    if (o->state_file != NULL) {
        size_t k;

        for (k = 0; k < state.script.count; k++) {
            const rt_input *in = &state.script.inputs[k];

            if (in->trigger != RT_TRIGGER_CLOCK || o->boot_rom != NULL)
                return error("--state takes clock inputs only, and none "
                             "with a boot ROM",
                             NULL);
        }
    }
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
    static uint16_t both[GB_SGB_SCREEN + GBF_SGB_PIXELS];
    bench *b = user;
    const uint16_t *picture = gbf_loop_sgb_picture(hashed_loop);
    size_t count = (size_t)GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT;

    if (picture != NULL) { /* an SGB: the core's frame, then its host's */
        memcpy(both, pixels, GB_SGB_SCREEN * sizeof both[0]);
        memcpy(both + GB_SGB_SCREEN, picture, GBF_SGB_PIXELS * sizeof both[0]);
        pixels = both;
        count = sizeof both / sizeof both[0];
    }
    rt_hashes_frame(&b->hashes, pixels, count);
    if (b->after_on)
        rt_hashes_frame(&b->after, pixels, count);
}

static void on_audio_change(void *user, uint64_t clock, gb_audio_what what,
                            uint8_t value)
{
    bench *b = user;

    rt_hashes_audio(&b->hashes, clock, (uint8_t)what, value);
    if (b->after_on)
        rt_hashes_audio(&b->after, clock, (uint8_t)what, value);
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

/* --- Save states ---------------------------------------------------------- */

/* Writes the loop's core to path inside the envelope, for the ROM whose
 * SHA-256 is rom_sha256, and after it an SGB's library (gb_persist.h).
 * Returns 0, or EXIT_ERROR (reported). */
static int save_state(gbf_loop *loop, const uint8_t *rom_sha256,
                      const char *path)
{
    const gb_core_t *gb = gbf_loop_core(loop);
    const gb_sgb_t *sgb = gbf_loop_sgb(loop);
    size_t size = gb_state_size(gb), host = gb_sgb_state_size(sgb);
    size_t all = GB_PERSIST_STATE_HEADER_SIZE + size + host;
    uint8_t *file = malloc(all);
    int status = 0;

    if (file == NULL)
        return error("out of memory", NULL);
    if (gb_persist_state_header(rom_sha256, size, file, all) != GB_PERSIST_OK
        || gb_save_state(gb, file + GB_PERSIST_STATE_HEADER_SIZE, size) != GB_OK
        || (sgb != NULL
            && !gb_sgb_save_state(
                sgb, file + GB_PERSIST_STATE_HEADER_SIZE + size, host))
        || gb_persist_write_file(path, file, all) != GB_PERSIST_OK)
        status = error("the state was not saved", path);
    free(file);
    return status;
}

/* Starts the loop from the state file at path. Returns 0, or EXIT_ERROR
 * (reported). */
static int load_state(gbf_loop *loop, const uint8_t *rom_sha256,
                      const char *path)
{
    const gb_sgb_t *sgb = gbf_loop_sgb(loop);
    size_t capacity = GB_PERSIST_STATE_HEADER_SIZE
                      + gb_state_size(gbf_loop_core(loop))
                      + gb_sgb_state_size(sgb);
    uint8_t *file = malloc(capacity);
    const uint8_t *core_state = NULL, *host = NULL;
    size_t file_size, state_size, host_size = 0;
    int status = 0;

    if (file == NULL)
        return error("out of memory", NULL);
    /* Only an SGB's file has a block after the core's state. */
    if (gb_persist_read_file(path, file, capacity, &file_size) != GB_PERSIST_OK
        || gb_persist_state_open(rom_sha256, file, file_size, &core_state,
                                 &state_size, sgb != NULL ? &host : NULL,
                                 sgb != NULL ? &host_size : NULL)
               != GB_PERSIST_OK
        || gbf_loop_load_state(loop, core_state, state_size, host, host_size)
               != GB_OK)
        status = error("the state was refused", path);
    free(file);
    return status;
}

/* Prints the digests of what followed the save, each line prefixed. */
static void print_after(void)
{
    char text[RT_HASHES_TEXT_SIZE];
    const char *line = text;

    rt_hashes_format(&state.after, text);
    while (*line != '\0') {
        const char *end = strchr(line, '\n');
        size_t length = end != NULL ? (size_t)(end - line) + 1u : strlen(line);

        printf("state-%.*s", (int)length, line);
        line += length;
    }
}

/* --- The border ----------------------------------------------------------- */

/* Prints the digest of a 256x224 picture's colours around its middle
 * 160x144, two bytes a colour, low first. */
static int print_border(const uint16_t *picture)
{
    uint8_t *bytes = malloc(GBF_SGB_PIXELS * 2u);
    uint8_t digest[GB_PERSIST_SHA256_SIZE];
    size_t n = 0, i;

    if (bytes == NULL)
        return error("out of memory", NULL);
    for (i = 0; i < GBF_SGB_PIXELS; i++) {
        size_t x = i % GB_SGB_WIDTH, y = i / GB_SGB_WIDTH;

        if (x >= GB_SGB_LEFT && x < GB_SGB_LEFT + GB_SCREEN_WIDTH
            && y >= GB_SGB_TOP && y < GB_SGB_TOP + GB_SCREEN_HEIGHT)
            continue;
        bytes[n++] = (uint8_t)(picture[i] & 0xFFu);
        bytes[n++] = (uint8_t)(picture[i] >> 8);
    }
    gb_persist_sha256(bytes, n, digest);
    free(bytes);
    printf("border-sha256: ");
    for (i = 0; i < sizeof digest; i++)
        printf("%02x", digest[i]);
    printf("\n");
    return 0;
}

/* --border on a model that is not an SGB: the border the player would
 * borrow for this ROM (loop/border.h; D25), on a throwaway loop and core
 * of its own, with no boot ROM. */
static int borrow_border(const uint8_t *rom, size_t rom_size)
{
    gbf_loop *spare = malloc(sizeof *spare);
    void *core = malloc(gb_core_size());
    uint16_t *picture = malloc(GBF_SGB_PIXELS * sizeof *picture);
    int status = 0;

    if (spare == NULL || core == NULL || picture == NULL)
        status = error("out of memory", NULL);
    else if (gbf_border_borrow(spare, core, rom, rom_size, NULL, 0, picture))
        status = print_border(picture);
    else
        printf("border: none\n");
    free(picture);
    free(core);
    free(spare);
    return status;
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
    uint8_t rom_sha256[GB_PERSIST_SHA256_SIZE];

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
    host.model = (gb_model)rt_model_core(o->model);
    if (gbf_loop_init(loop, core_memory, &host, rewind_memory, REWIND_MEMORY,
                      REWIND_FRAMES)
        != 0)
        return error("the core does not run the model",
                     rt_model_name(o->model));
    hashed_loop = loop;
    rt_hashes_init(&state.hashes);
    if (gbf_loop_load(loop, rom, rom_size, boot, boot_size) != GB_OK)
        return error("the core rejected the ROM or boot ROM", o->rom);
    gb_persist_sha256(rom, rom_size, rom_sha256);
    /* As the player does when the ROM starts: the running loop is not
     * part of it. */
    if (o->border && gbf_loop_sgb(loop) == NULL
        && borrow_border(rom, rom_size) != 0)
        return EXIT_ERROR;
    if (o->state_file != NULL) {
        if (load_state(loop, rom_sha256, o->state_file) != 0)
            return EXIT_ERROR;
        /* Without a boot ROM the handoff is the reset, at clock 0. The
         * digests start after the state, as the saving run's "state-"
         * ones: what the reset reported before it is not part of them. */
        rt_script_resume(&state.script, 0u);
        rt_hashes_init(&state.hashes);
    }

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
        ++frames;
        if (o->save_file != NULL && frames == o->save_at) {
            status = save_state(loop, rom_sha256, o->save_file);
            rt_hashes_init(&state.after);
            state.after_on = 1;
            printf("saved a state after frame %lu\n", frames);
        }
        if (frames > o->rewind_at)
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
    if (state.after_on)
        print_after();
    /* --border on an SGB: the border it shows now. */
    if (o->border && gbf_loop_sgb_picture(loop) != NULL)
        return print_border(gbf_loop_sgb_picture(loop));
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
