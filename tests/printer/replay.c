/*
 * printer-replay: a recording of a real Game Boy Printer against the
 * library (docs/research/phase-18.md, D7.1; the gate's first two criteria).
 *
 *   printer-replay <directory> <turn> <bytes> <packets> <class>=<n>...
 *                  [paper=<first>+<sheets>:<sha256>] pictures=<n> [-v]
 *
 * The directory holds the recording's channels, as a Saleae .sal archive
 * has them: digital-0.bin is what the console sends, -1 what the printer
 * sends and -2 the clock. The library is given each byte of the console's
 * at its time, and the ones it answers are compared with the printer's.
 * turn is a turn of that printer's motor, in microseconds (M6).
 *
 * The packets with a byte that differs are counted by the reason, which is
 * one of the behaviours the library leaves out (D5) or an edge in time:
 *   start   the printer, just switched on, had sent no $00 yet (M2);
 *   late    it was printing, and was late to give a byte: an answer that
 *           is not $81 and a status, or a stray byte before it (M7);
 *   misread it was printing, and such a delay had spoiled a packet
 *           before: BAD_SUM shows, or the end of the image is lost (M4);
 *   unread  a data packet's answer lacks UNPROCESSED, since the packet
 *           before was still being expanded (M5);
 *   edge    a job began or ended, or the thirteenth tick of a silence
 *           came, within EDGE of it, so the two printers were not at the
 *           same step (M2, M6);
 *   other   none of these.
 * What is not named must be 0. The counts are exact, so that a change of
 * the library that moves one does not pass unseen.
 *
 * paper= names a print of the recording, so many sheets from the first, and
 * its digest (paper.h): the one a game of tests/roms/printer.cmake must
 * print too. -v lists the sheets.
 *
 * pictures= is how many pictures the player's rule finds in the paper, each
 * of them a file (src/frontends/sdl3/loop/paper.h, C2), when it looks once a
 * frame as the player does.
 *
 * Exit status: 0 when the counts are those given, 1 when they are not, 2
 * on an error, 77 when the recording is missing (SKIP_RETURN_CODE).
 */
#include "gb/gb.h"
#include "gb/gb_printer.h"
#include "loop/paper.h"
#include "paper.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define EXIT_SKIPPED 77

#define SAMPLE_HZ 24000000u
/* Samples between two bits that part two bytes: 0.4 ms. */
#define BYTE_GAP  9600u
#define EDGE      (GB_CLOCK_HZ / 5u) /* clocks: 200 ms */
/* A tick of the printer's main loop, 10.24 ms. The silence that forgets the
 * image has thirteen, and starts anywhere in the first (M2). */
#define TICK      (GB_CLOCK_HZ / 100000u * 1024u)

/* --- The recording -------------------------------------------------------- */

typedef struct edges {
    uint64_t *at; /* the sample each edge is at */
    size_t count;
    unsigned first; /* the level before the first edge */
} edges;

static void fail(const char *what)
{
    fprintf(stderr, "printer-replay: %s\n", what);
    exit(2);
}

static void *allocate(size_t count, size_t size)
{
    void *memory = calloc(count + 1u, size);

    if (memory == NULL)
        fail("out of memory");
    return memory;
}

static uint8_t *read_file(const char *path, size_t *size)
{
    FILE *file = fopen(path, "rb");
    uint8_t *bytes;
    long length;

    if (file == NULL) {
        printf("printer-replay: skipped: %s is missing\n", path);
        exit(EXIT_SKIPPED);
    }
    length = fseek(file, 0L, SEEK_END) == 0 ? ftell(file) : -1L;
    if (length < 0 || fseek(file, 0L, SEEK_SET) != 0)
        fail("cannot read a channel");
    *size = (size_t)length;
    bytes = allocate(*size, 1u);
    if (fread(bytes, 1u, *size, file) != *size)
        fail("cannot read a channel");
    fclose(file);
    return bytes;
}

