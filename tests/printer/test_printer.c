/*
 * The Game Boy Printer library, rule by rule (include/gb/gb_printer.h;
 * docs/research/phase-18.md, M1-M6, D3, D6, "Step 1 as built"). Recordings
 * of real printers are replayed apart (replay.c); here are the rules, the
 * ones no recording shows included.
 *
 * The expected times are the dossier's, in milliseconds, not the library's
 * constants in clocks. Four hexadecimal digits in a comment are the place
 * in the firmware's listing (TMP87C840_printer_rom.asm).
 *
 * With an argument, --cut, every rule is checked on a printer that a save
 * state (D8) cuts again and again, at every moment of a bit in turn and
 * while it is left alone: a value the state forgets, or one a load refuses
 * though the printer holds it, breaks the rule it belongs to.
 */
#include "gb/gb_printer.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "gbt.h"

enum { INIT = 0x01, PRINT = 0x02, DATA = 0x04, BREAK = 0x08, POLL = 0x0F };

#define BAND 640u

#define CLOCKS_PER_MS 4194u
#define BIT           512u /* clocks: 8,192 Hz */

typedef struct sheet {
    int feed;
    unsigned exposure;
    uint64_t at;
    uint8_t dots[GB_PRINTER_ROWS * GB_PRINTER_WIDTH];
} sheet;

typedef struct bench {
    gb_printer_t printer;
    uint64_t now;
    unsigned count;
    sheet paper[96];
} bench;

static void keep(void *user, const uint8_t *dots, unsigned exposure)
{
    bench *b = user;
    sheet *s = &b->paper[b->count++ % GBT_COUNT(b->paper)];

    s->feed = dots == NULL;
    s->exposure = exposure;
    s->at = b->printer.clock;
    if (dots != NULL)
        memcpy(s->dots, dots, sizeof s->dots);
}

static bench *start(void)
{
    static bench b;

    memset(&b, 0xA5, sizeof b);
    b.now = 0u;
    b.count = 0u;
    gb_printer_init(&b.printer, keep, &b);
    return &b;
}

/* --- The cuts ------------------------------------------------------------- */

static int cutting;

/* With --cut, puts in the printer's place another, of which only what is
 * the host's is the same, that takes its state. */
static void cut(bench *b)
{
    uint8_t state[GB_PRINTER_STATE_SIZE];
    gb_printer_t other;

    if (!cutting)
        return;
    memset(&other, 0x5A, sizeof other);
    other.paper = b->printer.paper;
    other.user = b->printer.user;
    other.clock = b->printer.clock;
    other.turn = b->printer.turn;
    if (!gb_printer_save_state(&b->printer, state, sizeof state)
        || !gb_printer_load_state(&other, state, sizeof state)) {
        fprintf(stderr, "a state of the printer's own was refused\n");
        abort();
    }
    b->printer = other;
}

/* One in seventeen of the moments a bit begins or ends, so that all sixteen
 * of a byte have their turn. */
static void cut_sometimes(bench *b)
{
    static unsigned moment;

    if (++moment % 17u == 0u)
        cut(b);
}

/* --- The console's side --------------------------------------------------- */

static void wait_ms(bench *b, unsigned ms)
{
    for (; cutting && ms > 11u; ms -= 11u) {
        b->now += 11u * CLOCKS_PER_MS;
        gb_printer_advance(&b->printer, b->now);
        cut(b);
    }
    b->now += (uint64_t)ms * CLOCKS_PER_MS;
    gb_printer_advance(&b->printer, b->now);
    cut(b);
}

static unsigned send_bits(bench *b, unsigned byte, unsigned bits)
{
    unsigned got = 0, i;

    for (i = 0; i < bits; i++) {
        gb_printer_bit_start(&b->printer, b->now, (int)(byte >> (7u - i) & 1u));
        cut_sometimes(b);
        b->now += BIT / 2u;
        got = got << 1 | (unsigned)gb_printer_bit_end(&b->printer, b->now);
        cut_sometimes(b);
        b->now += BIT / 2u;
    }
    return got;
}

static unsigned send(bench *b, unsigned byte)
{
    return send_bits(b, byte, 8u);
}

/* A packet up to its checksum's low byte included, with junk added to the
 * sum. Gives the checksum's high byte. */
static unsigned send_body(bench *b, unsigned command, unsigned compression,
                          const uint8_t *data, unsigned length, unsigned junk)
{
    unsigned sum = command + compression + (length & 0xFFu) + (length >> 8);
    unsigned i;

    (void)send(b, 0x88u);
    (void)send(b, 0x33u);
    (void)send(b, command);
    (void)send(b, compression);
    (void)send(b, length & 0xFFu);
    (void)send(b, length >> 8);
    for (i = 0; i < length; i++) {
        sum += data[i];
        (void)send(b, data[i]);
    }
    sum += junk;
    (void)send(b, sum & 0xFFu);
    return sum >> 8 & 0xFFu;
}

/* A packet whole; gives its two answers, $81 and the status. */
static unsigned packet(bench *b, unsigned command, unsigned compression,
                       const uint8_t *data, unsigned length)
{
    unsigned answer;

    (void)send(b, send_body(b, command, compression, data, length, 0u));
    answer = send(b, 0u) << 8;
    return answer | send(b, 0u);
}

static unsigned command(bench *b, unsigned value)
{
    return packet(b, value, 0u, NULL, 0u);
}

static unsigned poll(bench *b)
{
    return command(b, POLL);
}

static unsigned wrong_sum(bench *b, unsigned value, const uint8_t *data,
                          unsigned length)
{
    unsigned answer;

    (void)send(b, send_body(b, value, 0u, data, length, 1u));
    answer = send(b, 0u) << 8;
    return answer | send(b, 0u);
}

/* A band whose bytes are all value: a colour of $00 or $FF, 0 or 3. */
static unsigned send_band(bench *b, unsigned value)
{
    uint8_t band[BAND];

    memset(band, (int)value, sizeof band);
    return packet(b, DATA, 0u, band, BAND);
}

static unsigned print(bench *b, unsigned sheets, unsigned margins,
                      unsigned palette, unsigned exposure)
{
    uint8_t arguments[4];

    arguments[0] = (uint8_t)sheets;
    arguments[1] = (uint8_t)margins;
    arguments[2] = (uint8_t)palette;
    arguments[3] = (uint8_t)exposure;
    return packet(b, PRINT, 0u, arguments, 4u);
}

/* The empty packet, a Print, the time until busy rises and a poll, from
 * which on FULL shows. */
static void end_and_print(bench *b, unsigned sheets, unsigned margins)
{
    (void)command(b, DATA);
    (void)print(b, sheets, margins, 0xE4u, 0x40u);
    wait_ms(b, 20u);
    (void)poll(b);
}

/* Runs until the job ends, for at most a minute and a half. */
static void finish(bench *b)
{
    unsigned i;

    for (i = 0; i < 90000u && gb_printer_busy(&b->printer); i++)
        wait_ms(b, 1u);
}

static int is_band(const sheet *s, unsigned dot)
{
    size_t i;

    for (i = 0; i < sizeof s->dots; i++)
        if (s->dots[i] != dot)
            return 0;
    return !s->feed;
}

/* The paper so far as letters: "." a feed, "0" to "3" a band of one dot,
 * "?" any other band. */
