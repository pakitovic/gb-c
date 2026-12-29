/*
 * Unit tests of the roll of paper (src/frontends/sdl3/loop/paper.h;
 * docs/research/phase-18.md, "Addendum: the printer in the SDL3 player",
 * C2, C3). printer-replay counts the pictures of the recordings with it.
 */
#include "gbt.h"
#include "loop/paper.h"

#include <string.h>

#define SHEETS 3u

static uint8_t memory[(SHEETS + 1u) * GBF_PAPER_SHEET];
static uint8_t band[GBF_PAPER_SHEET];

static void start(gbf_paper *p)
{
    memset(memory, 0xEE, sizeof memory);
    gbf_paper_init(p, memory, SHEETS);
}

static int all(const uint8_t *dots, uint8_t value)
{
    size_t i;

    for (i = 0; i < GBF_PAPER_SHEET; i++)
        if (dots[i] != value)
            return 0;
    return 1;
}

static void test_it_grows_until_it_ends(gbt_ctx *t)
{
    gbf_paper p;

    start(&p);
    GBT_CHECK(t, gbf_paper_rows(&p) == 0u);
    memset(band, 3, sizeof band);
    GBT_CHECK(t, gbf_paper_add(&p, band) == 0);
    GBT_CHECK(t, gbf_paper_add(&p, NULL) == 0);
    memset(band, 1, sizeof band);
    GBT_CHECK(t, gbf_paper_add(&p, band) == 0);
    GBT_CHECK(t, gbf_paper_rows(&p) == 3u * GB_PRINTER_ROWS);
    GBT_CHECK(t, all(memory, 3u));
    GBT_CHECK(t, all(memory + GBF_PAPER_SHEET, 0u));
    GBT_CHECK(t, all(memory + 2u * GBF_PAPER_SHEET, 1u));
    /* Full: nothing past the end, and nothing lost. */
    GBT_CHECK(t, gbf_paper_add(&p, band) == -1);
    GBT_CHECK(t, gbf_paper_add(&p, NULL) == -1);
    GBT_CHECK(t, gbf_paper_rows(&p) == 3u * GB_PRINTER_ROWS);
    GBT_CHECK(t, all(memory + SHEETS * GBF_PAPER_SHEET, 0xEEu));
    /* Ended, it is there to be looked at until the next sheet. */
    GBT_CHECK(t, gbf_paper_end(&p) == 1);
    GBT_CHECK(t, gbf_paper_end(&p) == 0);
    GBT_CHECK(t, gbf_paper_rows(&p) == 3u * GB_PRINTER_ROWS);
    GBT_CHECK(t, p.strip == 0u);
    GBT_CHECK(t, gbf_paper_add(&p, band) == 0);
    GBT_CHECK(t, gbf_paper_rows(&p) == GB_PRINTER_ROWS);
    GBT_CHECK(t, p.strip == 1u && !p.ended);
    GBT_CHECK(t, all(memory, 1u));
}

static void test_a_blank_strip(gbt_ctx *t)
{
    gbf_paper p;

    start(&p);
    GBT_CHECK(t, gbf_paper_end(&p) == 0 && !p.ended);
    (void)gbf_paper_add(&p, NULL);
    memset(band, 0, sizeof band);
    (void)gbf_paper_add(&p, band);
    /* Nothing to keep, and it does not head the next picture. */
    GBT_CHECK(t, gbf_paper_end(&p) == 0 && !p.ended);
    GBT_CHECK(t, gbf_paper_rows(&p) == 0u);
    (void)gbf_paper_add(&p, NULL);
    band[sizeof band - 1u] = 1; /* its last dot */
    (void)gbf_paper_add(&p, band);
    GBT_CHECK(t, gbf_paper_end(&p) == 1);
    GBT_CHECK(t, gbf_paper_rows(&p) == 2u * GB_PRINTER_ROWS);
}

#define FRAME 70224u

/* A printer that stopped, as it is after a job. */
static void idle(gb_printer_t *printer)
{
    gb_printer_init(printer, NULL, NULL);
    printer->stored = GB_PRINTER_BAND_BYTES;
    printer->after_print = 1u;
}

