/*
 * docboy-compare: runs docboy and gb-c in one process, on demand, to see
 * how docboy models a case. Informative only: SameBoy stays the reference
 * (tools/docboy-compare/README.md).
 *
 *   docboy-compare compare --boot-rom FILE --rom FILE
 *                          [--max-instructions N] [--from 0000|0100]
 *                          [--ignore pcmem]
 *   docboy-compare trace --boot-rom FILE --rom FILE
 *                        [--max-instructions N] [--from 0000|0100]
 *   docboy-compare frames --boot-rom FILE --rom FILE --frames N
 *                         [--input CLOCK:BUTTON:press|release]...
 *                         [--input-file FILE]
 *
 * compare: docboy and gb-c instruction by instruction, stopping at the
 * first divergence with the 20 entries before it, in sameboy-compare's
 * format (registers, the bytes at PC, CY). Both cores run the boot ROM;
 * by default the entries start at the $0100 handoff and CY counts from
 * there, with --from 0000 they start at power-on. --ignore pcmem blanks
 * the four bytes at PC on both sides (shown as 00), for a run that would
 * otherwise stop at a byte the program never wrote: each core fills
 * power-on RAM with its own pattern.
 *
 * trace: docboy's entries alone, one per line, for diffing by hand.
 *
 * frames: both cores from power-on, the picture compared at every frame
 * boundary for N frames; the first differing frame's first differing
 * lines are printed (docboy's row, then gb-c's with the equal pixels
 * blanked). --input and --input-file give both cores the same input
 * script, as sameboy-compare frames takes it (tools/common/script.h):
 * clock inputs only, from the $0100 handoff. docboy's side lands an input
 * when the opcode fetch after its time is issued, one M-cycle later than
 * gb-c's (docboy_side.h), which only a JOYP read in that M-cycle sees.
 *
 * Synthetic ROMs: write one with `sameboy-compare make-rom`.
 *
 * Exit codes: 0 no divergence, 1 divergence, 2 usage or other error, 77 a
 * ROM is missing.
 */
#include "compare.h"
#include "docboy_side.h"
#include "gbc_side.h"
#include "script.h"

#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define EXIT_DIVERGED 1
#define EXIT_USAGE    2
#define EXIT_SKIPPED  77

/* The largest ROM accepted: 8 MiB, MBC5's maximum (Pan Docs, "MBC5"). */
#define MAX_ROM_SIZE (8u * 1024u * 1024u)

#define FRAME_PIXELS (160u * 144u)
#define SHOWN_LINES  8u

typedef struct options {
    const char *command;
    const char *boot_rom;
    const char *rom;
    uint64_t max_instructions;
    uint64_t frames;
    int from_power_on;
    int ignore_pcmem;
    rt_script script;
} options;

static void usage(void)
{
    fputs("usage:\n"
          "  docboy-compare compare --boot-rom FILE --rom FILE "
          "[--max-instructions N] [--from 0000|0100]\n"
          "                         [--ignore pcmem]\n"
          "  docboy-compare trace --boot-rom FILE --rom FILE "
          "[--max-instructions N] [--from 0000|0100]\n"
          "  docboy-compare frames --boot-rom FILE --rom FILE --frames N\n"
          "                        [--input CLOCK:BUTTON:press|release]... "
          "[--input-file FILE]\n",
          stderr);
}

/* Reads a whole file. Returns 0, or EXIT_SKIPPED if it does not exist, or
 * EXIT_USAGE on any other error. */
