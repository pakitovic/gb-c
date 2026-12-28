/*
 * The Game Boy Printer library at the link port of a real console that
 * runs the synthetic ROM (docs/research/phase-18.md, D7.3, "Step 2 as
 * built", and its gate): the paper is compared dot by dot, and so is every
 * answer the console wrote down, on a DMG and on a CGB in double speed.
 *
 * The answers expected are written out from the dossier's M3 and M4, and
 * the paper from the picture, its palette and M6, not taken from the
 * library, whose own rules are in test_printer.c.
 */
#include "gb/gb.h"
#include "gb/gb_printer.h"
#include "printer_rom.h"
#include "rom.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "gbt.h"

enum { INIT = 0x01, PRINT = 0x02, DATA = 0x04, BREAK = 0x08 };

#define BUSY 0x02u

/* A shorter turn for all jobs but one, so that the test takes less. */
#define SHORT_MS  200u
#define SECOND    4194304u
#define MS        4194u
#define TURN_MS   1129u      /* M6 */
#define SLACK     (20u * MS) /* the host looks at the printer once a frame */
#define MAX_PAPER 32u
#define FEED      0xFFu
#define DOTS      (GB_PRINTER_ROWS * GB_PRINTER_WIDTH)

/* --- The console, with the printer at its port ---------------------------- */

typedef struct sheet {
    int feed;
    unsigned exposure;
    uint64_t at;
    uint8_t dots[DOTS];
} sheet;

typedef struct bench {
    gb_printer_t printer;
    void *memory;
    gb_core_t *gb;
    uint64_t bit_at, bit_clocks; /* the last bit's, start to end */
    unsigned count;
    sheet paper[MAX_PAPER];
    uint8_t rom[GBSC_ROM_SIZE];
} bench;

static void keep(void *user, const uint8_t *dots, unsigned exposure)
{
    bench *b = user;
    sheet *s = &b->paper[b->count++ % MAX_PAPER];

    s->feed = dots == NULL;
    s->exposure = exposure;
    s->at = gb_clock_count(b->gb);
    if (dots != NULL)
        memcpy(s->dots, dots, sizeof s->dots);
}

static void bit_start(void *user, int bit)
{
    bench *b = user;

    b->bit_at = gb_clock_count(b->gb);
    gb_printer_bit_start(&b->printer, b->bit_at, bit);
}

static int bit_end(void *user)
{
    bench *b = user;
    uint64_t now = gb_clock_count(b->gb);

    b->bit_clocks = now - b->bit_at;
    return gb_printer_bit_end(&b->printer, now);
}

/* Runs the ROM in b->rom on a console of model until its last step ends,
 * for at most half a minute; whether it did. A turn of the printer's motor
 * is turn ms, or its own with TURN_MS. */
static int run(bench *b, gb_model model, unsigned turn)
{
    gb_callbacks callbacks;

    memset(&callbacks, 0, sizeof callbacks);
    callbacks.user = b;
    callbacks.serial_bit_start = bit_start;
    callbacks.serial_bit_end = bit_end;
    b->count = 0u;
    b->memory = malloc(gb_core_size());
    if (b->memory == NULL
        || gb_init(b->memory, gb_core_size(), model, &b->gb) != GB_OK
        || gb_load_rom(b->gb, b->rom, sizeof b->rom) != GB_OK)
        abort();
    gb_set_callbacks(b->gb, &callbacks);
    gb_reset(b->gb);
    gb_printer_init(&b->printer, keep, b);
    if (turn != TURN_MS)
        gb_printer_set_turn(&b->printer, turn * MS);
    while (gb_peek(b->gb, PRINTER_ROM_DONE) != 1u) {
        if (gb_clock_count(b->gb) > UINT64_C(30) * SECOND)
            return 0;
        (void)gb_run_frame(b->gb);
        gb_printer_advance(&b->printer, gb_clock_count(b->gb));
    }
    return 1;
}

/* Whether the log holds $81 and each of these statuses, and no more. */
static int answers_are(const bench *b, const uint8_t *status, size_t count)
{
    unsigned end = gb_peek(b->gb, PRINTER_ROM_END)
                   | (unsigned)gb_peek(b->gb, PRINTER_ROM_END + 1u) << 8;
    size_t i;

    if (end != PRINTER_ROM_LOG + 2u * count)
        return 0;
    for (i = 0; i < count; i++) {
        uint16_t at = (uint16_t)(PRINTER_ROM_LOG + 2u * i);

        if (gb_peek(b->gb, at) != 0x81u
            || gb_peek(b->gb, (uint16_t)(at + 1u)) != status[i])
            return 0;
    }
    return 1;
}

