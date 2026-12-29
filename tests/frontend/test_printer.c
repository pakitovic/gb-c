/*
 * Unit tests of the printer on a loop's port (src/frontends/sdl3/loop/
 * printer.h; docs/research/phase-18.md, "Step 3 as built",
 * "Step 4 as built"), with the
 * synthetic ROM of tests/printer/printer_rom.h. What the paper shows is
 * test_printer_core.c's and gbprinter's.
 */
#include "gbt.h"
#include "loop/paper.h"
#include "loop/printer.h"
#include "printer_rom.h"
#include "rom.h"

#include <stdlib.h>
#include <string.h>

#define TURN_FRAMES 68u /* 1.129 s (phase-18.md, M6), rounded up */

/* What tests/roms/printer.cmake gives the commercial games. */
_Static_assert(GBF_PRINTER_FAST_TURN == 295960u, "the fast turn");

typedef struct fixture {
    gbf_loop *loop;
    void *core, *rewind;
    gb_printer_t printer;
    unsigned bands, feeds;
    gbf_paper roll;
    uint8_t dots[8u * GBF_PAPER_SHEET];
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
    (void)gbf_paper_add(&f->roll, dots);
    f->bands += dots != NULL;
    f->feeds += dots == NULL;
}

static int keep_nothing(void *user, const gbf_paper *p, int again)
{
    (void)user;
    (void)p;
    (void)again;
    return 0;
}

static void save_roll(void *user, uint8_t *bytes)
{
    gbf_paper_save(&((fixture *)user)->roll, bytes);
}

static void load_roll(void *user, const uint8_t *bytes)
{
    gbf_paper_restore(&((fixture *)user)->roll, bytes);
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
    host.user = f;
    host.extra_size = GBF_PAPER_MARK;
    host.save_extra = save_roll;
    host.load_extra = load_roll;
    gbf_paper_init(&f->roll, f->dots, 8u, keep_nothing, NULL);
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
            GBT_CHECK(t, gbf_loop_pace(f.loop, 1u) == 1u);
        GBT_CHECK(t, gb_printer_busy(&f.printer));
        GBT_CHECK(t, f.bands == 0u);
        /* A paused console's time stands still, and so does the printer. */
        gbf_loop_set_paused(f.loop, GBF_PAUSE_USER, 1);
        for (frames = 0; frames < 2u * TURN_FRAMES; frames++)
            GBT_CHECK(t, gbf_loop_pace(f.loop, 1u) == 0u);
        GBT_CHECK(t, f.bands == 0u);
        gbf_loop_set_paused(f.loop, GBF_PAUSE_USER, 0);
        for (frames = 0; frames < TURN_FRAMES + 5u; frames++)
            (void)gbf_loop_pace(f.loop, 1u);
        GBT_CHECK(t, f.bands == 1u && f.feeds == 0u);
        for (frames = 0; frames < TURN_FRAMES; frames++)
            (void)gbf_loop_pace(f.loop, 1u);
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
            (void)gbf_loop_pace(f.loop, 1u);
        GBT_CHECK(t, gb_printer_busy(&f.printer));
        for (i = 0; i < 600u; i++)
            (void)gbf_loop_pace(late.loop, 1u);
        /* The printer, cable and all, goes to the other console. */
        GBT_CHECK(t, gbf_printer_plug(late.loop, &f.printer) == 0);
        (void)gbf_loop_pace(late.loop, 1u);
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
                (void)gbf_loop_pace(f.loop, 1u);
            GBT_CHECK(t, gb_printer_busy(&f.printer) && f.bands == 0u);
            gbf_loop_reset(f.loop);
            for (i = 0; i < TURN_FRAMES - 5u; i++)
                (void)gbf_loop_pace(f.loop, 1u);
            GBT_CHECK(t, f.bands == 0u);
            for (i = 0; i < 10u; i++)
                (void)gbf_loop_pace(f.loop, 1u);
            GBT_CHECK(t, f.bands == 1u);
        }
        fixture_free(&f);
    }
}