static int read_file(const char *path, uint8_t **data, size_t *size)
{
    FILE *f = fopen(path, "rb");
    uint8_t *buf;
    size_t n;

    if (f == NULL) {
        if (errno == ENOENT) {
            printf("skipped: %s is missing\n", path);
            return EXIT_SKIPPED;
        }
        fprintf(stderr, "docboy-compare: cannot open %s\n", path);
        return EXIT_USAGE;
    }
    buf = malloc(MAX_ROM_SIZE + 1u);
    if (buf == NULL) {
        fclose(f);
        fputs("docboy-compare: out of memory\n", stderr);
        return EXIT_USAGE;
    }
    n = fread(buf, 1, MAX_ROM_SIZE + 1u, f);
    if (ferror(f) || n == 0 || n > MAX_ROM_SIZE) {
        fclose(f);
        free(buf);
        fprintf(stderr,
                "docboy-compare: %s is empty, unreadable or "
                "larger than 8 MiB\n",
                path);
        return EXIT_USAGE;
    }
    fclose(f);
    *data = buf;
    *size = n;
    return 0;
}

/* Adds the inputs of a script file, as sameboy-compare's --input-file:
 * one WHEN:BUTTON:ACTION per line; blank lines and lines starting with '#'
 * are skipped. Returns 0, or -1 on a bad line. */
static int add_input_file(rt_script *script, const char *path)
{
    FILE *f = fopen(path, "r");
    char line[128];
    unsigned long n = 0;

    if (f == NULL) {
        fprintf(stderr, "docboy-compare: cannot open %s\n", path);
        return -1;
    }
    while (fgets(line, sizeof line, f) != NULL) {
        size_t len = strcspn(line, "\r\n");
        char *start = line;

        n++;
        if (line[len] == '\0' && !feof(f)) {
            fprintf(stderr, "docboy-compare: %s:%lu is too long\n", path, n);
            fclose(f);
            return -1;
        }
        line[len] = '\0';
        while (*start == ' ' || *start == '\t')
            start++;
        if (*start == '\0' || *start == '#')
            continue;
        if (!rt_script_add(script, start)) {
            fprintf(stderr, "docboy-compare: bad input at %s:%lu\n", path, n);
            fclose(f);
            return -1;
        }
    }
    fclose(f);
    return 0;
}

static int parse_options(int argc, char **argv, options *o)
{
    int i;

    memset(o, 0, sizeof *o);
    rt_script_init(&o->script);
    o->max_instructions = UINT64_MAX;
    if (argc < 2)
        return -1;
    o->command = argv[1];
    for (i = 2; i < argc; i += 2) {
        const char *arg = argv[i];
        const char *value = i + 1 < argc ? argv[i + 1] : NULL;

        if (value == NULL)
            return -1;
        if (strcmp(arg, "--boot-rom") == 0) {
            o->boot_rom = value;
        } else if (strcmp(arg, "--rom") == 0) {
            o->rom = value;
        } else if (strcmp(arg, "--from") == 0) {
            if (strcmp(value, "0000") == 0)
                o->from_power_on = 1;
            else if (strcmp(value, "0100") != 0)
                return -1;
        } else if (strcmp(arg, "--input") == 0) {
            if (!rt_script_add(&o->script, value)) {
                fprintf(stderr, "docboy-compare: bad input '%s'\n", value);
                return -1;
            }
        } else if (strcmp(arg, "--input-file") == 0) {
            if (add_input_file(&o->script, value) != 0)
                return -1;
        } else if (strcmp(arg, "--ignore") == 0) {
            if (strcmp(value, "pcmem") != 0)
                return -1;
            o->ignore_pcmem = 1;
        } else if (strcmp(arg, "--max-instructions") == 0
                   || strcmp(arg, "--frames") == 0) {
            char *end;
            unsigned long long n;
            errno = 0;
            n = strtoull(value, &end, 10);
            if (errno != 0 || *end != '\0' || *value == '\0')
                return -1;
            if (arg[2] == 'f')
                o->frames = n;
            else
                o->max_instructions = n;
        } else {
            fprintf(stderr, "docboy-compare: unknown option '%s'\n", arg);
            return -1;
        }
    }
    if (o->boot_rom == NULL || o->rom == NULL) {
        fputs("docboy-compare: --boot-rom and --rom are required\n", stderr);
        return -1;
    }
    return 0;
}