static int paper_is(const bench *b, const char *expected)
{
    unsigned i;

    if (strlen(expected) != b->count)
        return 0;
    for (i = 0; i < b->count; i++) {
        const sheet *s = &b->paper[i];
        char is = '?';

        if (s->feed)
            is = '.';
        else if (is_band(s, s->dots[0]))
            is = "0123"[s->dots[0]];
        if (is != expected[i])
            return 0;
    }
    return 1;
}

/* Whether a time in clocks is ms, give or take slack. */
static int is_ms(uint64_t clocks, unsigned ms, unsigned slack)
{
    return clocks >= (uint64_t)(ms - slack) * CLOCKS_PER_MS
           && clocks <= (uint64_t)(ms + slack) * CLOCKS_PER_MS;
}

/* --- M1: the answer ------------------------------------------------------- */

/* $00 through the packet, and then $81 and the status (manual, 3.1). */
static void test_the_answer_comes_at_the_end(gbt_ctx *t)
{
    static const uint8_t body[8] = {0x88u, 0x33u, 0x0Fu, 0u, 0u, 0u, 0x0Fu, 0u};
    bench *b = start();
    unsigned i;

    (void)command(b, INIT);
    for (i = 0; i < 8u; i++)
        GBT_CHECK(t, send(b, body[i]) == 0x00u);
    GBT_CHECK(t, send(b, 0u) == 0x81u);
    GBT_CHECK(t, send(b, 0u) == 0x00u);
    GBT_CHECK(t, send(b, 0x88u) == 0x00u);
    (void)start();
    (void)command(b, BREAK + 1u);
    (void)print(b, 1u, 0u, 0xE4u, 0x40u);
    GBT_CHECK(t, poll(b) == 0x8110u);
    GBT_CHECK(t, send(b, 0x88u) == 0x00u);
}

/* The status is built before the sum is compared (B62F, B67C): a wrong sum
 * shows in the next answer, but its packet is refused on the spot. */
static void test_a_wrong_sum_shows_one_packet_late(gbt_ctx *t)
{
    static const uint8_t band[BAND] = {0u};
    bench *b = start();

    GBT_CHECK(t, wrong_sum(b, DATA, band, BAND) == 0x8100u);
    GBT_CHECK(t, poll(b) == 0x8101u);
    GBT_CHECK(t, poll(b) == 0x8100u);
    /* Nothing was stored: there is no image to print. */
    end_and_print(b, 1u, 0x01u);
    finish(b);
    GBT_CHECK(t, paper_is(b, "."));
}

/* The sum has 16 bits and its low byte goes first. */
static void test_the_sum_has_16_bits(gbt_ctx *t)
{
    bench *b = start();

    GBT_CHECK(t, send_band(b, 0xFFu) == 0x8100u); /* sum $27D86 */
    GBT_CHECK(t, command(b, DATA) == 0x8108u);
}

/* --- M2: the silences ----------------------------------------------------- */

/* 5.12 ms between two bytes drop the packet; a real printer took 4 ms and
 * refused 7 (B99E). */
static void test_a_silence_drops_the_packet(gbt_ctx *t)
{
    bench *b = start();

    (void)send(b, 0x88u);
    (void)send(b, 0x33u);
    wait_ms(b, 4u);
    (void)send(b, POLL);
    (void)send(b, 0u);
    (void)send(b, 0u);
    (void)send(b, 0u);
    (void)send(b, POLL);
    (void)send(b, 0u);
    GBT_CHECK(t, send(b, 0u) == 0x81u);
    GBT_CHECK(t, send(b, 0u) == 0x00u);

    (void)send(b, 0x88u);
    (void)send(b, 0x33u);
    wait_ms(b, 6u);
    GBT_CHECK(t, poll(b) == 0x8100u);
}

/* With the bits of a byte cut short (B99E resets the port)... */
static void test_a_silence_drops_loose_bits(gbt_ctx *t)
{
    bench *b = start();

    (void)send(b, 0x88u);
    (void)send_bits(b, 0u, 3u);
    wait_ms(b, 6u);
    GBT_CHECK(t, poll(b) == 0x8100u);
    /* Between two packets that wait does not run, and 6 ms drop nothing.
     * The firmware drops them after 123 to 246 (831F); here they stay. */
    (void)send_bits(b, 0x88u, 3u);
    wait_ms(b, 6u);
    (void)send_bits(b, 0x88u << 3, 5u);
    (void)send(b, 0x33u);
    GBT_CHECK(t, send(b, POLL) == 0x00u);
}

/* ...and with the data it had given, up to the last whole band (A382). */
static void test_a_silence_undoes_the_data(gbt_ctx *t)
{
    bench *b = start();
    unsigned i;

    (void)send_band(b, 0xFFu);
    (void)send(b, 0x88u);
    (void)send(b, 0x33u);
    (void)send(b, DATA);
    (void)send(b, 0u);
    (void)send(b, 0x80u);
    (void)send(b, 0x02u);
    for (i = 0; i < 100u; i++)
        (void)send(b, 0u);
    wait_ms(b, 6u);
    GBT_CHECK(t, send_band(b, 0xFFu) == 0x8108u);
    end_and_print(b, 1u, 0u);
    finish(b);
    GBT_CHECK(t, paper_is(b, "33"));
}

/* It goes back to where the packet began, or to the last band it ended
 * (A3AD); a packet without data undoes none. */
static void test_how_far_it_is_undone(gbt_ctx *t)
{
    uint8_t zeros[0x3FFu], black[BAND / 2u];
    bench *b = start();

    memset(zeros, 0, sizeof zeros);
    memset(black, 0xFF, sizeof black);
    (void)packet(b, DATA, 0u, black, sizeof black);
    (void)wrong_sum(b, DATA, zeros, 100u);
    (void)packet(b, DATA, 0u, black, sizeof black);
    (void)packet(b, DATA, 0u, black, sizeof black);
    (void)wrong_sum(b, DATA, zeros, 0x3FFu); /* ends two bands */
    (void)send_band(b, 0xFFu);
    (void)send(b, 0x88u);
    (void)send(b, 0x33u);
    wait_ms(b, 6u);
    (void)send_band(b, 0u);
    end_and_print(b, 1u, 0u);
    finish(b);
    GBT_CHECK(t, paper_is(b, "3?030"));
    GBT_CHECK(t, b->paper[1].dots[0] == 3u);
    GBT_CHECK(t, b->paper[1].dots[8u * GB_PRINTER_WIDTH] == 0u);
}

/* Thirteen ticks of 10.24 ms without a byte are an Init (82DC): 123 to
 * 133 ms. */
static void test_a_long_silence_is_an_init(gbt_ctx *t)
{
    bench *b = start();

    (void)send_band(b, 0xFFu);
    (void)command(b, DATA);
    wait_ms(b, 120u);
    GBT_CHECK(t, poll(b) == 0x8104u);
    wait_ms(b, 134u);
    GBT_CHECK(t, poll(b) == 0x8100u);
    GBT_CHECK(t, print(b, 1u, 0u, 0xE4u, 0x40u) == 0x8110u);
}

/* But not while a job runs: the image can be printed again after it. */
static void test_a_job_holds_the_long_silence(gbt_ctx *t)
{
    bench *b = start();

    (void)send_band(b, 0xFFu);
    end_and_print(b, 1u, 0x03u);
    wait_ms(b, 4600u); /* 39 ms and four turns are 4,555 */
    GBT_CHECK(t, poll(b) == 0x8104u);
    GBT_CHECK(t, print(b, 1u, 0u, 0xE4u, 0x40u) == 0x8104u);
    finish(b);
    GBT_CHECK(t, paper_is(b, "3...3"));
}