/* --- The picture ---------------------------------------------------------- */

/* The colour, 0 to 3, of a dot of a page that never repeats: rings around
 * its corner, too wide at the top left for a byte to hold two colours, and
 * narrow at the bottom right. */
static unsigned colour(unsigned x, unsigned y)
{
    return (x * x + 3u * y * y) / 1024u & 3u;
}

/* Bands first to first + count of the page as the console sends them: 40
 * tiles a band, two rows of 20, 16 bytes a tile, with the low bit of each
 * dot's colour in the first byte of a row (Pan Docs, "VRAM Tile Data"). */
static void make_bands(uint8_t *out, unsigned first, unsigned count)
{
    unsigned x, y;

    memset(out, 0, (size_t)count * GB_PRINTER_BAND_BYTES);
    for (y = 0; y < count * GB_PRINTER_ROWS; y++) {
        for (x = 0; x < GB_PRINTER_WIDTH; x++) {
            unsigned c = colour(x, first * GB_PRINTER_ROWS + y);
            unsigned at = (y / 8u * 20u + x / 8u) * 16u + y % 8u * 2u;
            unsigned mask = 0x80u >> (x % 8u);

            out[at] = (uint8_t)(out[at] | (c & 1u ? mask : 0u));
            out[at + 1u] = (uint8_t)(out[at + 1u] | (c & 2u ? mask : 0u));
        }
    }
}

/* Whether the paper is these bands of the page, FEED for a feed, through
 * the palette and with the exposure. */
static int paper_is(const bench *b, unsigned from, const uint8_t *bands,
                    unsigned count, unsigned palette, unsigned exposure)
{
    unsigned i, n;

    if (from + count > b->count || b->count > MAX_PAPER)
        return 0;
    for (i = 0; i < count; i++) {
        const sheet *s = &b->paper[from + i];

        if (s->feed != (bands[i] == FEED))
            return 0;
        if (s->feed)
            continue;
        if (s->exposure != exposure)
            return 0;
        for (n = 0; n < DOTS; n++) {
            unsigned y = bands[i] * GB_PRINTER_ROWS + n / GB_PRINTER_WIDTH;
            unsigned c = colour(n % GB_PRINTER_WIDTH, y);

            if (s->dots[n] != (palette >> 2u * c & 3u))
                return 0;
        }
    }
    return 1;
}

/* Whether what came out after sheet i came ms after it. */
static int follows(const bench *b, unsigned i, unsigned ms)
{
    uint64_t clocks = b->paper[i + 1u].at - b->paper[i].at;

    return clocks + SLACK >= (uint64_t)ms * MS
           && clocks <= (uint64_t)ms * MS + SLACK;
}

/* --- What the ROM is told to do ------------------------------------------- */

static void send_command(printer_rom *p, uint8_t command)
{
    printer_rom_send(p, command, 0u, NULL, 0u);
}

/* Bands first to first + count of the page, a packet each. */
static void send_bands(printer_rom *p, unsigned first, unsigned count)
{
    uint8_t band[GB_PRINTER_BAND_BYTES];
    unsigned i;

    for (i = first; i < first + count; i++) {
        make_bands(band, i, 1u);
        printer_rom_send(p, DATA, 0u, band, sizeof band);
    }
}

static void send_print(printer_rom *p, uint8_t sheets, uint8_t margins,
                       uint8_t palette, uint8_t exposure)
{
    const uint8_t arguments[4] = {sheets, margins, palette, exposure};

    printer_rom_send(p, PRINT, 0u, arguments, sizeof arguments);
}

/* Polls until the job has begun, and then until it has ended. */
static void see_job(printer_rom *p)
{
    printer_rom_poll(p, BUSY, BUSY);
    printer_rom_poll(p, BUSY, 0u);
}

/* Runs what the steps tell, in single speed on a DMG and in double speed on
 * a CGB, and checks what must be the same on both but for the clock of the
 * port: 512 clocks a bit, or 256 (Pan Docs, "Serial Data Transfer"). */