/* Runs frames until the fixture's printer has put out bands and feeds. */
static void run_until(fixture *f, unsigned bands, unsigned feeds)
{
    unsigned i;

    for (i = 0; i < 600u && (f->bands < bands || f->feeds < feeds); i++)
        (void)gbf_loop_pace(f->loop, 1u);
}

/* Going back takes the printer with it, in the middle of its job: it is
 * then what it was at that frame, and prints the band again. */
static void test_the_printer_goes_back(gbt_ctx *t)
{
    static uint8_t states[21][GB_PRINTER_STATE_SIZE];
    static uint8_t again[GB_PRINTER_STATE_SIZE];
    static fixture f;
    unsigned i;

    if (GBT_CHECK(t, fixture_new(&f, GB_MODEL_DMG_B))) {
        GBT_CHECK(t, gbf_printer_plug(f.loop, &f.printer) == 0);
        while (!gb_printer_busy(&f.printer))
            (void)gbf_loop_pace(f.loop, 1u);
        for (i = 0; i < TURN_FRAMES - 5u; i++)
            (void)gbf_loop_pace(f.loop, 1u);
        GBT_CHECK(t, f.bands == 0u);
        GBT_CHECK(
            t, gb_printer_save_state(&f.printer, states[0], sizeof states[0]));
        for (i = 1; i <= 20u; i++) {
            (void)gbf_loop_pace(f.loop, 1u);
            GBT_CHECK(t, gb_printer_save_state(&f.printer, states[i],
                                               sizeof states[i]));
        }
        GBT_CHECK(t, f.bands == 1u);
        GBT_CHECK(t, gbf_loop_rewind(f.loop, 20u) == 20u);
        GBT_CHECK(t, gb_printer_save_state(&f.printer, again, sizeof again));
        GBT_CHECK(t, memcmp(again, states[0], sizeof again) == 0);
        GBT_CHECK(t, f.bands == 1u);
        /* In one call: each frame is kept with the printer at its end. */
        (void)gbf_loop_pace(f.loop, 20u);
        GBT_CHECK(t, gb_printer_save_state(&f.printer, again, sizeof again));
        GBT_CHECK(t, memcmp(again, states[20], sizeof again) == 0);
        GBT_CHECK(t, f.bands == 2u && f.feeds == 0u);
        GBT_CHECK(t, gbf_loop_rewind(f.loop, 7u) == 7u);
        GBT_CHECK(t, gb_printer_save_state(&f.printer, again, sizeof again));
        GBT_CHECK(t, memcmp(again, states[13], sizeof again) == 0);
        run_until(&f, 3u, 1u);
        GBT_CHECK(t, f.feeds == 1u && !gb_printer_busy(&f.printer));
    }
    fixture_free(&f);
}

/* The key held goes back a frame a call, and the printer with it. */
static void test_the_rewind_key(gbt_ctx *t)
{
    static fixture f;
    unsigned i;

    if (GBT_CHECK(t, fixture_new(&f, GB_MODEL_DMG_B))) {
        GBT_CHECK(t, gbf_printer_plug(f.loop, &f.printer) == 0);
        while (!gb_printer_busy(&f.printer))
            (void)gbf_loop_pace(f.loop, 1u);
        (void)gbf_loop_pace(f.loop, 1u);
        gbf_loop_set_rewinding(f.loop, 1);
        for (i = 0; i < 12u; i++)
            GBT_CHECK(t, gbf_loop_pace(f.loop, 1u) == 1u);
        GBT_CHECK(t, !gb_printer_busy(&f.printer)); /* before the Print */
        gbf_loop_set_rewinding(f.loop, 0);
        run_until(&f, 1u, 1u);
        GBT_CHECK(t, f.bands == 1u && f.feeds == 1u);
    }
    fixture_free(&f);
}

