/*
 * gb-headless: the SDL3 frontend's loop with no window and no audio device
 * (docs/research/phase-9.md, D12, D15, D20, D21).
 *
 *   gb-headless --rom FILE [--boot-rom FILE] --budget-frames N
 *               [--model dmg-0|dmg-a|dmg-b|dmg-c|mgb|mgl|sgb|sgb-ntsc|sgb-pal
 *                       |sgb2|cgb-0|cgb-a|cgb-b|cgb-c|cgb-d|cgb-e|agb-a]
 *               [--input WHEN:BUTTON:press|release]...
 *               [--rewind-at F --rewind-frames N]
 *               [--save-state-at F FILE | --state FILE]
 *               [--rom2 FILE [--boot-rom FILE] [--model MODEL]
 *                [--input WHEN:BUTTON:press|release]...]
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
 * --border, on a model that is not an SGB, prints one more line,
 * "border-sha256: " and the digest of the colours, around the middle
 * 160x144 of a 256x224 picture, of the border the player would borrow
 * for the ROM (loop/border.h; phase-13.md, D25), looked for on a
 * throwaway SGB with no boot ROM before the run, or "border: none" when
 * the ROM has none. The run's own digests are those of a run without it:
 * the throwaway core is not the running one.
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
 * --rom2 names the ROM of a second console, joined to the first by a
 * cable (loop/pair.h, gbf_pair; docs/research/phase-14.md, D6, D7, D9,
 * "Step 4 as built"). --boot-rom, --model and --input after it are the
 * second console's, as in gb-romtest; the budget is the run's. The two
 * run under the link library's session, the console that is behind one
 * instruction at a time, and the run is gb-romtest --rom2's: a console's
 * run ends where one of its frames ends with its budget spent, and it
 * stays plugged in, running on, until the other's has ended too. Each
 * console prints its lines where its run ends, after a line "console 1"
 * or "console 2", its digests with "console-1-" or "console-2-" before
 * each, which must equal gb-romtest's for the same run. --save-state-at
 * F FILE saves the session's state (gb_persist.h, "Linked session's
 * state") once the first console has run F frames, wherever the second
 * then stands, and --state FILE starts from one. The picture a console
 * was drawing when the state was taken belongs to the host, not to the
 * state, so the frames digests after a state leave out the first frame
 * each console ends: the loading run's must equal the saving run's
 * "console-N-state-" lines. The run ends with a line "state-sha256: ",
 * the digest of the session's state there, both cores' and then the
 * cable's block, as gb-romtest --state-sha256 prints it. --rewind-at and
 * --border take one console. An SGB on the NTSC or PAL clock is not
 * linked: it has no port (D8). A linked SGB2 has its host: the 106
 * frames it holds the CPU pass in the session ("Step 4b as built") and
 * count as its frames, and its host's state follows its core's in its
 * file of the session and in the digest, and one more line,
 * "cores-sha256: ", has the digest of the two cores' states and the
 * cable's block alone, as gb-romtest prints it.
 *
 * Exit status: 0 the run ended, 2 usage or configuration error, 77 a ROM
 * or boot ROM is missing (CTest's SKIP_RETURN_CODE).
 */
#include "loop/border.h"
#include "loop/loop.h"
#include "loop/pair.h"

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
    /* --rom2: the second console's ROM, boot ROM and model. */
    const char *rom2;
    const char *boot_rom2;
    rt_model model2;
} options;

/* What a snapshot keeps besides the core: the script and the digests, and
 * with --save-state-at those of what follows the save. */
typedef struct bench {
    rt_script script;
    rt_hashes hashes;
    rt_hashes after;
    int after_on;
    /* Two linked consoles: the next frame is left out of hashes, or of
     * after, since its top was drawn before the state (see above). */
    int skip_frame, skip_after;
    /* The console's loop, for the frame hook: an SGB's picture is read
     * from it. */
    gbf_loop *loop;
} bench;