/* A band and some feeds on the strip, with the printer stopped. */
static int ends_after(unsigned feeds)
{
    static gb_printer_t printer;
    uint8_t dots[4u * GBF_PAPER_SHEET];
    gbf_paper p;

    idle(&printer);
    gbf_paper_init(&p, dots, 4u);
    memset(band, 3, sizeof band);
    (void)gbf_paper_add(&p, band);
    while (feeds-- > 0u)
        (void)gbf_paper_add(&p, NULL);
    return gbf_paper_run(&p, &printer, FRAME);
}

static void test_three_feeds_end_a_picture(gbt_ctx *t)
{
    static gb_printer_t printer;
    static uint8_t dots[8u * GBF_PAPER_SHEET];
    gbf_paper p;
    unsigned i;

    GBT_CHECK(t, !ends_after(0u));
    GBT_CHECK(t, !ends_after(1u)); /* McDonald's after its title */
    GBT_CHECK(t, !ends_after(2u));
    GBT_CHECK(t, ends_after(3u));

    /* Not while the job runs, once, and not feeds with a band between. */
    idle(&printer);
    gbf_paper_init(&p, dots, 8u);
    for (i = 0; i < 2u; i++)
        (void)gbf_paper_add(&p, NULL);
    (void)gbf_paper_add(&p, band);
    (void)gbf_paper_add(&p, NULL);
    GBT_CHECK(t, !gbf_paper_run(&p, &printer, FRAME));
    (void)gbf_paper_add(&p, NULL);
    (void)gbf_paper_add(&p, NULL);
    (void)gbf_paper_add(&p, NULL); /* a fourth */
    printer.job = 1u;
    GBT_CHECK(t, !gbf_paper_run(&p, &printer, FRAME));
    printer.job = 0u;
    GBT_CHECK(t, gbf_paper_run(&p, &printer, FRAME));
    GBT_CHECK(t, !gbf_paper_run(&p, &printer, FRAME));
}

static void test_a_break_ends_a_picture(gbt_ctx *t)
{
    static gb_printer_t printer;
    gbf_paper p;

    start(&p);
    idle(&printer);
    printer.blocked = 1u;
    GBT_CHECK(t, !gbf_paper_run(&p, &printer, FRAME)); /* no paper */
    (void)gbf_paper_add(&p, band);
    printer.job = 1u; /* the motor ends its turn */
    GBT_CHECK(t, !gbf_paper_run(&p, &printer, FRAME));
    printer.job = 0u;
    GBT_CHECK(t, gbf_paper_run(&p, &printer, FRAME));
}

/* Runs the quiet to its last clock: 1 when the picture did not end yet. */
static int wait_all_but_one(gbf_paper *p, const gb_printer_t *printer)
{
    unsigned i;

    for (i = 0; i < 29u; i++)
        if (gbf_paper_run(p, printer, GB_CLOCK_HZ))
            return 0;
    return !gbf_paper_run(p, printer, GB_CLOCK_HZ - 1u);
}

static void test_thirty_quiet_seconds_end_a_picture(gbt_ctx *t)
{
    static gb_printer_t printer;
    uint8_t mark[GBF_PAPER_MARK];
    gbf_paper p;

    start(&p);
    idle(&printer);
    (void)gbf_paper_add(&p, band);
    GBT_CHECK(t, wait_all_but_one(&p, &printer));
    /* A sheet, a job, data that arrive and a rewind each start it again. */
    (void)gbf_paper_add(&p, band);
    GBT_CHECK(t, wait_all_but_one(&p, &printer));
    printer.job = 1u;
    GBT_CHECK(t, !gbf_paper_run(&p, &printer, FRAME));
    printer.job = 0u;
    GBT_CHECK(t, wait_all_but_one(&p, &printer));
    printer.after_print = 0u;
    GBT_CHECK(t, !gbf_paper_run(&p, &printer, FRAME));
    printer.after_print = 1u;
    GBT_CHECK(t, wait_all_but_one(&p, &printer));
    gbf_paper_save(&p, mark);
    gbf_paper_restore(&p, mark);
    GBT_CHECK(t, wait_all_but_one(&p, &printer));
    GBT_CHECK(t, gbf_paper_run(&p, &printer, 1u));
}

