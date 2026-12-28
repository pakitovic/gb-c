/*
 * The Game Boy Printer's save state (include/gb/gb_printer.h, D8 and the
 * gate of docs/research/phase-18.md, "Step 4 as built"): its bytes, what a
 * load refuses, a console that sends anything, and a print through a real
 * core cut in a byte and in a job. The rules of test_printer.c run cut by
 * states too, with --cut.
 */
#include "gb/gb.h"
#include "gb/gb_persist.h"
#include "gb/gb_printer.h"
#include "printer_rom.h"
#include "rom.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "gbt.h"

enum { INIT = 0x01, PRINT = 0x02, DATA = 0x04, BREAK = 0x08, POLL = 0x0F };

#define STATE GB_PRINTER_STATE_SIZE
#define BAND  GB_PRINTER_BAND_BYTES
#define MS    4194u
#define BIT   512u /* clocks: 8,192 Hz */
#define DOTS  (GB_PRINTER_ROWS * GB_PRINTER_WIDTH)

/* Where each value of a state is. */
enum {
    S_VERSION,
    S_TICK,
    S_SILENCE = S_TICK + 4,
    S_DUE = S_SILENCE + 4,
    S_QUIET_TICKS = S_DUE + 4,
    S_IN,
    S_OUT,
    S_BIT,
    S_LOST,
    S_AT,
    S_COMMAND = S_AT + 4,
    S_COMPRESSION,
    S_LENGTH,
    S_SUM = S_LENGTH + 2,
    S_ARGS = S_SUM + 2,
    S_ANSWER = S_ARGS + 4,
    S_IS_DATA,
    S_HOLDS_BUSY,
    S_IGNORED,
    S_UNREAD,
    S_STATUS,
    S_HIDE_FULL,
    S_ENDED,
    S_AFTER_PRINT,
    S_BLOCKED,
    S_LOST_BUSY,
    S_INIT_WAITS,
    S_STORED,
    S_UNDO = S_STORED + 2,
    S_VALID = S_UNDO + 2,
    S_RUN = S_VALID + 2,
    S_REPEATS,
    S_JOB,
    S_PRINTING,
    S_STOPPING,
    S_COPIES,
    S_PALETTE,
    S_EXPOSURE,
    S_BEFORE,
    S_BANDS,
    S_AFTER,
    S_TURNS,
    S_DONE = S_TURNS + 2,
    S_IMAGE = S_DONE + 2
};

_Static_assert(S_IMAGE + GB_PRINTER_IMAGE_BYTES == STATE, "the whole state");

/* --- A console ------------------------------------------------------------ */

typedef struct bench {
    gb_printer_t printer;
    uint64_t now;
    uint32_t bands, feeds, hash; /* of the paper */
} bench;

static void keep(void *user, const uint8_t *dots, unsigned exposure)
{
    bench *b = user;
    unsigned i;

    b->bands += dots != NULL;
    b->feeds += dots == NULL;
    b->hash = (b->hash ^ exposure) * UINT32_C(16777619);
    for (i = 0; dots != NULL && i < DOTS; i++)
        b->hash = (b->hash ^ dots[i]) * UINT32_C(16777619);
}

static void start(bench *b, uint32_t turn)
{
    memset(b, 0, sizeof *b);
    gb_printer_init(&b->printer, keep, b);
    gb_printer_set_turn(&b->printer, turn);
}

static void wait_clocks(bench *b, uint64_t clocks)
{
    b->now += clocks;
    gb_printer_advance(&b->printer, b->now);
}

static void send_bits(bench *b, unsigned byte, unsigned bits)
{
    unsigned i;

    for (i = 0; i < bits; i++) {
        gb_printer_bit_start(&b->printer, b->now, (int)(byte >> (7u - i) & 1u));
        b->now += BIT / 2u;
        (void)gb_printer_bit_end(&b->printer, b->now);
        b->now += BIT / 2u;
    }
}

/* The first count bytes of a packet of length times fill. */
static void send_some(bench *b, unsigned command, unsigned compression,
                      unsigned length, unsigned fill, unsigned count)
{
    unsigned sum = command + compression + (length & 0xFFu) + (length >> 8)
                   + length * fill;
    const unsigned head[6] = {
        0x88u, 0x33u, command, compression, length & 0xFFu, length >> 8,
    };
    unsigned i;

    for (i = 0; i < count; i++) {
        unsigned byte = 0u;

        if (i < 6u)
            byte = head[i];
        else if (i < 6u + length)
            byte = fill;
        else if (i == 6u + length)
            byte = sum & 0xFFu;
        else if (i == 7u + length)
            byte = sum >> 8 & 0xFFu;
        send_bits(b, byte, 8u);
    }
}