/* A byte out of place: $FF until 5.12 ms of silence, and the image is
 * forgotten (B3BF). */
static void test_out_of_step(gbt_ctx *t)
{
    bench *b = start();

    (void)command(b, DATA);
    (void)send(b, 0x00u);
    wait_ms(b, 6u);
    GBT_CHECK(t, send(b, 0x88u) == 0xFFu);
    GBT_CHECK(t, send(b, 0x33u) == 0x00u);
    wait_ms(b, 6u);
    GBT_CHECK(t, poll(b) == 0x8100u);

    (void)send_band(b, 0xFFu);
    (void)command(b, DATA);
    (void)send(b, 0x00u);
    GBT_CHECK(t, poll(b) == 0xFFFFu);
    wait_ms(b, 4u);
    GBT_CHECK(t, poll(b) == 0xFFFFu);
    wait_ms(b, 6u);
    GBT_CHECK(t, send(b, 0x88u) == 0xFFu); /* it was in the port */
    (void)send(b, 0x32u);
    GBT_CHECK(t, poll(b) == 0xFFFFu);
    wait_ms(b, 6u);
    GBT_CHECK(t, poll(b) == 0x8100u);
}

/* If it was printing, every packet reads $FF until the job ends, and the
 * image stays. */
static void test_out_of_step_in_a_job(gbt_ctx *t)
{
    bench *b = start();
    unsigned i;

    (void)send_band(b, 0xFFu);
    end_and_print(b, 1u, 0u);
    (void)send(b, 0x00u);
    wait_ms(b, 6u);
    GBT_CHECK(t, poll(b) == 0xFFFFu);
    wait_ms(b, 500u);
    GBT_CHECK(t, poll(b) == 0xFFFFu);
    finish(b);
    wait_ms(b, 6u);
    GBT_CHECK(t, poll(b) == 0x8104u);
    /* Junk from before busy rises until after the job ends. */
    (void)print(b, 1u, 0u, 0xE4u, 0x40u);
    while (b->count < 2u)
        GBT_CHECK(t, send(b, 0x00u) != 0x81u);
    wait_ms(b, 6u);
    GBT_CHECK(t, poll(b) == 0xFFFFu); /* 7 ms before the end */
    for (i = 0; i < 20u; i++)
        (void)send(b, 0x00u);
    wait_ms(b, 6u);
    GBT_CHECK(t, !gb_printer_busy(&b->printer));
    GBT_CHECK(t, poll(b) == 0x8104u);
}

/* The command is carried out after the second answer byte, and the wait
 * for it started at the sum (B64A, B697, B6C9). No recording shows it
 * (O1). */
static void test_an_answer_read_late_cancels(gbt_ctx *t)
{
    bench *b = start();

    (void)send_band(b, 0xFFu);
    (void)send(b, send_body(b, DATA, 0u, NULL, 0u, 0u));
    (void)send(b, 0u);
    (void)send(b, 0u);
    (void)send(b, send_body(b, INIT, 0u, NULL, 0u, 0u));
    wait_ms(b, 3u);
    GBT_CHECK(t, send(b, 0u) == 0x81u);
    wait_ms(b, 3u); /* 7 ms and more after the sum */
    GBT_CHECK(t, send(b, 0x88u) == 0x00u);
    wait_ms(b, 6u);
    GBT_CHECK(t, poll(b) == 0x8104u);
    /* In time it is an Init. */
    (void)command(b, INIT);
    GBT_CHECK(t, poll(b) == 0x8100u);
}

/* --- M3: the commands ----------------------------------------------------- */

/* Init: it is answered with the status before it. */
static void test_init(gbt_ctx *t)
{
    bench *b = start();

    (void)send_band(b, 0xFFu);
    (void)command(b, DATA);
    GBT_CHECK(t, command(b, INIT) == 0x8108u);
    GBT_CHECK(t, poll(b) == 0x8100u);
    GBT_CHECK(t, command(b, DATA) == 0x8100u);
    (void)print(b, 1u, 0u, 0xE4u, 0x40u);
    finish(b);
    GBT_CHECK(t, paper_is(b, "")); /* no image, no feeds */
}

/* While busy it is ignored, but for UNPROCESSED (8564, B4F2). */
static void test_init_while_busy(gbt_ctx *t)
{
    bench *b = start();

    (void)send_band(b, 0xFFu);
    end_and_print(b, 1u, 0u);
    GBT_CHECK(t, command(b, INIT) == 0x810Eu);
    finish(b);
    GBT_CHECK(t, paper_is(b, "3"));
    GBT_CHECK(t, poll(b) == 0x8104u); /* a poll clears it by now */
}

/* An Init that came before busy rose waits for the job's end (B6F4). */
static void test_init_as_busy_rises(gbt_ctx *t)
{
    bench *b = start();
    unsigned high;

    (void)send_band(b, 0xFFu);
    (void)command(b, DATA);
    (void)print(b, 2u, 0u, 0xE4u, 0x40u);
    wait_ms(b, 15u);
    high = send_body(b, INIT, 0u, NULL, 0u, 0u); /* 7 ms */
    wait_ms(b, 4u);
    (void)send(b, high);
    GBT_CHECK(t, send(b, 0u) == 0x81u);
    (void)send(b, 0u);
    GBT_CHECK(t, poll(b) == 0x8106u);
    finish(b);
    GBT_CHECK(t, paper_is(b, "3"));
    GBT_CHECK(t, poll(b) == 0x8100u);
    /* Once. */
    (void)send_band(b, 0xFFu);
    end_and_print(b, 1u, 0u);
    finish(b);
    GBT_CHECK(t, poll(b) == 0x8104u);
}

/* A Print needs the empty packet and its four arguments (B4D4). */
static void test_what_a_print_needs(gbt_ctx *t)
{
    static const uint8_t arguments[5] = {1u, 0u, 0xE4u, 0x40u, 0u};
    bench *b = start();

    (void)send_band(b, 0xFFu);
    GBT_CHECK(t, print(b, 1u, 0u, 0xE4u, 0x40u) == 0x8118u);
    (void)command(b, DATA);
    GBT_CHECK(t, packet(b, PRINT, 0u, arguments, 3u) == 0x8118u);
    GBT_CHECK(t, packet(b, PRINT, 0u, arguments, 0u) == 0x8118u);
    GBT_CHECK(t, !gb_printer_busy(&b->printer));
    GBT_CHECK(t, packet(b, PRINT, 0u, arguments, 5u) == 0x8108u);
    GBT_CHECK(t, gb_printer_busy(&b->printer));
}

/* One that comes while it prints is ignored. */
static void test_a_print_while_printing(gbt_ctx *t)
{
    static const uint8_t few[3] = {1u, 0u, 0xE4u};
    bench *b = start();

    (void)send_band(b, 0xFFu);
    end_and_print(b, 1u, 0u);
    GBT_CHECK(t, print(b, 3u, 0x33u, 0x1Bu, 0x00u) == 0x8106u);
    /* Its length is not looked at, nor its sum compared. */
    GBT_CHECK(t, packet(b, PRINT, 0u, few, sizeof few) == 0x8106u);
    GBT_CHECK(t, wrong_sum(b, PRINT, few, sizeof few) == 0x8106u);
    GBT_CHECK(t, poll(b) == 0x8106u);
    finish(b);
    GBT_CHECK(t, paper_is(b, "3"));
    /* And while it feeds. */
    (void)print(b, 0u, 0x02u, 0xE4u, 0x40u);
    GBT_CHECK(t, print(b, 1u, 0u, 0xE4u, 0x40u) == 0x8106u);
    finish(b);
    GBT_CHECK(t, paper_is(b, "3.."));
}

