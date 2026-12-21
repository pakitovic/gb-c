/*
 * link_main.c - sameboy-compare link: two consoles joined by a cable
 * (docs/research/phase-14.md, M10, D7, D10).
 *
 *   sameboy-compare link --boot-rom FILE (--rom FILE | --synthetic KIND)
 *                        [--rom-sha256 HEX] [--model MODEL] [--host yes]
 *                        [--input WHEN:BUTTON:press|release]...
 *                        [--input-file FILE]
 *                        (--rom2 FILE | --synthetic2 KIND) [the same
 *                        options, for the second console]
 *                        (--max-instructions N [--from 0000|0100] |
 *                         --frames N [--reference PNG --palette
 *                         RRGGBB,RRGGBB,RRGGBB,RRGGBB])
 *                        [--right gb-c|sameboy|sameboy-unlinked]
 *                        [--output PREFIX]
 *
 * The options before --rom2 or --synthetic2 are the first console's and
 * those after it the second's, which takes the first one's boot ROM and
 * model when it names none. The left side is two SameBoys joined by the
 * cable of SameBoy's own frontend and run by its rule: the console that
 * is behind runs one instruction (sameboy_side.h, link()). The right
 * side is two gb-c cores joined by the link library, its cable and its
 * session (gb/gb_link.h; gbc_side.h, link()): the library the player
 * runs, so the comparison measures no other cable (phase-14.md, D6,
 * D14).
 *
 * With --max-instructions the trace of each console is compared with the
 * same console's on the other side, from the $0100 handoff, as compare
 * does for one console, up to N entries each: the first console's whole
 * trace, then the second's. With --frames the two pictures are compared
 * frame by frame from power-on, as frames does. --from 0000 starts the
 * traces at power-on instead, with each boot ROM run on both sides, for
 * two models whose boot ROMs end at different times: CY then counts from
 * power-on on both consoles, where from the handoff each console counts
 * from its own. With --reference, once the frames agree, the last frame
 * of each console of the left side must also be that picture, as
 * gb-romtest's framebuffer detector judges one (--palette as its own):
 * the one check of the two linked SameBoys against a result that is not
 * theirs. An SGB on the NTSC or PAL clock is refused: it has no link
 * port (D8).
 *
 * --host yes gives a console that is an SGB2 its Super NES side
 * (phase-14.md, D14, step 4b; "Step 4b as built"): SameBoy's own model
 * with its HLE on the left (sameboy_side.h, new_sgb()), and gb-c's core
 * under the Super Game Boy library on the right (gbc_side.h, new_sgb()),
 * in place of the two cores with no host. The host holds the CPU for 106
 * frames, clocks both sides count though no instruction runs, so it goes
 * with --from 0000 only: the traces start at power-on.
 *
 * --right sameboy puts a second pair of linked SameBoys on the right,
 * and sameboy-unlinked two SameBoys with no cable: the tool's own tests,
 * which show that a comparison of a pair agrees with itself and that
 * each synthetic pair is one the cable changes (D10).
 *
 * --sav FILE gives a console its battery-backed game, loaded into both
 * sides before the first instruction, as a frontend loads the .sav
 * beside a ROM (sameboy_side.h and gbc_side.h, load_battery()); with
 * --sav-sha256 the file is held to that digest. A missing file is a
 * missing asset, and so is one with another digest, since a game played
 * again writes its .sav anew. A cartridge with a clock is refused: its
 * footer would be read against the host's time on SameBoy's side and
 * against none on gb-c's (phase-7.md, D22), a difference of the bench's
 * making. The Cable Club of a Pokemon trade cannot be reached from a new
 * game (phase-14.md, D11). --right-sav no leaves the right side's
 * consoles without theirs: the tool's own test that a .sav is loaded.
 *
 * With --frames, the line that reports no difference ends with a digest
 * of the last frame of each console, so a test list can hold a script
 * to the place a person saw it reach, as picture's does.
 *
 * With --output, the last frame run of each console of the left side is
 * written as PREFIX-1.pgm and PREFIX-2.pgm, shade 0 white.
 *
 * A CGB's pictures are compared as 15-bit colours, as frames compares
 * one console's (docs/research/phase-15.md, D10, D14; step 15), and its
 * digest is over the two bytes of each colour, low byte first; a DMG's
 * stay shades, so their digests do not move. --reference and --output
 * judge and write shades, so they are refused on a CGB.
 *
 * Exit status as the other commands: 0 no divergence, 1 a divergence, 2
 * usage or an error, 77 an asset is missing.
 */