static void packet(bench *b, unsigned command, unsigned length, unsigned fill)
{
    send_some(b, command, 0u, length, fill, length + 10u);
}

/* One band, the empty packet and a Print whose four arguments are all
 * arguments. */
static void start_print(bench *b, unsigned arguments)
{
    packet(b, DATA, BAND, 0x5Au);
    packet(b, DATA, 0u, 0u);
    packet(b, PRINT, 4u, arguments);
}

/* --- The bytes ------------------------------------------------------------ */

static void test_the_layout(gbt_ctx *t)
{
    static const uint8_t expected[S_IMAGE] = {
        1,                                        /* the version */
        0x04, 0x03, 0x02, 0x01,                   /* tick */
        0x14, 0x13, 0x12, 0x11,                   /* silence */
        0x24, 0x23, 0x22, 0x21,                   /* due */
        0x30, 0x31, 0x32, 0x33, 0x34,             /* quiet_ticks to lost */
        0x44, 0x43, 0x42, 0x41,                   /* at */
        0x50, 0x51,                               /* command, compression */
        0x61, 0x60, 0x63, 0x62,                   /* length, sum */
        0x70, 0x71, 0x72, 0x73,                   /* args */
        0x80, 0x81, 0x82, 0x83, 0x84,             /* answer to unread */
        0x90, 0x91, 0x92, 0x93, 0x94, 0x95, 0x96, /* status to init_waits */
        0xA1, 0xA0, 0xA3, 0xA2, 0xA5, 0xA4,       /* stored, undo, valid */
        0xB0, 0xB1,                               /* run, repeats */
        0xC0, 0xC1, 0xC2, 0xC3, 0xC4, 0xC5, 0xC6, 0xC7, 0xC8, /* the job */
        0xD1, 0xD0, 0xD3, 0xD2,                               /* turns, done */
    };
    static bench b;
    static uint8_t state[STATE + 1u];
    gb_printer_t *p = &b.printer;
    unsigned i;

    start(&b, 77u);
    p->clock = UINT64_C(0xEEEEEEEEEEEEEEEE); /* the host's, as the turn */
    p->tick = 0x01020304u;
    p->silence = 0x11121314u;
    p->due = 0x21222324u;
    p->quiet_ticks = 0x30u;
    p->in = 0x31u;
    p->out = 0x32u;
    p->bit = 0x33u;
    p->lost = 0x34u;
    p->at = 0x41424344u;
    p->command = 0x50u;
    p->compression = 0x51u;
    p->length = 0x6061u;
    p->sum = 0x6263u;
    for (i = 0; i < 4u; i++)
        p->args[i] = (uint8_t)(0x70u + i);
    p->answer = 0x80u;
    p->is_data = 0x81u;
    p->holds_busy = 0x82u;
    p->ignored = 0x83u;
    p->unread = 0x84u;
    p->status = 0x90u;
    p->hide_full = 0x91u;
    p->ended = 0x92u;
    p->after_print = 0x93u;
    p->blocked = 0x94u;
    p->lost_busy = 0x95u;
    p->init_waits = 0x96u;
    p->stored = 0xA0A1u;
    p->undo = 0xA2A3u;
    p->valid = 0xA4A5u;
    p->run = 0xB0u;
    p->repeats = 0xB1u;
    p->job = 0xC0u;
    p->printing = 0xC1u;
    p->stopping = 0xC2u;
    p->copies = 0xC3u;
    p->palette = 0xC4u;
    p->exposure = 0xC5u;
    p->before = 0xC6u;
    p->bands = 0xC7u;
    p->after = 0xC8u;
    p->turns = 0xD0D1u;
    p->done = 0xD2D3u;
    for (i = 0; i < GB_PRINTER_IMAGE_BYTES; i++)
        p->image[i] = (uint8_t)(i * 7u + i / 256u);
    memset(state, 0xEE, sizeof state);
    GBT_CHECK(t, gb_printer_save_state(p, state, sizeof state));
    GBT_CHECK(t, memcmp(state, expected, sizeof expected) == 0);
    GBT_CHECK(t, memcmp(state + S_IMAGE, p->image, sizeof p->image) == 0);
    GBT_CHECK(t, state[STATE] == 0xEEu);
    GBT_CHECK(t, !gb_printer_save_state(p, state, STATE - 1u));
    GBT_CHECK(t, !gb_printer_save_state(p, NULL, STATE));
    GBT_CHECK(t, !gb_printer_save_state(NULL, state, STATE));
}