/* The empty data packet: the second is an error, and so are data after it
 * and an empty one that says it is compressed (B52A). */
static void test_the_empty_packet(gbt_ctx *t)
{
    bench *b = start();

    (void)send_band(b, 0xFFu);
    GBT_CHECK(t, packet(b, DATA, 1u, NULL, 0u) == 0x8118u);
    GBT_CHECK(t, command(b, DATA) == 0x8108u);
    GBT_CHECK(t, command(b, DATA) == 0x8118u);
    GBT_CHECK(t, send_band(b, 0xFFu) == 0x8118u);
    (void)print(b, 1u, 0u, 0xE4u, 0x40u);
    finish(b);
    GBT_CHECK(t, paper_is(b, "3"));
}

/* Data while busy are answered and lost, and their sum is not compared
 * (B8BE, B916). */
static void test_data_while_busy(gbt_ctx *t)
{
    static const uint8_t junk[4] = {1u, 2u, 3u, 4u};
    bench *b = start();

    (void)send_band(b, 0xFFu);
    end_and_print(b, 1u, 0u);
    GBT_CHECK(t, wrong_sum(b, DATA, junk, 4u) == 0x8106u);
    GBT_CHECK(t, poll(b) == 0x8106u);
    GBT_CHECK(t, command(b, DATA) == 0x8106u);
    GBT_CHECK(t, gb_printer_busy(&b->printer));
    finish(b);
    GBT_CHECK(t, poll(b) == 0x8104u);
}

/* Data right after a Print come in before busy rises: they are undone when
 * it does (B588). If they have all come by then, they are kept and their
 * answer hides it. */
static void test_data_as_busy_rises(gbt_ctx *t)
{
    static const uint8_t one[1] = {0xFFu}, band[BAND] = {0u};
    bench *b = start();

    (void)send_band(b, 0xFFu);
    (void)command(b, DATA);
    (void)print(b, 1u, 0u, 0xE4u, 0x40u);
    GBT_CHECK(t, wrong_sum(b, DATA, band, BAND) == 0x8102u);
    GBT_CHECK(t, poll(b) == 0x8102u); /* the sum was not compared */
    finish(b);
    end_and_print(b, 1u, 0x01u);
    finish(b);
    GBT_CHECK(t, b->count == 2u && b->paper[1].feed);

    b = start();
    (void)send_band(b, 0xFFu);
    (void)command(b, DATA);
    (void)print(b, 1u, 0u, 0xE4u, 0x40u);
    wait_ms(b, 18u); /* and seven bytes are 24.8 */
    GBT_CHECK(t, packet(b, DATA, 0u, one, 1u) == 0x8100u);
    GBT_CHECK(t, poll(b) == 0x810Au);

    /* The same when it rises in the last byte of them. */
    b = start();
    (void)send_band(b, 0xFFu);
    (void)command(b, DATA);
    (void)print(b, 1u, 0u, 0xE4u, 0x40u);
    b->now += 25u * CLOCKS_PER_MS - (6u * 8u * BIT + 2000u);
    GBT_CHECK(t, packet(b, DATA, 0u, one, 1u) == 0x8100u);
    GBT_CHECK(t, poll(b) == 0x810Au);
}

/* A data packet that is coming in as the job ends holds busy until its own
 * end (8634, 864A). */
static void test_data_hold_busy(gbt_ctx *t)
{
    bench *b = start();
    unsigned i;

    (void)send_band(b, 0xFFu);
    end_and_print(b, 1u, 0u);
    wait_ms(b, 1100u); /* the job ends in some 30 ms */
    GBT_CHECK(t, poll(b) == 0x8106u);
    (void)send(b, 0x88u);
    (void)send(b, 0x33u);
    (void)send(b, DATA);
    (void)send(b, 0u);
    (void)send(b, 0x80u);
    (void)send(b, 0x02u);
    for (i = 0; i < BAND; i++)
        (void)send(b, 0u);
    GBT_CHECK(t, gb_printer_busy(&b->printer));
    (void)send(b, 0u);
    (void)send(b, 0u);
    GBT_CHECK(t, send(b, 0u) == 0x81u);
    GBT_CHECK(t, send(b, 0u) == 0x06u);
    GBT_CHECK(t, !gb_printer_busy(&b->printer));
    GBT_CHECK(t, poll(b) == 0x8104u);
}

/* Break: the band in progress is the last, and data are refused until an
 * Init (85FD, B53B). */
static void test_break(gbt_ctx *t)
{
    bench *b = start();

    (void)send_band(b, 0xFFu);
    (void)send_band(b, 0x00u);
    (void)send_band(b, 0xFFu);
    end_and_print(b, 2u, 0x13u);
    wait_ms(b, 1129u + 300u); /* in the first band, after the feed */
    GBT_CHECK(t, command(b, BREAK) == 0x8106u);
    GBT_CHECK(t, poll(b) == 0x8106u);
    finish(b);
    GBT_CHECK(t, paper_is(b, ".3"));
    GBT_CHECK(t, is_ms(b->now - b->paper[1].at, 14u, 2u));
    GBT_CHECK(t, poll(b) == 0x8104u);
    GBT_CHECK(t, send_band(b, 0xFFu) == 0x8114u);
    GBT_CHECK(t, poll(b) == 0x8114u);
    (void)command(b, INIT);
    GBT_CHECK(t, send_band(b, 0xFFu) == 0x8100u);
    GBT_CHECK(t, poll(b) == 0x8100u);
    end_and_print(b, 1u, 0x02u);
    finish(b);
    GBT_CHECK(t, paper_is(b, ".33..")); /* the Break is over */
}

/* Before the head is ready, the motor turns once and nothing is printed. */
static void test_break_before_the_first_band(gbt_ctx *t)
{
    bench *b = start();

    (void)send_band(b, 0xFFu);
    (void)command(b, DATA);
    (void)print(b, 1u, 0x03u, 0xE4u, 0x40u);
    (void)command(b, BREAK); /* 10 ms after it */
    finish(b);
    GBT_CHECK(t, paper_is(b, "."));
}

/* Between two copies there is nothing to stop. */
static void test_break_between_copies(gbt_ctx *t)
{
    bench *b = start();

    (void)send_band(b, 0xFFu);
    end_and_print(b, 2u, 0u);
    while (b->count == 0u)
        wait_ms(b, 1u);
    wait_ms(b, 50u);
    GBT_CHECK(t, command(b, BREAK) == 0x8106u);
    finish(b);
    GBT_CHECK(t, paper_is(b, "33"));
}

/* With no job it does nothing, and a feed that it stops shuts no door. */
static void test_break_of_a_feed(gbt_ctx *t)
{
    bench *b = start();

    GBT_CHECK(t, command(b, BREAK) == 0x8100u);
    (void)command(b, DATA);
    (void)print(b, 0u, 0x05u, 0xE4u, 0x40u);
    wait_ms(b, 1500u);
    (void)command(b, BREAK);
    finish(b);
    GBT_CHECK(t, paper_is(b, ".."));
    GBT_CHECK(t, send_band(b, 0xFFu) == 0x8100u);
    GBT_CHECK(t, command(b, DATA) == 0x8108u);
}