static uint64_t get64(const uint8_t *at)
{
    uint64_t value = 0;
    unsigned i;

    for (i = 0; i < 8u; i++)
        value |= (uint64_t)at[i] << (8u * i);
    return value;
}

/* The format was read off the files. A header of $33 bytes, and then blocks
 * to the end: a byte, the block's first sample in units of 256, 30 bytes
 * more, the length of its data, the data, the number of marks and the marks,
 * 20 bytes each, whose first ends with the block's first level. The data
 * are the runs between edges, less one: six bits and then seven a byte, high
 * ones first, with a flag for more to come ($40 in the first byte, $80 in
 * the others). A block ends without an edge, unless the next one starts at
 * the other level. */
#define HEADER 0x33u
#define BLOCK  48u /* up to its data */
#define MARK   20u

static edges read_channel(const char *directory, const char *name)
{
    edges out = {NULL, 0u, 0u};
    size_t size, at = HEADER;
    unsigned level = 0u;
    char path[4096];
    uint8_t *file;

    if (snprintf(path, sizeof path, "%s/%s", directory, name)
        >= (int)sizeof path)
        fail("the path is too long");
    file = read_file(path, &size);
    out.at = allocate(size, sizeof *out.at);
    while (at < size) {
        uint64_t sample, length, marks;
        size_t end;

        if (size - at < BLOCK)
            fail("a channel's block is cut");
        sample = get64(file + at + 1u) * 256u;
        length = get64(file + at + 40u);
        at += BLOCK;
        if (length > size - at || size - at - (size_t)length < 8u + MARK)
            fail("a channel's block is cut");
        end = at + (size_t)length;
        marks = get64(file + end);
        if (marks == 0u || marks > (size - end - 8u) / MARK)
            fail("a channel's block is cut");
        if (at == HEADER + BLOCK)
            out.first = file[end + 24u];
        else if (level != file[end + 24u])
            out.at[out.count++] = sample;
        level = file[end + 24u];
        while (at < end) {
            unsigned byte = file[at++];
            uint64_t run = byte & 0x3Fu;
            unsigned more = byte & 0x40u;

            while (more != 0u && at < end) {
                byte = file[at++];
                run = run << 7 | (byte & 0x7Fu);
                more = byte & 0x80u;
            }
            sample += run + 1u;
            if (at < end) {
                out.at[out.count++] = sample;
                level ^= 1u;
            }
        }
        at = end + 8u + (size_t)marks * MARK;
    }
    free(file);
    return out;
}

/* The level of a channel at a sample; *from is the edge to look from and
 * moves on, since the samples asked for only grow. */
static unsigned level_at(const edges *e, uint64_t sample, size_t *from)
{
    while (*from < e->count && e->at[*from] <= sample)
        (*from)++;
    return (e->first ^ (unsigned)(*from & 1u)) & 1u;
}

/* Sheets the player's strip holds here: more than any picture recorded. */
#define ROLL  64u
#define FRAME 70224u /* clocks */

/* --- The replay ----------------------------------------------------------- */

enum { START, LATE, MISREAD, UNREAD, EDGES, OTHER, CLASSES };

static const char *const class_names[CLASSES] = {"start",  "late", "misread",
                                                 "unread", "edge", "other"};

enum { SENT, REAL, OURS, SIDES }; /* of a byte */

typedef struct replay {
    gb_printer_t printer;
    uint64_t clock;     /* now */
    uint64_t job_moved; /* when a job last began or ended */
    uint64_t silent;    /* when a silence of twelve to thirteen ticks ended */
    int busy, awake;    /* a job runs; the printer has answered */

    uint8_t packet[SIDES][0x10000u + 10u];
    size_t size;
    int was_busy, was_asleep; /* at the packet's first byte */

    unsigned long bytes, packets, counts[CLASSES];
    int verbose;

    /* The print that paper= names, and the sheets that came out. */
    paper_digest paper;
    unsigned long sheets, first, wanted;

    gbf_paper roll;
    uint8_t dots[ROLL * GBF_PAPER_SHEET];
    unsigned long pictures;
    uint64_t framed; /* the end of its last frame */
} replay;