/* --- What a load refuses -------------------------------------------------- */

/* The moments whose states are changed below. */
enum {
    IDLE,
    IN_HEADER,     /* two bytes of a packet */
    DATA_HEADER,   /* the first six of a data packet */
    IN_DATA,       /* a data packet that is being stored */
    IN_POLL,       /* a poll without its answer */
    LOST,          /* out of step */
    PREPARING,     /* a Print, before busy */
    STOPPED_EARLY, /* and a Break before it */
    TURNING,       /* the first of three turns */
    SETTLING,      /* after the last */
    WAITING,       /* and the job waits for a data packet */
    PAUSING,       /* between two copies */
    FEEDING,       /* a feed, with no print */
    STOPPING,      /* a Break came */
    FULL,          /* nine bands */
    MOMENTS
};

#define TURN (100u * MS)

static void reach(bench *b, unsigned moment)
{
    unsigned i;

    start(b, TURN);
    switch (moment) {
    case IN_HEADER:
        send_some(b, DATA, 0u, BAND, 0u, 2u);
        break;
    case DATA_HEADER:
        send_some(b, DATA, 0u, BAND, 0u, 6u);
        break;
    case IN_DATA:
        packet(b, DATA, BAND, 1u);
        send_some(b, DATA, 0u, BAND, 0u, 6u + 100u);
        break;
    case IN_POLL:
        send_some(b, POLL, 0u, 0u, 0u, 8u);
        break;
    case LOST:
        send_bits(b, 0x12u, 8u);
        break;
    case PREPARING:
        start_print(b, 0x11u);
        break;
    case STOPPED_EARLY:
        start_print(b, 0x11u);
        packet(b, BREAK, 0u, 0u);
        break;
    case TURNING:
        start_print(b, 0x11u);
        wait_clocks(b, 50u * MS);
        break;
    case SETTLING:
        start_print(b, 0x01u);
        wait_clocks(b, 25u * MS + 2u * TURN + 7u * MS);
        break;
    case WAITING:
        start_print(b, 0x01u);
        wait_clocks(b, 25u * MS + 2u * TURN);
        send_some(b, DATA, 0u, BAND, 0u, 40u);
        break;
    case PAUSING:
        start_print(b, 0x02u);
        wait_clocks(b, 25u * MS + 3u * TURN + 50u * MS);
        break;
    case FEEDING:
        packet(b, DATA, 0u, 0u);
        packet(b, PRINT, 4u, 0x03u);
        break;
    case STOPPING:
        start_print(b, 0x11u);
        wait_clocks(b, 50u * MS);
        packet(b, BREAK, 0u, 0u);
        break;
    case FULL:
        for (i = 0; i < 9u; i++)
            packet(b, DATA, BAND, i);
        break;
    default:
        break;
    }
}

/* Loads the state of a moment with one value of size bytes changed: whether
 * it is taken. A refusal must leave the printer as it was. */
static int takes(gbt_ctx *t, unsigned moment, unsigned at, unsigned size,
                 uint32_t value)
{
    static bench b, other;
    static uint8_t state[STATE], before[STATE], after[STATE];
    unsigned i;
    int taken;

    reach(&b, moment);
    GBT_CHECK(t, gb_printer_save_state(&b.printer, state, sizeof state));
    for (i = 0; i < size; i++)
        state[at + i] = (uint8_t)(value >> (8u * i));
    start(&other, 3u);
    packet(&other, DATA, BAND, 0x77u);
    GBT_CHECK(t, gb_printer_save_state(&other.printer, before, sizeof before));
    taken = gb_printer_load_state(&other.printer, state, sizeof state);
    GBT_CHECK(t, gb_printer_save_state(&other.printer, after, sizeof after));
    GBT_CHECK(t, memcmp(after, taken ? state : before, sizeof after) == 0);
    GBT_CHECK(t, other.printer.turn == 3u
                     && other.printer.clock == other.now - BIT / 2u
                     && other.printer.user == &other);
    return taken;
}