typedef void (*make_steps)(printer_rom *p);
typedef void (*check_run)(gbt_ctx *t, const bench *b);

static void on_both(gbt_ctx *t, unsigned turn, make_steps make, check_run check)
{
    static bench b;
    unsigned fast;

    for (fast = 0; fast < 2u; fast++) {
        unsigned long failures = t->failures;
        printer_rom p;

        printer_rom_begin(&p, b.rom, fast != 0u);
        make(&p);
        printer_rom_finish(&p);
        GBT_CHECK(t, run(&b, fast ? GB_MODEL_CGB_E : GB_MODEL_DMG_B, turn));
        GBT_CHECK(t, b.bit_clocks == (fast ? 256u : 512u));
        check(t, &b);
        if (t->failures != failures)
            fprintf(stderr, "the checks above failed on the %s\n",
                    fast ? "CGB-E in double speed" : "DMG-B");
        free(b.memory);
    }
}

/* --- The jobs ------------------------------------------------------------- */

/* A whole page, with a feed before it and three after. */
static void page_steps(printer_rom *p)
{
    send_command(p, INIT);
    send_bands(p, 0u, 9u);
    send_command(p, DATA);
    send_print(p, 1u, 0x13u, 0xE4u, 0x40u);
    see_job(p);
}

static void page_check(gbt_ctx *t, const bench *b)
{
    /* Init, nine bands, the empty packet, Print, and the polls: before busy
     * rises, while it prints and after it. */
    static const uint8_t answers[] = {0x00, 0x00, 0x08, 0x08, 0x08,
                                      0x08, 0x08, 0x08, 0x08, 0x08,
                                      0x08, 0x08, 0x04, 0x06, 0x04};
    static const uint8_t paper[] = {FEED, 0, 1, 2,    3,    4,   5,
                                    6,    7, 8, FEED, FEED, FEED};
    unsigned i;

    GBT_CHECK(t, answers_are(b, answers, sizeof answers));
    GBT_CHECK(t, b->count == sizeof paper);
    GBT_CHECK(t, paper_is(b, 0u, paper, sizeof paper, 0xE4u, 0x40u));
    for (i = 0; i + 1u < sizeof paper; i++)
        GBT_CHECK(t, follows(b, i, SHORT_MS));
}

static void test_a_page(gbt_ctx *t)
{
    on_both(t, SHORT_MS, page_steps, page_check);
}

/* Band i of the page, compressed; gives its size. */
static size_t pack_band(uint8_t *packed, size_t size, unsigned i)
{
    uint8_t band[GB_PRINTER_BAND_BYTES];

    make_bands(band, i, 1u);
    return printer_rom_compress(packed, size, band, sizeof band);
}

/* Two bands compressed, each in a packet of its own, and one that is not.
 * The palette sends each colour to the next. After a compressed packet the
 * ROM waits 100 to 117 ms, seven VBlanks: 27 were too few for a real
 * printer and 107 enough (M5), and 123 are the long silence (M2). */
static void compressed_steps(printer_rom *p)
{
    unsigned i;

    send_command(p, INIT);
    for (i = 0; i < 2u; i++) {
        uint8_t packed[1024];

        printer_rom_send(p, DATA, 1u, packed,
                         pack_band(packed, sizeof packed, i));
        printer_rom_wait(p, 7u);
    }
    send_bands(p, 2u, 1u);
    send_command(p, DATA);
    send_print(p, 1u, 0x00u, 0x39u, 0x7Fu);
    see_job(p);
}

static void compressed_check(gbt_ctx *t, const bench *b)
{
    static const uint8_t answers[] = {0x00, 0x00, 0x08, 0x08, 0x08,
                                      0x08, 0x04, 0x06, 0x04};
    static const uint8_t paper[] = {0, 1, 2};

    GBT_CHECK(t, answers_are(b, answers, sizeof answers));
    GBT_CHECK(t, b->count == sizeof paper);
    GBT_CHECK(t, paper_is(b, 0u, paper, sizeof paper, 0x39u, 0x7Fu));
}

static void test_compressed_data(gbt_ctx *t)
{
    uint8_t packed[1024];

    /* With no runs the paper would be right too, and the packets longer. */
    GBT_CHECK(t, pack_band(packed, sizeof packed, 0u) < GB_PRINTER_BAND_BYTES);
    GBT_CHECK(t, pack_band(packed, sizeof packed, 1u) < GB_PRINTER_BAND_BYTES);
    on_both(t, SHORT_MS, compressed_steps, compressed_check);
}