/* The roll goes back with the game: the band is taken in while the key is
 * held, wherever it is let go, and printed once more (loop/paper.h). */
static void test_the_roll_goes_back(gbt_ctx *t)
{
    static uint8_t once[2u * GBF_PAPER_SHEET];
    static fixture f;
    static const unsigned times[] = {1u, 10u, 11u, 40u};
    size_t n;
    unsigned i;

    for (n = 0; n < GBT_COUNT(times); n++) {
        unsigned held = times[n];

        if (GBT_CHECK(t, fixture_new(&f, GB_MODEL_DMG_B))) {
            GBT_CHECK(t, gbf_printer_plug(f.loop, &f.printer) == 0);
            run_until(&f, 1u, 0u);
            for (i = 0; i < 9u; i++)
                (void)gbf_loop_pace(f.loop, 1u);
            GBT_CHECK(t, gbf_paper_rows(&f.roll) == GB_PRINTER_ROWS);
            gbf_loop_set_rewinding(f.loop, 1);
            for (i = 0; i < held; i++)
                GBT_CHECK(t, gbf_loop_pace(f.loop, 1u) == 1u);
            /* The first call shows the present again. */
            GBT_CHECK(t, gbf_paper_rows(&f.roll)
                             == (held <= 10u ? GB_PRINTER_ROWS : 0u));
            gbf_loop_set_rewinding(f.loop, 0);
            run_until(&f, 1u, 1u);
            GBT_CHECK(t, gbf_paper_rows(&f.roll) == 2u * GB_PRINTER_ROWS);
            if (n == 0u)
                memcpy(once, f.dots, sizeof once);
            GBT_CHECK(t, memcmp(once, f.dots, sizeof once) == 0);
        }
        fixture_free(&f);
    }
}

/* Unplugged, the port is empty, the printer sees no more time and the
 * history is lost; plugged in again, it goes on. */
static void test_unplugging(gbt_ctx *t)
{
    static fixture f;
    unsigned i;

    if (GBT_CHECK(t, fixture_new(&f, GB_MODEL_DMG_B))) {
        gbf_printer_unplug(f.loop); /* none: nothing */
        (void)gbf_loop_pace(f.loop, 4u);
        gbf_printer_unplug(f.loop);
        GBT_CHECK(t, gbf_loop_rewind(f.loop, 2u) == 2u);
        GBT_CHECK(t, gbf_printer_plug(f.loop, &f.printer) == 0);
        gbf_loop_reset(f.loop); /* the packets again */
        while (!gb_printer_busy(&f.printer))
            (void)gbf_loop_pace(f.loop, 1u);
        gbf_printer_unplug(f.loop);
        GBT_CHECK(t, gbf_loop_host_state_size(f.loop) == 0u);
        GBT_CHECK(t, gbf_loop_rewind(f.loop, 2u) == 0u);
        for (i = 0; i < 2u * TURN_FRAMES; i++)
            (void)gbf_loop_pace(f.loop, 1u);
        GBT_CHECK(t, f.bands == 0u && gb_printer_busy(&f.printer));
        /* The console sends its packets again, to nobody. */
        gbf_loop_reset(f.loop);
        for (i = 0; i < 2u * TURN_FRAMES; i++)
            (void)gbf_loop_pace(f.loop, 1u);
        GBT_CHECK(t, f.printer.at == 0u && f.printer.bit == 0u);
        GBT_CHECK(t, gbf_printer_plug(f.loop, &f.printer) == 0);
        run_until(&f, 1u, 1u);
        GBT_CHECK(t, f.bands == 1u && f.feeds == 1u);
    }
    fixture_free(&f);
}

/* Another ROM leaves the printer where it is, but for a model with no
 * port. */
