/*
 * Unit tests of the printer on a loop's port (src/frontends/sdl3/loop/
 * printer.h; docs/research/phase-18.md, "Step 3 as built"), with the
 * synthetic ROM of tests/printer/printer_rom.h. What the paper shows is
 * test_printer_core.c's and gbprinter's.
 */
#include "gbt.h"
#include "loop/printer.h"
#include "printer_rom.h"
#include "rom.h"

#include <stdlib.h>
#include <string.h>

#define TURN_FRAMES 68u /* 1.129 s (phase-18.md, M6), rounded up */

typedef struct fixture {
    gbf_loop *loop;
    void *core, *rewind;
    gb_printer_t printer;
    unsigned bands, feeds;
    uint8_t rom[GBSC_ROM_SIZE];
} fixture;

#define REWIND_SIZE (8ul * 1024ul * 1024ul)

static size_t queue_is_empty(void *user)
{
    (void)user;
    return 0;
}

static void on_paper(void *user, const uint8_t *dots, unsigned exposure)
{
    fixture *f = user;

    (void)exposure;
    f->bands += dots != NULL;
    f->feeds += dots == NULL;
}

/* A loop with a ROM that prints a band and a feed, and never polls: the
 * port is silent while the paper comes out. */
static int fixture_new(fixture *f, gb_model model)
{
    static const uint8_t print[4] = {1u, 0x01u, 0xE4u, 0x40u};
    static const uint8_t band[GB_PRINTER_BAND_BYTES] = {0};
    gbf_host host;
    printer_rom p;

    memset(f, 0, sizeof *f);
    memset(&host, 0, sizeof host);
    host.audio_queued = queue_is_empty;
    host.model = model;
    f->loop = malloc(sizeof *f->loop);
    f->core = malloc(gb_core_size());
    f->rewind = malloc(REWIND_SIZE);
    printer_rom_begin(&p, f->rom, 0);
    printer_rom_send(&p, 0x04u, 0u, band, sizeof band);
    printer_rom_send(&p, 0x04u, 0u, NULL, 0u);
    printer_rom_send(&p, 0x02u, 0u, print, sizeof print);
    printer_rom_finish(&p);
    gb_printer_init(&f->printer, on_paper, f);
    return f->loop != NULL && f->core != NULL && f->rewind != NULL
           && gbf_loop_init(f->loop, f->core, &host, f->rewind, REWIND_SIZE,
                            600)
                  == 0
           && gbf_loop_load(f->loop, f->rom, sizeof f->rom, NULL, 0) == GB_OK;
}

static void fixture_free(fixture *f)
{
    free(f->loop);
    free(f->core);
    free(f->rewind);
}

static void test_the_paper_comes_out_in_silence(gbt_ctx *t)
{
    static fixture f;
    unsigned frames = 0;

    if (GBT_CHECK(t, fixture_new(&f, GB_MODEL_DMG_B))) {
        GBT_CHECK(t, gbf_printer_plug(f.loop, &f.printer) == 0);
        while (gb_peek(gbf_loop_core(f.loop), PRINTER_ROM_DONE) != 1u
               && frames++ < 120u)
            GBT_CHECK(t, gbf_printer_pace(f.loop, 1u) == 1u);
        GBT_CHECK(t, gb_printer_busy(&f.printer));
        GBT_CHECK(t, f.bands == 0u);
        /* A paused console's time stands still, and so does the printer. */
        gbf_loop_set_paused(f.loop, GBF_PAUSE_USER, 1);
        for (frames = 0; frames < 2u * TURN_FRAMES; frames++)
            GBT_CHECK(t, gbf_printer_pace(f.loop, 1u) == 0u);
        GBT_CHECK(t, f.bands == 0u);
        gbf_loop_set_paused(f.loop, GBF_PAUSE_USER, 0);
        for (frames = 0; frames < TURN_FRAMES + 5u; frames++)
            (void)gbf_printer_pace(f.loop, 1u);
        GBT_CHECK(t, f.bands == 1u && f.feeds == 0u);
        for (frames = 0; frames < TURN_FRAMES; frames++)
            (void)gbf_printer_pace(f.loop, 1u);
        GBT_CHECK(t, f.bands == 1u && f.feeds == 1u);
        GBT_CHECK(t, !gb_printer_busy(&f.printer));
    }
    fixture_free(&f);
}

/* The time a console ran before the printer was plugged in is not the
 * printer's: a job in it would have ended at once. */