/* Three copies with margins: the feeds before the image are the first
 * copy's alone, and between two copies the motor rests some 123 ms (M6).
 * Then a second image with no Init, which its first packet starts (M3). */
static void copies_steps(printer_rom *p)
{
    send_bands(p, 4u, 1u);
    send_command(p, DATA);
    send_print(p, 3u, 0x21u, 0xE4u, 0x00u);
    see_job(p);
    send_bands(p, 7u, 1u);
    send_command(p, DATA);
    send_print(p, 1u, 0x01u, 0x1Bu, 0x20u);
    see_job(p);
}

static void copies_check(gbt_ctx *t, const bench *b)
{
    static const uint8_t answers[] = {0x00, 0x08, 0x08, 0x04, 0x06, 0x04,
                                      0x00, 0x08, 0x08, 0x04, 0x06, 0x04};
    static const uint8_t first[] = {FEED, FEED, 4, FEED, 4, FEED, 4, FEED};
    static const uint8_t second[] = {7, FEED};
    /* The job's 39 ms besides its turns are at its two ends. */
    const unsigned between = SHORT_MS + 123u + 39u;

    GBT_CHECK(t, answers_are(b, answers, sizeof answers));
    GBT_CHECK(t, b->count == sizeof first + sizeof second);
    GBT_CHECK(t, paper_is(b, 0u, first, sizeof first, 0xE4u, 0x00u));
    GBT_CHECK(t,
              paper_is(b, sizeof first, second, sizeof second, 0x1Bu, 0x20u));
    GBT_CHECK(t, follows(b, 2u, SHORT_MS));
    GBT_CHECK(t, follows(b, 3u, between));
    GBT_CHECK(t, follows(b, 5u, between));
}

static void test_copies_and_margins(gbt_ctx *t)
{
    on_both(t, SHORT_MS, copies_steps, copies_check);
}

/* At the real printer's speed. A Break a second and a half into a job of three
 * bands, two copies and a feed after each: the band in progress, the second, is
 * the last thing that comes out. Data then gets $10 until an Init, after which
 * it prints again (M3). */
static void break_steps(printer_rom *p)
{
    send_command(p, INIT);
    send_bands(p, 0u, 3u);
    send_command(p, DATA);
    send_print(p, 2u, 0x01u, 0xE4u, 0x40u);
    printer_rom_poll(p, BUSY, BUSY);
    printer_rom_wait(p, 90u);
    send_command(p, BREAK);
    printer_rom_poll(p, BUSY, 0u);
    send_bands(p, 5u, 1u);
    send_command(p, INIT);
    send_bands(p, 6u, 1u);
    send_command(p, DATA);
    send_print(p, 1u, 0x00u, 0xE4u, 0x40u);
    see_job(p);
}

static void break_check(gbt_ctx *t, const bench *b)
{
    /* The Break is answered as the poll before it, and so are the polls
     * until the motor stops, but the log keeps the Break's. */
    static const uint8_t answers[] = {
        0x00, 0x00, 0x08, 0x08, 0x08, 0x08, /* Init, data, Print */
        0x04, 0x06, 0x06, 0x04,             /* polls, Break, poll */
        0x14, 0x04,                         /* the data refused, Init */
        0x00, 0x08, 0x08, 0x04, 0x06, 0x04, /* and the print after it */
    };
    static const uint8_t paper[] = {0, 1, 6};

    GBT_CHECK(t, answers_are(b, answers, sizeof answers));
    GBT_CHECK(t, b->count == sizeof paper);
    GBT_CHECK(t, paper_is(b, 0u, paper, sizeof paper, 0xE4u, 0x40u));
    GBT_CHECK(t, follows(b, 0u, TURN_MS));
}

static void test_a_break(gbt_ctx *t)
{
    on_both(t, TURN_MS, break_steps, break_check);
}

int main(void)
{
    static const gbt_case cases[] = {
        {"a page", test_a_page},
        {"compressed data", test_compressed_data},
        {"copies and margins", test_copies_and_margins},
        {"a Break", test_a_break},
    };

    return gbt_run(cases, GBT_COUNT(cases));
}