/* The player's file of a picture. */
static int on_picture(void *user, const gbf_paper *roll, int again)
{
    replay *r = user;

    if (again || roll->sheets == ROLL)
        fail("a picture longer than the strip");
    r->pictures++;
    if (r->verbose)
        printf("%8.3f s: picture %lu, %u rows\n",
               (double)r->framed / GB_CLOCK_HZ, r->pictures,
               (unsigned)gbf_paper_rows(roll));
    return 0;
}

static void on_paper(void *user, const uint8_t *dots, unsigned exposure)
{
    replay *r = user;

    if (r->verbose)
        printf("%8.3f s: sheet %lu, %s\n", (double)r->clock / GB_CLOCK_HZ,
               r->sheets, dots != NULL ? "a band" : "a feed");
    if (r->sheets - r->first < r->wanted) /* unsigned: not before it */
        paper_add(&r->paper, dots, exposure);
    r->sheets++;
    (void)gbf_paper_add(&r->roll, dots);
}

/* Whether a job begins or ends within EDGE, either way. */
static int near_edge(const replay *r)
{
    static gb_printer_t later;

    later = r->printer;
    later.paper = NULL; /* its sheets are not this printer's */
    gb_printer_advance(&later, r->clock + EDGE);
    return r->clock - r->job_moved < EDGE || r->clock - r->silent < EDGE
           || gb_printer_busy(&later) != r->busy;
}

static unsigned classify(const replay *r)
{
    const uint8_t *real = r->packet[REAL], *ours = r->packet[OURS];
    size_t answer = r->size - 2u;
    unsigned apart = real[answer + 1u] ^ ours[answer + 1u];
    int stray = memcmp(real, ours, answer) != 0;

    if (r->was_asleep)
        return START;
    if (r->busy && r->was_busy && (real[answer] != 0x81u || stray))
        return LATE;
    if (stray || real[answer] != 0x81u || ours[answer] != 0x81u)
        return near_edge(r) ? EDGES : OTHER;
    if (r->busy && (apart & ~0x05u) == 0u
        && (real[answer + 1u] & 0x05u) != 0x04u)
        return MISREAD;
    if (apart == 0x08u && r->packet[SENT][2] == 0x04u
        && !(real[answer + 1u] & 0x08u))
        return UNREAD;
    return near_edge(r) ? EDGES : OTHER;
}

/* A packet is whole, or a byte that starts none (size 1). */
static void end_packet(replay *r)
{
    const uint8_t *real = r->packet[REAL], *ours = r->packet[OURS];
    unsigned class;

    if (r->size > 1u)
        r->packets++;
    if (memcmp(real, ours, r->size) == 0)
        return;
    class = r->size > 1u ? classify(r) : r->was_asleep ? START : OTHER;
    r->counts[class]++;
    if (r->verbose)
        printf("%8.3f s: %s, command $%02X, $%02X%02X, not $%02X%02X\n",
               (double)r->clock / GB_CLOCK_HZ, class_names[class],
               (unsigned)r->packet[SENT][2], (unsigned)ours[r->size - 2u],
               (unsigned)ours[r->size - 1u], (unsigned)real[r->size - 2u],
               (unsigned)real[r->size - 1u]);
}