/* A command it does not know is answered and ignored. */
static void test_an_unknown_command(gbt_ctx *t)
{
    static const uint8_t arguments[4] = {1u, 0x01u, 0xE4u, 0x40u};
    static const uint8_t long_one[0x400] = {0u};
    bench *b = start();

    (void)send_band(b, 0xFFu);
    (void)command(b, DATA);
    GBT_CHECK(t, packet(b, 0x03u, 0u, arguments, 4u) == 0x8108u);
    GBT_CHECK(t, command(b, 0x10u) == 0x8108u);
    GBT_CHECK(t, packet(b, 0x03u, 0u, long_one, sizeof long_one) == 0x8108u);
    GBT_CHECK(t, !gb_printer_busy(&b->printer));
    GBT_CHECK(t, poll(b) == 0x8104u);
    /* While busy its sum is not compared. */
    (void)print(b, 1u, 0x01u, 0xE4u, 0x40u);
    wait_ms(b, 30u);
    (void)wrong_sum(b, 0x03u, arguments, 4u);
    GBT_CHECK(t, poll(b) == 0x8106u);
}

/* After a print the next data packet starts an image, with no Init
 * (B54B)... */
static void test_data_after_a_print(gbt_ctx *t)
{
    bench *b = start();

    (void)send_band(b, 0xFFu);
    (void)send_band(b, 0xFFu);
    end_and_print(b, 1u, 0u);
    finish(b);
    GBT_CHECK(t, poll(b) == 0x8104u);
    GBT_CHECK(t, send_band(b, 0x00u) == 0x8100u);
    GBT_CHECK(t, send_band(b, 0xFFu) == 0x8108u);
    end_and_print(b, 1u, 0u);
    finish(b);
    GBT_CHECK(t, paper_is(b, "3303"));
}

/* ...unless UNPROCESSED is set: it is left there, answered $FF and lost
 * (B548), as real printers did to Asteroids. */
static void test_data_after_a_print_with_unprocessed(gbt_ctx *t)
{
    bench *b = start();

    (void)send_band(b, 0xFFu);
    end_and_print(b, 1u, 0u);
    (void)command(b, INIT); /* refused: UNPROCESSED */
    finish(b);
    (void)send(b, 0x88u);
    (void)send(b, 0x33u);
    (void)send(b, DATA);
    (void)send(b, 0u);
    (void)send(b, 0x80u);
    GBT_CHECK(t, send(b, 0x02u) == 0x00u);
    GBT_CHECK(t, send(b, 0x88u) == 0xFFu); /* the payload's first */
    GBT_CHECK(t, send_band(b, 0x00u) == 0xFFFFu);
    wait_ms(b, 6u);
    GBT_CHECK(t, send_band(b, 0x00u) == 0x8100u);

    /* That packet was the one after the print (B53E): when no payload came
     * to lose the step, the next one finds the image ended. */
    b = start();
    (void)send_band(b, 0xFFu);
    end_and_print(b, 1u, 0u);
    (void)command(b, INIT);
    finish(b);
    (void)send(b, 0x88u);
    (void)send(b, 0x33u);
    (void)send(b, DATA);
    (void)send(b, 0u);
    (void)send(b, 0x80u);
    (void)send(b, 0x02u);
    wait_ms(b, 6u);
    GBT_CHECK(t, poll(b) == 0x8104u);
    GBT_CHECK(t, send_band(b, 0x00u) == 0x8114u);
}

/* --- M4: the status ------------------------------------------------------- */

/* The end of the image is hidden until a poll, and the memory being full
 * sets nothing. */
static void test_full_is_the_images_end(gbt_ctx *t)
{
    bench *b = start();
    unsigned i;

    for (i = 0; i < 9u; i++)
        (void)send_band(b, 0xFFu);
    GBT_CHECK(t, poll(b) == 0x8100u);
    GBT_CHECK(t, command(b, DATA) == 0x8100u);
    GBT_CHECK(t, print(b, 1u, 0u, 0xE4u, 0x40u) == 0x8100u);
    wait_ms(b, 30u);
    GBT_CHECK(t, poll(b) == 0x8106u);
}

/* Busy rises 25 to 26 ms after the Print, not with it. */
static void test_when_busy_rises(gbt_ctx *t)
{
    bench *b = start();

    (void)send_band(b, 0xFFu);
    (void)command(b, DATA);
    (void)print(b, 1u, 0u, 0xE4u, 0x40u);
    wait_ms(b, 14u);
    GBT_CHECK(t, poll(b) == 0x8104u); /* built at 21 ms */
    wait_ms(b, 0u);
    GBT_CHECK(t, poll(b) == 0x8106u);
    GBT_CHECK(t, gb_printer_busy(&b->printer));
}

/* A wrong sum clears the end of the image, but in a Print or a Break. */
static void test_a_wrong_sum_clears_full(gbt_ctx *t)
{
    static const uint8_t arguments[4] = {1u, 0u, 0xE4u, 0x40u};
    bench *b = start();

    (void)send_band(b, 0xFFu);
    (void)command(b, DATA);
    (void)poll(b);
    (void)wrong_sum(b, PRINT, arguments, 4u);
    GBT_CHECK(t, poll(b) == 0x8105u);
    (void)wrong_sum(b, BREAK, NULL, 0u);
    GBT_CHECK(t, poll(b) == 0x8105u);
    (void)wrong_sum(b, POLL, NULL, 0u);
    GBT_CHECK(t, poll(b) == 0x8101u);
}

/* UNPROCESSED comes with data that were stored and goes with a poll, which
 * clears it before it answers, but not while it prints. */
static void test_unprocessed(gbt_ctx *t)
{
    bench *b = start();

    GBT_CHECK(t, send_band(b, 0xFFu) == 0x8100u);
    GBT_CHECK(t, send_band(b, 0xFFu) == 0x8108u);
    GBT_CHECK(t, command(b, DATA) == 0x8108u);
    GBT_CHECK(t, print(b, 1u, 0x01u, 0xE4u, 0x40u) == 0x8108u);
    GBT_CHECK(t, command(b, BREAK + 1u) == 0x8100u); /* the Print did */
    wait_ms(b, 30u);
    (void)command(b, INIT);
    GBT_CHECK(t, poll(b) == 0x810Eu);
    GBT_CHECK(t, poll(b) == 0x810Eu);
    (void)command(b, BREAK);
    finish(b);
    GBT_CHECK(t, command(b, DATA) == 0x8114u); /* the Break did */
}

/* A packet error is of the packet that is answered, and a poll repeats the
 * last one. */
static void test_the_packet_error(gbt_ctx *t)
{
    bench *b = start();

    GBT_CHECK(t, print(b, 1u, 0u, 0xE4u, 0x40u) == 0x8110u);
    GBT_CHECK(t, poll(b) == 0x8110u);
    GBT_CHECK(t, poll(b) == 0x8110u);
    GBT_CHECK(t, command(b, 0x03u) == 0x8100u);
    GBT_CHECK(t, poll(b) == 0x8100u);
}

/* --- M5: the image -------------------------------------------------------- */