#include "link_main.h"

#include "compare.h"
#include "detect.h"
#include "gbc_side.h"
#include "model.h"
#include "png.h"
#include "sameboy_side.h"
#include "script.h"

#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define EXIT_DIVERGED 1
#define EXIT_USAGE    2

#define FRAME_PIXELS (160u * 144u)

/* A console may stay this long with no entry and no frame: SameBoy's
 * side's own budget, 10 s of emulated time, which covers the boot ROM
 * and a console stopped until its script wakes it. */
#define BUDGET ((uint64_t)4194304u * 10u)

/* The frames of one console kept while the other's is waited for: they
 * end at the same rate, so more than a few is two consoles apart. */
#define FRAME_SLOTS 8u

typedef struct console_options {
    const char *boot_rom, *rom, *rom_sha256, *synthetic;
    const char *sav, *sav_sha256;
    uint8_t *battery; /* --sav's bytes, once read */
    size_t battery_size;
    rt_model model;
    rt_script script;
    int host; /* --host yes: an SGB2 with its Super NES side */
} console_options;

typedef struct link_options {
    console_options console[2];
    unsigned consoles;
    uint64_t max_instructions, frames;
    const char *right, *output, *reference;
    uint32_t palette[4];
    int has_palette, from_power_on;
    int right_unloaded; /* --right-sav no */
} link_options;

/* What a console's entries or frames wait in until they are asked for. */
typedef struct entry_queue {
    gbsc_entry *entries;
    size_t count, size, read;
    uint64_t kept, limit; /* entries kept so far, and the most compared */
    int closed;           /* its comparison is over: nothing more is kept */
} entry_queue;

/* A frame is shades widened, or a CGB's 15-bit colours. */
typedef struct frame_queue {
    uint16_t frames[FRAME_SLOTS][FRAME_PIXELS];
    unsigned count, read;
} frame_queue;

/* How a pair of consoles of one emulator is run: one instruction of the
 * console its own rule names (pair_step() of sameboy_side.h and of
 * gbc_side.h), a console's clocks, its picture, as shades or as colours,
 * 0 or -1, and its end. */
typedef struct pair_ops {
    int (*step)(void *a, void *b, unsigned *console, gbsc_entry *out);
    uint64_t (*clock)(const void *console);
    int (*picture)(const void *console, int colours, uint16_t *out);
    void (*free)(void *console);
} pair_ops;

/* Two consoles: SameBoys, joined or not, or gb-c cores with the link
 * library between them. */
typedef struct console_pair {
    const pair_ops *ops;
    void *console[2];
    int colours[2]; /* a CGB's pictures are colours */
    entry_queue entries[2];
    frame_queue frames[2];
} console_pair;

/* One side of the comparison: two consoles. */
typedef struct link_side {
    const char *name;
    void *ctx;
    int (*entry)(void *ctx, unsigned console, gbsc_entry *out);
    int (*frame)(void *ctx, unsigned console, uint16_t *pixels);
} link_side;

static void usage(void)
{
    fputs("usage:\n"
          "  sameboy-compare link --boot-rom FILE "
          "(--rom FILE | --synthetic KIND) [--rom-sha256 HEX]\n"
          "                       [--model MODEL] [--host yes] "
          "[--input WHEN:BUTTON:press|release]...\n"
          "                       [--input-file FILE] "
          "[--sav FILE [--sav-sha256 HEX]]\n"
          "                       (--rom2 FILE | --synthetic2 KIND) "
          "[the same options, for the second console]\n"
          "                       (--max-instructions N [--from 0000|0100] "
          "| --frames N [--reference PNG --palette C,C,C,C])\n"
          "                       [--right gb-c|sameboy|sameboy-unlinked] "
          "[--right-sav no] [--output PREFIX]\n",
          stderr);
}

static int parse_count(const char *text, uint64_t *out)
{
    char *end;
    unsigned long long n;

    errno = 0;
    n = strtoull(text, &end, 10);
    if (errno != 0 || *end != '\0' || *text == '\0' || n == 0u)
        return -1;
    *out = n;
    return 0;
}

