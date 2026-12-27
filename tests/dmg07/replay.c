/*
 * dmg07-replay: a capture of a real adapter against the library
 * (docs/research/phase-17.md, D7; the gate's first criterion).
 *
 *   dmg07-replay <directory> <size> <bytes> <returns>
 *
 * The directory holds the capture's channels, as a Saleae .sal archive
 * has them: digital-4.bin is what the console on port 0 sends, -5 the
 * clock and -6 what the adapter sends, sampled at 25 MHz. The library
 * drives fake consoles (fake_core.h) that send the same replies, and
 * each byte it gives, the time since the one before and the time its
 * eight bits take are compared with the capture's.
 *
 * Port 3 had no console and its line floats (M7), but what the adapter
 * read on it is in the capture: a packet's last block is that port's
 * replies in the packet before. A second console sends those, so that
 * block is compared as the others are.
 *
 * Two things are not the library's:
 *   - the first packet's first two status bytes, since a capture can
 *     start with the console already connected;
 *   - the returns to the ping that port 0 did not ask for, and port 3's
 *     noise seems to have. The library takes no request from a port that
 *     is not connected (D5), so it gets one from port 0, in the last data
 *     packet, in replies that carry no data. They are counted.
 *
 * bytes and returns are how many bytes the capture holds from its first
 * whole ping packet on, and how many returns port 0 did not ask for, so
 * that a change in what is compared does not pass unseen.
 *
 * Exit status: 0 when everything matches, 1 when it does not, 2 on an
 * error, 77 when the capture is missing (SKIP_RETURN_CODE).
 */
#include "gb/gb_dmg07.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fake_core.h"

#define EXIT_SKIPPED 77

#define SAMPLE_HZ  25000000u
/* Samples without a falling edge that part two bytes: 80 us, five bits. */
#define BYTE_GAP   2000u
/* How far the time to the next byte may be, in clocks. The gate asks for
 * one byte step, 4,203 clocks at the fastest; the worst seen is 807. */
#define TIME_SLACK 1000
/* And the time from a byte's first bit to its last. */
#define BITS_SLACK 8

/* --- The capture ---------------------------------------------------------- */

typedef struct edges {
    uint64_t *at; /* the sample each edge is at */
    size_t count;
    int first; /* the level after the first edge */
} edges;

typedef struct capture_byte {
    uint64_t first, last; /* samples of its first and last falling edges */
    uint8_t reply;        /* what the console sent */
    uint8_t port_3;       /* what port 3 did, as far as it is known */
    uint8_t sent;         /* what the adapter sent */
} capture_byte;

typedef struct capture {
    capture_byte *bytes;
    size_t count;
} capture;

static void fail(const char *what)
{
    fprintf(stderr, "dmg07-replay: %s\n", what);
    exit(2);
}

static void *allocate(size_t count, size_t size)
{
    void *memory = calloc(count + 1u, size);

    if (memory == NULL)
        fail("out of memory");
    return memory;
}

/* A file whole, or NULL when it cannot be opened. */
static uint8_t *read_file(const char *path, size_t *size)
{
    FILE *file = fopen(path, "rb");
    uint8_t *bytes;
    long length;

    if (file == NULL)
        return NULL;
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

/* The format was read off the files. A header of $2B bytes, and 8 more
 * when its byte $2A is not zero; the number of blocks; and each block's
 * first and last sample, its first level, a byte, the length of its data
 * and the data. The data are the runs between edges, less one: six bits
 * and then seven a byte, high ones first, with a flag for more to come
 * ($40 in the first byte, $80 in the others). A block ends without an
 * edge, unless the next one starts at the other level. */
#define HEADER 0x2Bu
#define BLOCK  26u

static edges read_channel(const uint8_t *file, size_t size)
{
    size_t at = HEADER, end;
    uint64_t blocks, left, sample = 0;
    unsigned level = 0;
    edges out = {NULL, 0u, 0};

    if (size < HEADER + 16u)
        fail("a channel is too short");
    if (file[HEADER - 1u] != 0u)
        at += 8u;
    out.at = allocate(size, sizeof *out.at);
    blocks = get64(file + at);
    at += 8u;
    for (left = blocks; left > 0u; left--) {
        if (size - at < BLOCK || get64(file + at + 18u) > size - at - BLOCK)
            fail("a channel's block is cut");
        if (left != blocks && file[at + 16u] != level)
            out.at[out.count++] = sample;
        sample = get64(file + at);
        level = file[at + 16u];
        if (out.count == 0u)
            out.first = level == 0u;
        end = at + BLOCK + (size_t)get64(file + at + 18u);
        at += BLOCK;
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
            level ^= 1u;
            if (at < end)
                out.at[out.count++] = sample;
        }
        /* The last run ends the block, not a level. */
        level ^= 1u;
    }
    if (at != size)
        fail("a channel has bytes left over");
    return out;
}