/* Tiles as the Game Boy's, 20 in a row and two rows in a band. */
static void test_the_tiles(gbt_ctx *t)
{
    bench *b = start();
    uint8_t band[BAND] = {0u};
    const sheet *s = &b->paper[0];
    unsigned i, set = 0u;

    band[0] = 0x80u;                        /* tile 0, row 0, low plane */
    band[17] = 0x01u;                       /* tile 1, row 0, high plane */
    band[320u + 14u] = 0x40u;               /* tile 20, row 7 */
    band[BAND - 2u] = band[BAND - 1u] = 1u; /* tile 39, row 7, both */
    (void)packet(b, DATA, 0u, band, BAND);
    end_and_print(b, 1u, 0u);
    finish(b);
    GBT_CHECK(t, b->count == 1u && !s->feed);
    GBT_CHECK(t, s->dots[0] == 1u);
    GBT_CHECK(t, s->dots[15] == 2u);
    GBT_CHECK(t, s->dots[15u * GB_PRINTER_WIDTH + 1u] == 1u);
    GBT_CHECK(t, s->dots[15u * GB_PRINTER_WIDTH + 159u] == 3u);
    for (i = 0; i < sizeof s->dots; i++)
        set += s->dots[i] != 0u;
    GBT_CHECK(t, set == 4u);
}

/* Nine bands; a tenth is answered as they are and lost (A375). */
static void test_nine_bands(gbt_ctx *t)
{
    bench *b = start();
    unsigned i;

    for (i = 0; i < 9u; i++)
        (void)send_band(b, i % 2u != 0u ? 0xFFu : 0u);
    GBT_CHECK(t, send_band(b, 0xFFu) == 0x8108u);
    GBT_CHECK(t, command(b, DATA) == 0x8108u);
    (void)print(b, 1u, 0u, 0xE4u, 0x40u);
    finish(b);
    GBT_CHECK(t, paper_is(b, "030303030"));
}

/* The packet that fills the memory sets no UNPROCESSED, and a wrong sum
 * does not undo it (A3FC). */
static void test_the_packet_that_fills_the_memory(gbt_ctx *t)
{
    uint8_t band[BAND];
    bench *b = start();
    unsigned i;

    memset(band, 0xFF, sizeof band);
    for (i = 0; i < 8u; i++)
        (void)send_band(b, 0u);
    (void)poll(b);
    (void)send_band(b, 0xFFu);
    GBT_CHECK(t, command(b, DATA) == 0x8100u);

    b = start();
    for (i = 0; i < 8u; i++)
        (void)send_band(b, 0u);
    (void)poll(b);
    (void)wrong_sum(b, DATA, band, BAND);
    GBT_CHECK(t, command(b, DATA) == 0x8101u);
    (void)print(b, 1u, 0u, 0xE4u, 0x40u);
    finish(b);
    GBT_CHECK(t, paper_is(b, "000000003"));
}

/* A packet holds up to $3FF bytes and goes on into the next band; one of
 * $400 is an error, but for a compressed one, which is lost in silence. */
static void test_the_length(gbt_ctx *t)
{
    uint8_t data[0x400];
    bench *b = start();

    memset(data, 0xFF, sizeof data);
    GBT_CHECK(t, packet(b, DATA, 0u, data, 0x400u) == 0x8110u);
    GBT_CHECK(t, packet(b, DATA, 1u, data, 0x400u) == 0x8100u);
    GBT_CHECK(t, packet(b, POLL, 0u, data, 0x400u) == 0x8110u);
    GBT_CHECK(t, packet(b, DATA, 0u, data, 0x3FFu) == 0x8100u);
    /* Not padded: 257 bytes more end the second band. */
    GBT_CHECK(t, packet(b, DATA, 0u, data, 257u) == 0x8108u);
    end_and_print(b, 1u, 0u);
    finish(b);
    GBT_CHECK(t, paper_is(b, "33"));
}

/* A print takes whole bands: a half filled one ends with what the memory
 * had, which an Init does not clear. */
static void test_the_memory_is_never_cleared(gbt_ctx *t)
{
    uint8_t half[BAND / 2u];
    bench *b = start();
    const sheet *s = &b->paper[0];
    unsigned i, black = 0u;

    memset(half, 0, sizeof half);
    (void)send_band(b, 0xFFu);
    (void)command(b, INIT);
    (void)packet(b, DATA, 0u, half, sizeof half);
    (void)command(b, DATA);
    (void)packet(b, DATA, 0u, half, sizeof half); /* refused */
    end_and_print(b, 1u, 0u);
    finish(b);
    GBT_CHECK(t, b->count == 1u);
    for (i = 0; i < sizeof s->dots; i++)
        black += s->dots[i] == (i < sizeof s->dots / 2u ? 0u : 3u);
    GBT_CHECK(t, black == sizeof s->dots);
}

/* Switched on, the memory holds its self-test's count (DD85), in the order
 * of the firmware's columns of two tiles (A57E): byte k of the memory is
 * k mod 256. */
static void test_the_memory_at_power_on(gbt_ctx *t)
{
    static const uint8_t one[1] = {0u};
    bench *b = start();
    const sheet *s = &b->paper[0];
    unsigned x, bits = 0u;

    (void)packet(b, DATA, 0u, one, 1u);
    end_and_print(b, 1u, 0u);
    finish(b);
    GBT_CHECK(t, b->count == 1u);
    /* Tile 1 is at place 32: its first row is $20 and $21. */
    for (x = 8; x < 16u; x++)
        bits = bits << 2 | s->dots[x];
    GBT_CHECK(t, bits == 0x0C02u);
    /* Tile 20 is at place 16: $10 and $11. */
    for (bits = 0u, x = 0; x < 8u; x++)
        bits = bits << 2 | s->dots[8u * GB_PRINTER_WIDTH + x];
    GBT_CHECK(t, bits == 0x0302u);
}

/* A control byte below $80 copies the next n + 1 bytes, and from there on
 * repeats the next one n - $80 + 2 times (manual, section 9). */
static void test_compression(gbt_ctx *t)
{
    /* 640 bytes: 2 + 3 + 129 + 129 + 129 + 129 + 119. */
    static const uint8_t data[] = {
        0x01u, 0x80u, 0x00u, 0x81u, 0x00u, 0xFFu, 0x00u, 0xFFu,
        0x00u, 0xFFu, 0x00u, 0xFFu, 0x00u, 0xF5u, 0xFFu,
    };
    bench *b = start();
    const sheet *s = &b->paper[0];

    GBT_CHECK(t, packet(b, DATA, 1u, data, sizeof data) == 0x8100u);
    GBT_CHECK(t, command(b, DATA) == 0x8108u);
    (void)print(b, 1u, 0u, 0xE4u, 0x40u);
    finish(b);
    GBT_CHECK(t, b->count == 1u);
    GBT_CHECK(t, s->dots[0] == 1u && s->dots[1] == 0u);
    /* The run of $FF starts at byte 521: tile 32, row 4, high plane. */
    GBT_CHECK(t, s->dots[11u * GB_PRINTER_WIDTH + 96u] == 0u);
    GBT_CHECK(t, s->dots[12u * GB_PRINTER_WIDTH + 96u] == 2u);
    GBT_CHECK(t, s->dots[13u * GB_PRINTER_WIDTH + 96u] == 3u);
    GBT_CHECK(t, s->dots[15u * GB_PRINTER_WIDTH + 159u] == 3u);
}

/* The end of a compressed packet fills its band with zeros (A327)... */
static void test_a_compressed_packet_is_padded(gbt_ctx *t)
{
    static const uint8_t two[2] = {0x80u, 0x00u};
    bench *b = start();

    (void)send_band(b, 0xFFu);
    (void)command(b, INIT);
    (void)packet(b, DATA, 1u, two, 2u);
    (void)send_band(b, 0xFFu);
    end_and_print(b, 1u, 0u);
    finish(b);
    GBT_CHECK(t, paper_is(b, "03"));
}