/* RRGGBB,RRGGBB,RRGGBB,RRGGBB: the reference's colours of shades 0 to 3,
 * as gb-romtest's --palette. */
static int parse_palette(const char *text, uint32_t palette[4])
{
    unsigned i;

    for (i = 0; i < 4u; i++) {
        char *end;

        palette[i] = (uint32_t)strtoul(text, &end, 16);
        if (end != text + 6 || *end != (i < 3u ? ',' : '\0'))
            return -1;
        text = end + 1;
    }
    return 0;
}

static int parse_options(int argc, char **argv, link_options *o)
{
    console_options *c = &o->console[0];
    int i;

    memset(o, 0, sizeof *o);
    rt_script_init(&o->console[0].script);
    rt_script_init(&o->console[1].script);
    o->consoles = 1;
    o->right = "gb-c";
    for (i = 2; i + 1 < argc; i += 2) {
        const char *arg = argv[i], *value = argv[i + 1];

        if (strcmp(arg, "--rom2") == 0 || strcmp(arg, "--synthetic2") == 0) {
            if (o->consoles == 2u) {
                fputs("sameboy-compare: the second console given twice\n",
                      stderr);
                return -1;
            }
            o->consoles = 2;
            c = &o->console[1];
            if (arg[2] == 'r')
                c->rom = value;
            else
                c->synthetic = value;
        } else if (strcmp(arg, "--boot-rom") == 0) {
            c->boot_rom = value;
        } else if (strcmp(arg, "--rom") == 0) {
            c->rom = value;
        } else if (strcmp(arg, "--synthetic") == 0) {
            c->synthetic = value;
        } else if (strcmp(arg, "--rom-sha256") == 0) {
            c->rom_sha256 = value;
        } else if (strcmp(arg, "--sav") == 0) {
            c->sav = value;
        } else if (strcmp(arg, "--sav-sha256") == 0) {
            c->sav_sha256 = value;
        } else if (strcmp(arg, "--model") == 0) {
            c->model = rt_model_parse(value);
            if (!gbsc_sameboy_has_model(c->model)) {
                fprintf(stderr,
                        "sameboy-compare: '%s' is not a model SameBoy "
                        "emulates\n",
                        value);
                return -1;
            }
        } else if (strcmp(arg, "--host") == 0) {
            if (strcmp(value, "yes") != 0) {
                fprintf(stderr, "sameboy-compare: --host takes yes, not '%s'\n",
                        value);
                return -1;
            }
            c->host = 1;
        } else if (strcmp(arg, "--input") == 0) {
            if (!rt_script_add(&c->script, value)) {
                fprintf(stderr, "sameboy-compare: bad --input '%s'\n", value);
                return -1;
            }
        } else if (strcmp(arg, "--input-file") == 0) {
            if (gbsc_tool_add_input_file(&c->script, value) != 0)
                return -1;
        } else if (strcmp(arg, "--max-instructions") == 0) {
            if (parse_count(value, &o->max_instructions) != 0)
                return -1;
        } else if (strcmp(arg, "--frames") == 0) {
            if (parse_count(value, &o->frames) != 0)
                return -1;
        } else if (strcmp(arg, "--right") == 0) {
            o->right = value;
        } else if (strcmp(arg, "--right-sav") == 0) {
            if (strcmp(value, "no") != 0)
                return -1;
            o->right_unloaded = 1;
        } else if (strcmp(arg, "--output") == 0) {
            o->output = value;
        } else if (strcmp(arg, "--reference") == 0) {
            o->reference = value;
        } else if (strcmp(arg, "--palette") == 0) {
            if (parse_palette(value, o->palette) != 0)
                return -1;
            o->has_palette = 1;
        } else if (strcmp(arg, "--from") == 0) {
            if (strcmp(value, "0000") == 0)
                o->from_power_on = 1;
            else if (strcmp(value, "0100") != 0)
                return -1;
        } else {
            fprintf(stderr, "sameboy-compare: unknown option '%s'\n", arg);
            return -1;
        }
    }
    if (i != argc || o->consoles != 2u
        || (o->max_instructions == 0u) == (o->frames == 0u)
        || o->console[0].boot_rom == NULL)
        return -1;
    if (strcmp(o->right, "gb-c") != 0 && strcmp(o->right, "sameboy") != 0
        && strcmp(o->right, "sameboy-unlinked") != 0)
        return -1;
    if (o->console[0].model == RT_MODEL_NONE)
        o->console[0].model = RT_MODEL_DMG_B;
    if (o->console[1].model == RT_MODEL_NONE)
        o->console[1].model = o->console[0].model;
    if (o->console[1].boot_rom == NULL)
        o->console[1].boot_rom = o->console[0].boot_rom;
    /* --reference judges pictures, and --from chooses where traces
     * start. */
    if ((o->reference != NULL) != o->has_palette
        || (o->reference != NULL && o->frames == 0u)
        || (o->from_power_on && o->frames != 0u))
        return -1;
    for (i = 0; i < 2; i++) {
        rt_model m = o->console[i].model;

        if (o->console[i].sav_sha256 != NULL && o->console[i].sav == NULL) {
            fputs("sameboy-compare: --sav-sha256 needs --sav\n", stderr);
            return -1;
        }

        if (m == RT_MODEL_SGB || m == RT_MODEL_SGB_PAL) {
            /* SameBoy would link one; gb-c's library refuses it. */
            fprintf(stderr,
                    "sameboy-compare: the %s has no link port: only the "
                    "models with one are linked (phase-14.md, D8)\n",
                    rt_model_name(m));
            return -1;
        }
        if (rt_model_is_cgb(m) && (o->reference != NULL || o->output != NULL)) {
            /* A reference and the .pgm files are shades, which would
             * call two colours of one shade the same. */
            fprintf(stderr,
                    "sameboy-compare: --reference and --output are "
                    "shades, and the %s draws colours (phase-15.md, D10, "
                    "D14)\n",
                    rt_model_name(m));
            return -1;
        }
        if (o->console[i].host && (m != RT_MODEL_SGB2 || !o->from_power_on)) {
            fprintf(stderr, "sameboy-compare: --host yes is for an SGB2 and "
                            "traces from power-on (--from 0000)\n");
            return -1;
        }
    }
    return 0;
}

