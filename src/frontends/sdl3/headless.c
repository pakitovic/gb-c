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
 *               [--adapter [--rom2 ...] [--rom3 ...] [--rom4 ...]]
 *               [--printer FILE]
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
 * F FILE saves the session's state (gb_persist.h, "A session's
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
 * --adapter plugs the consoles into a Four Player Adapter instead
 * (loop/hub.h, gbf_hub; docs/research/phase-17.md, D8, "Step 4 as built"):
 * --rom's into the port marked 1, and --rom2's, --rom3's and --rom4's, with
 * their options after each as above, into theirs; a port with no ROM is
 * empty. Everything else is as with a cable, with the adapter's block in
 * the cable's place, but for the note of a byte in flight, which is the
 * cable's.
 *
 * --printer plugs a Game Boy Printer into the console's port (loop/
 * printer.h; docs/research/phase-18.md, D6, D7.4, "Step 3 as built") and
 * writes the paper that came out during the run to FILE, as one strip: a
 * binary PGM, 160 dots wide, whose greys are 255, 170, 85 and 0 from white
 * to black. The feeds are in it, as white rows, and the exposure is not. A
 * line "paper: " tells its rows, or "none", and then there is no FILE, not
 * even an earlier run's; it says "still printing" when the budget ended with a
 * job running, but not between two jobs of one picture. It takes
 * one console and neither a rewind nor a state, which do not hold the
 * printer yet.
 *
 * Exit status: 0 the run ended, 2 usage or configuration error, 77 a ROM
 * or boot ROM is missing (CTest's SKIP_RETURN_CODE).
 */
#include "loop/border.h"
#include "loop/hub.h"
#include "loop/loop.h"
#include "loop/pair.h"
#include "loop/printer.h"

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

/* The most consoles of a run: the adapter's ports. */
#define CONSOLES GB_DMG07_PORTS

typedef struct console_options {
    const char *rom; /* --rom, --rom2, --rom3, --rom4 */
    const char *boot_rom;
    rt_model model; /* --model; the DMG-B when not given */
} console_options;

typedef struct options {
    console_options console[CONSOLES];
    int adapter; /* --adapter */
    unsigned long budget_frames;
    unsigned long rewind_at;
    unsigned long rewind_frames;
    unsigned long save_at;  /* --save-state-at: the frame */
    const char *save_file;  /* --save-state-at: the file */
    const char *state_file; /* --state */
    int border;             /* --border */
    const char *printer;    /* --printer: the paper's file */
} options;

/* What a snapshot keeps besides the core: the script and the digests, and
 * with --save-state-at those of what follows the save. */
typedef struct bench {
    rt_script script;
    rt_hashes hashes;
    rt_hashes after;
    int after_on;
    /* A session of several consoles: the next frame is left out of hashes, or
     * of after, since its top was drawn before the state (see above). */
    int skip_frame, skip_after;
    /* The console's loop, for the frame hook: an SGB's picture is read
     * from it. */
    gbf_loop *loop;
} bench;

/* One for each console. */
static bench benches[CONSOLES];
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

/* The console whose ROM an option names, from 0, or CONSOLES. */
static unsigned rom_option(const char *opt)
{
    static const char *const names[CONSOLES] = {"--rom", "--rom2", "--rom3",
                                                "--rom4"};
    unsigned c = 0;

    while (c < CONSOLES && strcmp(opt, names[c]) != 0)
        c++;
    return c;
}

static int parse_args(int argc, char **argv, options *o)
{
    unsigned c = 0, named; /* the console the options are for */
    int i, linked;

    memset(o, 0, sizeof *o);
    for (named = 0; named < CONSOLES; named++)
        o->console[named].model = RT_MODEL_DMG_B;
    for (i = 1; i < argc; i++) {
        const char *opt = argv[i];
        const char *val;

        if (strcmp(opt, "--border") == 0) { /* the two with no value */
            o->border = 1;
            continue;
        }
        if (strcmp(opt, "--adapter") == 0) {
            o->adapter = 1;
            continue;
        }
        if (i + 1 >= argc)
            return error("missing value", opt);
        val = argv[++i];
        named = rom_option(opt);
        if (named < CONSOLES) {
            if (named > 0u && o->console[named].rom != NULL)
                return error("a console's ROM given twice", val);
            o->console[named].rom = val;
            c = named > 0u ? named : c;
        } else if (strcmp(opt, "--save-state-at") == 0) {
            if (!parse_count(val, &o->save_at))
                return error("--save-state-at needs a number above 0", val);
            if (i + 1 >= argc)
                return error("--save-state-at needs a file", NULL);
            o->save_file = argv[++i];
        } else if (strcmp(opt, "--state") == 0) {
            o->state_file = val;
        } else if (strcmp(opt, "--printer") == 0) {
            o->printer = val;
        } else if (strcmp(opt, "--boot-rom") == 0) {
            o->console[c].boot_rom = val;
        } else if (strcmp(opt, "--model") == 0) {
            o->console[c].model = rt_model_parse(val);
            if (o->console[c].model == RT_MODEL_NONE)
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
            if (!rt_script_add(&benches[c].script, val))
                return error("bad --input", val);
        } else {
            return error("unknown option", opt);
        }
    }
    if (o->console[0].rom == NULL || o->budget_frames == 0) {
        fprintf(stderr, "usage: gb-headless --rom FILE [--boot-rom FILE] "
                        "--budget-frames N\n"
                        "         [--model " RT_MODEL_NAMES "]\n"
                        "         [--input WHEN:BUTTON:press|release]... "
                        "[--rewind-at F --rewind-frames N]\n"
                        "         [--save-state-at F FILE | --state FILE] "
                        "[--border]\n"
                        "         [--rom2 FILE [--boot-rom FILE] "
                        "[--model MODEL] [--input ...]...]\n"
                        "         [--adapter [--rom2 ...] [--rom3 ...] "
                        "[--rom4 ...]]\n"
                        "         [--printer FILE]\n");
        return EXIT_ERROR;
    }
    if (!o->adapter && (o->console[2].rom != NULL || o->console[3].rom != NULL))
        return error("--rom3 and --rom4 need --adapter", NULL);
    linked = o->adapter || o->console[1].rom != NULL;
    if (linked && (o->rewind_at != 0 || o->border))
        return error("--rewind-at and --border take one console", NULL);
    if (o->printer != NULL
        && (linked || o->rewind_at != 0 || o->save_file != NULL
            || o->state_file != NULL))
        return error("--printer takes one console, and no rewind or state",
                     NULL);
    if ((o->rewind_at == 0) != (o->rewind_frames == 0))
        return error("--rewind-at and --rewind-frames go together", NULL);
    if ((o->save_file != NULL) + (o->state_file != NULL) + (o->rewind_at != 0)
        > 1)
        return error("--rewind-at, --save-state-at and --state go apart", NULL);
    if (o->save_at >= o->budget_frames && o->save_file != NULL)
        return error("--save-state-at must be below --budget-frames", NULL);
    if (o->state_file != NULL) {
        size_t k;

        for (c = 0; c < CONSOLES; c++) {
            for (k = 0; k < benches[c].script.count; k++) {
                const rt_input *in = &benches[c].script.inputs[k];

                if (in->trigger != RT_TRIGGER_CLOCK
                    || o->console[c].boot_rom != NULL)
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

/* --- A session of several consoles ---------------------------------------- */

/* The files of the consoles, the memory of their cores and their loops,
 * joined by a cable, with count 2, or by the adapter, with count 4, whose
 * empty ports have no loop. */
typedef struct session {
    unsigned count;
    uint8_t *rom[CONSOLES], *boot[CONSOLES];
    size_t rom_size[CONSOLES], boot_size[CONSOLES];
    void *core_memory[CONSOLES];
    gbf_loop *loop[CONSOLES];
    uint8_t rom_sha256[CONSOLES][GB_PERSIST_SHA256_SIZE];
    int adapter;
    gbf_pair pair;
    gbf_hub hub;
} session;

/* The bytes of the block of what joins the consoles. */
static size_t join_size(const session *k)
{
    return k->adapter ? GB_DMG07_STATE_SIZE : GB_LINK_STATE_SIZE;
}

static int save_join(session *k, uint8_t *at)
{
    return k->adapter ? gb_dmg07_save_state(gbf_hub_adapter(&k->hub), at,
                                            GB_DMG07_STATE_SIZE)
                      : gb_link_save_state(gbf_pair_link(&k->pair), at,
                                           GB_LINK_STATE_SIZE);
}

/* The bytes of console c's core state, and of its host's; 0 for an empty
 * port. */
static size_t core_state_size(const session *k, unsigned c)
{
    return k->loop[c] == NULL ? 0u : gb_state_size(gbf_loop_core(k->loop[c]));
}

static size_t host_state_size(const session *k, unsigned c)
{
    return k->loop[c] == NULL ? 0u
                              : gb_sgb_state_size(gbf_loop_sgb(k->loop[c]));
}

/* Writes console c's core state at at and, with hosts, its host's after
 * it. */
static int save_console(const session *k, unsigned c, int hosts, uint8_t *at)
{
    gbf_loop *loop = k->loop[c];
    size_t core = core_state_size(k, c), host = host_state_size(k, c);

    return loop == NULL
           || (gb_save_state(gbf_loop_core(loop), at, core) == GB_OK
               && (!hosts || host == 0u
                   || gb_sgb_save_state(gbf_loop_sgb(loop), at + core, host)));
}

/* The bytes of console c's state file. */
static size_t file_size_of(const session *k, unsigned c)
{
    return k->loop[c] == NULL
               ? 0u
               : GB_PERSIST_STATE_HEADER_SIZE + core_state_size(k, c)
                     + host_state_size(k, c);
}

/* Writes the session to path: the session's header, the block of what
 * joins the consoles and each console's state file, its envelope around
 * its core's state (gb_persist.h). Returns 0, or EXIT_ERROR (reported). */
static int save_session(session *k, const char *path)
{
    size_t header = GB_PERSIST_SESSION_HEADER_SIZE(k->count);
    size_t size[CONSOLES] = {0}, all = header + join_size(k);
    uint8_t *file, *at;
    int ok;
    unsigned c;

    for (c = 0; c < k->count; c++) {
        size[c] = file_size_of(k, c);
        all += size[c];
    }
    file = malloc(all);
    if (file == NULL)
        return error("out of memory", NULL);
    ok = gb_persist_session_header(k->count, join_size(k), size, file, all)
             == GB_PERSIST_OK
         && save_join(k, file + header);
    at = file + header + join_size(k);
    for (c = 0; c < k->count && ok; c++) {
        if (size[c] == 0u)
            continue;
        ok = gb_persist_state_header(k->rom_sha256[c], core_state_size(k, c),
                                     at, size[c])
                 == GB_PERSIST_OK
             && save_console(k, c, 1, at + GB_PERSIST_STATE_HEADER_SIZE);
        at += size[c];
    }
    ok = ok && gb_persist_write_file(path, file, all) == GB_PERSIST_OK;
    free(file);
    return ok ? 0 : error("the session's state was not saved", path);
}

/* Starts the session from the file at path. Returns 0, or EXIT_ERROR
 * (reported). */
static int load_session(session *k, const char *path)
{
    size_t capacity = GB_PERSIST_SESSION_HEADER_SIZE(k->count) + join_size(k);
    const uint8_t *join = NULL, *part[CONSOLES] = {NULL};
    const uint8_t *core[CONSOLES] = {NULL}, *host[CONSOLES] = {NULL};
    size_t file_size, joined = 0, part_size[CONSOLES] = {0};
    size_t core_size[CONSOLES] = {0}, host_size[CONSOLES] = {0};
    uint8_t *file;
    int ok;
    unsigned c;

    for (c = 0; c < k->count; c++)
        capacity += file_size_of(k, c);
    file = malloc(capacity);
    if (file == NULL)
        return error("out of memory", NULL);
    ok = gb_persist_read_file(path, file, capacity, &file_size) == GB_PERSIST_OK
         && gb_persist_session_open(k->count, file, file_size, &join, &joined,
                                    part, part_size)
                == GB_PERSIST_OK;
    for (c = 0; c < k->count && ok; c++) {
        /* Only an SGB2's file has a block after the core's state. */
        int hosted = host_state_size(k, c) != 0u;

        ok = k->loop[c] == NULL
                 ? part_size[c] == 0u
                 : gb_persist_state_open(k->rom_sha256[c], part[c],
                                         part_size[c], &core[c], &core_size[c],
                                         hosted ? &host[c] : NULL,
                                         hosted ? &host_size[c] : NULL)
                       == GB_PERSIST_OK;
    }
    ok = ok
         && (k->adapter ? gbf_hub_load_state(&k->hub, core, core_size, host,
                                             host_size, join, joined)
                        : gbf_pair_load_state(&k->pair, core, core_size, host,
                                              host_size, join, joined))
                == GB_OK;
    free(file);
    return ok ? 0 : error("the session's state was refused", path);
}

/* The lines of a console whose run has ended. */
static void print_console(unsigned c, const char *rom, gbf_loop *loop)
{
    static const char *const prefix[CONSOLES] = {"console-1-", "console-2-",
                                                 "console-3-", "console-4-"};
    static const char *const after[CONSOLES] = {
        "console-1-state-", "console-2-state-", "console-3-state-",
        "console-4-state-"};
    unsigned long clocks = (unsigned long)gb_clock_count(gbf_loop_core(loop));

    printf("console %u\nrom: %s\nran %lu clocks (%lu frames)\n", c + 1u, rom,
           clocks, clocks / GB_CLOCKS_PER_FRAME);
    rt_hashes_print(&benches[c].hashes, prefix[c]);
    if (benches[c].after_on)
        rt_hashes_print(&benches[c].after, after[c]);
}

/* Prints, after label, the digest of the session's state where the run
 * ends: each console's, its core's and with hosts then its host's when it
 * has one, and then the block of what joins them, as gb-romtest
 * --state-sha256 prints a pair's for the same run. Returns 0, or
 * EXIT_ERROR (reported). */
static int print_session_digest(session *k, int hosts, const char *label)
{
    size_t all = join_size(k), i;
    uint8_t digest[GB_PERSIST_SHA256_SIZE];
    uint8_t *bytes, *at;
    int ok = 1;
    unsigned c;

    for (c = 0; c < k->count; c++)
        all += core_state_size(k, c) + (hosts ? host_state_size(k, c) : 0u);
    bytes = malloc(all);
    if (bytes == NULL)
        return error("out of memory", NULL);
    at = bytes;
    for (c = 0; c < k->count && ok; c++) {
        ok = save_console(k, c, hosts, at);
        at += core_state_size(k, c) + (hosts ? host_state_size(k, c) : 0u);
    }
    ok = ok && save_join(k, at);
    if (ok) {
        gb_persist_sha256(bytes, all, digest);
        printf("%s", label);
        for (i = 0; i < sizeof digest; i++)
            printf("%02x", digest[i]);
        printf(" (%lu bytes)\n", (unsigned long)all);
    }
    free(bytes);
    return ok ? 0 : error("the session's state was not saved", NULL);
}

/* Whether a console clocks a byte that is under way: a master's SC reads
 * bits 7 and 0 set. */
static int clocks_a_byte(gbf_loop *loop)
{
    return (gb_peek(gbf_loop_core(loop), 0xFF02u) & 0x81u) == 0x81u;
}

/* Sets up console c's loop with its ROM. Returns 0, or EXIT_ERROR
 * (reported). */
static int start_console(const options *o, session *k, unsigned c)
{
    const console_options *console = &o->console[c];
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
    host.model = (gb_model)rt_model_core(console->model);
    /* No rewind buffer: a session's rewind is the player's (D12). */
    if (gbf_loop_init(k->loop[c], k->core_memory[c], &host, NULL, 0u, 0u) != 0)
        return error("the core does not run the model",
                     rt_model_name(console->model));
    rt_hashes_init(&benches[c].hashes);
    if (gbf_loop_load(k->loop[c], k->rom[c], k->rom_size[c],
                      console->boot_rom != NULL ? k->boot[c] : NULL,
                      k->boot_size[c])
        != GB_OK)
        return error("the core rejected the ROM or boot ROM", console->rom);
    gb_persist_sha256(k->rom[c], k->rom_size[c], k->rom_sha256[c]);
    return 0;
}

static int run_session(const options *o, session *k)
{
    uint64_t budget = (uint64_t)o->budget_frames * GB_CLOCKS_PER_FRAME;
    unsigned long frames = 0;
    unsigned c, left = 0;
    int done[CONSOLES] = {0}, hosts = 0;

    for (c = 0; c < k->count; c++) {
        if (k->loop[c] == NULL)
            continue;
        if (start_console(o, k, c) != 0)
            return EXIT_ERROR;
        hosts |= gbf_loop_sgb(k->loop[c]) != NULL;
        left++;
    }
    if ((k->adapter ? gbf_hub_init(&k->hub, k->loop)
                    : gbf_pair_init(&k->pair, k->loop[0], k->loop[1]))
        != 0)
        return error("these models are not linked: the SGB has no link port",
                     NULL);
    if (o->state_file != NULL) {
        if (load_session(k, o->state_file) != 0)
            return EXIT_ERROR;
        for (c = 0; c < k->count; c++) {
            rt_script_resume(&benches[c].script, 0u);
            rt_hashes_init(&benches[c].hashes);
            benches[c].skip_frame = 1;
        }
    }
    while (left > 0u) {
        int ended;

        c = k->adapter ? gbf_hub_step(&k->hub, &ended)
                       : gbf_pair_step(&k->pair, &ended);
        if (!ended)
            continue;
        if (c == 0u && o->save_file != NULL && ++frames == o->save_at) {
            unsigned b;

            if (save_session(k, o->save_file) != 0)
                return EXIT_ERROR;
            for (b = 0; b < k->count; b++) {
                rt_hashes_init(&benches[b].after);
                benches[b].after_on = benches[b].skip_after = 1;
            }
            printf("saved the session after frame %lu of console 1%s\n", frames,
                   !k->adapter
                           && (clocks_a_byte(k->loop[0])
                               || clocks_a_byte(k->loop[1]))
                       ? ", with a byte in flight"
                       : "");
        }
        if (!done[c] && gb_clock_count(gbf_loop_core(k->loop[c])) >= budget) {
            print_console(c, o->console[c].rom, k->loop[c]);
            done[c] = 1;
            left--;
        }
    }
    if (print_session_digest(k, 1, "state-sha256: ") != 0)
        return EXIT_ERROR;
    /* With a host, once more without it, as gb-romtest prints them: the
     * bytes of the session that do not follow the samples rendered. */
    return hosts ? print_session_digest(k, 0, "cores-sha256: ") : 0;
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

/* --- The printer's paper -------------------------------------------------- */

/* "P5", the width, the rows padded to ten places and the darkest value. */
#define PAPER_HEADER 22u
#define PAPER_BAND   ((size_t)GB_PRINTER_ROWS * GB_PRINTER_WIDTH)

/* All the paper that came out, as its file will be. */
typedef struct roll {
    uint8_t *file; /* PAPER_HEADER bytes, then a byte for each dot */
    size_t bands, room;
    int failed; /* out of memory: paper was lost */
} roll;

static void on_paper(void *user, const uint8_t *dots, unsigned exposure)
{
    roll *r = user;
    uint8_t *band;
    size_t i;

    (void)exposure;
    if (r->bands == r->room) {
        size_t room = r->room != 0u ? r->room * 2u : 8u;
        uint8_t *file = realloc(r->file, PAPER_HEADER + room * PAPER_BAND);

        if (file == NULL) {
            r->failed = 1;
            return;
        }
        r->file = file;
        r->room = room;
    }
    band = r->file + PAPER_HEADER + r->bands++ * PAPER_BAND;
    for (i = 0; i < PAPER_BAND; i++)
        band[i] = (uint8_t)(dots != NULL ? 255u - 85u * dots[i] : 255u);
}

/* Writes the roll to path and tells what came out. Returns 0, or EXIT_ERROR
 * (reported). */
static int save_paper(const roll *r, int printing, const char *path)
{
    char header[48];
    unsigned long rows = (unsigned long)(r->bands * GB_PRINTER_ROWS);
    const char *end = printing ? ", still printing" : "";

    if (r->failed)
        return error("out of memory", NULL);
    if (rows == 0u) {
        (void)remove(path); /* an earlier run's paper is not this one's */
        printf("paper: none%s\n", end);
        return 0;
    }
    snprintf(header, sizeof header, "P5\n%u %10lu\n255\n", GB_PRINTER_WIDTH,
             rows);
    memcpy(r->file, header, PAPER_HEADER);
    if (gb_persist_write_file(path, r->file,
                              PAPER_HEADER + r->bands * PAPER_BAND)
        != GB_PERSIST_OK)
        return error("the paper was not saved", path);
    printf("paper: %lu rows%s\n", rows, end);
    return 0;
}

/* --- Main ----------------------------------------------------------------- */

static int run(const options *o, const uint8_t *rom, size_t rom_size,
               const uint8_t *boot, size_t boot_size, void *core_memory,
               void *rewind_memory, gbf_loop *loop, gb_printer_t *printer)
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
    host.model = (gb_model)rt_model_core(o->console[0].model);
    if (gbf_loop_init(loop, core_memory, &host, rewind_memory, REWIND_MEMORY,
                      REWIND_FRAMES)
        != 0)
        return error("the core does not run the model",
                     rt_model_name(o->console[0].model));
    state.loop = loop;
    rt_hashes_init(&state.hashes);
    if (gbf_loop_load(loop, rom, rom_size, boot, boot_size) != GB_OK)
        return error("the core rejected the ROM or boot ROM",
                     o->console[0].rom);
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

    if (printer != NULL && gbf_printer_plug(loop, printer) != 0)
        return error("an SGB has no port for a printer", NULL);

    if (o->rewind_at > 0) {
        clock_at = calloc(o->rewind_at + 1u, sizeof *clock_at);
        hashed_at = calloc(o->rewind_at + 1u, sizeof *hashed_at);
        if (clock_at == NULL || hashed_at == NULL) {
            free(clock_at);
            free(hashed_at);
            return error("out of memory", NULL);
        }
    }

    printf("rom: %s\n", o->console[0].rom);
    while (status == 0 && gb_clock_count(gbf_loop_core(loop)) < budget) {
        if ((printer != NULL ? gbf_printer_pace(loop, 1u)
                             : gbf_loop_pace(loop, 1u))
            == 0u) {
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

/* Allocates console c's memory and reads its files. Returns 1, 0 when a
 * file is missing or -1 on an error (both reported). */
static int read_console(const options *o, session *k, unsigned c)
{
    const console_options *console = &o->console[c];
    int status;

    k->rom[c] = malloc(MAX_ROM_SIZE);
    k->boot[c] = malloc(GB_CGB_BOOT_ROM_SIZE);
    k->core_memory[c] = malloc(gb_core_size());
    k->loop[c] = malloc(sizeof *k->loop[c]);
    if (k->rom[c] == NULL || k->boot[c] == NULL || k->core_memory[c] == NULL
        || k->loop[c] == NULL) {
        error("out of memory", NULL);
        return -1;
    }
    status = read_asset("ROM", console->rom, k->rom[c], MAX_ROM_SIZE,
                        &k->rom_size[c]);
    if (status == 1 && console->boot_rom != NULL)
        status = read_asset("boot ROM", console->boot_rom, k->boot[c],
                            GB_CGB_BOOT_ROM_SIZE, &k->boot_size[c]);
    return status;
}

/* Runs one console alone, with a rewind buffer. */
static int run_alone(const options *o, session *k)
{
    void *rewind_memory = malloc(REWIND_MEMORY);
    gb_printer_t printer;
    roll paper = {NULL, 0u, 0u, 0};
    int status;

    if (rewind_memory == NULL)
        return error("out of memory", NULL);
    gb_printer_init(&printer, on_paper, &paper);
    status = run(o, k->rom[0], k->rom_size[0],
                 o->console[0].boot_rom != NULL ? k->boot[0] : NULL,
                 k->boot_size[0], k->core_memory[0], rewind_memory, k->loop[0],
                 o->printer != NULL ? &printer : NULL);
    if (status == 0 && o->printer != NULL)
        status = save_paper(&paper, gb_printer_busy(&printer), o->printer);
    free(paper.file);
    free(rewind_memory);
    return status;
}

int main(int argc, char **argv)
{
    options o;
    session *k;
    int status;
    unsigned c;

    for (c = 0; c < CONSOLES; c++)
        rt_script_init(&benches[c].script);
    status = parse_args(argc, argv, &o);
    if (status != 0)
        return status;
    k = calloc(1, sizeof *k);
    if (k == NULL)
        return error("out of memory", NULL);
    k->adapter = o.adapter;
    k->count = o.adapter ? CONSOLES : 2u;
    status = 1;
    for (c = 0; c < CONSOLES && status == 1; c++) {
        if (o.console[c].rom != NULL)
            status = read_console(&o, k, c);
    }
    if (status <= 0)
        status = status == 0 ? EXIT_SKIPPED : EXIT_ERROR;
    else if (o.adapter || o.console[1].rom != NULL)
        status = run_session(&o, k);
    else
        status = run_alone(&o, k);
    for (c = 0; c < CONSOLES; c++) {
        free(k->loop[c]);
        free(k->core_memory[c]);
        free(k->boot[c]);
        free(k->rom[c]);
    }
    free(k);
    return status;
}