/* Both sides, powered on with the same boot ROM and cartridge. gb-c gets
 * the boot ROM only when it runs from power-on; otherwise it starts at the
 * $0100 handoff in its post-boot state (docs/research/phase-3.md, D6). */
typedef struct sides {
    uint8_t *boot, *rom;
    size_t boot_size, rom_size;
    gbdc_docboy *db;
    gbsc_gbc *gc;
} sides;

static int open_sides(const options *o, int gbc_boot_rom, sides *s)
{
    int rc;

    memset(s, 0, sizeof *s);
    rc = read_file(o->boot_rom, &s->boot, &s->boot_size);
    if (rc == 0)
        rc = read_file(o->rom, &s->rom, &s->rom_size);
    if (rc != 0)
        return rc;
    s->db = gbdc_docboy_new(o->boot_rom, o->rom);
    s->gc = gbc_boot_rom
                ? gbsc_gbc_new(s->rom, s->rom_size, s->boot, s->boot_size)
                : gbsc_gbc_new(s->rom, s->rom_size, NULL, 0u);
    if (s->db == NULL || s->gc == NULL) {
        fputs("docboy-compare: cannot start both sides\n", stderr);
        return EXIT_USAGE;
    }
    if (o->from_power_on)
        gbdc_docboy_set_from_power_on(s->db);
    return 0;
}

static void close_sides(sides *s)
{
    gbdc_docboy_free(s->db);
    gbsc_gbc_free(s->gc);
    free(s->boot);
    free(s->rom);
}

static void emit_line(void *user, const char *line)
{
    fprintf((FILE *)user, "%s\n", line);
}

/* A side whose entries have their PCMEM blanked (--ignore pcmem). */
typedef struct blanked {
    void *ctx;
    int (*next)(void *ctx, gbsc_entry *out);
} blanked;

static int next_blanked(void *ctx, gbsc_entry *out)
{
    const blanked *b = ctx;
    int rc = b->next(b->ctx, out);

    if (rc == GBSC_NEXT_ENTRY)
        memset(out->pcmem, 0, sizeof out->pcmem);
    return rc;
}

static int run_compare(const options *o)
{
    sides s;
    gbsc_side left, right;
    blanked left_blanked, right_blanked;
    gbsc_result res;
    int rc = open_sides(o, o->from_power_on, &s);

    if (rc == 0) {
        left.name = "docboy";
        left.ctx = s.db;
        left.next = gbdc_docboy_next;
        right.name = "gb-c";
        right.ctx = s.gc;
        right.next = gbsc_gbc_next;
        if (o->ignore_pcmem) {
            left_blanked.ctx = left.ctx;
            left_blanked.next = left.next;
            left.ctx = &left_blanked;
            left.next = next_blanked;
            right_blanked.ctx = right.ctx;
            right_blanked.next = right.next;
            right.ctx = &right_blanked;
            right.next = next_blanked;
        }
        res =
            gbsc_compare(&left, &right, o->max_instructions, emit_line, stdout);
        if (res.status == GBSC_SAME) {
            printf("no divergence in %" PRIu64 " instructions\n", res.index);
        } else if (res.status == GBSC_DIVERGED) {
            rc = EXIT_DIVERGED;
        } else {
            fprintf(stderr,
                    "docboy-compare: a side failed at entry %" PRIu64 "\n",
                    res.index);
            rc = EXIT_USAGE;
        }
    }
    close_sides(&s);
    return rc;
}

static int run_trace(const options *o)
{
    sides s;
    gbsc_entry e;
    char line[GBSC_LINE_MAX];
    uint64_t i;
    int rc = open_sides(o, 0, &s);

    for (i = 0; rc == 0 && i < o->max_instructions; i++) {
        int next = gbdc_docboy_next(s.db, &e);

        if (next == GBSC_NEXT_END)
            break;
        if (next != GBSC_NEXT_ENTRY) {
            rc = EXIT_USAGE;
            break;
        }
        gbsc_format(&e, line, NULL);
        printf("%s\n", line);
    }
    close_sides(&s);
    return rc;
}