/* ...and a run that crosses the end of a band is cut there (A3E6). */
static void test_a_run_ends_with_its_band(gbt_ctx *t)
{
    /* Five runs of 129 are 645 bytes; the sixth starts the next band. */
    static const uint8_t runs[] = {0xFFu, 0x00u, 0xFFu, 0x00u, 0xFFu, 0x00u,
                                   0xFFu, 0x00u, 0xFFu, 0x00u, 0x80u, 0xFFu};
    bench *b = start();
    const sheet *s = &b->paper[1];

    (void)packet(b, DATA, 1u, runs, sizeof runs);
    end_and_print(b, 1u, 0u);
    finish(b);
    GBT_CHECK(t, b->count == 2u && is_band(&b->paper[0], 0u));
    GBT_CHECK(t, s->dots[0] == 3u);
    GBT_CHECK(t, s->dots[GB_PRINTER_WIDTH] == 0u);
}

/* A compression other than 0 and 1 is an error. */
static void test_an_unknown_compression(gbt_ctx *t)
{
    static const uint8_t data[2] = {0x80u, 0x00u};
    bench *b = start();

    GBT_CHECK(t, packet(b, DATA, 2u, data, 2u) == 0x8110u);
}

/* A run that a packet leaves open at the end of a band, where nothing is
 * padded, goes on in the next one: only an image's first packet starts with
 * none (A304-A313, A39B). */
static void test_a_run_goes_on_in_the_next_packet(gbt_ctx *t)
{
    static const uint8_t open[] = {0xFFu, 0u, 0xFFu, 0u, 0xFFu, 0u,
                                   0xFFu, 0u, 0xFFu, 0u, 0xFFu};
    static const uint8_t next[2] = {0x80u, 0xFFu};
    bench *b = start();

    (void)packet(b, DATA, 1u, open, sizeof open);
    (void)packet(b, DATA, 1u, next, 2u);
    end_and_print(b, 1u, 0u);
    finish(b);
    GBT_CHECK(t, b->count == 2u);
    GBT_CHECK(t, is_band(&b->paper[0], 0u));
    /* 129 times $80, and not twice $FF. */
    GBT_CHECK(t, b->paper[1].dots[0] == 3u);
    GBT_CHECK(t, b->paper[1].dots[1] == 0u);
    GBT_CHECK(t, b->paper[1].dots[56] == 3u);
    GBT_CHECK(t, b->paper[1].dots[64] == 1u);

    /* An image starts with none, and data that are not compressed take no
     * part in one. */
    b = start();
    (void)packet(b, DATA, 1u, open, sizeof open);
    (void)command(b, INIT);
    (void)packet(b, DATA, 1u, next, 2u);
    end_and_print(b, 1u, 0u);
    finish(b);
    GBT_CHECK(t, b->count == 1u && b->paper[0].dots[1] == 3u);

    /* Nor does one that was undone (A394). */
    b = start();
    (void)send_body(b, DATA, 1u, open, 1u, 0u);
    wait_ms(b, 6u);
    (void)packet(b, DATA, 1u, next, 2u);
    end_and_print(b, 1u, 0u);
    finish(b);
    GBT_CHECK(t, b->count == 1u && b->paper[0].dots[1] == 3u);

    b = start();
    (void)packet(b, DATA, 1u, open, sizeof open);
    (void)send_band(b, 0xFFu);
    end_and_print(b, 1u, 0u);
    finish(b);
    GBT_CHECK(t, paper_is(b, "03"));
}

/* --- M6: the job ---------------------------------------------------------- */

/* A band and a feed are a turn each, and a job 39 ms more. */
static void test_the_jobs_length(gbt_ctx *t)
{
    bench *b = start();
    uint64_t from;
    unsigned i;

    for (i = 0; i < 9u; i++)
        (void)send_band(b, 0xFFu);
    (void)command(b, DATA);
    (void)print(b, 1u, 0x13u, 0xE4u, 0x40u);
    from = b->now;
    finish(b);
    GBT_CHECK(t, paper_is(b, ".333333333..."));
    GBT_CHECK(t, is_ms(b->now - from, 13u * 1129u + 39u, 12u));
    GBT_CHECK(t, is_ms(b->paper[0].at - from, 25u + 1129u, 3u));
    GBT_CHECK(t, is_ms(b->paper[1].at - b->paper[0].at, 1129u, 2u));
}

/* A printer with another turn, which counts from the next one on. */
static void test_another_turn(gbt_ctx *t)
{
    bench *b = start();

    (void)send_band(b, 0xFFu);
    end_and_print(b, 1u, 0x02u);
    gb_printer_set_turn(&b->printer, 100u * CLOCKS_PER_MS);
    finish(b);
    GBT_CHECK(t, paper_is(b, "3.."));
    GBT_CHECK(t, is_ms(b->paper[1].at - b->paper[0].at, 100u, 1u));
    /* 0 is a clock, not a job with no end. */
    gb_printer_set_turn(&b->printer, 0u);
    (void)print(b, 1u, 0x02u, 0xE4u, 0x40u);
    wait_ms(b, 45u);
    GBT_CHECK(t, paper_is(b, "3..3.."));
}

/* Copies come after a pause of twelve ticks, 123 ms, and the feeds before
 * the image are the first one's alone (8644, 8D5E). */
static void test_copies(gbt_ctx *t)
{
    bench *b;
    unsigned phase;

    for (phase = 0; phase < 10u; phase++) {
        b = start();
        wait_ms(b, phase);
        (void)send_band(b, 0xFFu);
        end_and_print(b, 3u, 0x21u);
        finish(b);
        GBT_CHECK(t, paper_is(b, "..3.3.3."));
        /* 14 ms, 113 to 123, 25 and the turn. */
        GBT_CHECK(t, is_ms(b->paper[4].at - b->paper[3].at,
                           14u + 118u + 25u + 1129u, 7u));
    }
}

/* The palette is BGP's, and $00 is $E4. */
static void test_the_palette(gbt_ctx *t)
{
    static const uint8_t palettes[3] = {0x1Bu, 0x00u, 0xE1u};
    static const char *const papers[3] = {"03", "0330", "033013"};
    bench *b = start();
    unsigned i;

    (void)send_band(b, 0xFFu);
    (void)send_band(b, 0x00u);
    (void)command(b, DATA);
    for (i = 0; i < 3u; i++) {
        (void)print(b, 1u, 0u, palettes[i], 0x40u);
        finish(b);
        GBT_CHECK(t, i == 2u || paper_is(b, papers[i]));
    }
    GBT_CHECK(t, paper_is(b, "033031"));
}

/* And its colours in the middle are not swapped. */
static void test_the_palettes_middle(gbt_ctx *t)
{
    uint8_t band[BAND];
    bench *b = start();
    unsigned i;

    for (i = 0; i < BAND; i++)
        band[i] = i % 2u == 0u ? 0xFFu : 0u; /* colour 1 */
    (void)packet(b, DATA, 0u, band, BAND);
    (void)command(b, DATA);
    (void)print(b, 1u, 0u, 0xC8u, 0x40u); /* 3, 0, 2, 0 */
    finish(b);
    GBT_CHECK(t, paper_is(b, "2"));
}