static void test_what_is_refused(gbt_ctx *t)
{
    /* The last value taken and the first that is not. */
    static const struct {
        unsigned moment, at, size;
        uint32_t good, bad;
    } edges[] = {
        {IDLE, S_VERSION, 1u, 1u, 0u},
        {IDLE, S_VERSION, 1u, 1u, 2u},
        {IDLE, S_TICK, 4u, 42950u, 42951u}, /* 10.24 ms */
        {IDLE, S_TICK, 4u, 1u, 0u},
        {IDLE, S_SILENCE, 4u, 21475u, 21476u}, /* 5.12 ms */
        {IDLE, S_QUIET_TICKS, 1u, 13u, 14u},
        {IDLE, S_BIT, 1u, 7u, 8u},
        {LOST, S_LOST, 1u, 1u, 2u},
        {IDLE, S_ANSWER, 1u, 0x1Fu, 0x20u},
        {IDLE, S_STATUS, 1u, 0x1Du, 0x20u},
        {IDLE, S_HIDE_FULL, 1u, 1u, 2u},
        {IDLE, S_ENDED, 1u, 1u, 2u},
        {IDLE, S_AFTER_PRINT, 1u, 1u, 2u},
        {IDLE, S_BLOCKED, 1u, 1u, 2u},
        {IDLE, S_IGNORED, 1u, 1u, 2u},
        {IDLE, S_UNDO, 2u, 5760u, 5761u},
        {IDLE, S_RUN, 1u, 129u, 130u},
        {IDLE, S_REPEATS, 1u, 1u, 2u},
        {IDLE, S_EXPOSURE, 1u, 0x7Fu, 0x80u},
        {IDLE, S_BEFORE, 1u, 15u, 16u},
        {IDLE, S_BANDS, 1u, 9u, 10u},
        {IDLE, S_AFTER, 1u, 15u, 16u},
        {IDLE, S_TURNS, 2u, 3825u, 3826u}, /* 255 feeds of 15 */
        {IDLE, S_DONE, 2u, 0u, 1u},        /* of no turns */
        /* A packet in progress. */
        {IN_HEADER, S_SILENCE, 4u, 1u, 0u},
        {IN_HEADER, S_LOST, 1u, 1u, 2u},
        {IN_POLL, S_LOST, 1u, 0u, 1u}, /* too far to be out of step */
        {IN_POLL, S_AT, 4u, 9u, 10u},
        {IN_POLL, S_HOLDS_BUSY, 1u, 0u, 1u}, /* it is no data packet */
        {IDLE, S_HOLDS_BUSY, 1u, 0u, 1u},
        {IDLE, S_UNREAD, 1u, 0u, 1u}, /* and not ignored */
        {IN_DATA, S_AT, 4u, 6u + BAND + 3u, 6u + BAND + 4u},
        {IN_DATA, S_AT, 4u, 6u, 5u},
        {IN_DATA, S_IS_DATA, 1u, 1u, 2u},
        {IN_DATA, S_HOLDS_BUSY, 1u, 1u, 0u},
        {IN_DATA, S_COMMAND, 1u, DATA, PRINT},
        {IN_DATA, S_COMPRESSION, 1u, 1u, 2u},
        {DATA_HEADER, S_LENGTH, 2u, 1u, 0u},
        {WAITING, S_HOLDS_BUSY, 1u, 1u, 2u},
        {WAITING, S_UNREAD, 1u, 1u, 2u},
        {IN_DATA, S_LENGTH, 2u, 0x3FFu, 0x400u},
        {IN_DATA, S_UNDO, 2u, BAND + 100u, BAND + 101u},
        {IN_DATA, S_STORED, 2u, BAND, BAND - 1u}, /* less than is valid */
        {IN_DATA, S_VALID, 2u, BAND, BAND + 1u},  /* it can be undone */
        {FULL, S_STORED, 2u, 5760u, 5761u},
        {FULL, S_VALID, 2u, 5760u, 5759u},
        /* The job. */
        {IDLE, S_JOB, 1u, 0u, 1u},
        {IDLE, S_DUE, 4u, 0u, 1u},
        {IDLE, S_STATUS, 1u, 0u, 0x02u}, /* busy with nothing */
        {IDLE, S_PRINTING, 1u, 0u, 1u},
        {IDLE, S_STOPPING, 1u, 0u, 1u},
        {IDLE, S_LOST_BUSY, 1u, 0u, 1u},
        {IDLE, S_INIT_WAITS, 1u, 0u, 1u},
        {PREPARING, S_JOB, 1u, 1u, 2u},
        {PREPARING, S_DUE, 4u, 104858u, 104859u}, /* 25 ms */
        {PREPARING, S_DUE, 4u, 1u, 0u},
        {PREPARING, S_PRINTING, 1u, 1u, 0u},
        {PREPARING, S_PRINTING, 1u, 1u, 2u},
        {STOPPED_EARLY, S_TURNS, 2u, 1u, 0u},
        {PREPARING, S_DONE, 2u, 0u, 1u},
        {PREPARING, S_STOPPING, 1u, 1u, 2u},
        {TURNING, S_JOB, 1u, 2u, 1u},
        {TURNING, S_JOB, 1u, 2u, 3u},
        {TURNING, S_JOB, 1u, 2u, 4u},
        {TURNING, S_JOB, 1u, 2u, 5u},
        {TURNING, S_DUE, 4u, UINT32_MAX, 0u}, /* a turn is the host's */
        {TURNING, S_STATUS, 1u, 0x06u, 0x04u},
        {TURNING, S_LOST_BUSY, 1u, 1u, 2u},
        {TURNING, S_INIT_WAITS, 1u, 1u, 2u},
        {TURNING, S_PRINTING, 1u, 1u, 0u}, /* a feed has no bands */
        {TURNING, S_DONE, 2u, 2u, 3u},
        {TURNING, S_BANDS, 1u, 1u, 2u}, /* not what its turns are */
        {TURNING, S_BEFORE, 1u, 1u, 0u},
        {TURNING, S_AFTER, 1u, 1u, 2u},
        {FEEDING, S_BANDS, 1u, 0u, 1u},
        {FEEDING, S_TURNS, 2u, 3825u, 3826u},
        {SETTLING, S_DUE, 4u, 58720u, 58721u}, /* 14 ms */
        {SETTLING, S_DUE, 4u, 1u, 0u},
        {SETTLING, S_DONE, 2u, 2u, 1u},
        {SETTLING, S_STATUS, 1u, 0x02u, 0x00u},
        {WAITING, S_HOLDS_BUSY, 1u, 1u, 0u},
        {WAITING, S_STOPPING, 1u, 0u, 1u},
        {WAITING, S_PRINTING, 1u, 0u, 1u},
        {PAUSING, S_JOB, 1u, 4u, 5u},
        {PAUSING, S_BANDS, 1u, 1u, 0u}, /* of what copy? */
        {PAUSING, S_PRINTING, 1u, 0u, 1u},
        {PAUSING, S_STOPPING, 1u, 0u, 1u},
        {PAUSING, S_STATUS, 1u, 0x02u, 0x00u},
        {STOPPING, S_STOPPING, 1u, 1u, 2u},
    };
    static bench b;
    static uint8_t state[STATE + 1u];
    size_t i;
    uint32_t tick, due;

    for (i = 0; i < GBT_COUNT(edges); i++) {
        unsigned long failures = t->failures;

        GBT_CHECK(t, takes(t, edges[i].moment, edges[i].at, edges[i].size,
                           edges[i].good));
        GBT_CHECK(t, !takes(t, edges[i].moment, edges[i].at, edges[i].size,
                            edges[i].bad));
        if (t->failures != failures)
            fprintf(stderr, "the checks above failed on edge %u\n",
                    (unsigned)i);
    }

    /* A pause ends with a tick, the twelfth at most. */
    reach(&b, PAUSING);
    tick = b.printer.tick;
    due = b.printer.due;
    GBT_CHECK(t, due > tick && (due - tick) % 42950u == 0u);
    GBT_CHECK(t, takes(t, PAUSING, S_DUE, 4u, tick));
    GBT_CHECK(t, takes(t, PAUSING, S_DUE, 4u, tick + 11u * 42950u));
    GBT_CHECK(t, !takes(t, PAUSING, S_DUE, 4u, tick + 12u * 42950u));
    GBT_CHECK(t, !takes(t, PAUSING, S_DUE, 4u, tick + 1u));
    GBT_CHECK(t, !takes(t, PAUSING, S_DUE, 4u, tick - 1u));

    /* Only a Break leaves a print without bands. */
    reach(&b, PREPARING);
    b.printer.bands = 0u;
    b.printer.turns = 2u;
    GBT_CHECK(t, gb_printer_save_state(&b.printer, state, STATE));
    GBT_CHECK(t, !gb_printer_load_state(&b.printer, state, STATE));
    state[S_STOPPING] = 1u;
    GBT_CHECK(t, gb_printer_load_state(&b.printer, state, STATE));

    reach(&b, PAUSING);
    GBT_CHECK(t, gb_printer_save_state(&b.printer, state, sizeof state));
    GBT_CHECK(t, !gb_printer_load_state(&b.printer, state, STATE - 1u));
    GBT_CHECK(t, !gb_printer_load_state(&b.printer, state, STATE + 1u));
    GBT_CHECK(t, !gb_printer_load_state(&b.printer, NULL, STATE));
    GBT_CHECK(t, !gb_printer_load_state(NULL, state, STATE));
    GBT_CHECK(t, gb_printer_load_state(&b.printer, state, STATE));
}