static void test_another_rom(gbt_ctx *t)
{
    static fixture f;

    if (GBT_CHECK(t, fixture_new(&f, GB_MODEL_DMG_B))) {
        GBT_CHECK(t, gbf_printer_restarted(f.loop) == 0);
        GBT_CHECK(t, gbf_printer_plug(f.loop, &f.printer) == 0);
        GBT_CHECK(t, gbf_loop_set_model(f.loop, GB_MODEL_CGB_E) == 0);
        GBT_CHECK(t,
                  gbf_loop_load(f.loop, f.rom, sizeof f.rom, NULL, 0) == GB_OK);
        GBT_CHECK(t, gbf_printer_restarted(f.loop) == 0);
        run_until(&f, 1u, 1u);
        GBT_CHECK(t, f.bands == 1u && f.feeds == 1u);
        GBT_CHECK(t, gbf_loop_set_model(f.loop, GB_MODEL_SGB_NTSC) == 0);
        GBT_CHECK(t,
                  gbf_loop_load(f.loop, f.rom, sizeof f.rom, NULL, 0) == GB_OK);
        GBT_CHECK(t, gbf_printer_restarted(f.loop) == -1);
        GBT_CHECK(t, f.loop->printer == NULL);
        GBT_CHECK(t, gbf_printer_restarted(f.loop) == 0);
    }
    fixture_free(&f);
}

/* A slot of the player: a state saved with a printer loads without one, and
 * the other way round, and the printer on the port stays as it is. */
static void test_a_state_with_or_without_the_printer(gbt_ctx *t)
{
    static const gb_model models[] = {GB_MODEL_DMG_B, GB_MODEL_SGB2};
    static uint8_t before[GB_PRINTER_STATE_SIZE], after[GB_PRINTER_STATE_SIZE];
    static fixture f, other;
    size_t m;

    for (m = 0; m < GBT_COUNT(models); m++) {
        size_t core, library, all;
        uint8_t *state, *block;
        uint64_t clock;

        if (!GBT_CHECK(t, fixture_new(&f, models[m]))
            || !GBT_CHECK(t, fixture_new(&other, models[m])))
            break;
        library = gbf_loop_host_state_size(f.loop);
        all = library + GB_PRINTER_STATE_SIZE;
        core = gb_state_size(gbf_loop_core(f.loop));
        state = malloc(core);
        block = malloc(all + 1u);
        if (state == NULL || block == NULL)
            abort();
        GBT_CHECK(t, gbf_printer_plug(f.loop, &f.printer) == 0);
        while (!gb_printer_busy(&f.printer))
            (void)gbf_loop_pace(f.loop, 1u);
        clock = gb_clock_count(gbf_loop_core(f.loop));
        GBT_CHECK(t,
                  gb_save_state(gbf_loop_core(f.loop), state, core) == GB_OK);
        GBT_CHECK(t, gbf_loop_save_host_state(f.loop, block, all));

        /* With a printer, into a console with none. */
        GBT_CHECK(
            t, gbf_printer_load_state(other.loop, state, core, block, all + 1u)
                   == GB_ERR_BAD_STATE);
        block[library] ^= 0xFFu; /* the version of the printer's part */
        GBT_CHECK(t, gbf_printer_load_state(other.loop, state, core, block, all)
                         == GB_ERR_BAD_STATE);
        block[library] ^= 0xFFu;
        GBT_CHECK(t, gb_clock_count(gbf_loop_core(other.loop)) == 0u);
        GBT_CHECK(t, gbf_printer_load_state(other.loop, state, core, block, all)
                         == GB_OK);
        GBT_CHECK(t, gb_clock_count(gbf_loop_core(other.loop)) == clock);
        GBT_CHECK(t, other.loop->printer == NULL);

        /* With none, into a console with one, which keeps it as it is. */
        gbf_loop_reset(f.loop);
        GBT_CHECK(t, gb_printer_save_state(&f.printer, before, sizeof before));
        GBT_CHECK(
            t, gbf_printer_load_state(f.loop, state, core - 1u, block, library)
                   != GB_OK);
        GBT_CHECK(t, f.loop->printer == &f.printer);
        GBT_CHECK(t, gbf_printer_load_state(f.loop, state, core, block, library)
                         == GB_OK);
        GBT_CHECK(t, gb_clock_count(gbf_loop_core(f.loop)) == clock);
        GBT_CHECK(t, f.loop->printer == &f.printer);
        GBT_CHECK(t, gb_printer_save_state(&f.printer, after, sizeof after));
        GBT_CHECK(t, memcmp(before, after, sizeof after) == 0);
        run_until(&f, 1u, 1u);
        GBT_CHECK(t, f.bands == 1u && f.feeds == 1u);

        /* Both with one: as gbf_loop_load_state(), the job prints again. */
        (void)gbf_loop_pace(f.loop, 2u); /* the job's last 14 ms */
        GBT_CHECK(t, !gb_printer_busy(&f.printer));
        GBT_CHECK(t, gbf_printer_load_state(f.loop, state, core, block, all)
                         == GB_OK);
        GBT_CHECK(t, gb_printer_busy(&f.printer));
        free(state);
        free(block);
        fixture_free(&f);
        fixture_free(&other);
    }
}