static void test_going_back_takes_paper_in(gbt_ctx *t)
{
    static const uint8_t bytes[GBF_PAPER_MARK] = {1, 0, 0, 0, 2, 0, 0, 0, 1, 0};
    static gb_printer_t printer;
    uint8_t before[GBF_PAPER_MARK], mark[GBF_PAPER_MARK], later[GBF_PAPER_MARK];
    static uint8_t dots[5u * GBF_PAPER_SHEET];
    gbf_paper p;

    idle(&printer);
    memset(band, 3, sizeof band);
    gbf_paper_init(&p, dots, 5u);
    (void)gbf_paper_add(&p, band);
    (void)gbf_paper_end(&p);
    gbf_paper_save(&p, before); /* the strip before */
    (void)gbf_paper_add(&p, band);
    (void)gbf_paper_add(&p, NULL);
    gbf_paper_save(&p, mark);
    GBT_CHECK(t, memcmp(mark, bytes, sizeof mark) == 0);
    (void)gbf_paper_add(&p, NULL);
    (void)gbf_paper_add(&p, NULL);
    GBT_CHECK(t, gbf_paper_run(&p, &printer, FRAME));
    gbf_paper_save(&p, later);
    /* A frame after the end: nothing to take in, nor to keep again. */
    gbf_paper_restore(&p, later);
    GBT_CHECK(t, p.ended && !gbf_paper_run(&p, &printer, FRAME));
    /* The middle: the same strip goes on, and ends after two feeds more. */
    gbf_paper_restore(&p, mark);
    GBT_CHECK(t, gbf_paper_rows(&p) == 2u * GB_PRINTER_ROWS);
    GBT_CHECK(t, !p.ended && p.strip == 1u);
    (void)gbf_paper_add(&p, NULL);
    GBT_CHECK(t, !gbf_paper_run(&p, &printer, FRAME));
    (void)gbf_paper_add(&p, NULL);
    GBT_CHECK(t, gbf_paper_run(&p, &printer, FRAME));
    /* From before it: whole, it stays; in part, it is all taken in, and what
     * comes next is another picture. */
    gbf_paper_restore(&p, before);
    GBT_CHECK(t, gbf_paper_rows(&p) == 4u * GB_PRINTER_ROWS && p.ended);
    gbf_paper_restore(&p, mark);
    gbf_paper_restore(&p, before);
    GBT_CHECK(t, gbf_paper_rows(&p) == 0u && p.strip == 2u && !p.ended);
    gbf_paper_restore(&p, before); /* the frames further back */
    GBT_CHECK(t, p.strip == 2u);
    (void)gbf_paper_add(&p, NULL);
    GBT_CHECK(t, p.strip == 2u && p.feeds == 1u);
}

static void test_the_part_a_window_shows(gbt_ctx *t)
{
    uint32_t back = 7u;
    gbf_paper p;

    start(&p);
    GBT_CHECK(t, gbf_paper_top(&p, 40u, &back) == 0u && back == 0u);
    (void)gbf_paper_add(&p, NULL);
    (void)gbf_paper_add(&p, NULL);
    back = 1u;
    GBT_CHECK(t, gbf_paper_top(&p, 32u, &back) == 0u && back == 0u);
    (void)gbf_paper_add(&p, NULL); /* 48 rows in a window of 40 */
    GBT_CHECK(t, gbf_paper_top(&p, 40u, &back) == 8u && back == 0u);
    back = 5u;
    GBT_CHECK(t, gbf_paper_top(&p, 40u, &back) == 3u && back == 5u);
    back = 9u;
    GBT_CHECK(t, gbf_paper_top(&p, 40u, &back) == 0u && back == 8u);
}

int main(void)
{
    static const gbt_case cases[] = {
        {"it grows until it ends", test_it_grows_until_it_ends},
        {"a blank strip", test_a_blank_strip},
        {"three feeds end a picture", test_three_feeds_end_a_picture},
        {"a break ends a picture", test_a_break_ends_a_picture},
        {"thirty quiet seconds end a picture",
         test_thirty_quiet_seconds_end_a_picture},
        {"going back takes paper in", test_going_back_takes_paper_in},
        {"the part a window shows", test_the_part_a_window_shows},
    };

    return gbt_run(cases, GBT_COUNT(cases));
}