/* One for each console: the first, and --rom2's. */
static bench benches[2];
#define state benches[0]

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
    o->model = o->model2 = RT_MODEL_DMG_B;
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
        if (strcmp(opt, "--rom2") == 0) {
            if (o->rom2 != NULL)
                return error("--rom2 given twice", val);
            o->rom2 = val;
        } else if (o->rom2 != NULL && strcmp(opt, "--boot-rom") == 0) {
            o->boot_rom2 = val;
        } else if (o->rom2 != NULL && strcmp(opt, "--model") == 0) {
            o->model2 = rt_model_parse(val);
            if (o->model2 == RT_MODEL_NONE)
                return error("unknown model", val);
        } else if (o->rom2 != NULL && strcmp(opt, "--input") == 0) {
            if (!rt_script_add(&benches[1].script, val))
                return error("bad --input", val);
        } else if (strcmp(opt, "--save-state-at") == 0) {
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
                        "[--border]\n"
                        "         [--rom2 FILE [--boot-rom FILE] "
                        "[--model MODEL] [--input ...]...]\n");
        return EXIT_ERROR;
    }
    if (o->rom2 != NULL && (o->rewind_at != 0 || o->border))
        return error("--rewind-at and --border take one console", NULL);
    if ((o->rewind_at == 0) != (o->rewind_frames == 0))
        return error("--rewind-at and --rewind-frames go together", NULL);
    if ((o->save_file != NULL) + (o->state_file != NULL) + (o->rewind_at != 0)
        > 1)
        return error("--rewind-at, --save-state-at and --state go apart", NULL);
    if (o->save_at >= o->budget_frames && o->save_file != NULL)
        return error("--save-state-at must be below --budget-frames", NULL);
    if (o->state_file != NULL) {
        unsigned c;
        size_t k;

        for (c = 0; c < 2u; c++) {
            const char *boot = c == 0u ? o->boot_rom : o->boot_rom2;

            for (k = 0; k < benches[c].script.count; k++) {
                const rt_input *in = &benches[c].script.inputs[k];

                if (in->trigger != RT_TRIGGER_CLOCK || boot != NULL)
                    return error("--state takes clock inputs only, and none "
                                 "with a boot ROM",
                                 NULL);
            }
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
    const uint16_t *picture =
        b->loop != NULL ? gbf_loop_sgb_picture(b->loop) : NULL;
    size_t count = (size_t)GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT;

    if (picture != NULL) { /* an SGB: the core's frame, then its host's */
        memcpy(both, pixels, GB_SGB_SCREEN * sizeof both[0]);
        memcpy(both + GB_SGB_SCREEN, picture, GBF_SGB_PIXELS * sizeof both[0]);
        pixels = both;
        count = sizeof both / sizeof both[0];
    }
    if (b->skip_frame)
        b->skip_frame = 0;
    else
        rt_hashes_frame(&b->hashes, pixels, count);
    if (b->after_on && b->skip_after)
        b->skip_after = 0;
    else if (b->after_on)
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

/* --- Two linked consoles ---------------------------------------------------
 */

/* The files of the two consoles, the memory of their cores and their
 * loops. */
typedef struct linked {
    const uint8_t *rom[2], *boot[2];
    size_t rom_size[2], boot_size[2];
    void *core_memory[2];
    gbf_loop *loop[2];
    uint8_t rom_sha256[2][GB_PERSIST_SHA256_SIZE];
    gbf_pair pair;
} linked;

/* Writes the session to path: the session's header, the cable's block
 * and each console's state file, its envelope around its core's state
 * (gb_persist.h). Returns 0, or EXIT_ERROR (reported). */
static int save_session(linked *k, const char *path)
{
    size_t size[2], all = GB_PERSIST_SESSION_HEADER_SIZE + GB_LINK_STATE_SIZE;
    uint8_t *file, *at;
    int ok;
    unsigned c;

    for (c = 0; c < 2u; c++) {
        size[c] = GB_PERSIST_STATE_HEADER_SIZE
                  + gb_state_size(gbf_loop_core(k->loop[c]))
                  + gb_sgb_state_size(gbf_loop_sgb(k->loop[c]));
        all += size[c];
    }
    file = malloc(all);
    if (file == NULL)
        return error("out of memory", NULL);
    at = file + GB_PERSIST_SESSION_HEADER_SIZE;
    ok = gb_persist_session_header(GB_LINK_STATE_SIZE, size, file, all)
             == GB_PERSIST_OK
         && gb_link_save_state(gbf_pair_link(&k->pair), at, GB_LINK_STATE_SIZE);
    at += GB_LINK_STATE_SIZE;
    for (c = 0; c < 2u && ok; c++) {
        const gb_sgb_t *sgb = gbf_loop_sgb(k->loop[c]);
        size_t core = gb_state_size(gbf_loop_core(k->loop[c]));
        uint8_t *bytes = at + GB_PERSIST_STATE_HEADER_SIZE;

        ok = gb_persist_state_header(k->rom_sha256[c], core, at, size[c])
                 == GB_PERSIST_OK
             && gb_save_state(gbf_loop_core(k->loop[c]), bytes, core) == GB_OK
             && (sgb == NULL
                 || gb_sgb_save_state(sgb, bytes + core,
                                      gb_sgb_state_size(sgb)));
        at += size[c];
    }
    ok = ok && gb_persist_write_file(path, file, all) == GB_PERSIST_OK;
    free(file);
    return ok ? 0 : error("the session's state was not saved", path);
}

/* Starts the pair from the session file at path. Returns 0, or
 * EXIT_ERROR (reported). */
static int load_session(linked *k, const char *path)
{
    size_t capacity = GB_PERSIST_SESSION_HEADER_SIZE + GB_LINK_STATE_SIZE;
    const uint8_t *cable = NULL, *part[2] = {NULL, NULL}, *core[2];
    size_t file_size, cable_size = 0, part_size[2] = {0, 0}, core_size[2];
    const uint8_t *host[2] = {NULL, NULL};
    size_t host_size[2] = {0, 0};
    uint8_t *file;
    int ok;
    unsigned c;

    for (c = 0; c < 2u; c++)
        capacity += GB_PERSIST_STATE_HEADER_SIZE
                    + gb_state_size(gbf_loop_core(k->loop[c]))
                    + gb_sgb_state_size(gbf_loop_sgb(k->loop[c]));
    file = malloc(capacity);
    if (file == NULL)
        return error("out of memory", NULL);
    ok = gb_persist_read_file(path, file, capacity, &file_size) == GB_PERSIST_OK
         && gb_persist_session_open(file, file_size, &cable, &cable_size, part,
                                    part_size)
                == GB_PERSIST_OK;
    /* Only an SGB2's file has a block after the core's state. */
    for (c = 0; c < 2u && ok; c++) {
        int hosted = gbf_loop_sgb(k->loop[c]) != NULL;

        ok = gb_persist_state_open(k->rom_sha256[c], part[c], part_size[c],
                                   &core[c], &core_size[c],
                                   hosted ? &host[c] : NULL,
                                   hosted ? &host_size[c] : NULL)
             == GB_PERSIST_OK;
    }
    ok = ok
         && gbf_pair_load_state(&k->pair, core, core_size, host, host_size,
                                cable, cable_size)
                == GB_OK;
    free(file);
    return ok ? 0 : error("the session's state was refused", path);
}

/* The lines of a console whose run has ended. */
static void print_console(unsigned c, const char *rom, gbf_loop *loop)
{
    static const char *const prefix[2] = {"console-1-", "console-2-"};
    static const char *const after[2] = {"console-1-state-",
                                         "console-2-state-"};
    unsigned long clocks = (unsigned long)gb_clock_count(gbf_loop_core(loop));

    printf("console %u\nrom: %s\nran %lu clocks (%lu frames)\n", c + 1u, rom,
           clocks, clocks / GB_CLOCKS_PER_FRAME);
    rt_hashes_print(&benches[c].hashes, prefix[c]);
    if (benches[c].after_on)
        rt_hashes_print(&benches[c].after, after[c]);
}

/* Prints the digest of the session's state where the run ends, each
 * console's, its core's and then its host's when it has one, and then
 * the cable's block, as gb-romtest --state-sha256 prints it for the same
 * run. Returns 0, or EXIT_ERROR (reported). */
static int print_session_digest(linked *k)
{
    size_t core[2], host[2], all = GB_LINK_STATE_SIZE, i;
    uint8_t digest[GB_PERSIST_SHA256_SIZE];
    uint8_t *bytes, *at;
    int ok = 1;
    unsigned c;

    for (c = 0; c < 2u; c++) {
        core[c] = gb_state_size(gbf_loop_core(k->loop[c]));
        host[c] = gb_sgb_state_size(gbf_loop_sgb(k->loop[c]));
        all += core[c] + host[c];
    }
    bytes = malloc(all);
    if (bytes == NULL)
        return error("out of memory", NULL);
    at = bytes;
    for (c = 0; c < 2u && ok; c++) {
        const gb_sgb_t *sgb = gbf_loop_sgb(k->loop[c]);

        ok = gb_save_state(gbf_loop_core(k->loop[c]), at, core[c]) == GB_OK
             && (sgb == NULL || gb_sgb_save_state(sgb, at + core[c], host[c]));
        at += core[c] + host[c];
    }
    ok = ok
         && gb_link_save_state(gbf_pair_link(&k->pair), at, GB_LINK_STATE_SIZE);
    if (ok) {
        gb_persist_sha256(bytes, all, digest);
        printf("state-sha256: ");
        for (i = 0; i < sizeof digest; i++)
            printf("%02x", digest[i]);
        printf(" (%lu bytes)\n", (unsigned long)all);
    }
    if (ok && host[0] + host[1] != 0u) {
        /* With a host, the cores' states and the cable's block once
         * more without it, as gb-romtest prints them: the bytes of the
         * session that do not follow the samples rendered. */
        all -= host[0] + host[1];
        memmove(bytes + core[0], bytes + core[0] + host[0],
                all - core[0] + host[1]);
        memmove(bytes + core[0] + core[1], bytes + core[0] + core[1] + host[1],
                GB_LINK_STATE_SIZE);
        gb_persist_sha256(bytes, all, digest);
        printf("cores-sha256: ");
        for (i = 0; i < sizeof digest; i++)
            printf("%02x", digest[i]);
        printf(" (%lu bytes)\n", (unsigned long)all);
    }
    free(bytes);
    return ok ? 0 : error("the session's state was not saved", NULL);
}

static int run_pair(const options *o, linked *k)
{
    uint64_t budget = (uint64_t)o->budget_frames * GB_CLOCKS_PER_FRAME;
    unsigned long frames = 0;
    unsigned c, left = 2u;
    int done[2] = {0, 0};

    for (c = 0; c < 2u; c++) {
        rt_model model = c == 0u ? o->model : o->model2;
        gbf_host host;

        memset(&host, 0, sizeof host);
        benches[c].loop = k->loop[c];
        host.user = &benches[c];
        host.audio_queued = queue_never_fills;
        host.frame = on_frame;
        host.audio_change = on_audio_change;
        host.instruction = on_instruction;
        if (benches[c].script.count > 0u)
            host.boundary = on_boundary;
        host.model = (gb_model)rt_model_core(model);
        /* No rewind buffer: a session's rewind is the player's (D12). */
        if (gbf_loop_init(k->loop[c], k->core_memory[c], &host, NULL, 0u, 0u)
            != 0)
            return error("the core does not run the model",
                         rt_model_name(model));
        rt_hashes_init(&benches[c].hashes);
        if (gbf_loop_load(k->loop[c], k->rom[c], k->rom_size[c], k->boot[c],
                          k->boot_size[c])
            != GB_OK)
            return error("the core rejected the ROM or boot ROM",
                         c == 0u ? o->rom : o->rom2);
        gb_persist_sha256(k->rom[c], k->rom_size[c], k->rom_sha256[c]);
    }
    if (gbf_pair_init(&k->pair, k->loop[0], k->loop[1]) != 0)
        return error("these two models are not linked: the SGB has no link "
                     "port",
                     NULL);
    if (o->state_file != NULL) {
        if (load_session(k, o->state_file) != 0)
            return EXIT_ERROR;
        for (c = 0; c < 2u; c++) {
            rt_script_resume(&benches[c].script, 0u);
            rt_hashes_init(&benches[c].hashes);
            benches[c].skip_frame = 1;
        }
    }
    while (left > 0u) {
        int ended;

        c = gbf_pair_step(&k->pair, &ended);
        if (!ended)
            continue;
        if (c == 0u && o->save_file != NULL && ++frames == o->save_at) {
            unsigned b;

            if (save_session(k, o->save_file) != 0)
                return EXIT_ERROR;
            for (b = 0; b < 2u; b++) {
                rt_hashes_init(&benches[b].after);
                benches[b].after_on = benches[b].skip_after = 1;
            }
            /* A master's SC reads bits 7 and 0 set while its byte is
             * under way. */
            printf(
                "saved the session after frame %lu of console 1%s\n", frames,
                (gb_peek(gbf_loop_core(k->loop[0]), 0xFF02u) & 0x81u) == 0x81u
                        || (gb_peek(gbf_loop_core(k->loop[1]), 0xFF02u) & 0x81u)
                               == 0x81u
                    ? ", with a byte in flight"
                    : "");
        }
        if (!done[c] && gb_clock_count(gbf_loop_core(k->loop[c])) >= budget) {
            print_console(c, c == 0u ? o->rom : o->rom2, k->loop[c]);
            done[c] = 1;
            left--;
        }
    }
    return print_session_digest(k);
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
    state.loop = loop;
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
        rt_hashes_print(&state.after, "state-");
    return 0;
}

int main(int argc, char **argv)
{
    options o;
    uint8_t *rom = NULL, *boot = NULL, *rom2 = NULL, *boot2 = NULL;
    linked *k = NULL;
    size_t rom_size = 0, boot_size = 0;
    void *core_memory = NULL, *rewind_memory = NULL;
    gbf_loop *loop = NULL;
    int status;

    rt_script_init(&benches[0].script);
    rt_script_init(&benches[1].script);
    status = parse_args(argc, argv, &o);
    if (status != 0)
        return status;

    status = EXIT_ERROR;
    rom = malloc(MAX_ROM_SIZE);
    boot = malloc(GB_CGB_BOOT_ROM_SIZE);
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
        status = read_asset("boot ROM", o.boot_rom, boot, GB_CGB_BOOT_ROM_SIZE,
                            &boot_size);
    if (status <= 0) {
        status = status == 0 ? EXIT_SKIPPED : EXIT_ERROR;
        goto done;
    }
    if (o.rom2 == NULL) {
        status = run(&o, rom, rom_size, o.boot_rom != NULL ? boot : NULL,
                     boot_size, core_memory, rewind_memory, loop);
        goto done;
    }
    status = EXIT_ERROR;
    rom2 = malloc(MAX_ROM_SIZE);
    boot2 = malloc(GB_CGB_BOOT_ROM_SIZE);
    k = calloc(1, sizeof *k);
    if (rom2 == NULL || boot2 == NULL || k == NULL) {
        error("out of memory", NULL);
        goto done;
    }
    k->core_memory[0] = core_memory;
    k->core_memory[1] = malloc(gb_core_size());
    k->loop[0] = loop;
    k->loop[1] = malloc(sizeof *loop);
    if (k->core_memory[1] == NULL || k->loop[1] == NULL) {
        error("out of memory", NULL);
        goto done;
    }
    status = read_asset("ROM", o.rom2, rom2, MAX_ROM_SIZE, &k->rom_size[1]);
    if (status == 1 && o.boot_rom2 != NULL)
        status = read_asset("boot ROM", o.boot_rom2, boot2,
                            GB_CGB_BOOT_ROM_SIZE, &k->boot_size[1]);
    if (status <= 0) {
        status = status == 0 ? EXIT_SKIPPED : EXIT_ERROR;
        goto done;
    }
    k->rom[0] = rom;
    k->rom_size[0] = rom_size;
    k->boot[0] = o.boot_rom != NULL ? boot : NULL;
    k->boot_size[0] = boot_size;
    k->rom[1] = rom2;
    k->boot[1] = o.boot_rom2 != NULL ? boot2 : NULL;
    status = run_pair(&o, k);

done:
    if (k != NULL) {
        free(k->loop[1]);
        free(k->core_memory[1]);
    }
    free(k);
    free(boot2);
    free(rom2);
    free(loop);
    free(rewind_memory);
    free(core_memory);
    free(boot);
    free(rom);
    return status;
}