/* Prints the first SHOWN_LINES lines that differ: docboy's shades, then
 * gb-c's with the pixels equal to docboy's as spaces. */
static void show_frame_diff(const uint8_t *db, const uint8_t *gc)
{
    unsigned x, y, shown = 0;

    for (y = 0; y < 144u && shown < SHOWN_LINES; y++) {
        const uint8_t *a = db + y * 160u, *b = gc + y * 160u;

        if (memcmp(a, b, 160u) == 0)
            continue;
        printf("%3u docboy  ", y);
        for (x = 0; x < 160u; x++)
            putchar('0' + a[x]);
        printf("\n    gb-c    ");
        for (x = 0; x < 160u; x++)
            putchar(a[x] == b[x] ? ' ' : '0' + b[x]);
        putchar('\n');
        shown++;
    }
}

/* gb-c hands over a frame the LCD does not show as GB_PIXEL_LCD_OFF
 * (gb/gb.h, 4), as SameBoy does; docboy's blank LCD is white (0) and it has
 * no such frames, so the blank pixel is compared as white. */
static void blank_as_white(uint8_t *shades)
{
    size_t i;

    for (i = 0; i < FRAME_PIXELS; i++) {
        if (shades[i] > 3u)
            shades[i] = 0u;
    }
}

static int run_frames(const options *o)
{
    sides s;
    uint8_t *db_px = NULL, *gc_px = NULL;
    uint64_t f;
    int rc;

    if (o->frames == 0) {
        fputs("docboy-compare: frames needs --frames\n", stderr);
        return EXIT_USAGE;
    }
    for (f = 0; f < o->script.count; f++) {
        if (o->script.inputs[f].trigger != RT_TRIGGER_CLOCK) {
            fputs("docboy-compare: frames takes clock inputs only\n", stderr);
            return EXIT_USAGE;
        }
    }
    rc = open_sides(o, 1, &s);
    if (rc == 0 && o->script.count > 0) {
        gbdc_docboy_set_script(s.db, &o->script);
        gbsc_gbc_set_script(s.gc, &o->script);
    }
    if (rc == 0) {
        db_px = malloc(FRAME_PIXELS);
        gc_px = malloc(FRAME_PIXELS);
        if (db_px == NULL || gc_px == NULL)
            rc = EXIT_USAGE;
    }
    for (f = 0; rc == 0 && f < o->frames; f++) {
        if (gbdc_docboy_frame(s.db, db_px) != 0) {
            fprintf(stderr,
                    "docboy-compare: docboy gave no frame %" PRIu64 "\n", f);
            rc = EXIT_USAGE;
            break;
        }
        gbsc_gbc_frame(s.gc, gc_px);
        blank_as_white(gc_px);
        if (memcmp(db_px, gc_px, FRAME_PIXELS) != 0) {
            printf("frame %" PRIu64 " differs\n", f);
            show_frame_diff(db_px, gc_px);
            rc = EXIT_DIVERGED;
        }
    }
    if (rc == 0)
        printf("no difference in %" PRIu64 " frames\n", o->frames);
    free(db_px);
    free(gc_px);
    close_sides(&s);
    return rc;
}

int main(int argc, char **argv)
{
    options o;

    if (parse_options(argc, argv, &o) != 0) {
        usage();
        return EXIT_USAGE;
    }
    printf("docboy %s (informative; SameBoy is the reference)\n",
           gbdc_docboy_commit);
    if (strcmp(o.command, "compare") == 0)
        return run_compare(&o);
    if (strcmp(o.command, "trace") == 0)
        return run_trace(&o);
    if (strcmp(o.command, "frames") == 0)
        return run_frames(&o);
    usage();
    return EXIT_USAGE;
}