/* --- A pair of consoles ----------------------------------------------------
 */

static int sameboy_step(void *a, void *b, unsigned *console, gbsc_entry *out)
{
    return gbsc_sameboy_pair_step(a, b, console, out);
}

static uint64_t sameboy_clock(const void *console)
{
    return gbsc_sameboy_clock(console);
}

/* Shades widened to the frame's pixels. */
static void widen(const uint8_t *shades, uint16_t *out)
{
    size_t i;

    for (i = 0; i < FRAME_PIXELS; i++)
        out[i] = shades[i];
}

static int sameboy_picture(const void *console, int colours, uint16_t *out)
{
    static uint8_t shades[FRAME_PIXELS];

    if (colours)
        return gbsc_sameboy_colours(console, out);
    gbsc_sameboy_shades(console, shades);
    widen(shades, out);
    return 0;
}

static void sameboy_free(void *console)
{
    gbsc_sameboy_free(console);
}

static const pair_ops sameboy_ops = {sameboy_step, sameboy_clock,
                                     sameboy_picture, sameboy_free};

static int gbc_step(void *a, void *b, unsigned *console, gbsc_entry *out)
{
    return gbsc_gbc_pair_step(a, b, console, out);
}

static uint64_t gbc_clock(const void *console)
{
    return gbsc_gbc_clock(console);
}

static int gbc_picture(const void *console, int colours, uint16_t *out)
{
    static uint8_t shades[FRAME_PIXELS];

    if (colours) {
        gbsc_gbc_colours(console, out);
        return 0;
    }
    gbsc_gbc_shades(console, shades);
    widen(shades, out);
    return 0;
}

static void gbc_free(void *console)
{
    gbsc_gbc_free(console);
}

static const pair_ops gbc_ops = {gbc_step, gbc_clock, gbc_picture, gbc_free};

static int queue_push(entry_queue *q, const gbsc_entry *e)
{
    if (q->closed || q->kept == q->limit)
        return 0;
    q->kept++;
    if (q->read == q->count)
        q->read = q->count = 0;
    if (q->count == q->size) {
        size_t size = q->size != 0u ? q->size * 2u : 4096u;
        gbsc_entry *grown = realloc(q->entries, size * sizeof *grown);

        if (grown == NULL)
            return -1;
        q->entries = grown;
        q->size = size;
    }
    q->entries[q->count++] = *e;
    return 0;
}