/* Every moment's own state is taken: a print goes on from it as if it had
 * never been cut, and at another speed when the host asks for one. */
static void test_the_turn_is_the_hosts(gbt_ctx *t)
{
    static bench b, other;
    static uint8_t state[STATE];

    reach(&b, TURNING);
    GBT_CHECK(t, gb_printer_save_state(&b.printer, state, sizeof state));
    start(&other, 10u * MS);
    GBT_CHECK(t, gb_printer_load_state(&other.printer, state, sizeof state));
    wait_clocks(&other, TURN); /* the turn in progress keeps its length */
    GBT_CHECK(t, other.feeds == 2u && other.bands == 1u);
}

/* --- A console that sends anything ---------------------------------------- */

static uint32_t seed;

static uint32_t any(uint32_t below)
{
    seed = seed * UINT32_C(1664525) + UINT32_C(1013904223);
    return (seed >> 8) % below;
}

/* A packet of any kind, whole, cut short or out of step, or a wait. */
static void do_anything(bench *b)
{
    static const uint8_t commands[] = {INIT, PRINT, PRINT, DATA, DATA,
                                       DATA, BREAK, POLL,  0x07};
    static const uint16_t lengths[] = {0, 0, 0, 4, 40, 640, 640, 1023, 1024};
    static const uint32_t waits[] = {BIT, 4u * MS, 6u * MS, 30u * MS,
                                     200u * MS};
    unsigned command = commands[any(GBT_COUNT(commands))];
    unsigned length = lengths[any(GBT_COUNT(lengths))];

    if (command == PRINT && any(8u) != 0u)
        length = 4u;
    if (command != PRINT && command != DATA && any(8u) != 0u)
        length = 0u;
    switch (any(16u)) {
    case 0:
        send_bits(b, any(256u), 1u + any(8u));
        break;
    case 1:
        send_some(b, command, any(3u), length, any(256u), any(length + 10u));
        break;
    case 2:
    case 3:
    case 4:
        wait_clocks(b, 1u + any(waits[any(GBT_COUNT(waits))]));
        break;
    default:
        send_some(b, command, any(4u) == 0u, length,
                  command == PRINT ? any(5u) * 0x11u : any(256u), length + 10u);
        break;
    }
}