/* The frames before the printer was plugged in do not hold it. */
static void test_no_going_back_past_the_plug(gbt_ctx *t)
{
    static fixture f;

    if (GBT_CHECK(t, fixture_new(&f, GB_MODEL_DMG_B))) {
        (void)gbf_loop_pace(f.loop, 4u);
        GBT_CHECK(t, gbf_printer_plug(f.loop, &f.printer) == 0);
        GBT_CHECK(t, gbf_loop_rewind(f.loop, 2u) == 0u);
        (void)gbf_loop_pace(f.loop, 4u);
        GBT_CHECK(t, gbf_loop_rewind(f.loop, 9u) == 3u);
    }
    fixture_free(&f);
}

/* A save state's block after the core's: the printer's, alone or after an
 * SGB2's library. A new console with a new printer goes on from it. A block
 * that is not whole is refused, and nothing changes. */
static void test_the_states_block(gbt_ctx *t)
{
    static const struct {
        gb_model model;
        int sgb;
    } cases[] = {{GB_MODEL_DMG_B, 0}, {GB_MODEL_SGB2, 1}};
    static fixture f, other;
    size_t i;

    for (i = 0; i < GBT_COUNT(cases); i++) {
        size_t core, sgb, all;
        uint8_t *state, *block, *before;

        if (!GBT_CHECK(t, fixture_new(&f, cases[i].model))
            || !GBT_CHECK(t, fixture_new(&other, cases[i].model)))
            break;
        core = gb_state_size(gbf_loop_core(f.loop));
        sgb = cases[i].sgb ? gb_sgb_state_size(gbf_loop_sgb(f.loop)) : 0u;
        all = sgb + GB_PRINTER_STATE_SIZE;
        state = malloc(core);
        block = malloc(all + 1u);
        before = malloc(all);
        if (state == NULL || block == NULL || before == NULL)
            abort();
        GBT_CHECK(t, gbf_loop_host_state_size(f.loop) == sgb);
        GBT_CHECK(t, gbf_loop_save_host_state(f.loop, block, sgb));
        GBT_CHECK(t, gbf_printer_plug(f.loop, &f.printer) == 0);
        GBT_CHECK(t, gbf_loop_host_state_size(f.loop) == all);
        while (!gb_printer_busy(&f.printer))
            (void)gbf_loop_pace(f.loop, 1u);
        (void)gbf_loop_pace(f.loop, 9u);
        GBT_CHECK(t,
                  gb_save_state(gbf_loop_core(f.loop), state, core) == GB_OK);
        GBT_CHECK(t, !gbf_loop_save_host_state(f.loop, block, all + 1u));
        GBT_CHECK(t, !gbf_loop_save_host_state(f.loop, block, all - 1u));
        GBT_CHECK(t, gbf_loop_save_host_state(f.loop, block, all));
        GBT_CHECK(t, gb_printer_save_state(&f.printer, before,
                                           GB_PRINTER_STATE_SIZE));
        GBT_CHECK(t, memcmp(before, block + sgb, GB_PRINTER_STATE_SIZE) == 0);

        /* With no printer the block is not this console's. */
        GBT_CHECK(t, gbf_loop_load_state(other.loop, state, core, block, all)
                         == GB_ERR_BAD_STATE);
        GBT_CHECK(t, gbf_printer_plug(other.loop, &other.printer) == 0);
        GBT_CHECK(t, gbf_loop_save_host_state(other.loop, before, all));
        GBT_CHECK(t, gbf_loop_load_state(other.loop, state, core, NULL, 0u)
                         == GB_ERR_BAD_STATE);
        GBT_CHECK(t, gbf_loop_load_state(other.loop, state, core, block, sgb)
                         == GB_ERR_BAD_STATE);
        GBT_CHECK(t,
                  gbf_loop_load_state(other.loop, state, core, block, all + 1u)
                      == GB_ERR_BAD_STATE);
        GBT_CHECK(t,
                  gbf_loop_load_state(other.loop, state, core - 1u, block, all)
                      != GB_OK);
        if (sgb != 0u) { /* the library's part, with a printer's that is good */
            block[0] ^= 0xFFu;
            GBT_CHECK(t,
                      gbf_loop_load_state(other.loop, state, core, block, all)
                          == GB_ERR_BAD_STATE);
            block[0] ^= 0xFFu;
        }
        block[sgb] ^= 0xFFu;
        GBT_CHECK(t, gbf_loop_load_state(other.loop, state, core, block, all)
                         == GB_ERR_BAD_STATE);
        block[sgb] ^= 0xFFu;
        GBT_CHECK(t, gb_clock_count(gbf_loop_core(other.loop)) == 0u);
        GBT_CHECK(t, gbf_loop_save_host_state(other.loop, block, all));
        GBT_CHECK(t, memcmp(before, block, all) == 0);

        GBT_CHECK(t, gbf_loop_save_host_state(f.loop, block, all));
        GBT_CHECK(t, gbf_loop_load_state(other.loop, state, core, block, all)
                         == GB_OK);
        GBT_CHECK(t, gbf_loop_save_host_state(other.loop, before, all));
        GBT_CHECK(t, memcmp(before, block, all) == 0);
        /* Both print the band at the same frame, and the feed. */
        run_until(&f, 1u, 0u);
        run_until(&other, 1u, 0u);
        GBT_CHECK(t, gb_clock_count(gbf_loop_core(f.loop))
                         == gb_clock_count(gbf_loop_core(other.loop)));
        run_until(&other, 1u, 1u);
        GBT_CHECK(t, other.bands == 1u && other.feeds == 1u);
        free(state);
        free(block);
        free(before);
        fixture_free(&f);
        fixture_free(&other);
    }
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
            (void)gbf_loop_pace(f.loop, 4u);
            GBT_CHECK(t,
                      gbf_printer_plug(f.loop, &f.printer) == cases[i].plugged);
            /* Refused: the loop is as it was, its history too. */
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
        {"the printer goes back", test_the_printer_goes_back},
        {"the rewind key", test_the_rewind_key},
        {"the roll goes back", test_the_roll_goes_back},
        {"unplugging", test_unplugging},
        {"another ROM", test_another_rom},
        {"a state with or without the printer",
         test_a_state_with_or_without_the_printer},
        {"no going back past the plug", test_no_going_back_past_the_plug},
        {"the states block", test_the_states_block},
        {"the SGB has no port", test_the_sgb_has_no_port},
    };

    return gbt_run(cases, GBT_COUNT(cases));
}