/* Runs the pair until console has what wanted names, a GBSC_PAIR_ event,
 * keeping what the other console makes meanwhile. */
static int pair_run(console_pair *p, unsigned console, int wanted)
{
    uint64_t start = p->ops->clock(p->console[console]);

    for (;;) {
        gbsc_entry e;
        unsigned ran;
        int events;

        if (p->ops->clock(p->console[console]) - start > BUDGET)
            return GBSC_NEXT_END;
        events = p->ops->step(p->console[0], p->console[1], &ran, &e);
        if (events < 0)
            return GBSC_NEXT_ERROR;
        if ((events & GBSC_PAIR_ENTRY) != 0 && wanted == GBSC_PAIR_ENTRY
            && queue_push(&p->entries[ran], &e) != 0) {
            fputs("sameboy-compare: out of memory\n", stderr);
            return GBSC_NEXT_ERROR;
        }
        if ((events & GBSC_PAIR_FRAME) != 0 && wanted == GBSC_PAIR_FRAME) {
            frame_queue *q = &p->frames[ran];

            if (q->count - q->read == FRAME_SLOTS) {
                fprintf(stderr,
                        "sameboy-compare: console %u is %u frames ahead "
                        "of the other\n",
                        ran + 1u, FRAME_SLOTS);
                return GBSC_NEXT_ERROR;
            }
            if (p->ops->picture(p->console[ran], p->colours[ran],
                                q->frames[q->count++ % FRAME_SLOTS])
                != 0) {
                fprintf(stderr,
                        "sameboy-compare: console %u's picture is no "
                        "15-bit colours\n",
                        ran + 1u);
                return GBSC_NEXT_ERROR;
            }
        }
        if (ran == console && (events & wanted) != 0)
            return GBSC_NEXT_ENTRY;
    }
}

static int pair_entry(void *ctx, unsigned console, gbsc_entry *out)
{
    console_pair *p = ctx;
    entry_queue *q = &p->entries[console];

    if (q->read == q->count) {
        int rc = pair_run(p, console, GBSC_PAIR_ENTRY);

        if (rc != GBSC_NEXT_ENTRY)
            return rc;
    }
    *out = q->entries[q->read++];
    return GBSC_NEXT_ENTRY;
}

static int pair_frame(void *ctx, unsigned console, uint16_t *pixels)
{
    console_pair *p = ctx;
    frame_queue *q = &p->frames[console];

    if (q->read == q->count
        && pair_run(p, console, GBSC_PAIR_FRAME) != GBSC_NEXT_ENTRY)
        return -1;
    memcpy(pixels, q->frames[q->read++ % FRAME_SLOTS], sizeof q->frames[0]);
    return 0;
}

static void pair_free(console_pair *p)
{
    unsigned i;

    for (i = 0; i < 2u; i++) {
        if (p->console[i] != NULL)
            p->ops->free(p->console[i]);
        free(p->entries[i].entries);
    }
}

/* --- The comparison --------------------------------------------------------
 */

typedef struct console_side {
    const link_side *side;
    unsigned console;
} console_side;

static int console_next(void *ctx, gbsc_entry *out)
{
    console_side *c = ctx;

    return c->side->entry(c->side->ctx, c->console, out);
}

static void emit_line(void *user, const char *line)
{
    fprintf(user, "%s\n", line);
}

static int compare_traces(const link_options *o, const link_side *left,
                          const link_side *right, console_pair *closing[2])
{
    int rc = 0;
    unsigned k, i;

    for (k = 0; k < 2u; k++) {
        console_side lc, rc_side;
        gbsc_side l, r;
        gbsc_result res;

        lc.side = left;
        rc_side.side = right;
        lc.console = rc_side.console = k;
        l.name = left->name;
        l.ctx = &lc;
        l.next = console_next;
        r.name = right->name;
        r.ctx = &rc_side;
        r.next = console_next;
        printf("console %u\n", k + 1u);
        res = gbsc_compare(&l, &r, o->max_instructions, emit_line, stdout);
        if (res.status == GBSC_SAME) {
            printf("console %u: no divergence in %" PRIu64 " instructions\n",
                   k + 1u, res.index);
        } else if (res.status == GBSC_DIVERGED) {
            printf("console %u: divergence\n", k + 1u);
            rc = EXIT_DIVERGED;
        } else {
            fprintf(stderr,
                    "sameboy-compare: a side failed at entry %" PRIu64 "\n",
                    res.index);
            return EXIT_USAGE;
        }
        /* This console's later entries are not kept. */
        for (i = 0; i < 2u; i++) {
            closing[i]->entries[k].closed = 1;
            closing[i]->entries[k].read = closing[i]->entries[k].count = 0;
        }
    }
    /* Printed only by a comparison that ran to its end on both consoles,
     * so a test that expects a divergence does not pass on an error. */
    puts(rc == 0 ? "no divergence on either console"
                 : "link: the traces diverge");
    return rc;
}