/* The level of a channel at a sample; *from is the edge to look from and
 * moves on, since the samples asked for only grow. */
static unsigned level_at(const edges *e, uint64_t sample, size_t *from)
{
    while (*from < e->count && e->at[*from] <= sample)
        (*from)++;
    /* *from edges have passed: the first gives e->first. */
    return ((unsigned)e->first ^ (*from & 1u) ^ 1u) & 1u;
}

/* The bytes of a capture: groups of eight falling edges of the clock, the
 * data taken as the clock rises. A group cut by the capture's start is
 * dropped. */
static capture read_capture(const char *directory)
{
    static const char *const names[3] = {"digital-4.bin", "digital-5.bin",
                                         "digital-6.bin"};
    edges channel[3];
    size_t from[2] = {0u, 0u}, i;
    capture out;
    unsigned bits = 0;

    for (i = 0; i < 3u; i++) {
        char path[4096];
        size_t size;
        uint8_t *file;

        if (snprintf(path, sizeof path, "%s/%s", directory, names[i])
            >= (int)sizeof path)
            fail("the path is too long");
        file = read_file(path, &size);
        if (file == NULL) {
            printf("dmg07-replay: skipped: %s is missing\n", path);
            exit(EXIT_SKIPPED);
        }
        channel[i] = read_channel(file, size);
        free(file);
    }
    out.bytes = allocate(channel[1].count / 16u + 1u, sizeof *out.bytes);
    out.count = 0u;
    /* The clock's falling edges are every other one, each with the rise
     * after it. */
    for (i = channel[1].first ? 1u : 0u; i + 1u < channel[1].count; i += 2u) {
        uint64_t fall = channel[1].at[i], rise = channel[1].at[i + 1u];
        capture_byte *b = &out.bytes[out.count];

        if (bits != 0u && fall - b->last > BYTE_GAP)
            bits = 0u;
        if (bits == 0u)
            b->first = fall;
        b->last = fall;
        b->reply = (uint8_t)(b->reply << 1
                             | level_at(&channel[0], rise - 2u, &from[0]));
        b->sent = (uint8_t)(b->sent << 1
                            | level_at(&channel[2], rise - 2u, &from[1]));
        if (++bits == 8u) {
            bits = 0u;
            out.count++;
        }
    }
    for (i = 0; i < 3u; i++)
        free(channel[i].at);
    return out;
}

/* --- The replay ----------------------------------------------------------- */

static int32_t clocks_of(uint64_t samples)
{
    return (int32_t)((samples * GB_CLOCK_HZ + SAMPLE_HZ / 2u) / SAMPLE_HZ);
}

static int32_t distance(uint64_t clocks, uint64_t samples)
{
    int32_t apart = (int32_t)clocks - clocks_of(samples);

    return apart < 0 ? -apart : apart;
}

static void keep(gb_core_t *gb, uint8_t received)
{
    *(uint8_t *)gb->user = received;
}

/* Whether the packet at i is a return: all $FF with a ping after it. */
static int is_return(const capture *c, size_t i, size_t packet)
{
    size_t n;

    if (i + packet >= c->count || c->bytes[i + packet].sent != 0xFEu)
        return 0;
    for (n = 0; n < packet; n++)
        if (c->bytes[i + n].sent != 0xFFu)
            return 0;
    return 1;
}

/* And one that the console did not ask for in the two packets before. */
static int is_noise_return(const capture *c, size_t i, size_t packet)
{
    size_t n;

    if (!is_return(c, i, packet))
        return 0;
    for (n = 1; n <= 2u * packet && n <= i; n++)
        if (c->bytes[i - n].reply == 0xFFu)
            return 0;
    return 1;
}

/* Fills in port 3's replies, each from the byte that carries it: reply
 * n + 1 of a packet comes back as byte n of the next one's last block. The
 * first data packet's come from the last ping's, whose fourth byte is its
 * first reply (M5). */