/* Two printers hear the same. One is replaced after each packet or wait by
 * another that takes its state, and both end the same. */
static void test_a_console_that_sends_anything(gbt_ctx *t, unsigned runs)
{
    static bench whole, cut, fresh;
    static uint8_t state[STATE], end[STATE];
    unsigned run, i, prints = 0;

    for (run = 0; run < runs; run++) {
        uint32_t turn = run % 2u ? 40u * MS : 1u;
        uint32_t heard;

        start(&whole, turn);
        start(&cut, turn);
        for (i = 0; i < 60u; i++) {
            seed = run * 1000u + i;
            heard = any(1u << 24);
            seed = heard;
            do_anything(&whole);
            seed = heard;
            do_anything(&cut);
            GBT_CHECK(t, gb_printer_save_state(&cut.printer, state, STATE));
            start(&fresh, turn);
            memset(fresh.printer.image, 0x5A, sizeof fresh.printer.image);
            fresh.printer.clock = cut.printer.clock;
            fresh.printer.user = &cut;
            if (!GBT_CHECK(
                    t, gb_printer_load_state(&fresh.printer, state, STATE))) {
                fprintf(stderr, "refused in run %u, step %u\n", run, i);
                return;
            }
            cut.printer = fresh.printer;
        }
        GBT_CHECK(t, gb_printer_save_state(&whole.printer, end, STATE));
        GBT_CHECK(t, memcmp(state, end, STATE) == 0);
        GBT_CHECK(t, whole.bands == cut.bands && whole.feeds == cut.feeds
                         && whole.hash == cut.hash);
        prints += whole.bands;
    }
    GBT_CHECK(t, prints > runs / 4u); /* or it says little */
}

static void test_anything(gbt_ctx *t)
{
    const char *runs = getenv("GB_PRINTER_RUNS"); /* for a longer search */

    test_a_console_that_sends_anything(
        t, runs != NULL ? (unsigned)strtoul(runs, NULL, 10) : 150u);
}