static void take_byte(replay *r, const uint8_t byte[SIDES])
{
    size_t whole = 0u;
    unsigned side;
    int busy = gb_printer_busy(&r->printer);

    if (busy != r->busy)
        r->job_moved = r->clock;
    r->busy = busy;
    r->bytes++;
    r->awake |= byte[REAL] == 0u;
    if (r->size == 0u) {
        r->was_busy = busy;
        r->was_asleep = !r->awake;
    }
    for (side = 0; side < SIDES; side++)
        r->packet[side][r->size] = byte[side];
    r->size++;
    if (r->size == 2u
        && (r->packet[SENT][0] != 0x88u || r->packet[SENT][1] != 0x33u)) {
        r->size = 1u;
        end_packet(r);
        for (side = 0; side < SIDES; side++)
            r->packet[side][0] = byte[side];
        return;
    }
    if (r->size >= 6u)
        whole = 10u + r->packet[SENT][4] + ((size_t)r->packet[SENT][5] << 8);
    if (r->size == whole) {
        end_packet(r);
        r->size = 0u;
    }
}

static uint64_t clocks_of(uint64_t samples)
{
    return samples * GB_CLOCK_HZ / SAMPLE_HZ;
}

/* The frames of a player until the console's clock is until. */
static void run_frames(replay *r, uint64_t until)
{
    while (until - r->framed >= FRAME) {
        r->framed += FRAME;
        if (r->framed > r->clock) /* not in the middle of a byte */
            gb_printer_advance(&r->printer, r->framed);
        (void)gbf_paper_run(&r->roll, &r->printer, FRAME);
    }
}

/* The eight bits whose falling edges start at clock->at[i]. The data are
 * taken as the clock rises. */
static void send_byte(replay *r, const edges channel[3], size_t i,
                      size_t from[2])
{
    const uint64_t *at = &channel[2].at[i];
    uint8_t byte[SIDES] = {0u, 0u, 0u};
    uint64_t silence = clocks_of(at[0]) - r->clock;
    unsigned bit;

    if (silence >= 12u * (uint64_t)TICK && silence <= 13u * (uint64_t)TICK)
        r->silent = clocks_of(at[0]);
    run_frames(r, clocks_of(at[0]));
    for (bit = 0; bit < 8u; bit++, at += 2) {
        unsigned sent = level_at(&channel[0], at[1] - 2u, &from[0]);
        unsigned real = level_at(&channel[1], at[1] - 2u, &from[1]);
        int ours;

        gb_printer_bit_start(&r->printer, clocks_of(at[0]), (int)sent);
        r->clock = clocks_of(at[1]);
        ours = gb_printer_bit_end(&r->printer, r->clock);
        byte[SENT] = (uint8_t)(byte[SENT] << 1 | sent);
        byte[REAL] = (uint8_t)(byte[REAL] << 1 | real);
        byte[OURS] = (uint8_t)(byte[OURS] << 1 | (unsigned)ours);
    }
    take_byte(r, byte);
}

/* The place of the edge after i's eight bits when a gap cuts them, or 0. */
static size_t cut_byte(const edges *clock, size_t i)
{
    size_t bit;

    for (bit = 1; bit < 8u; bit++)
        if (clock->at[i + 2u * bit] - clock->at[i + 2u * bit - 2u] > BYTE_GAP)
            return i + 2u * bit;
    return 0u;
}

static unsigned long expected(int argc, char **argv, const char *name)
{
    size_t length = strlen(name);
    int i;

    for (i = 5; i < argc; i++)
        if (strncmp(argv[i], name, length) == 0 && argv[i][length] == '=')
            return strtoul(argv[i] + length + 1u, NULL, 10);
    return 0u;
}

/* Whether an argument after the four numbers is one this program has: one
 * that is misspelt would leave its check out. */
static int known(const char *argument)
{
    const char *value = strchr(argument, '=');
    size_t length = value != NULL ? (size_t)(value - argument) : 0u;
    unsigned class;

    for (class = 0; class < CLASSES; class++)
        if (length != 0u && strlen(class_names[class]) == length
            && strncmp(argument, class_names[class], length) == 0)
            return 1;
    return strncmp(argument, "paper=", 6) == 0
           || strncmp(argument, "pictures=", 9) == 0
           || strcmp(argument, "-v") == 0;
}