static int write_pgm(const char *prefix, unsigned console,
                     const uint16_t *shades)
{
    char path[1024];
    FILE *out;
    size_t i;

    if (snprintf(path, sizeof path, "%s-%u.pgm", prefix, console + 1u)
        >= (int)sizeof path)
        return -1;
    out = fopen(path, "wb");
    if (out == NULL)
        return -1;
    fputs("P5\n160 144\n3\n", out);
    for (i = 0; i < FRAME_PIXELS; i++)
        fputc(shades[i] > 3u ? 3 : 3 - shades[i], out);
    return fclose(out);
}

/* The last frame of each console of the left side against a reference
 * picture, as gb-romtest's framebuffer detector judges one: what pins
 * the two linked SameBoys to a result that is not their own. */
static int check_reference(const link_options *o,
                           uint16_t shades[2][FRAME_PIXELS])
{
    static uint8_t expected[FRAME_PIXELS];
    uint8_t *data = NULL;
    size_t size = 0, i;
    png_image image;
    char err[160];
    unsigned k;
    int rc = gbsc_tool_read_file(o->reference, &data, &size);

    if (rc != 0)
        return rc;
    if (!png_decode(data, size, &image, err, sizeof err)) {
        fprintf(stderr, "sameboy-compare: %s: %s\n", o->reference, err);
        free(data);
        return EXIT_USAGE;
    }
    if (!rt_reference_to_shades(image.rgba, image.width, image.height,
                                o->palette, expected, err, sizeof err)) {
        fprintf(stderr, "sameboy-compare: %s: %s\n", o->reference, err);
        rc = EXIT_USAGE;
    }
    png_free(&image);
    free(data);
    for (k = 0; k < 2u && rc != EXIT_USAGE; k++) {
        unsigned long off = 0;

        /* The LCD-off colour is judged as shade 0, as the detector's. */
        for (i = 0; i < FRAME_PIXELS; i++)
            off += (shades[k][i] > 3u ? 0u : shades[k][i]) != expected[i];
        if (off != 0u) {
            printf("console %u: %lu pixels off the reference\n", k + 1u, off);
            rc = EXIT_DIVERGED;
        }
    }
    if (rc == 0)
        puts("both consoles show the reference");
    return rc;
}

/* FNV-1a, 64 bits, over a frame's shades, or over its colours, two
 * bytes each, low byte first. */
static uint64_t frame_digest(const uint16_t *pixels, int colours)
{
    uint64_t h = UINT64_C(0xCBF29CE484222325);
    size_t i;

    for (i = 0; i < FRAME_PIXELS; i++) {
        h = (h ^ (pixels[i] & 0xFFu)) * UINT64_C(0x100000001B3);
        if (colours)
            h = (h ^ (unsigned)(pixels[i] >> 8)) * UINT64_C(0x100000001B3);
    }
    return h;
}