/* A state with one or two bytes changed is refused, or the printer goes on
 * from it only through states that a load takes: a value it never holds
 * that slips in ends in one that is refused. */
static void test_a_changed_state(gbt_ctx *t)
{
    const char *runs = getenv("GB_PRINTER_RUNS");
    unsigned count = runs != NULL ? (unsigned)strtoul(runs, NULL, 10) : 1500u;
    static bench b, next;
    static uint8_t state[STATE];
    unsigned run, i, taken = 0;

    for (run = 0; run < count; run++) {
        seed = run * 7919u;
        reach(&b, any(MOMENTS));
        GBT_CHECK(t, gb_printer_save_state(&b.printer, state, STATE));
        for (i = 0; i <= run % 2u; i++) {
            uint32_t at = 1u + any(S_IMAGE - 1u);

            state[at] = (uint8_t)(any(2u) ? any(4u) : any(256u));
        }
        start(&next, 1u);
        if (!gb_printer_load_state(&next.printer, state, STATE))
            continue;
        taken++;
        for (i = 0; i < 8u; i++) {
            do_anything(&next);
            GBT_CHECK(t, gb_printer_save_state(&next.printer, state, STATE));
            if (!GBT_CHECK(
                    t, gb_printer_load_state(&next.printer, state, STATE))) {
                fprintf(stderr, "refused in run %u, step %u\n", run, i);
                return;
            }
        }
    }
    GBT_CHECK(t, taken > count / 8u);
}

/* --- Through a real core -------------------------------------------------- */

typedef struct console {
    bench b;
    void *memory;
    gb_core_t *gb;
} console;

static void bit_start(void *user, int bit)
{
    console *c = user;

    gb_printer_bit_start(&c->b.printer, gb_clock_count(c->gb), bit);
}

static int bit_end(void *user)
{
    console *c = user;

    return gb_printer_bit_end(&c->b.printer, gb_clock_count(c->gb));
}

static void console_start(console *c, gb_model model, const uint8_t *rom)
{
    gb_callbacks callbacks;

    memset(&callbacks, 0, sizeof callbacks);
    callbacks.user = c;
    callbacks.serial_bit_start = bit_start;
    callbacks.serial_bit_end = bit_end;
    start(&c->b, 200u * MS);
    c->memory = malloc(gb_core_size());
    if (c->memory == NULL
        || gb_init(c->memory, gb_core_size(), model, &c->gb) != GB_OK
        || gb_load_rom(c->gb, rom, GBSC_ROM_SIZE) != GB_OK)
        abort();
    gb_set_callbacks(c->gb, &callbacks);
    gb_reset(c->gb);
}

/* Runs the console, an instruction at a time, to a moment: 0, the fourth
 * bit of a byte in the middle of the image; 1, the second band of the job
 * on its way; 2, the end. */
static int at_moment(const console *c, unsigned moment)
{
    const gb_printer_t *p = &c->b.printer;

    if (moment == 0u)
        return p->is_data && p->stored == BAND + 300u && p->bit == 4u;
    if (moment == 1u)
        return c->b.feeds == 1u && c->b.bands == 1u;
    return gb_peek(c->gb, PRINTER_ROM_DONE) == 1u && !gb_printer_busy(p);
}

static int run_to(console *c, unsigned moment)
{
    unsigned long steps = 0;

    while (!at_moment(c, moment)) {
        if (++steps > 20000000ul)
            return 0;
        (void)gb_step(c->gb);
        gb_printer_advance(&c->b.printer, gb_clock_count(c->gb));
    }
    return 1;
}

static int is_digest(const uint8_t *data, size_t size, const char *expected)
{
    uint8_t digest[GB_PERSIST_SHA256_SIZE];
    char text[2u * GB_PERSIST_SHA256_SIZE + 1u];
    size_t i;

    gb_persist_sha256(data, size, digest);
    for (i = 0; i < sizeof digest; i++)
        (void)snprintf(text + 2u * i, 3u, "%02x", digest[i]);
    if (strcmp(text, expected) == 0)
        return 1;
    fprintf(stderr, "the digest is %s\n", text);
    return 0;
}

/* The gate's round trip: a print of three bands, whole and then carried to
 * a new console and a new printer in the middle of a byte and again in the
 * middle of the job. The three states have the same digest on every target,
 * and both prints end with the same bytes and the same paper. */