static void read_port_3(capture *c, size_t start, size_t size)
{
    size_t i = start, before, n;
    int data = 0, first = 0;

    while (i < c->count) {
        if (!data) {
            data = first = c->bytes[i].sent == 0xCCu;
            i += 4u;
            continue;
        }
        if (is_return(c, i, 4u * size)) {
            data = 0;
        } else {
            before = i - (first ? 8u : 4u * size);
            for (n = 0; n < size && i + 3u * size + n < c->count; n++)
                c->bytes[before + (first && n == 3u ? 0u : n + 1u)].port_3 =
                    c->bytes[i + 3u * size + n].sent;
            first = 0;
        }
        i += 4u * size;
    }
}

typedef struct tally {
    unsigned long bytes, wrong, late, returns;
    int32_t worst;
} tally;

/* One byte of the capture, c->bytes[i], with the library at the same
 * place. */
static void replay_byte(const capture *c, size_t i, size_t start, size_t size,
                        gb_dmg07_t *hub, gb_core_t *gb, gb_core_t *port_3,
                        tally *sum)
{
    const capture_byte *b = &c->bytes[i];
    size_t packet = 4u * size, place = hub->position;
    /* The replies of the noise's request: with a size of 1 the data go
     * into a packet that is never sent. */
    size_t ask = size == 1u ? 1u : 5u;
    unsigned long before = gb->bytes;
    uint8_t received = 0;

    gb->reply = b->reply;
    port_3->reply = b->port_3;
    if (place >= ask && place < ask + 3u
        && is_noise_return(c, i - place + packet, packet)) {
        gb->reply = 0xFFu;
        sum->returns += place == ask;
    }
    gb->user = &received;
    while (gb->bytes == before)
        (void)gb_dmg07_step(hub);
    sum->bytes++;

    if (b->sent != received && i - start != 1u && i - start != 2u
        && ++sum->wrong <= 10u)
        printf("byte %lu: $%02X, the capture has $%02X\n", (unsigned long)i,
               (unsigned)received, (unsigned)b->sent);
    if (distance(gb->last - gb->first, b->last - b->first) > BITS_SLACK)
        sum->late++;
    if (i > start) {
        int32_t off = distance(gb->first - gb->before, b->first - b[-1].first);

        if (off > sum->worst)
            sum->worst = off;
        if (off > TIME_SLACK && ++sum->late <= 10u)
            printf("byte %lu: %ld clocks off\n", (unsigned long)i, (long)off);
    }
}

int main(int argc, char **argv)
{
    tally sum = {0u, 0u, 0u, 0u, 0};
    size_t i, start = 0, size;
    gb_core_t gb, port_3;
    gb_dmg07_t hub;
    capture c;
    int ok;

    size = argc == 5 ? (size_t)strtoul(argv[2], NULL, 10) : 0u;
    if (size < 1u || size > GB_DMG07_MAX_BYTES) {
        fprintf(stderr,
                "usage: dmg07-replay <directory> <size> <bytes> <returns>\n");
        return 2;
    }
    c = read_capture(argv[1]);
    while (start < c.count && c.bytes[start].sent != 0xFEu)
        start++;
    read_port_3(&c, start, size);

    fake_core_init(&gb, GB_MODEL_DMG_B);
    gb.byte = keep;
    gb.until = &hub.left[0];
    fake_core_init(&port_3, GB_MODEL_DMG_B);
    port_3.until = &hub.left[3];
    gb_dmg07_init(&hub);
    if (gb_dmg07_plug(&hub, 0u, &gb) != GB_OK
        || gb_dmg07_plug(&hub, 3u, &port_3) != GB_OK)
        fail("cannot plug the consoles in");
    for (i = start; i < c.count; i++)
        replay_byte(&c, i, start, size, &hub, &gb, &port_3, &sum);
    free(c.bytes);

    printf("%lu bytes: %lu wrong, %lu late, the worst by %ld clocks; %lu "
           "returns that port 0 did not ask for\n",
           sum.bytes, sum.wrong, sum.late, (long)sum.worst, sum.returns);
    ok = sum.wrong == 0u && sum.late == 0u
         && sum.bytes == strtoul(argv[3], NULL, 10)
         && sum.returns == strtoul(argv[4], NULL, 10);
    if (!ok)
        printf("expected %s bytes and %s returns, none wrong or late\n",
               argv[3], argv[4]);
    return ok ? 0 : 1;
}