/* The exposure goes to the host; above $7F it is $40. */
static void test_the_exposure(gbt_ctx *t)
{
    bench *b = start();

    (void)send_band(b, 0xFFu);
    (void)command(b, DATA);
    (void)print(b, 1u, 0x01u, 0xE4u, 0x7Fu);
    finish(b);
    (void)print(b, 1u, 0u, 0xE4u, 0x80u);
    finish(b);
    GBT_CHECK(t, paper_is(b, "3.3"));
    GBT_CHECK(t, b->paper[0].exposure == 0x7Fu);
    GBT_CHECK(t, b->paper[1].exposure == 0x00u);
    GBT_CHECK(t, b->paper[2].exposure == 0x40u);
}

/* With no sheets, or no image, only the low margin counts, once for each
 * sheet: the manual's example, 5 sheets and $13, feeds 15 (B22C). */
static void test_a_feed_alone(gbt_ctx *t)
{
    bench *b = start();

    (void)command(b, DATA);
    (void)print(b, 5u, 0x13u, 0xE4u, 0x40u);
    GBT_CHECK(t, poll(b) == 0x8106u); /* busy at once */
    finish(b);
    GBT_CHECK(t, paper_is(b, "..............."));

    b = start();
    (void)send_band(b, 0xFFu);
    (void)command(b, DATA);
    (void)print(b, 0u, 0x32u, 0xE4u, 0x40u);
    GBT_CHECK(t, command(b, 0x03u) == 0x810Au); /* UNPROCESSED stays */
    finish(b);
    GBT_CHECK(t, paper_is(b, ".."));
    (void)print(b, 0u, 0x01u, 0xE4u, 0x40u);
    finish(b);
    GBT_CHECK(t, paper_is(b, "..."));
}

/* --- D3: the time --------------------------------------------------------- */

/* The paper is the same however the host cuts the time. */
static void test_how_the_time_is_cut(gbt_ctx *t)
{
    bench *b = start();
    uint64_t at;

    (void)send_band(b, 0xFFu);
    end_and_print(b, 2u, 0x11u);
    finish(b);
    at = b->paper[4].at;
    GBT_CHECK(t, paper_is(b, ".3.3."));

    b = start();
    (void)send_band(b, 0xFFu);
    end_and_print(b, 2u, 0x11u);
    b->now += 60000u * (uint64_t)CLOCKS_PER_MS;
    gb_printer_advance(&b->printer, b->now);
    GBT_CHECK(t, paper_is(b, ".3.3."));
    GBT_CHECK(t, !gb_printer_busy(&b->printer));
    GBT_CHECK(t, at != 0u);
}

/* A console that starts again starts its count, and the printer goes on. */
static void test_the_consoles_clock_starts_again(gbt_ctx *t)
{
    bench *b = start();

    (void)send_band(b, 0xFFu);
    end_and_print(b, 1u, 0u);
    wait_ms(b, 600u);
    b->now = 0u;
    gb_printer_set_clock(&b->printer, 0u);
    GBT_CHECK(t, poll(b) == 0x8106u);
    wait_ms(b, 480u);
    GBT_CHECK(t, gb_printer_busy(&b->printer));
    wait_ms(b, 80u);
    GBT_CHECK(t, !gb_printer_busy(&b->printer));
    GBT_CHECK(t, paper_is(b, "3"));
    /* Nor is a minute that the host gives no part of. */
    (void)print(b, 1u, 0u, 0xE4u, 0x40u);
    b->now += 60000u * (uint64_t)CLOCKS_PER_MS;
    gb_printer_set_clock(&b->printer, b->now);
    wait_ms(b, 10u);
    GBT_CHECK(t, gb_printer_busy(&b->printer));
    finish(b);
    /* A clock that goes back is no time. */
    gb_printer_advance(&b->printer, 0u);
    GBT_CHECK(t, !gb_printer_busy(&b->printer));
}

/* A host may want no paper. */
static void test_no_paper(gbt_ctx *t)
{
    bench *b = start();

    gb_printer_init(&b->printer, NULL, NULL);
    (void)send_band(b, 0xFFu);
    end_and_print(b, 1u, 0x01u);
    GBT_CHECK(t, gb_printer_busy(&b->printer));
    finish(b);
    GBT_CHECK(t, !gb_printer_busy(&b->printer));
    GBT_CHECK(t, b->count == 0u);
}

int main(int argc, char **argv)
{
    static const gbt_case cases[] = {
        {"the answer comes at the end", test_the_answer_comes_at_the_end},
        {"a wrong sum shows one packet late",
         test_a_wrong_sum_shows_one_packet_late},
        {"the sum has 16 bits", test_the_sum_has_16_bits},
        {"a silence drops the packet", test_a_silence_drops_the_packet},
        {"a silence drops loose bits", test_a_silence_drops_loose_bits},
        {"a silence undoes the data", test_a_silence_undoes_the_data},
        {"how far it is undone", test_how_far_it_is_undone},
        {"a long silence is an init", test_a_long_silence_is_an_init},
        {"a job holds the long silence", test_a_job_holds_the_long_silence},
        {"out of step", test_out_of_step},
        {"out of step in a job", test_out_of_step_in_a_job},
        {"an answer read late cancels", test_an_answer_read_late_cancels},
        {"init", test_init},
        {"init while busy", test_init_while_busy},
        {"init as busy rises", test_init_as_busy_rises},
        {"what a print needs", test_what_a_print_needs},
        {"a print while printing", test_a_print_while_printing},
        {"the empty packet", test_the_empty_packet},
        {"data while busy", test_data_while_busy},
        {"data as busy rises", test_data_as_busy_rises},
        {"data hold busy", test_data_hold_busy},
        {"break", test_break},
        {"break before the first band", test_break_before_the_first_band},
        {"break between copies", test_break_between_copies},
        {"break of a feed", test_break_of_a_feed},
        {"an unknown command", test_an_unknown_command},
        {"data after a print", test_data_after_a_print},
        {"data after a print with unprocessed",
         test_data_after_a_print_with_unprocessed},
        {"full is the images end", test_full_is_the_images_end},
        {"when busy rises", test_when_busy_rises},
        {"a wrong sum clears full", test_a_wrong_sum_clears_full},
        {"unprocessed", test_unprocessed},
        {"the packet error", test_the_packet_error},
        {"the tiles", test_the_tiles},
        {"nine bands", test_nine_bands},
        {"the packet that fills the memory",
         test_the_packet_that_fills_the_memory},
        {"the length", test_the_length},
        {"the memory is never cleared", test_the_memory_is_never_cleared},
        {"the memory at power on", test_the_memory_at_power_on},
        {"compression", test_compression},
        {"a compressed packet is padded", test_a_compressed_packet_is_padded},
        {"a run ends with its band", test_a_run_ends_with_its_band},
        {"an unknown compression", test_an_unknown_compression},
        {"a run goes on in the next packet",
         test_a_run_goes_on_in_the_next_packet},
        {"the jobs length", test_the_jobs_length},
        {"another turn", test_another_turn},
        {"copies", test_copies},
        {"the palette", test_the_palette},
        {"the palettes middle", test_the_palettes_middle},
        {"the exposure", test_the_exposure},
        {"a feed alone", test_a_feed_alone},
        {"how the time is cut", test_how_the_time_is_cut},
        {"the consoles clock starts again",
         test_the_consoles_clock_starts_again},
        {"no paper", test_no_paper},
    };

    cutting = argc > 1 && strcmp(argv[1], "--cut") == 0;
    return gbt_run(cases, GBT_COUNT(cases));
}