static void test_a_printer_plugged_late_misses_nothing(gbt_ctx *t)
{
    static fixture f;
    static fixture late;
    unsigned i;

    if (GBT_CHECK(t, fixture_new(&f, GB_MODEL_DMG_B))
        && GBT_CHECK(t, fixture_new(&late, GB_MODEL_DMG_B))) {
        GBT_CHECK(t, gbf_printer_plug(f.loop, &f.printer) == 0);
        for (i = 0; i < 120u && !gb_printer_busy(&f.printer); i++)
            (void)gbf_printer_pace(f.loop, 1u);
        GBT_CHECK(t, gb_printer_busy(&f.printer));
        for (i = 0; i < 600u; i++)
            (void)gbf_loop_pace(late.loop, 1u);
        /* The printer, cable and all, goes to the other console. */
        GBT_CHECK(t, gbf_printer_plug(late.loop, &f.printer) == 0);
        (void)gbf_printer_pace(late.loop, 1u);
        GBT_CHECK(t, gb_printer_busy(&f.printer) && f.bands == 0u);
    }
    fixture_free(&f);
    fixture_free(&late);
}

/* A reset does not switch the printer off, and its motor does not wait for
 * the 106 frames an SGB2 then holds its CPU. */
static void test_a_reset_does_not_stop_the_motor(gbt_ctx *t)
{
    static const gb_model models[] = {GB_MODEL_DMG_B, GB_MODEL_SGB2};
    static fixture f;
    size_t m;
    unsigned i;

    for (m = 0; m < GBT_COUNT(models); m++) {
        if (GBT_CHECK(t, fixture_new(&f, models[m]))) {
            GBT_CHECK(t, gbf_printer_plug(f.loop, &f.printer) == 0);
            for (i = 0; i < 240u && !gb_printer_busy(&f.printer); i++)
                (void)gbf_printer_pace(f.loop, 1u);
            GBT_CHECK(t, gb_printer_busy(&f.printer) && f.bands == 0u);
            gbf_loop_reset(f.loop);
            for (i = 0; i < TURN_FRAMES - 5u; i++)
                (void)gbf_printer_pace(f.loop, 1u);
            GBT_CHECK(t, f.bands == 0u);
            for (i = 0; i < 10u; i++)
                (void)gbf_printer_pace(f.loop, 1u);
            GBT_CHECK(t, f.bands == 1u);
        }
        fixture_free(&f);
    }
}

static void test_the_rewind_is_held(gbt_ctx *t)
{
    static fixture f;

    if (GBT_CHECK(t, fixture_new(&f, GB_MODEL_DMG_B))) {
        (void)gbf_loop_pace(f.loop, 4u);
        GBT_CHECK(t, gbf_printer_plug(f.loop, &f.printer) == 0);
        (void)gbf_printer_pace(f.loop, 4u);
        GBT_CHECK(t, gbf_loop_rewind(f.loop, 2u) == 0u);
    }
    fixture_free(&f);
}

static void test_the_sgb_has_no_port(gbt_ctx *t)
{
    static const struct {
        gb_model model;
        int plugged;
    } cases[] = {{GB_MODEL_SGB_NTSC, -1},
                 {GB_MODEL_SGB_PAL, -1},
                 {GB_MODEL_SGB2, 0},
                 {GB_MODEL_MGB, 0}};
    static fixture f;
    size_t i;

    for (i = 0; i < GBT_COUNT(cases); i++) {
        if (GBT_CHECK(t, fixture_new(&f, cases[i].model))) {
            GBT_CHECK(t,
                      gbf_printer_plug(f.loop, &f.printer) == cases[i].plugged);
            (void)gbf_loop_pace(f.loop, 4u);
            /* Refused: the loop still rewinds. */
            GBT_CHECK(t, (gbf_loop_rewind(f.loop, 2u) == 2u)
                             == (cases[i].plugged != 0));
        }
        fixture_free(&f);
    }
}

int main(void)
{
    static const gbt_case cases[] = {
        {"the paper comes out in silence", test_the_paper_comes_out_in_silence},
        {"a printer plugged late misses nothing",
         test_a_printer_plugged_late_misses_nothing},
        {"a reset does not stop the motor",
         test_a_reset_does_not_stop_the_motor},
        {"the rewind is held", test_the_rewind_is_held},
        {"the SGB has no port", test_the_sgb_has_no_port},
    };

    return gbt_run(cases, GBT_COUNT(cases));
}