static int compare_frames(const link_options *o, const link_side *left,
                          const link_side *right)
{
    static uint16_t l[2][FRAME_PIXELS], r[FRAME_PIXELS];
    uint64_t frame;
    unsigned k;
    int rc = 0;

    for (frame = 0; frame < o->frames && rc == 0; frame++) {
        for (k = 0; k < 2u && rc == 0; k++) {
            if (left->frame(left->ctx, k, l[k]) != 0
                || right->frame(right->ctx, k, r) != 0) {
                fprintf(stderr,
                        "sameboy-compare: console %u ends no frame %" PRIu64
                        "\n",
                        k + 1u, frame);
                rc = EXIT_USAGE;
            } else if (memcmp(l[k], r, sizeof r) != 0) {
                size_t i = 0;

                while (l[k][i] == r[i])
                    i++;
                printf("console %u: frame %" PRIu64 " differs, first at "
                       "column %u, row %u: %s $%04X, %s $%04X\n",
                       k + 1u, frame, (unsigned)(i % 160u),
                       (unsigned)(i / 160u), left->name, (unsigned)l[k][i],
                       right->name, (unsigned)r[i]);
                rc = EXIT_DIVERGED;
            }
        }
    }
    if (rc == 0)
        printf("no difference in %" PRIu64 " frames on either console, "
               "last frames %016" PRIx64 " %016" PRIx64 "\n",
               o->frames,
               frame_digest(l[0], rt_model_is_cgb(o->console[0].model)),
               frame_digest(l[1], rt_model_is_cgb(o->console[1].model)));
    else if (rc == EXIT_DIVERGED)
        puts("link: the pictures differ");
    if (rc == 0 && o->reference != NULL)
        rc = check_reference(o, l);
    if (rc != EXIT_USAGE && o->output != NULL
        && (write_pgm(o->output, 0u, l[0]) != 0
            || write_pgm(o->output, 1u, l[1]) != 0)) {
        fprintf(stderr, "sameboy-compare: cannot write %s-*.pgm\n", o->output);
        if (rc == 0)
            rc = EXIT_USAGE;
    }
    return rc;
}

/* SameBoy's HLE model of an SGB2, with gb-c's default border in place
 * of its own, as the comparison of the composed picture hands it
 * (sameboy_side.h, new_sgb()). */
static gbsc_sameboy *hosted_sameboy(rt_model model, const uint8_t *boot,
                                    size_t boot_size, const uint8_t *rom,
                                    size_t rom_size)
{
    static uint8_t border[GBSC_BORDER_SIZE];
    gbsc_gbc *g = gbsc_gbc_new_sgb(model, rom, rom_size, boot, boot_size);

    if (g == NULL)
        return NULL;
    gbsc_gbc_border(g, border);
    gbsc_gbc_free(g);
    return gbsc_sameboy_new_sgb(model, boot, boot_size, rom, rom_size, border);
}

/* A pair of SameBoys at power-on. Returns 0, or -1. */
static int pair_start(console_pair *p, const link_options *o,
                      uint8_t *const boot[2], const size_t boot_size[2],
                      uint8_t *const rom[2], const size_t rom_size[2],
                      int linked)
{
    unsigned i;

    p->ops = &sameboy_ops;
    for (i = 0; i < 2u; i++)
        p->colours[i] = rt_model_is_cgb(o->console[i].model);
    for (i = 0; i < 2u; i++) {
        gbsc_sameboy *s =
            o->console[i].host
                ? hosted_sameboy(o->console[i].model, boot[i], boot_size[i],
                                 rom[i], rom_size[i])
                : gbsc_sameboy_new_model(o->console[i].model, boot[i],
                                         boot_size[i], rom[i], rom_size[i]);

        p->console[i] = s;
        if (s == NULL)
            return -1;
        if (o->console[i].battery != NULL)
            gbsc_sameboy_load_battery(s, o->console[i].battery,
                                      o->console[i].battery_size);
        gbsc_sameboy_set_script(s, &o->console[i].script);
        if (o->from_power_on)
            gbsc_sameboy_set_from_power_on(s);
        p->entries[i].limit = o->max_instructions;
    }
    if (linked)
        gbsc_sameboy_link(p->console[0], p->console[1]);
    return 0;
}

/* Two gb-c cores joined by the link library. The traces start at the
 * handoff, as compare's; the pictures at power-on, as frames'. Returns
 * 0, or -1. */