static void test_a_print_cut(gbt_ctx *t)
{
    static const struct {
        gb_model model;
        const char *digests[3];
    } cases[] = {
        {GB_MODEL_DMG_B,
         {"83ba237d91ae60e5aaf63095ebadffdf"
          "8c75fe24d0cb9643c9d62e9c3ae26164",
          "e7b0b2a1da63ed252382b7785b2755b7"
          "a8b50c6873f1471cca6ee42f5421faaf",
          "9876671d2fb48dfe6bc4b477ffb2099f"
          "c00dacc99aeae88a94ec05883583a8ad"}},
        {GB_MODEL_CGB_E,
         {"b0688b26afed80bb43ef455f5b161f96"
          "0888d73bc03f12d026eee1b27e9c2141",
          "2060c904cd77e5b8113308718120e3e9"
          "ae8b75816896e8cdd61c0dfec8184adb",
          "30827f75dd2a63da589b393a1b8abf37"
          "0cc03ea57623881e7243275cf728ab63"}},
    };
    static uint8_t rom[GBSC_ROM_SIZE], band[BAND], state[STATE], end[STATE];
    static const uint8_t print[4] = {1u, 0x12u, 0xE4u, 0x40u};
    static console whole, cut[3];
    size_t size = 0, i;
    unsigned m, n;

    for (m = 0; m < GBT_COUNT(cases); m++) {
        printer_rom p;
        uint8_t *core, *core_end;

        printer_rom_begin(&p, rom, cases[m].model == GB_MODEL_CGB_E);
        printer_rom_send(&p, INIT, 0u, NULL, 0u);
        for (n = 0; n < 3u; n++) {
            for (i = 0; i < BAND; i++)
                band[i] = (uint8_t)(i * (n + 3u) + i / 64u);
            printer_rom_send(&p, DATA, 0u, band, BAND);
        }
        printer_rom_send(&p, DATA, 0u, NULL, 0u);
        printer_rom_send(&p, PRINT, 0u, print, sizeof print);
        printer_rom_poll(&p, 0x02u, 0x02u);
        printer_rom_poll(&p, 0x02u, 0u);
        printer_rom_finish(&p);

        console_start(&whole, cases[m].model, rom);
        size = gb_state_size(whole.gb);
        core = malloc(size);
        core_end = malloc(size);
        if (core == NULL || core_end == NULL)
            abort();
        GBT_CHECK(t, run_to(&whole, 2u));
        GBT_CHECK(t, whole.b.bands == 3u && whole.b.feeds == 3u);

        console_start(&cut[0], cases[m].model, rom);
        for (n = 0; n < 3u; n++) {
            console *c = &cut[n];

            GBT_CHECK(t, run_to(c, n));
            GBT_CHECK(t, gb_printer_save_state(&c->b.printer, state, STATE));
            GBT_CHECK(t, is_digest(state, STATE, cases[m].digests[n]));
            GBT_CHECK(t, gb_save_state(c->gb, core, size) == GB_OK);
            if (n == 2u)
                break;
            console_start(c + 1, cases[m].model, rom);
            GBT_CHECK(t, gb_load_state(c[1].gb, core, size) == GB_OK);
            GBT_CHECK(t, gb_printer_load_state(&c[1].b.printer, state, STATE));
            gb_printer_set_clock(&c[1].b.printer, gb_clock_count(c[1].gb));
            c[1].b.bands = c->b.bands;
            c[1].b.feeds = c->b.feeds;
            c[1].b.hash = c->b.hash;
        }
        GBT_CHECK(t, gb_printer_save_state(&whole.b.printer, end, STATE));
        GBT_CHECK(t, memcmp(state, end, STATE) == 0);
        GBT_CHECK(t, gb_save_state(whole.gb, core_end, size) == GB_OK);
        GBT_CHECK(t, memcmp(core, core_end, size) == 0);
        GBT_CHECK(t, whole.b.hash == cut[2].b.hash);
        GBT_CHECK(t, cut[2].b.bands == 3u && cut[2].b.feeds == 3u);
        for (n = 0; n < 3u; n++)
            free(cut[n].memory);
        free(whole.memory);
        free(core);
        free(core_end);
    }
}

int main(void)
{
    static const gbt_case cases[] = {
        {"the layout", test_the_layout},
        {"what is refused", test_what_is_refused},
        {"the turn is the hosts", test_the_turn_is_the_hosts},
        {"a console that sends anything", test_anything},
        {"a changed state", test_a_changed_state},
        {"a print cut", test_a_print_cut},
    };

    return gbt_run(cases, GBT_COUNT(cases));
}