/* The digest given for a print, whose place goes to r, or NULL. */
static const char *expected_paper(int argc, char **argv, replay *r)
{
    static const char name[] = "paper=";
    int i;

    for (i = 5; i < argc; i++) {
        char *at = argv[i] + sizeof name - 1u;

        if (strncmp(argv[i], name, sizeof name - 1u) != 0)
            continue;
        r->first = strtoul(at, &at, 10);
        if (*at == '+')
            r->wanted = strtoul(at + 1, &at, 10);
        if (*at != ':' || r->wanted == 0u)
            fail("paper= is not <first>+<sheets>:<sha256>");
        return at + 1;
    }
    return NULL;
}

/* Whether the print is all there and has this digest. */
static int check_paper(replay *r, const char *digest)
{
    char text[PAPER_TEXT];
    const char *hex;

    paper_text(&r->paper, text);
    hex = strrchr(text, ' ') + 1;
    printf("sheets %lu to %lu of %lu: %s\n", r->first,
           r->first + r->wanted - 1u, r->sheets, text);
    return r->sheets - r->first >= r->wanted && r->sheets > r->first
           && strcmp(hex, digest) == 0;
}

int main(int argc, char **argv)
{
    static replay r;
    edges channel[3];
    size_t from[2] = {0u, 0u}, i;
    unsigned long turn;
    unsigned class;
    const char *paper;
    int ok;

    turn = argc >= 5 ? strtoul(argv[2], NULL, 10) : 0u;
    if (turn == 0u) {
        fprintf(stderr, "usage: printer-replay <directory> <turn> <bytes> "
                        "<packets> <class>=<n>... "
                        "[paper=<first>+<sheets>:<sha256>] pictures=<n> "
                        "[-v]\n");
        return 2;
    }
    for (i = 5; i < (size_t)argc; i++) {
        if (!known(argv[i]))
            fail("an argument it does not know");
    }
    r.verbose = strcmp(argv[argc - 1], "-v") == 0;
    channel[0] = read_channel(argv[1], "digital-0.bin");
    channel[1] = read_channel(argv[1], "digital-1.bin");
    channel[2] = read_channel(argv[1], "digital-2.bin");

    paper = expected_paper(argc, argv, &r);
    paper_init(&r.paper);
    gbf_paper_init(&r.roll, r.dots, ROLL, on_picture, &r);
    gb_printer_init(&r.printer, on_paper, &r);
    gb_printer_set_turn(&r.printer,
                        (uint32_t)((uint64_t)turn * GB_CLOCK_HZ / 1000000u));
    /* The clock's falling edges are every other one. */
    i = channel[2].first != 0u ? 0u : 1u;
    if (i < channel[2].count) {
        r.framed = clocks_of(channel[2].at[i]);
        gb_printer_set_clock(&r.printer, r.framed);
    }
    while (i + 15u < channel[2].count) {
        size_t next = cut_byte(&channel[2], i);

        if (next == 0u) {
            send_byte(&r, channel, i, from);
            next = i + 16u;
        }
        i = next;
    }
    for (i = 0; i < 3u; i++)
        free(channel[i].at);
    run_frames(&r, r.clock + 2u * GBF_PAPER_QUIET); /* the last one ends */

    ok = r.bytes == strtoul(argv[3], NULL, 10)
         && r.packets == strtoul(argv[4], NULL, 10);
    printf("%lu bytes, %lu packets", r.bytes, r.packets);
    for (class = 0; class < CLASSES; class++) {
        if (r.counts[class] != 0u)
            printf(" %s=%lu", class_names[class], r.counts[class]);
        ok = ok && r.counts[class] == expected(argc, argv, class_names[class]);
    }
    printf(", %lu pictures\n", r.pictures);
    ok = ok && r.pictures == expected(argc, argv, "pictures");
    if (!ok)
        printf("not the counts given\n");
    if (paper != NULL && !check_paper(&r, paper)) {
        printf("not the paper given, %s\n", paper);
        ok = 0;
    }
    return ok ? 0 : 1;
}