static int gbc_start(console_pair *p, const link_options *o,
                     uint8_t *const boot[2], const size_t boot_size[2],
                     uint8_t *const rom[2], const size_t rom_size[2])
{
    int power_on = o->frames != 0u || o->from_power_on;
    unsigned i;

    p->ops = &gbc_ops;
    for (i = 0; i < 2u; i++) {
        gbsc_gbc *g;

        p->colours[i] = rt_model_is_cgb(o->console[i].model);
        g = o->console[i].host
                ? gbsc_gbc_new_sgb(o->console[i].model, rom[i], rom_size[i],
                                   boot[i], boot_size[i])
                : gbsc_gbc_new_model(o->console[i].model, rom[i], rom_size[i],
                                     power_on ? boot[i] : NULL,
                                     power_on ? boot_size[i] : 0u);

        p->console[i] = g;
        if (g == NULL)
            return -1;
        if (o->console[i].battery != NULL
            && gbsc_gbc_load_battery(g, o->console[i].battery,
                                     o->console[i].battery_size, 0u)
                   != 0) {
            fprintf(stderr, "sameboy-compare: gb-c cannot load %s\n",
                    o->console[i].sav);
            return -1;
        }
        gbsc_gbc_set_script(g, &o->console[i].script);
        p->entries[i].limit = o->max_instructions;
    }
    return gbsc_gbc_link(p->console[0], p->console[1]);
}

/* Whether the cartridge keeps time: the MBC3 with its clock ($0F, $10)
 * and the HuC3 ($FE) (Pan Docs, "The Cartridge Header", $0147). */
static int has_clock(const uint8_t *rom, size_t size)
{
    return size > 0x0147u
           && (rom[0x0147] == 0x0Fu || rom[0x0147] == 0x10u
               || rom[0x0147] == 0xFEu);
}

int gbsc_link_main(int argc, char **argv)
{
    link_options o;
    uint8_t *boot[2] = {NULL, NULL}, *rom[2] = {NULL, NULL};
    size_t boot_size[2] = {0u, 0u}, rom_size[2] = {0u, 0u};
    static console_pair sb, other; /* their frames: too large a local */
    console_pair *closing[2];
    link_side left, right;
    unsigned i;
    int rc = 0;

    memset(&sb, 0, sizeof sb);
    memset(&other, 0, sizeof other);
    sb.ops = other.ops = &sameboy_ops;
    closing[0] = &sb;
    closing[1] = &other;
    if (parse_options(argc, argv, &o) != 0) {
        usage();
        return EXIT_USAGE;
    }
    for (i = 0; i < 2u && rc == 0; i++) {
        console_options *c = &o.console[i];

        rc = gbsc_tool_read_file(c->boot_rom, &boot[i], &boot_size[i]);
        if (rc == 0)
            rc = gbsc_tool_load_rom(c->rom, c->rom_sha256, c->synthetic,
                                    &rom[i], &rom_size[i]);
        if (rc == 0 && c->sav != NULL && has_clock(rom[i], rom_size[i])) {
            fprintf(stderr,
                    "sameboy-compare: %s has a clock, which --sav would "
                    "set apart on the two sides\n",
                    c->rom != NULL ? c->rom : c->synthetic);
            rc = EXIT_USAGE;
        }
        if (rc == 0 && c->sav != NULL)
            rc = gbsc_tool_load_sav(c->sav, c->sav_sha256, &c->battery,
                                    &c->battery_size);
    }
    if (rc == 0 && pair_start(&sb, &o, boot, boot_size, rom, rom_size, 1) != 0)
        rc = EXIT_USAGE;
    /* SameBoy copied each .sav (GB_load_battery_from_buffer()). */
    for (i = 0; i < 2u && o.right_unloaded; i++) {
        free(o.console[i].battery);
        o.console[i].battery = NULL;
    }
    left.name = "SameBoy";
    left.ctx = &sb;
    left.entry = pair_entry;
    left.frame = pair_frame;
    right = left;
    right.ctx = &other;
    if (strcmp(o.right, "gb-c") != 0) {
        right.name = "SameBoy, right";
        if (rc == 0
            && pair_start(&other, &o, boot, boot_size, rom, rom_size,
                          strcmp(o.right, "sameboy") == 0)
                   != 0)
            rc = EXIT_USAGE;
    } else {
        right.name = "gb-c";
        if (rc == 0
            && gbc_start(&other, &o, boot, boot_size, rom, rom_size) != 0)
            rc = EXIT_USAGE;
    }
    if (rc == EXIT_USAGE)
        fputs("sameboy-compare: cannot start both sides\n", stderr);
    if (rc == 0)
        rc = o.frames != 0u ? compare_frames(&o, &left, &right)
                            : compare_traces(&o, &left, &right, closing);
    pair_free(&sb);
    pair_free(&other);
    for (i = 0; i < 2u; i++) {
        free(boot[i]);
        free(rom[i]);
        free(o.console[i].battery);
    }
    return rc;
}
