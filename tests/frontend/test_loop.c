/*
 * Unit tests of the frontend's loop with no SDL (src/frontends/sdl3/loop/
 * loop.h; docs/research/phase-9.md, D18, D19, D24), on the real core with
 * small synthetic ROMs:
 *
 *   - pacing: frames run while the host's queue holds less than its
 *     target, each frame hands over its share of samples at 48 kHz, and
 *     nothing past GBF_AUDIO_CAP is queued (SameBoy, SDL/main.c:838);
 *   - fast forward: SameBoy's thinning, 1/speed of each eighth of a
 *     second kept, a half uncapped (SDL/main.c:820-845);
 *   - rewind: the state of n frames back, the audio timeline still moving
 *     forward, and the output module fed the restored mixer values;
 *   - rumble: the share of each frame's clocks with the motor on
 *     (SameBoy's GB_handle_rumble(), Core/rumble.c);
 *   - the model: set for the next load, kept by a failed one, and a state
 *     of another model refused (docs/research/phase-12.md, D23).
 */
#include "core.h"
#include "gbt.h"
#include "loop/hub.h"
#include "loop/hub_file.h"
#include "loop/loop.h"
#include "loop/model.h"
#include "loop/pair.h"

#include <stdlib.h>
#include <string.h>

#define ROM_SIZE 0x8000u

/* Waits for button A (Pan Docs, "Joypad Input": the buttons row, bit 0
 * low when pressed), then plays a tone on CH2 (Pan Docs, "Sound Channel
 * 2": APU on, both sides at full volume, CH2 to both sides, envelope 15,
 * period 0, trigger) and sets the motor of an MBC5 with rumble (Pan Docs,
 * "MBC5": bit 3 of $4000-$5FFF), then loops. */
static const uint8_t tone_code[] = {
    0x3E, 0x10, 0xE0, 0x00,       /* ld a,$10 ; ldh (JOYP),a: buttons row */
    0xF0, 0x00,                   /* wait: ldh a,(JOYP) */
    0xE6, 0x01,                   /* and $01: A */
    0x20, 0xFA,                   /* jr nz,wait */
    0x3E, 0x80, 0xE0, 0x26,       /* ld a,$80 ; ldh (NR52),a */
    0x3E, 0x77, 0xE0, 0x24,       /* ld a,$77 ; ldh (NR50),a */
    0x3E, 0xFF, 0xE0, 0x25,       /* ld a,$FF ; ldh (NR51),a */
    0x3E, 0xF0, 0xE0, 0x17,       /* ld a,$F0 ; ldh (NR22),a */
    0x3E, 0x00, 0xE0, 0x18,       /* ld a,$00 ; ldh (NR23),a */
    0x3E, 0x87, 0xE0, 0x19,       /* ld a,$87 ; ldh (NR24),a */
    0x3E, 0x08, 0xEA, 0x00, 0x40, /* ld a,$08 ; ld ($4000),a: motor on */
    0x18, 0xFE,                   /* jr $ */
};

typedef struct host_state {
    size_t queued; /* what the fake queue reports */
    size_t pushed; /* sample frames pushed in all */
    int live;      /* pushes go into the queue at once */
    int16_t last_left;
    size_t nonzero;   /* sample frames pushed whose left side is not 0 */
    unsigned frames;  /* frame hook calls */
    size_t written;   /* pixels of the last frame handed that the core wrote */
    size_t white;     /* and those that are a CGB's white, $7FFF */
    uint32_t rumble;  /* the last share reported */
    unsigned rumbles; /* rumble hook calls */
} host_state;

static size_t queued(void *user)
{
    return ((host_state *)user)->queued;
}

static void push(void *user, const int16_t *samples, size_t frames)
{
    host_state *h = user;

    size_t i;

    for (i = 0; i < frames; i++)
        h->nonzero += samples[i * 2u] != 0;
    h->pushed += frames;
    if (h->live)
        h->queued += frames;
    h->last_left = samples[(frames - 1u) * 2u];
}

static void on_frame(void *user, const gb_pixel *pixels)
{
    host_state *h = user;
    size_t i;

    h->written = h->white = 0;
    for (i = 0; i < (size_t)GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT; i++) {
        h->written += pixels[i] != GBF_PIXEL_UNWRITTEN;
        h->white += pixels[i] == 0x7FFFu;
    }
    h->frames++;
}

static void on_rumble(void *user, uint32_t share)
{
    host_state *h = user;

    h->rumble = share;
    h->rumbles++;
}

typedef struct fixture {
    gbf_loop *loop;
    void *core;
    void *rewind;
    uint8_t *rom;
    host_state host;
} fixture;

#define REWIND_SIZE (8ul * 1024ul * 1024ul)

static int fixture_new_model(fixture *f, int rewind, gb_model model);

static int fixture_new(fixture *f, int rewind)
{
    return fixture_new_model(f, rewind, (gb_model)0);
}

static int fixture_new_model(fixture *f, int rewind, gb_model model)
{
    gbf_host host;

    memset(f, 0, sizeof *f);
    f->loop = malloc(sizeof *f->loop);
    f->core = malloc(gb_core_size());
    f->rom = malloc(ROM_SIZE);
    if (rewind)
        f->rewind = malloc(REWIND_SIZE);
    if (f->loop == NULL || f->core == NULL || f->rom == NULL
        || (rewind && f->rewind == NULL))
        return 0;
    memset(f->rom, 0x76, ROM_SIZE); /* HALT */
    memset(f->rom + 0x0104, 0x00, 0x4C);
    f->rom[0x0147] = 0x1C; /* MBC5 + rumble */
    memcpy(f->rom + 0x0100, tone_code, sizeof tone_code);

    memset(&host, 0, sizeof host);
    host.user = &f->host;
    host.audio_queued = queued;
    host.audio_push = push;
    host.frame = on_frame;
    host.rumble = on_rumble;
    host.model = model;
    if (gbf_loop_init(f->loop, f->core, &host, f->rewind, REWIND_SIZE, 600)
        != 0)
        return 0;
    return gbf_loop_load(f->loop, f->rom, ROM_SIZE, NULL, 0) == GB_OK;
}

static void fixture_free(fixture *f)
{
    free(f->loop);
    free(f->core);
    free(f->rewind);
    free(f->rom);
}

/* 70,224 clocks at 48,000 Hz: 803.6 samples a frame. */
static size_t samples_for(uint64_t clocks)
{
    return (size_t)(clocks * GBF_AUDIO_RATE / GB_AUDIO_CLOCK_RATE);
}

static void test_pacing_fills_the_queue_to_its_target(gbt_ctx *t)
{
    fixture f;
    unsigned run;

    if (!GBT_CHECK(t, fixture_new(&f, 0))) {
        fixture_free(&f);
        return;
    }
    /* A full queue runs nothing. */
    f.host.queued = GBF_AUDIO_TARGET;
    GBT_CHECK(t, gbf_loop_pace(f.loop, 10) == 0u);
    /* An empty one runs whole frames, at most max_frames. */
    f.host.queued = 0;
    GBT_CHECK(t, gbf_loop_pace(f.loop, 5) == 5u);
    GBT_CHECK(t, f.host.frames >= 4u);
    /* A queue that holds what was pushed stops near the target. */
    f.host.queued = 0;
    f.host.pushed = 0;
    run = 0;
    while (f.host.queued < GBF_AUDIO_TARGET && run < 10u) {
        run += gbf_loop_frame(f.loop) > 0u;
        f.host.queued = f.host.pushed;
    }
    GBT_CHECK(t, run == 3u); /* 3 x 803.6 > 2,048 > 2 x 803.6 */
    GBT_CHECK(t, gbf_loop_pace(f.loop, 10) == 0u);
    fixture_free(&f);
}

static void test_each_frame_hands_over_its_samples(gbt_ctx *t)
{
    fixture f;
    uint64_t start;
    unsigned i;

    if (!GBT_CHECK(t, fixture_new(&f, 0))) {
        fixture_free(&f);
        return;
    }
    gbf_loop_set_joypad(f.loop, GB_BUTTON_A);
    (void)gbf_loop_frame(f.loop);
    start = gbf_loop_timeline(f.loop);
    f.host.pushed = 0;
    for (i = 0; i < 60u; i++)
        (void)gbf_loop_frame(f.loop);
    {
        size_t want =
            samples_for(gbf_loop_timeline(f.loop)) - samples_for(start);
        GBT_CHECK(t, f.host.pushed + 1u >= want && f.host.pushed <= want + 1u);
    }
    /* The tone is on: the output moves. */
    GBT_CHECK(t, f.host.last_left != 0);
    fixture_free(&f);
}

static void test_nothing_past_the_cap_is_queued(gbt_ctx *t)
{
    fixture f;

    if (!GBT_CHECK(t, fixture_new(&f, 0))) {
        fixture_free(&f);
        return;
    }
    f.host.queued = GBF_AUDIO_CAP - 100u;
    (void)gbf_loop_frame(f.loop);
    GBT_CHECK(t, f.host.pushed == 100u);
    f.host.pushed = 0;
    f.host.queued = GBF_AUDIO_CAP;
    (void)gbf_loop_frame(f.loop);
    GBT_CHECK(t, f.host.pushed == 0u);
    fixture_free(&f);
}

/* The target and the cap are settings of the file (D19). */
static void test_the_queue_numbers_are_settings(gbt_ctx *t)
{
    fixture f;

    if (!GBT_CHECK(t, fixture_new(&f, 0))) {
        fixture_free(&f);
        return;
    }
    gbf_loop_set_audio_queue(f.loop, 4000u, 7000u);
    f.host.queued = GBF_AUDIO_TARGET; /* the default target, now short */
    GBT_CHECK(t, gbf_loop_pace(f.loop, 1) == 1u);
    f.host.queued = 4000u;
    GBT_CHECK(t, gbf_loop_pace(f.loop, 1) == 0u);
    f.host.pushed = 0;
    f.host.queued = 6900u;
    (void)gbf_loop_frame(f.loop);
    GBT_CHECK(t, f.host.pushed == 100u);
    /* A cap that leaves less than GBF_AUDIO_CHUNK above the target is
     * raised to that much: past the cap samples are dropped, so with no
     * room for a frame's samples the queue would never reach the target
     * and the loop would run unthrottled. */
    gbf_loop_set_audio_queue(f.loop, 3000u, 10u);
    f.host.pushed = 0;
    f.host.queued = 3000u + GBF_AUDIO_CHUNK - 100u;
    (void)gbf_loop_frame(f.loop);
    GBT_CHECK(t, f.host.pushed == 100u);
    fixture_free(&f);
}

/* A device that plays 48 sample frames a millisecond, and the SDL
 * layer's pass: pace at most 8 frames, then wait a millisecond. Over a
 * second about 59.7 frames run (70,224 clocks a frame at 4 MiHz), however
 * close the cap is set to the target. */
static unsigned frames_in_a_second(fixture *f)
{
    unsigned ms, frames = 0;

    f->host.live = 1;
    for (ms = 0; ms < 1000u; ms++) {
        size_t played = f->host.queued < 48u ? f->host.queued : 48u;

        f->host.queued -= played;
        frames += gbf_loop_pace(f->loop, 8);
    }
    return frames;
}

static void test_the_device_sets_the_pace(gbt_ctx *t)
{
    /* The default, and the cap at or under the target that review B1
     * found running the core unthrottled. */
    static const size_t caps[] = {GBF_AUDIO_CAP, 2048u, 0u};
    unsigned k;

    for (k = 0; k < 3u; k++) {
        fixture f;
        unsigned frames, fill;

        if (!GBT_CHECK(t, fixture_new(&f, 0))) {
            fixture_free(&f);
            return;
        }
        gbf_loop_set_audio_queue(f.loop, GBF_AUDIO_TARGET, caps[k]);
        /* Fill the queue to its target, with nothing played yet. */
        f.host.live = 1;
        for (fill = 0; fill < 10u && gbf_loop_pace(f.loop, 8) != 0u; fill++)
            ;
        frames = frames_in_a_second(&f);
        GBT_CHECK(t, frames >= 58u && frames <= 62u);
        fixture_free(&f);
    }
}

/* Over whole eighth-second blocks, fast forward keeps 1/speed of the
 * samples, or a half uncapped, and uncapped runs whatever the queue. */
static void test_fast_forward_thins_the_audio(gbt_ctx *t)
{
    static const uint8_t speeds[] = {2, 4, GBF_FAST_UNCAPPED};
    static const unsigned divisors[] = {2, 4, 2};
    unsigned k;

    for (k = 0; k < 3u; k++) {
        fixture f;
        size_t made = 0;
        uint64_t start;

        if (!GBT_CHECK(t, fixture_new(&f, 0))) {
            fixture_free(&f);
            return;
        }
        gbf_loop_set_fast_forward(f.loop, speeds[k]);
        start = gbf_loop_timeline(f.loop);
        /* About 16 blocks of 6,000 samples. */
        while (made < 16u * GBF_AUDIO_BLOCK) {
            (void)gbf_loop_frame(f.loop);
            made = samples_for(gbf_loop_timeline(f.loop)) - samples_for(start);
        }
        GBT_CHECK(t, f.host.pushed * divisors[k] <= made + GBF_AUDIO_BLOCK);
        GBT_CHECK(t, f.host.pushed * divisors[k] + GBF_AUDIO_BLOCK >= made);
        if (speeds[k] == GBF_FAST_UNCAPPED) {
            f.host.queued = GBF_AUDIO_CAP;
            GBT_CHECK(t, gbf_loop_pace(f.loop, 7) == 7u);
        }
        fixture_free(&f);
    }
}

static void test_rewind_restores_the_state_of_n_frames_back(gbt_ctx *t)
{
    fixture f;
    uint64_t clock_at[12];
    unsigned i;

    if (!GBT_CHECK(t, fixture_new(&f, 1))) {
        fixture_free(&f);
        return;
    }
    for (i = 1; i <= 10u; i++) {
        (void)gbf_loop_frame(f.loop);
        clock_at[i] = gb_clock_count(gbf_loop_core(f.loop));
    }
    GBT_CHECK(t, gbf_loop_rewind(f.loop, 3) == 3u);
    GBT_CHECK(t, gb_clock_count(gbf_loop_core(f.loop)) == clock_at[7]);
    /* Running on from there goes through the same frames. */
    (void)gbf_loop_frame(f.loop);
    GBT_CHECK(t, gb_clock_count(gbf_loop_core(f.loop)) == clock_at[8]);
    /* Going back further than the buffer goes to its oldest frame: it
     * holds frames 1 to 6 and 8. */
    GBT_CHECK(t, gbf_loop_rewind(f.loop, 100) == 6u);
    GBT_CHECK(t, gb_clock_count(gbf_loop_core(f.loop)) == clock_at[1]);
    GBT_CHECK(t, gbf_loop_rewind(f.loop, 1) == 0u);
    fixture_free(&f);
}

/* The output module's timeline only moves forward: after a rewind it
 * carries on from where it was, at the same pace, and the module is fed
 * the mixer values the core holds again, here those from before the
 * tone. */
static void test_rewind_keeps_the_audio_timeline_going(gbt_ctx *t)
{
    fixture f;
    uint8_t before_tone[GB_AUDIO_WHAT_COUNT];
    uint64_t before;
    unsigned i;

    if (!GBT_CHECK(t, fixture_new(&f, 1))) {
        fixture_free(&f);
        return;
    }
    for (i = 0; i < 3u; i++)
        (void)gbf_loop_frame(f.loop);
    memcpy(before_tone, f.loop->reported, sizeof before_tone);
    gbf_loop_set_joypad(f.loop, GB_BUTTON_A);
    for (i = 0; i < 10u; i++)
        (void)gbf_loop_frame(f.loop);
    GBT_CHECK(t, f.loop->reported[GB_AUDIO_NR51] == 0xFFu);
    GBT_CHECK(t, before_tone[GB_AUDIO_NR51] != 0xFFu);
    before = gbf_loop_timeline(f.loop);
    GBT_CHECK(t, gbf_loop_rewind(f.loop, 10) == 10u);
    GBT_CHECK(t, gbf_loop_timeline(f.loop) == before);
    GBT_CHECK(t, gb_clock_count(gbf_loop_core(f.loop)) < before);
    GBT_CHECK(t,
              memcmp(f.loop->reported, before_tone, sizeof before_tone) == 0);
    GBT_CHECK(t, memcmp(f.loop->fed, before_tone, sizeof before_tone) == 0);
    f.host.pushed = 0;
    (void)gbf_loop_frame(f.loop);
    GBT_CHECK(t, f.host.pushed + 2u >= 803u && f.host.pushed <= 805u);
    GBT_CHECK(t, gbf_loop_timeline(f.loop) > before);
    fixture_free(&f);
}

/* Rewinding as the player does, as SameBoy's loop: the present again,
 * then one frame further back per call; empty, it stops. */
static void test_rewinding_while_paced(gbt_ctx *t)
{
    fixture f;
    uint64_t clock_at[8];
    unsigned i;

    if (!GBT_CHECK(t, fixture_new(&f, 1))) {
        fixture_free(&f);
        return;
    }
    for (i = 1; i <= 6u; i++) {
        (void)gbf_loop_frame(f.loop);
        clock_at[i] = gb_clock_count(gbf_loop_core(f.loop));
    }
    gbf_loop_set_rewinding(f.loop, 1);
    GBT_CHECK(t, gbf_loop_pace(f.loop, 4) == 1u);
    GBT_CHECK(t, gb_clock_count(gbf_loop_core(f.loop)) == clock_at[6]);
    GBT_CHECK(t, gbf_loop_pace(f.loop, 4) == 1u);
    GBT_CHECK(t, gb_clock_count(gbf_loop_core(f.loop)) == clock_at[5]);
    GBT_CHECK(t, gbf_loop_pace(f.loop, 4) == 1u);
    GBT_CHECK(t, gb_clock_count(gbf_loop_core(f.loop)) == clock_at[4]);
    for (i = 0; i < 10u; i++)
        (void)gbf_loop_pace(f.loop, 4);
    GBT_CHECK(t, gbf_loop_pace(f.loop, 4) == 0u);
    gbf_loop_set_rewinding(f.loop, 0);
    gbf_loop_set_paused(f.loop, GBF_PAUSE_USER, 1);
    GBT_CHECK(t, gbf_loop_pace(f.loop, 4) == 0u);
    fixture_free(&f);
}

/* The loop stays paused while any reason holds it: the player's pause,
 * the menu or the open dialog, each set and cleared on its own, so
 * closing one never runs a game another still holds (the open dialog
 * pauses as SameBoy's modal one stops its loop). */
static void test_each_pause_reason_holds_the_loop(gbt_ctx *t)
{
    fixture f;

    if (!GBT_CHECK(t, fixture_new(&f, 0))) {
        fixture_free(&f);
        return;
    }
    GBT_CHECK(t, gbf_loop_pace(f.loop, 1) == 1u);
    gbf_loop_set_paused(f.loop, GBF_PAUSE_DIALOG, 1);
    GBT_CHECK(t, gbf_loop_pace(f.loop, 1) == 0u);
    gbf_loop_set_paused(f.loop, GBF_PAUSE_USER, 1);
    gbf_loop_set_paused(f.loop, GBF_PAUSE_USER, 0);
    GBT_CHECK(t, gbf_loop_pace(f.loop, 1) == 0u);
    gbf_loop_set_paused(f.loop, GBF_PAUSE_MENU, 1);
    gbf_loop_set_paused(f.loop, GBF_PAUSE_DIALOG, 0);
    GBT_CHECK(t, gbf_loop_pace(f.loop, 1) == 0u);
    gbf_loop_set_paused(f.loop, GBF_PAUSE_MENU, 0);
    GBT_CHECK(t, gbf_loop_pace(f.loop, 1) == 1u);
    fixture_free(&f);
}

/* A reset, and so a load, lifts the player's pause, as SameBoy's Mod+R
 * does (SDL/main.c:569-573), but not the menu's or the dialog's: the
 * game starts again at once, or as soon as they close. */
static void test_reset_lifts_the_players_pause(gbt_ctx *t)
{
    fixture f;

    if (!GBT_CHECK(t, fixture_new(&f, 0))) {
        fixture_free(&f);
        return;
    }
    gbf_loop_set_paused(f.loop, GBF_PAUSE_USER, 1);
    GBT_CHECK(t, gbf_loop_paused(f.loop, GBF_PAUSE_USER));
    GBT_CHECK(t, gbf_loop_pace(f.loop, 1) == 0u);
    gbf_loop_reset(f.loop);
    GBT_CHECK(t, !gbf_loop_paused(f.loop, GBF_PAUSE_USER));
    GBT_CHECK(t, gbf_loop_pace(f.loop, 1) == 1u);
    gbf_loop_set_paused(f.loop, GBF_PAUSE_USER, 1);
    gbf_loop_set_paused(f.loop, GBF_PAUSE_MENU, 1);
    gbf_loop_reset(f.loop);
    GBT_CHECK(t, gbf_loop_pace(f.loop, 1) == 0u);
    gbf_loop_set_paused(f.loop, GBF_PAUSE_MENU, 0);
    GBT_CHECK(t, gbf_loop_pace(f.loop, 1) == 1u);
    gbf_loop_set_paused(f.loop, GBF_PAUSE_DIALOG, 1);
    gbf_loop_reset(f.loop);
    GBT_CHECK(t, gbf_loop_paused(f.loop, GBF_PAUSE_DIALOG));
    GBT_CHECK(t, gbf_loop_pace(f.loop, 1) == 0u);
    gbf_loop_set_paused(f.loop, GBF_PAUSE_DIALOG, 0);
    /* Loading a ROM resets, so it lifts the player's pause too. */
    gbf_loop_set_paused(f.loop, GBF_PAUSE_USER, 1);
    GBT_CHECK(t, gbf_loop_load(f.loop, f.rom, ROM_SIZE, NULL, 0) == GB_OK);
    GBT_CHECK(t, !gbf_loop_paused(f.loop, GBF_PAUSE_USER));
    GBT_CHECK(t, gbf_loop_pace(f.loop, 1) == 1u);
    fixture_free(&f);
}

/* The motor: off until A is pressed, then on for good. The frame it
 * starts in reports a share, the next ones all of it; a rewind to before
 * it brings the line back off. */
static void test_rumble_reports_each_frames_share(gbt_ctx *t)
{
    fixture f;
    unsigned i;

    if (!GBT_CHECK(t, fixture_new(&f, 1))) {
        fixture_free(&f);
        return;
    }
    for (i = 0; i < 3u; i++)
        (void)gbf_loop_frame(f.loop);
    /* No motor yet: nothing reported, as SameBoy for a cartridge with no
     * motor. */
    GBT_CHECK(t, f.host.rumbles == 0u);
    gbf_loop_set_joypad(f.loop, GB_BUTTON_A);
    (void)gbf_loop_frame(f.loop);
    GBT_CHECK(t, f.host.rumble > 0u && f.host.rumble < GBF_RUMBLE_FULL);
    (void)gbf_loop_frame(f.loop);
    GBT_CHECK(t, f.host.rumble == GBF_RUMBLE_FULL);
    GBT_CHECK(t, gbf_loop_rewind(f.loop, 2) == 2u);
    gbf_loop_set_joypad(f.loop, 0);
    (void)gbf_loop_frame(f.loop);
    GBT_CHECK(t, f.host.rumble == 0u);
    /* A reset turns the motor off. */
    gbf_loop_set_joypad(f.loop, GB_BUTTON_A);
    (void)gbf_loop_frame(f.loop);
    (void)gbf_loop_frame(f.loop);
    GBT_CHECK(t, f.host.rumble == GBF_RUMBLE_FULL);
    gbf_loop_set_joypad(f.loop, 0);
    gbf_loop_reset(f.loop);
    (void)gbf_loop_frame(f.loop);
    GBT_CHECK(t, f.host.rumble == 0u);
    fixture_free(&f);
}

/* A load the core refuses leaves the loop as it was: the previous ROM
 * runs on, with its frames and its clock. */
static void test_a_failed_load_leaves_the_loop_as_it_was(gbt_ctx *t)
{
    fixture f;
    uint8_t *bad;
    uint8_t boot[GB_DMG_BOOT_ROM_SIZE + 1u];
    uint64_t clock;
    unsigned frames;

    if (!GBT_CHECK(t, fixture_new(&f, 1))) {
        fixture_free(&f);
        return;
    }
    bad = malloc(ROM_SIZE);
    if (!GBT_CHECK(t, bad != NULL)) {
        fixture_free(&f);
        return;
    }
    memcpy(bad, f.rom, ROM_SIZE);
    bad[0x0147] = 0xFC; /* Pocket Camera: not supported */
    memset(boot, 0, sizeof boot);
    (void)gbf_loop_frame(f.loop);
    (void)gbf_loop_frame(f.loop);

    GBT_CHECK(t, gbf_loop_load(f.loop, bad, ROM_SIZE, NULL, 0) != GB_OK);
    GBT_CHECK(t, gbf_loop_load(f.loop, f.rom, ROM_SIZE, boot, sizeof boot)
                     != GB_OK);
    clock = gb_clock_count(gbf_loop_core(f.loop));
    frames = f.host.frames;
    (void)gbf_loop_frame(f.loop);
    (void)gbf_loop_frame(f.loop);
    GBT_CHECK(t, f.host.frames == frames + 2u);
    GBT_CHECK(t, gb_clock_count(gbf_loop_core(f.loop)) > clock);
    GBT_CHECK(t, gbf_loop_rewind(f.loop, 1) == 1u);
    free(bad);
    fixture_free(&f);
}

/* The user's reset takes the boot ROM it is given, or none: execution
 * starts at $0000 with one and at $0100 without (gb.h, gb_reset()), so a
 * boot ROM turned off or on in the settings is seen by the next reset,
 * as SameBoy's reset loads its boot ROM anew (Core/gb.c, GB_reset(),
 * request_boot_rom()). A boot ROM of another size resets nothing. */
static void test_a_reset_takes_the_boot_rom_given(gbt_ctx *t)
{
    fixture f;
    uint8_t boot[GB_DMG_BOOT_ROM_SIZE + 1u];
    gb_cpu_regs regs;
    uint64_t clock;

    if (!GBT_CHECK(t, fixture_new(&f, 1))) {
        fixture_free(&f);
        return;
    }
    memset(boot, 0, sizeof boot);
    (void)gbf_loop_frame(f.loop);
    GBT_CHECK(t,
              gbf_loop_reset_boot(f.loop, boot, GB_DMG_BOOT_ROM_SIZE) == GB_OK);
    gb_get_cpu_regs(gbf_loop_core(f.loop), &regs);
    GBT_CHECK(t, regs.pc == 0x0000u);
    GBT_CHECK(t, gb_clock_count(gbf_loop_core(f.loop)) == 0u);
    /* gbf_loop_reset() alone keeps it. */
    (void)gbf_loop_frame(f.loop);
    gbf_loop_reset(f.loop);
    gb_get_cpu_regs(gbf_loop_core(f.loop), &regs);
    GBT_CHECK(t, regs.pc == 0x0000u);

    (void)gbf_loop_frame(f.loop);
    GBT_CHECK(t, gbf_loop_reset_boot(f.loop, NULL, 0) == GB_OK);
    gb_get_cpu_regs(gbf_loop_core(f.loop), &regs);
    GBT_CHECK(t, regs.pc == 0x0100u);

    (void)gbf_loop_frame(f.loop);
    clock = gb_clock_count(gbf_loop_core(f.loop));
    GBT_CHECK(t,
              gbf_loop_reset_boot(f.loop, boot, sizeof boot) == GB_ERR_BAD_ROM);
    GBT_CHECK(t, gb_clock_count(gbf_loop_core(f.loop)) == clock);
    gbf_loop_reset(f.loop);
    gb_get_cpu_regs(gbf_loop_core(f.loop), &regs);
    GBT_CHECK(t, regs.pc == 0x0100u);
    fixture_free(&f);
}

/* A CGB's boot ROM is 2,304 bytes and every other model's 256 (gb.h,
 * gb_load_boot_rom()): a load takes the size of the model it is about to
 * set up, not of the one that runs, and a reset the size of the one that
 * runs (docs/research/phase-15.md, the addendum of D16, P1). Another size
 * leaves the loop as it was. */
static void test_a_boot_rom_is_of_the_models_size(gbt_ctx *t)
{
    static const uint8_t boot[GB_CGB_BOOT_ROM_SIZE] = {0};
    fixture f;
    gb_cpu_regs regs;

    if (!GBT_CHECK(t, fixture_new(&f, 1))) {
        fixture_free(&f);
        return;
    }
    GBT_CHECK(t, !gbf_loop_cgb(f.loop));
    GBT_CHECK(t, gbf_loop_set_model(f.loop, GB_MODEL_CGB_E) == 0);
    /* The CGB-E waits for the load: the DMG-B still resets with its own. */
    GBT_CHECK(t, gbf_loop_reset_boot(f.loop, boot, GB_CGB_BOOT_ROM_SIZE)
                     == GB_ERR_BAD_ROM);
    GBT_CHECK(t,
              gbf_loop_reset_boot(f.loop, boot, GB_DMG_BOOT_ROM_SIZE) == GB_OK);
    GBT_CHECK(t,
              gbf_loop_load(f.loop, f.rom, ROM_SIZE, boot, GB_DMG_BOOT_ROM_SIZE)
                  == GB_ERR_BAD_ROM);
    GBT_CHECK(t, gbf_loop_model(f.loop) == GB_MODEL_DMG_B);
    GBT_CHECK(t, !gbf_loop_cgb(f.loop));

    GBT_CHECK(t,
              gbf_loop_load(f.loop, f.rom, ROM_SIZE, boot, GB_CGB_BOOT_ROM_SIZE)
                  == GB_OK);
    GBT_CHECK(t, gbf_loop_model(f.loop) == GB_MODEL_CGB_E);
    GBT_CHECK(t, gbf_loop_cgb(f.loop));
    gb_get_cpu_regs(gbf_loop_core(f.loop), &regs);
    GBT_CHECK(t, regs.pc == 0x0000u);

    GBT_CHECK(t, gbf_loop_set_model(f.loop, GB_MODEL_MGB) == 0);
    GBT_CHECK(t, gbf_loop_reset_boot(f.loop, boot, GB_DMG_BOOT_ROM_SIZE)
                     == GB_ERR_BAD_ROM);
    GBT_CHECK(t,
              gbf_loop_reset_boot(f.loop, boot, GB_CGB_BOOT_ROM_SIZE) == GB_OK);
    GBT_CHECK(t,
              gbf_loop_load(f.loop, f.rom, ROM_SIZE, boot, GB_CGB_BOOT_ROM_SIZE)
                  == GB_ERR_BAD_ROM);
    GBT_CHECK(t, gbf_loop_model(f.loop) == GB_MODEL_CGB_E);
    GBT_CHECK(t,
              gbf_loop_load(f.loop, f.rom, ROM_SIZE, boot, GB_DMG_BOOT_ROM_SIZE)
                  == GB_OK);
    GBT_CHECK(t, gbf_loop_model(f.loop) == GB_MODEL_MGB);
    fixture_free(&f);
}

/* Another ROM empties the rewind buffer: its states hold the previous
 * ROM. */
static void test_loading_a_rom_empties_the_rewind_buffer(gbt_ctx *t)
{
    fixture f;
    unsigned i;

    if (!GBT_CHECK(t, fixture_new(&f, 1))) {
        fixture_free(&f);
        return;
    }
    for (i = 0; i < 5u; i++)
        (void)gbf_loop_frame(f.loop);
    GBT_CHECK(t, gbf_loop_load(f.loop, f.rom, ROM_SIZE, NULL, 0) == GB_OK);
    GBT_CHECK(t, gbf_loop_rewind(f.loop, 1) == 0u);
    GBT_CHECK(t, gb_clock_count(gbf_loop_core(f.loop)) < GB_CLOCKS_PER_FRAME);
    fixture_free(&f);
}

/* A reset takes the core's mixer values back to 0, then to those its
 * state reports: the output module follows, so no tone is left behind
 * (gb.h, gb_callbacks.audio). */
static void test_a_reset_takes_the_module_with_it(gbt_ctx *t)
{
    fixture f;
    unsigned i;

    if (!GBT_CHECK(t, fixture_new(&f, 0))) {
        fixture_free(&f);
        return;
    }
    gbf_loop_set_joypad(f.loop, GB_BUTTON_A);
    /* The duty cycle leaves the level at 0 at some frame ends: run until
     * the module holds a CH2 level the reset must take back to 0. */
    for (i = 0; i < 60u && f.loop->fed[GB_AUDIO_CH2] == 0u; i++)
        (void)gbf_loop_frame(f.loop);
    GBT_CHECK(t, f.loop->fed[GB_AUDIO_CH2] != 0u);
    gbf_loop_set_joypad(f.loop, 0);
    gbf_loop_reset(f.loop);
    GBT_CHECK(t, f.loop->reported[GB_AUDIO_CH2] == 0u);
    GBT_CHECK(t, memcmp(f.loop->fed, f.loop->reported, sizeof f.loop->reported)
                     == 0);
    fixture_free(&f);
}

/* The hidden layers live in gb_core_t, so a restore brings back the mask
 * of its snapshot: the loop sets the current one again (D16). */
static void test_a_restore_keeps_the_hidden_layers(gbt_ctx *t)
{
    fixture f;
    unsigned i;

    if (!GBT_CHECK(t, fixture_new(&f, 1))) {
        fixture_free(&f);
        return;
    }
    for (i = 0; i < 3u; i++)
        (void)gbf_loop_frame(f.loop);
    gbf_loop_set_hidden_layers(f.loop, GB_LAYER_BG | GB_LAYER_OBJ);
    GBT_CHECK(t, gbf_loop_rewind(f.loop, 2) == 2u);
    GBT_CHECK(t, gbf_loop_core(f.loop)->layer_bg_mask[0] == 0x00u);
    GBT_CHECK(t, gbf_loop_core(f.loop)->layer_bg_mask[1] == 0xFFu);
    GBT_CHECK(t, gbf_loop_core(f.loop)->layer_obj_mask == 0xFCu);
    fixture_free(&f);
}

/* Rewinding with fast forward: two frames back per call after the
 * first, as SameBoy's three pops (SDL/main.c:1279-1285). */
static void test_rewinding_with_fast_forward(gbt_ctx *t)
{
    fixture f;
    uint64_t clock_at[10];
    unsigned i;

    if (!GBT_CHECK(t, fixture_new(&f, 1))) {
        fixture_free(&f);
        return;
    }
    for (i = 1; i <= 8u; i++) {
        (void)gbf_loop_frame(f.loop);
        clock_at[i] = gb_clock_count(gbf_loop_core(f.loop));
    }
    gbf_loop_set_fast_forward(f.loop, 2);
    gbf_loop_set_rewinding(f.loop, 1);
    GBT_CHECK(t, gbf_loop_pace(f.loop, 4) == 1u);
    GBT_CHECK(t, gb_clock_count(gbf_loop_core(f.loop)) == clock_at[7]);
    GBT_CHECK(t, gbf_loop_pace(f.loop, 4) == 1u);
    GBT_CHECK(t, gb_clock_count(gbf_loop_core(f.loop)) == clock_at[5]);
    fixture_free(&f);
}

/* The last complete frame and the one before it, for the picture. */
static void test_pictures_follow_the_frames(gbt_ctx *t)
{
    fixture f;
    const gb_pixel *first;

    if (!GBT_CHECK(t, fixture_new(&f, 0))) {
        fixture_free(&f);
        return;
    }
    GBT_CHECK(t, gbf_loop_picture(f.loop) == NULL);
    (void)gbf_loop_frame(f.loop);
    first = gbf_loop_picture(f.loop);
    GBT_CHECK(t, first != NULL);
    GBT_CHECK(t, gbf_loop_previous_picture(f.loop) == NULL);
    (void)gbf_loop_frame(f.loop);
    GBT_CHECK(t, gbf_loop_previous_picture(f.loop) == first);
    GBT_CHECK(t, gbf_loop_picture(f.loop) != first);
    fixture_free(&f);
}

/* A CGB whose LCD goes off and on in VBlank repeats its picture
 * (gb_frame_repeated()): the loop goes on showing the last one, and the
 * one before it stays the one it blends with, for one frame. The hook gets
 * the core's own frame, blank, whatever the loop shows: a digest of the
 * frames does not depend on a picture no state holds. */
static void test_a_repeated_frame_keeps_the_picture(gbt_ctx *t)
{
    const gb_pixel *shown, *before;
    unsigned frames;
    fixture f;

    if (!GBT_CHECK(t, fixture_new_model(&f, 0, GB_MODEL_CGB_E))) {
        fixture_free(&f);
        return;
    }
    (void)gbf_loop_frame(f.loop);
    /* Every background pixel colour 3, black, so that blank is told. */
    gb_bus_write(f.loop->gb, 0xFF47u, 0xFFu);
    (void)gbf_loop_frame(f.loop);
    GBT_CHECK(t, f.host.white < (size_t)GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT);
    shown = gbf_loop_picture(f.loop);
    before = gbf_loop_previous_picture(f.loop);
    frames = f.host.frames;
    gb_bus_write(f.loop->gb, 0xFF40u, 0x11u);
    gb_bus_write(f.loop->gb, 0xFF40u, 0x91u);
    (void)gbf_loop_frame(f.loop);
    GBT_CHECK(t, f.host.frames == frames + 1u);
    GBT_CHECK(t, f.host.white == (size_t)GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT);
    GBT_CHECK(t, gbf_loop_picture(f.loop) == shown);
    GBT_CHECK(t, gbf_loop_previous_picture(f.loop) == before);
    (void)gbf_loop_frame(f.loop);
    GBT_CHECK(t, gbf_loop_picture(f.loop) != shown);
    GBT_CHECK(t, gbf_loop_previous_picture(f.loop) == shown);
    fixture_free(&f);
}

/* A state from a file (docs/research/phase-11.md, D6, D19): the core's
 * own state, loaded with gb_load_state(), brings back its clock, and the
 * loop takes the mixer values and the motor line from the core by
 * inspection, feeds the module what differs on its own timeline, which
 * keeps moving forward, as after a rewind. Here the state is from before
 * the tone, loaded while it plays. */
static void test_a_state_load_takes_the_cores_values(gbt_ctx *t)
{
    fixture f;
    uint8_t before_tone[GB_AUDIO_WHAT_COUNT];
    uint8_t *state;
    size_t size;
    uint64_t saved_at, before;
    unsigned i;

    if (!GBT_CHECK(t, fixture_new(&f, 1))) {
        fixture_free(&f);
        return;
    }
    for (i = 0; i < 3u; i++)
        (void)gbf_loop_frame(f.loop);
    memcpy(before_tone, f.loop->reported, sizeof before_tone);
    size = gb_state_size(gbf_loop_core(f.loop));
    state = malloc(size);
    if (!GBT_CHECK(t, state != NULL)) {
        fixture_free(&f);
        return;
    }
    GBT_CHECK(t, gb_save_state(gbf_loop_core(f.loop), state, size) == GB_OK);
    saved_at = gb_clock_count(gbf_loop_core(f.loop));
    gbf_loop_set_joypad(f.loop, GB_BUTTON_A);
    for (i = 0; i < 10u; i++)
        (void)gbf_loop_frame(f.loop);
    GBT_CHECK(t, f.host.rumble == GBF_RUMBLE_FULL);
    before = gbf_loop_timeline(f.loop);
    GBT_CHECK(t, gbf_loop_load_state(f.loop, state, size, NULL, 0u) == GB_OK);
    GBT_CHECK(t, gb_clock_count(gbf_loop_core(f.loop)) == saved_at);
    GBT_CHECK(t, gbf_loop_timeline(f.loop) == before);
    GBT_CHECK(t,
              memcmp(f.loop->reported, before_tone, sizeof before_tone) == 0);
    GBT_CHECK(t, memcmp(f.loop->fed, before_tone, sizeof before_tone) == 0);
    /* The buttons came back with the state (D12): none held, no tone. */
    f.host.pushed = 0;
    (void)gbf_loop_frame(f.loop);
    GBT_CHECK(t, f.host.rumble == 0u);
    GBT_CHECK(t, f.host.pushed + 2u >= 803u && f.host.pushed <= 805u);
    GBT_CHECK(t, gbf_loop_timeline(f.loop) > before);
    free(state);
    fixture_free(&f);
}

/* The other way, into a second loop that has run less than the state:
 * its clock jumps ahead, its timeline still moves on from where it was,
 * the module gets the tone's values and the motor's share is reported at
 * once, though this loop never saw the motor run. */
static void test_a_state_load_into_another_loop(gbt_ctx *t)
{
    fixture f, g;
    uint8_t *state;
    size_t size;
    uint64_t before;
    unsigned i;
    /* Both made before the check, so both can be freed. */
    int made_f = fixture_new(&f, 1), made_g = fixture_new(&g, 0);

    if (!GBT_CHECK(t, made_f && made_g)) {
        fixture_free(&f);
        fixture_free(&g);
        return;
    }
    gbf_loop_set_joypad(f.loop, GB_BUTTON_A);
    for (i = 0; i < 20u; i++)
        (void)gbf_loop_frame(f.loop);
    size = gb_state_size(gbf_loop_core(f.loop));
    state = malloc(size);
    if (!GBT_CHECK(t, state != NULL)) {
        fixture_free(&f);
        fixture_free(&g);
        return;
    }
    GBT_CHECK(t, gb_save_state(gbf_loop_core(f.loop), state, size) == GB_OK);
    (void)gbf_loop_frame(g.loop);
    before = gbf_loop_timeline(g.loop);
    GBT_CHECK(t, gbf_loop_load_state(g.loop, state, size, NULL, 0u) == GB_OK);
    GBT_CHECK(t, gb_clock_count(gbf_loop_core(g.loop))
                     == gb_clock_count(gbf_loop_core(f.loop)));
    GBT_CHECK(t, gbf_loop_timeline(g.loop) == before);
    GBT_CHECK(
        t, memcmp(g.loop->reported, f.loop->reported, sizeof f.loop->reported)
               == 0);
    GBT_CHECK(t,
              memcmp(g.loop->fed, f.loop->reported, sizeof g.loop->fed) == 0);
    (void)gbf_loop_frame(g.loop);
    GBT_CHECK(t, g.host.rumble == GBF_RUMBLE_FULL);
    free(state);
    fixture_free(&f);
    fixture_free(&g);
}

/* A state the core refuses leaves the loop as it was. */
static void test_a_refused_state_leaves_the_loop_as_it_was(gbt_ctx *t)
{
    fixture f;
    uint8_t *state;
    size_t size;
    uint64_t clock, timeline;

    if (!GBT_CHECK(t, fixture_new(&f, 1))) {
        fixture_free(&f);
        return;
    }
    (void)gbf_loop_frame(f.loop);
    size = gb_state_size(gbf_loop_core(f.loop));
    state = calloc(size, 1);
    if (!GBT_CHECK(t, state != NULL)) {
        fixture_free(&f);
        return;
    }
    clock = gb_clock_count(gbf_loop_core(f.loop));
    timeline = gbf_loop_timeline(f.loop);
    GBT_CHECK(t, gbf_loop_load_state(f.loop, state, size, NULL, 0u)
                     == GB_ERR_BAD_STATE);
    GBT_CHECK(t, gb_clock_count(gbf_loop_core(f.loop)) == clock);
    GBT_CHECK(t, gbf_loop_timeline(f.loop) == timeline);
    free(state);
    fixture_free(&f);
}

/* The model set is the model of the next load, and of no frame before it
 * (docs/research/phase-12.md, D23): the core holds its model from
 * gb_init() on (D7), so the game that runs keeps its own through frames
 * and a reset, and the load sets the core up again. The load lends the
 * framebuffer, the callbacks and the hidden layers to the new core,
 * keeps the audio timeline moving forward and empties the rewind buffer,
 * whose snapshots are the other model's core. */
static void test_the_model_set_starts_with_the_next_load(gbt_ctx *t)
{
    fixture f;
    uint64_t timeline;
    unsigned frames;

    if (!GBT_CHECK(t, fixture_new(&f, 1))) {
        fixture_free(&f);
        return;
    }
    GBT_CHECK(t, gbf_loop_model(f.loop) == GB_MODEL_DMG_B);
    gbf_loop_set_hidden_layers(f.loop, GB_LAYER_OBJ);
    (void)gbf_loop_frame(f.loop);
    GBT_CHECK(t, gbf_loop_set_model(f.loop, GB_MODEL_MGB) == 0);
    (void)gbf_loop_frame(f.loop);
    gbf_loop_reset(f.loop);
    (void)gbf_loop_frame(f.loop);
    GBT_CHECK(t, gbf_loop_model(f.loop) == GB_MODEL_DMG_B);
    GBT_CHECK(t, gbf_loop_core(f.loop)->model == GB_MODEL_DMG_B);

    timeline = gbf_loop_timeline(f.loop);
    frames = f.host.frames;
    GBT_CHECK(t, gbf_loop_load(f.loop, f.rom, ROM_SIZE, NULL, 0) == GB_OK);
    GBT_CHECK(t, gbf_loop_model(f.loop) == GB_MODEL_MGB);
    GBT_CHECK(t, gbf_loop_core(f.loop)->model == GB_MODEL_MGB);
    GBT_CHECK(t, gb_clock_count(gbf_loop_core(f.loop)) == 0u);
    GBT_CHECK(t, gbf_loop_timeline(f.loop) == timeline);
    GBT_CHECK(t, gbf_loop_core(f.loop)->layer_obj_mask == 0xFCu);
    GBT_CHECK(t, gbf_loop_rewind(f.loop, 1) == 0u);
    (void)gbf_loop_frame(f.loop);
    (void)gbf_loop_frame(f.loop);
    GBT_CHECK(t, f.host.frames == frames + 2u);
    GBT_CHECK(t, gbf_loop_timeline(f.loop) > timeline);
    /* The MGB's post-boot A is $FF (SameBoy's GB_MODEL_MGB; phase-12.md,
     * M2), which the ROM's own code has overwritten by now: the model is
     * read where the core keeps it. The next load keeps it. */
    GBT_CHECK(t, gbf_loop_load(f.loop, f.rom, ROM_SIZE, NULL, 0) == GB_OK);
    GBT_CHECK(t, gbf_loop_core(f.loop)->model == GB_MODEL_MGB);
    fixture_free(&f);
}

/* A load the core refuses leaves the model as it was too: the previous
 * ROM runs on as the model it ran, and the model set waits for the next
 * load. A model the player does not offer is not taken. */
static void test_a_failed_load_keeps_the_model(gbt_ctx *t)
{
    fixture f;
    uint8_t *bad;
    uint64_t clock;

    if (!GBT_CHECK(t, fixture_new(&f, 1))) {
        fixture_free(&f);
        return;
    }
    bad = malloc(ROM_SIZE);
    if (!GBT_CHECK(t, bad != NULL)) {
        fixture_free(&f);
        return;
    }
    memcpy(bad, f.rom, ROM_SIZE);
    bad[0x0147] = 0xFC; /* Pocket Camera: not supported */
    (void)gbf_loop_frame(f.loop);
    (void)gbf_loop_frame(f.loop);
    clock = gb_clock_count(gbf_loop_core(f.loop));

    GBT_CHECK(t, gbf_loop_set_model(f.loop, (gb_model)0) == -1);
    GBT_CHECK(t, gbf_loop_set_model(f.loop, (gb_model)99) == -1);
    /* Names of the player's, not models a core is set up as. */
    GBT_CHECK(t, gbf_loop_set_model(f.loop, GBF_MODEL_DMG_A) == -1);
    GBT_CHECK(t, gbf_loop_set_model(f.loop, GBF_MODEL_AGB_0) == -1);
    GBT_CHECK(t, gbf_loop_set_model(f.loop, GB_MODEL_DMG_C) == 0);
    GBT_CHECK(t, gbf_loop_load(f.loop, bad, ROM_SIZE, NULL, 0) != GB_OK);
    GBT_CHECK(t, gbf_loop_model(f.loop) == GB_MODEL_DMG_B);
    GBT_CHECK(t, gbf_loop_core(f.loop)->model == GB_MODEL_DMG_B);
    GBT_CHECK(t, gb_clock_count(gbf_loop_core(f.loop)) == clock);
    (void)gbf_loop_frame(f.loop);
    GBT_CHECK(t, gb_clock_count(gbf_loop_core(f.loop)) > clock);
    GBT_CHECK(t, gbf_loop_rewind(f.loop, 1) == 1u);

    GBT_CHECK(t, gbf_loop_load(f.loop, f.rom, ROM_SIZE, NULL, 0) == GB_OK);
    GBT_CHECK(t, gbf_loop_core(f.loop)->model == GB_MODEL_DMG_C);
    free(bad);
    fixture_free(&f);
}

/* A state saved on one model is refused on another (gb_load_state();
 * docs/research/phase-12.md, D14, D23), and the loop is left as it was:
 * the slot of another model in the player. */
static void test_a_state_of_another_model_is_refused(gbt_ctx *t)
{
    fixture f;
    uint8_t *state;
    size_t size;
    uint64_t clock, timeline;

    if (!GBT_CHECK(t, fixture_new(&f, 1))) {
        fixture_free(&f);
        return;
    }
    (void)gbf_loop_frame(f.loop);
    size = gb_state_size(gbf_loop_core(f.loop));
    state = malloc(size);
    if (!GBT_CHECK(t, state != NULL)) {
        fixture_free(&f);
        return;
    }
    GBT_CHECK(t, gb_save_state(gbf_loop_core(f.loop), state, size) == GB_OK);
    GBT_CHECK(t, gbf_loop_load_state(f.loop, state, size, NULL, 0u) == GB_OK);

    GBT_CHECK(t, gbf_loop_set_model(f.loop, GB_MODEL_DMG_0) == 0);
    GBT_CHECK(t, gbf_loop_load(f.loop, f.rom, ROM_SIZE, NULL, 0) == GB_OK);
    (void)gbf_loop_frame(f.loop);
    (void)gbf_loop_frame(f.loop);
    clock = gb_clock_count(gbf_loop_core(f.loop));
    timeline = gbf_loop_timeline(f.loop);
    GBT_CHECK(t, gbf_loop_load_state(f.loop, state, size, NULL, 0u)
                     == GB_ERR_BAD_STATE);
    GBT_CHECK(t, gbf_loop_core(f.loop)->model == GB_MODEL_DMG_0);
    GBT_CHECK(t, gb_clock_count(gbf_loop_core(f.loop)) == clock);
    GBT_CHECK(t, gbf_loop_timeline(f.loop) == timeline);
    free(state);
    fixture_free(&f);
}

/* The core a change of model leaves is the core a start as that model
 * gives: after a game has run as the DMG-B, the model set and the load,
 * the same frames end in the same save state, byte for byte, as in a
 * loop set up as that model from the first (review of PR #185, S1). So
 * nothing of the other model's core outlives the change. */
static void test_a_changed_model_is_the_model_from_the_start(gbt_ctx *t)
{
    static const gb_model models[] = {GB_MODEL_DMG_0, GB_MODEL_DMG_C,
                                      GB_MODEL_MGB, GB_MODEL_CGB_E,
                                      GB_MODEL_AGB_A};
    unsigned m, i;

    for (m = 0; m < GBT_COUNT(models); m++) {
        fixture hot, cold;
        gbf_host host;
        uint8_t *a = NULL, *b = NULL;
        size_t size;

        memset(&cold, 0, sizeof cold);
        if (!GBT_CHECK(t, fixture_new(&hot, 1))) {
            fixture_free(&hot);
            return;
        }
        /* The game runs as the DMG-B, with a button and a rewind. */
        gbf_loop_set_joypad(hot.loop, GB_BUTTON_A);
        for (i = 0; i < 8u; i++)
            (void)gbf_loop_frame(hot.loop);
        (void)gbf_loop_rewind(hot.loop, 2);
        gbf_loop_set_joypad(hot.loop, 0);
        GBT_CHECK(t, gbf_loop_set_model(hot.loop, models[m]) == 0);
        GBT_CHECK(t,
                  gbf_loop_load(hot.loop, hot.rom, ROM_SIZE, NULL, 0) == GB_OK);

        cold.loop = malloc(sizeof *cold.loop);
        cold.core = malloc(gb_core_size());
        memset(&host, 0, sizeof host);
        host.user = &cold.host;
        host.audio_queued = queued;
        host.audio_push = push;
        host.frame = on_frame;
        host.rumble = on_rumble;
        host.model = models[m];
        if (!GBT_CHECK(t, cold.loop != NULL && cold.core != NULL)
            || !GBT_CHECK(
                t, gbf_loop_init(cold.loop, cold.core, &host, NULL, 0, 0) == 0)
            || !GBT_CHECK(t,
                          gbf_loop_load(cold.loop, hot.rom, ROM_SIZE, NULL, 0)
                              == GB_OK)) {
            fixture_free(&hot);
            fixture_free(&cold);
            return;
        }
        for (i = 0; i < 6u; i++) {
            (void)gbf_loop_frame(hot.loop);
            (void)gbf_loop_frame(cold.loop);
        }
        size = gb_state_size(gbf_loop_core(hot.loop));
        GBT_CHECK(t, size == gb_state_size(gbf_loop_core(cold.loop)));
        a = malloc(size);
        b = malloc(size);
        if (GBT_CHECK(t, a != NULL && b != NULL)) {
            GBT_CHECK(t,
                      gb_save_state(gbf_loop_core(hot.loop), a, size) == GB_OK);
            GBT_CHECK(t, gb_save_state(gbf_loop_core(cold.loop), b, size)
                             == GB_OK);
            GBT_CHECK(t, memcmp(a, b, size) == 0);
            GBT_CHECK(
                t,
                memcmp(gbf_loop_picture(hot.loop), gbf_loop_picture(cold.loop),
                       GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT * sizeof(gb_pixel))
                    == 0);
        }
        free(a);
        free(b);
        fixture_free(&hot);
        fixture_free(&cold);
    }
}

/* --- The Super Game Boy (docs/research/phase-13.md, D20, D23) ------------- */

static const gb_model sgb_models[3] = {GB_MODEL_SGB_NTSC, GB_MODEL_SGB_PAL,
                                       GB_MODEL_SGB2};

/* The console holds the CPU for its first 106 frames (SameBoy GB_run(),
 * Core/gb.c:1197): the loop runs no core, each frame lasts
 * GB_CLOCKS_PER_FRAME on the timeline and is handed to the host, and the
 * library's picture is black. A reset starts the 106 frames again. */
static void test_an_sgb_holds_the_cpu_at_the_start(gbt_ctx *t)
{
    fixture f;
    unsigned i, m, round;

    for (m = 0; m < 3u; m++) {
        if (!GBT_CHECK(t, fixture_new_model(&f, 1, sgb_models[m]))) {
            fixture_free(&f);
            return;
        }
        GBT_CHECK(t, gbf_loop_sgb(f.loop) != NULL);
        GBT_CHECK(t, gbf_loop_sgb_picture(f.loop) == NULL);
        for (round = 0; round < 2u; round++) {
            uint64_t timeline = gbf_loop_timeline(f.loop);

            f.host.frames = 0;
            for (i = 0; i < 106u; i++) {
                GBT_CHECK(t, gbf_loop_frame(f.loop) == GB_CLOCKS_PER_FRAME);
                GBT_CHECK(t, gb_clock_count(gbf_loop_core(f.loop)) == 0u);
            }
            GBT_CHECK(t, f.host.frames == 106u);
            GBT_CHECK(t, gbf_loop_timeline(f.loop)
                             == timeline + 106u * GB_CLOCKS_PER_FRAME);
            /* No frame of the core's yet, the first time. */
            GBT_CHECK(t, round != 0u || gbf_loop_picture(f.loop) == NULL);
            GBT_CHECK(t, gbf_loop_sgb_picture(f.loop) != NULL
                             && gbf_loop_sgb_previous_picture(f.loop) != NULL);
            (void)gbf_loop_frame(f.loop);
            GBT_CHECK(t, gb_clock_count(gbf_loop_core(f.loop)) > 0u);
            GBT_CHECK(t, f.host.frames == 107u);
            gbf_loop_reset(f.loop);
        }
        fixture_free(&f);
    }
    /* Another model has no library and no pictures of it. */
    if (GBT_CHECK(t, fixture_new(&f, 0))) {
        (void)gbf_loop_frame(f.loop);
        GBT_CHECK(t, gbf_loop_sgb(f.loop) == NULL);
        GBT_CHECK(t, gbf_loop_sgb_picture(f.loop) == NULL);
        GBT_CHECK(t, gb_clock_count(gbf_loop_core(f.loop)) > 0u);
    }
    fixture_free(&f);
}

/* The module counts the model's clocks (gb_clock_rate()): a frame of an
 * SGB on an NTSC Super NES hands over 70,224 x 48,000 / 4,295,454 = 784.7
 * samples and on a PAL one 791.9, where the SGB2, on a Game Boy's
 * crystal, hands over 803.6. */
static void test_an_sgb_is_paced_at_its_own_rate(gbt_ctx *t)
{
    static const unsigned long long want[3] = {
        100ull * GB_CLOCKS_PER_FRAME * 48000u / (21477272u / 5u),
        100ull * GB_CLOCKS_PER_FRAME * 48000u / (21281370u / 5u),
        100ull * GB_CLOCKS_PER_FRAME * 48000u / 4194304u};
    fixture f;
    unsigned i, m;

    GBT_CHECK(t, want[0] == 78472u && want[1] == 79194u && want[2] == 80364u);
    for (m = 0; m < 3u; m++) {
        if (!GBT_CHECK(t, fixture_new_model(&f, 0, sgb_models[m]))) {
            fixture_free(&f);
            return;
        }
        for (i = 0; i < 100u; i++)
            (void)gbf_loop_frame(f.loop);
        GBT_CHECK(t, f.host.pushed == want[m] || f.host.pushed == want[m] + 1u);
        fixture_free(&f);
    }
}

/* The module mixes as the model does (gb_audio_set_model(); docs/research/
 * phase-16.md, M2): an AGB's digital mix from the start, the one with DACs
 * once a load makes it a CGB-E, and the digital one again once another
 * makes it an AGB. */
static void test_the_agb_mixes_digitally(gbt_ctx *t)
{
    fixture f;

    if (!GBT_CHECK(t, fixture_new_model(&f, 0, GB_MODEL_AGB_A))) {
        fixture_free(&f);
        return;
    }
    (void)gbf_loop_frame(f.loop);
    GBT_CHECK(t, f.loop->audio.digital != 0u);
    GBT_CHECK(t, f.loop->reported[GB_AUDIO_DACS] == 0x0Fu);
    GBT_CHECK(t, gbf_loop_set_model(f.loop, GB_MODEL_CGB_E) == 0);
    GBT_CHECK(t, f.loop->audio.digital != 0u); /* until the load */
    GBT_CHECK(t, gbf_loop_load(f.loop, f.rom, ROM_SIZE, NULL, 0) == GB_OK);
    GBT_CHECK(t, f.loop->audio.digital == 0u);
    GBT_CHECK(t, gbf_loop_set_model(f.loop, GB_MODEL_AGB_A) == 0);
    GBT_CHECK(t, f.loop->audio.digital == 0u);
    GBT_CHECK(t, gbf_loop_load(f.loop, f.rom, ROM_SIZE, NULL, 0) == GB_OK);
    GBT_CHECK(t, f.loop->audio.digital != 0u);
    fixture_free(&f);
}

/* The buttons go to the library's first controller and reach the game
 * on the lines the host drives (gb_icd_set_joyp()); and nothing of the
 * Game Boy sounds until the console shows it, the 210th frame (SameBoy
 * GB_apu_run(), Core/apu.c:384). Until then the samples are the start's
 * jingle, silent for ten frames and faded out by the last
 * (render_jingle(), Core/sgb.c:870-945). */
static void test_an_sgb_takes_its_buttons_and_hides_its_sound(gbt_ctx *t)
{
    fixture f;
    unsigned i;

    if (!GBT_CHECK(t, fixture_new_model(&f, 0, GB_MODEL_SGB_NTSC))) {
        fixture_free(&f);
        return;
    }
    gbf_loop_set_joypad(f.loop, GB_BUTTON_A);
    for (i = 0; i < 209u; i++) {
        if (i == 10u) {
            GBT_CHECK(t, f.host.nonzero == 0u);
            f.host.nonzero = 0;
        }
        (void)gbf_loop_frame(f.loop);
    }
    GBT_CHECK(t, f.host.nonzero > 100000u); /* of some 156,000 samples */
    /* The tone plays in the core from the first frame it ran. */
    GBT_CHECK(t, gb_mixer_value(gbf_loop_core(f.loop), GB_AUDIO_NR51) == 0xFFu);
    GBT_CHECK(t, f.host.rumble == GBF_RUMBLE_FULL);
    GBT_CHECK(t, !gb_sgb_shows(gbf_loop_sgb(f.loop)));
    /* The 210th frame's picture is shown; its samples came before it. */
    f.host.nonzero = 0;
    (void)gbf_loop_frame(f.loop);
    GBT_CHECK(t, f.host.nonzero == 0u);
    GBT_CHECK(t, gb_sgb_shows(gbf_loop_sgb(f.loop)));
    (void)gbf_loop_frame(f.loop);
    GBT_CHECK(t, f.host.nonzero > 700u);
    fixture_free(&f);

    /* A second controller is not the game's: no tone, no motor. */
    if (!GBT_CHECK(t, fixture_new_model(&f, 0, GB_MODEL_SGB_NTSC))) {
        fixture_free(&f);
        return;
    }
    gbf_loop_set_buttons(f.loop, 1u, GB_BUTTON_A);
    for (i = 0; i < 212u; i++)
        (void)gbf_loop_frame(f.loop);
    GBT_CHECK(t, f.host.rumbles == 0u);
    gbf_loop_set_buttons(f.loop, 0u, GB_BUTTON_A);
    (void)gbf_loop_frame(f.loop);
    (void)gbf_loop_frame(f.loop);
    GBT_CHECK(t, f.host.last_left != 0);
    fixture_free(&f);
}

/* The window feeds every controller through gbf_loop_set_buttons(): the
 * first is the core's matrix on a model that is not an SGB, as
 * gbf_loop_set_joypad() is, and the others are no one's there (review of
 * PR #215, B1). */
static void test_the_first_controller_is_the_joypad_on_any_model(gbt_ctx *t)
{
    fixture f;
    unsigned i;

    if (!GBT_CHECK(t, fixture_new(&f, 0))) {
        fixture_free(&f);
        return;
    }
    gbf_loop_set_buttons(f.loop, 1u, GB_BUTTON_A);
    for (i = 0; i < 3u; i++)
        (void)gbf_loop_frame(f.loop);
    GBT_CHECK(t, f.host.rumble == 0u);
    GBT_CHECK(t, gb_mixer_value(gbf_loop_core(f.loop), GB_AUDIO_NR51) != 0xFFu);
    gbf_loop_set_buttons(f.loop, 0u, GB_BUTTON_A);
    for (i = 0; i < 3u; i++)
        (void)gbf_loop_frame(f.loop);
    GBT_CHECK(t, gb_mixer_value(gbf_loop_core(f.loop), GB_AUDIO_NR51) == 0xFFu);
    GBT_CHECK(t, f.host.rumble == GBF_RUMBLE_FULL);
    fixture_free(&f);
}

/* The six CGB models and the AGB hand over 15-bit colours and no other does,
 * which tells the host how to draw the frame (gb.h, gb_pixel). */
static void test_the_cgb_models_are_told_apart(gbt_ctx *t)
{
    static const struct {
        gb_model model;
        int cgb;
    } models[] = {
        {GB_MODEL_DMG_0, 0}, {GB_MODEL_DMG_B, 0},    {GB_MODEL_DMG_C, 0},
        {GB_MODEL_MGB, 0},   {GB_MODEL_SGB_NTSC, 0}, {GB_MODEL_SGB_PAL, 0},
        {GB_MODEL_SGB2, 0},  {GB_MODEL_CGB_0, 1},    {GB_MODEL_CGB_A, 1},
        {GB_MODEL_CGB_B, 1}, {GB_MODEL_CGB_C, 1},    {GB_MODEL_CGB_D, 1},
        {GB_MODEL_CGB_E, 1}, {GB_MODEL_AGB_A, 1},
    };
    fixture f;
    unsigned i;

    for (i = 0; i < sizeof models / sizeof models[0]; i++) {
        if (GBT_CHECK(t, fixture_new_model(&f, 0, models[i].model)))
            GBT_CHECK(t, gbf_loop_cgb(f.loop) == models[i].cgb);
        fixture_free(&f);
    }
}

/* The library is part of a snapshot: going back into the held frames
 * holds the CPU again for what was left of them. */
static void test_an_sgb_rewinds_with_its_library(gbt_ctx *t)
{
    fixture f;
    unsigned i;

    if (!GBT_CHECK(t, fixture_new_model(&f, 1, GB_MODEL_SGB_NTSC))) {
        fixture_free(&f);
        return;
    }
    for (i = 0; i < 110u; i++)
        (void)gbf_loop_frame(f.loop);
    GBT_CHECK(t, gb_clock_count(gbf_loop_core(f.loop)) > 0u);
    GBT_CHECK(t, gbf_loop_sgb_previous_picture(f.loop) != NULL);
    GBT_CHECK(t, gbf_loop_rewind(f.loop, 10u) == 10u); /* after frame 100 */
    GBT_CHECK(t, gb_clock_count(gbf_loop_core(f.loop)) == 0u);
    /* The picture of before stays up, with none to blend it with: the
     * one before it is of another moment (review of PR #215, S3). */
    GBT_CHECK(t, gbf_loop_sgb_picture(f.loop) != NULL);
    GBT_CHECK(t, gbf_loop_sgb_previous_picture(f.loop) == NULL);
    for (i = 0; i < 6u; i++) {
        GBT_CHECK(t, gb_sgb_holds_cpu(gbf_loop_sgb(f.loop)));
        (void)gbf_loop_frame(f.loop);
        GBT_CHECK(t, gb_clock_count(gbf_loop_core(f.loop)) == 0u);
    }
    GBT_CHECK(t, !gb_sgb_holds_cpu(gbf_loop_sgb(f.loop)));
    (void)gbf_loop_frame(f.loop);
    GBT_CHECK(t, gb_clock_count(gbf_loop_core(f.loop)) > 0u);
    fixture_free(&f);
}

/* An SGB's save state is the core's and the library's, loaded as one
 * (review of PR #213, S3): with the library's block missing, damaged or
 * of another length, or with the core's state damaged, nothing changes;
 * and a block given to a model that is not an SGB is refused. */
static void test_an_sgb_state_loads_core_and_library_as_one(gbt_ctx *t)
{
    fixture f, g;
    uint8_t *state, *host, *now;
    size_t size, host_size;
    uint64_t clock;
    unsigned i;

    if (!GBT_CHECK(t, fixture_new_model(&f, 0, GB_MODEL_SGB_NTSC))) {
        fixture_free(&f);
        return;
    }
    for (i = 0; i < 50u; i++)
        (void)gbf_loop_frame(f.loop);
    size = gb_state_size(gbf_loop_core(f.loop));
    host_size = gb_sgb_state_size(gbf_loop_sgb(f.loop));
    state = malloc(size);
    host = malloc(host_size);
    now = malloc(host_size);
    if (!GBT_CHECK(t, state != NULL && host != NULL && now != NULL)) {
        fixture_free(&f);
        return;
    }
    GBT_CHECK(t, gb_save_state(gbf_loop_core(f.loop), state, size) == GB_OK);
    GBT_CHECK(t, gb_sgb_save_state(gbf_loop_sgb(f.loop), host, host_size));
    for (i = 0; i < 70u; i++)
        (void)gbf_loop_frame(f.loop);
    clock = gb_clock_count(gbf_loop_core(f.loop));
    GBT_CHECK(t, clock > 0u);
    GBT_CHECK(t, gb_sgb_save_state(gbf_loop_sgb(f.loop), now, host_size));

    GBT_CHECK(t, gbf_loop_load_state(f.loop, state, size, NULL, 0u)
                     == GB_ERR_BAD_STATE);
    GBT_CHECK(t, gbf_loop_load_state(f.loop, state, size, host, host_size - 1u)
                     == GB_ERR_BAD_STATE);
    host[0] ^= 0xFFu; /* the library's version */
    GBT_CHECK(t, gbf_loop_load_state(f.loop, state, size, host, host_size)
                     == GB_ERR_BAD_STATE);
    host[0] ^= 0xFFu;
    GBT_CHECK(t, gb_clock_count(gbf_loop_core(f.loop)) == clock);
    GBT_CHECK(t, gbf_loop_load_state(f.loop, state, size - 1u, host, host_size)
                     != GB_OK);
    GBT_CHECK(t, gb_clock_count(gbf_loop_core(f.loop)) == clock);
    {
        uint8_t *again = malloc(host_size);

        if (GBT_CHECK(t, again != NULL)) {
            GBT_CHECK(
                t, gb_sgb_save_state(gbf_loop_sgb(f.loop), again, host_size));
            GBT_CHECK(t, memcmp(again, now, host_size) == 0);
        }
        free(again);
    }

    /* Whole: the CPU is held again, with 56 frames to go. */
    GBT_CHECK(t, gbf_loop_load_state(f.loop, state, size, host, host_size)
                     == GB_OK);
    GBT_CHECK(t, gb_clock_count(gbf_loop_core(f.loop)) == 0u);
    for (i = 0; i < 56u; i++) {
        GBT_CHECK(t, gb_sgb_holds_cpu(gbf_loop_sgb(f.loop)));
        (void)gbf_loop_frame(f.loop);
    }
    GBT_CHECK(t, !gb_sgb_holds_cpu(gbf_loop_sgb(f.loop)));

    if (GBT_CHECK(t, fixture_new(&g, 0))) {
        size_t dmg = gb_state_size(gbf_loop_core(g.loop));
        uint8_t *other = malloc(dmg);

        (void)gbf_loop_frame(g.loop);
        clock = gb_clock_count(gbf_loop_core(g.loop));
        if (GBT_CHECK(t, other != NULL)) {
            GBT_CHECK(t, gb_save_state(gbf_loop_core(g.loop), other, dmg)
                             == GB_OK);
            (void)gbf_loop_frame(g.loop);
            GBT_CHECK(t,
                      gbf_loop_load_state(g.loop, other, dmg, host, host_size)
                          == GB_ERR_BAD_STATE);
            GBT_CHECK(t, gb_clock_count(gbf_loop_core(g.loop)) > clock);
            GBT_CHECK(t, gbf_loop_load_state(g.loop, other, dmg, NULL, 0u)
                             == GB_OK);
            GBT_CHECK(t, gb_clock_count(gbf_loop_core(g.loop)) == clock);
        }
        free(other);
    }
    fixture_free(&g);
    free(state);
    free(host);
    free(now);
    fixture_free(&f);
}

/* With no boot ROM to send the header packets over the wire, the loop
 * hands the library the cartridge's header at each reset (docs/research/
 * phase-13.md, D9); with a boot ROM it leaves that to the wire. */
static void test_an_sgb_with_no_boot_rom_gets_its_header(gbt_ctx *t)
{
    static gb_sgb_t fresh;
    static uint8_t boot[GB_DMG_BOOT_ROM_SIZE];
    fixture f;
    size_t size = gb_sgb_state_size(&fresh);
    uint8_t *got = malloc(size), *want = malloc(size);

    if (!GBT_CHECK(t, fixture_new_model(&f, 0, GB_MODEL_SGB_NTSC))
        || !GBT_CHECK(t, got != NULL && want != NULL)) {
        free(got);
        free(want);
        fixture_free(&f);
        return;
    }
    gb_sgb_reset(&fresh);
    GBT_CHECK(t, gb_sgb_save_state(&fresh, want, size));
    GBT_CHECK(t, gb_sgb_save_state(gbf_loop_sgb(f.loop), got, size));
    GBT_CHECK(t, memcmp(got, want, size) != 0);
    gb_sgb_set_header(&fresh, f.rom + 0x0104u);
    GBT_CHECK(t, gb_sgb_save_state(&fresh, want, size));
    GBT_CHECK(t, memcmp(got, want, size) == 0);
    (void)gbf_loop_frame(f.loop);
    gbf_loop_reset(f.loop);
    GBT_CHECK(t, gb_sgb_save_state(gbf_loop_sgb(f.loop), got, size));
    GBT_CHECK(t, memcmp(got, want, size) == 0);

    memset(boot, 0x00, sizeof boot); /* NOPs: any 256 bytes are a boot ROM */
    GBT_CHECK(t, gbf_loop_reset_boot(f.loop, boot, sizeof boot) == GB_OK);
    gb_sgb_reset(&fresh);
    GBT_CHECK(t, gb_sgb_save_state(&fresh, want, size));
    GBT_CHECK(t, gb_sgb_save_state(gbf_loop_sgb(f.loop), got, size));
    GBT_CHECK(t, memcmp(got, want, size) == 0);
    GBT_CHECK(t, gbf_loop_reset_boot(f.loop, NULL, 0) == GB_OK);
    GBT_CHECK(t, gb_sgb_save_state(gbf_loop_sgb(f.loop), got, size));
    GBT_CHECK(t, memcmp(got, want, size) != 0);
    /* A load says it too: with a boot ROM no header by hand, and with
     * none after that, the header again (review of PR #214, S1). */
    GBT_CHECK(t, gbf_loop_load(f.loop, f.rom, ROM_SIZE, boot, sizeof boot)
                     == GB_OK);
    GBT_CHECK(t, gb_sgb_save_state(gbf_loop_sgb(f.loop), got, size));
    GBT_CHECK(t, memcmp(got, want, size) == 0);
    GBT_CHECK(t, gbf_loop_load(f.loop, f.rom, ROM_SIZE, NULL, 0) == GB_OK);
    gb_sgb_set_header(&fresh, f.rom + 0x0104u);
    GBT_CHECK(t, gb_sgb_save_state(&fresh, want, size));
    GBT_CHECK(t, gb_sgb_save_state(gbf_loop_sgb(f.loop), got, size));
    GBT_CHECK(t, memcmp(got, want, size) == 0);
    free(got);
    free(want);
    fixture_free(&f);
}

/* A reset or a load starts the console again (review of PR #214, S1 to
 * S3): the frames handed while it holds the CPU are ones the core never
 * wrote, not the last one of the game before; the library's pictures are
 * none until it composes one, and the one of the 210th frame, the first
 * shown, is not the one before it, whose screen is black inside the
 * border; and a button held stays held, as
 * the core's (gb.h) and SameBoy's keys (Core/gb.c:1715). */
static void test_an_sgb_starts_again_at_a_reset(gbt_ctx *t)
{
    const size_t bytes = (size_t)GB_SGB_WIDTH * GB_SGB_HEIGHT * 2u;
    fixture f;
    unsigned i, round;

    if (!GBT_CHECK(t, fixture_new_model(&f, 0, GB_MODEL_SGB_NTSC))) {
        fixture_free(&f);
        return;
    }
    gbf_loop_set_joypad(f.loop, GB_BUTTON_A);
    for (round = 0; round < 3u; round++) {
        const uint16_t *now, *before;

        GBT_CHECK(t, gbf_loop_sgb_picture(f.loop) == NULL);
        GBT_CHECK(t, gbf_loop_sgb_previous_picture(f.loop) == NULL);
        (void)gbf_loop_frame(f.loop);
        GBT_CHECK(t, gbf_loop_sgb_picture(f.loop) != NULL);
        GBT_CHECK(t, gbf_loop_sgb_previous_picture(f.loop) == NULL);
        GBT_CHECK(t, f.host.written == 0u);
        for (i = 1; i < 106u; i++)
            (void)gbf_loop_frame(f.loop);
        GBT_CHECK(t, f.host.written == 0u);
        for (; i < 209u; i++)
            (void)gbf_loop_frame(f.loop);
        GBT_CHECK(t, f.host.written != 0u);
        before = gbf_loop_sgb_picture(f.loop);
        (void)gbf_loop_frame(f.loop);
        now = gbf_loop_sgb_picture(f.loop);
        GBT_CHECK(t, gbf_loop_sgb_previous_picture(f.loop) == before);
        if (GBT_CHECK(t, now != NULL && before != NULL && now != before)) {
            const size_t middle =
                GB_SGB_WIDTH * (GB_SGB_HEIGHT / 2u) + GB_SGB_WIDTH / 2u;

            /* The border is the same; the screen was black. */
            GBT_CHECK(t, before[0] == now[0] && now[0] != 0u);
            GBT_CHECK(t, before[middle] == 0u && now[middle] != 0u);
            GBT_CHECK(t, memcmp(before, now, bytes) != 0);
        }
        /* The button of before the reset plays the tone. */
        (void)gbf_loop_frame(f.loop);
        GBT_CHECK(t, f.host.last_left != 0);
        if (round == 0u)
            gbf_loop_reset(f.loop);
        else
            GBT_CHECK(t,
                      gbf_loop_load(f.loop, f.rom, ROM_SIZE, NULL, 0) == GB_OK);
    }
    fixture_free(&f);
}

/* --- Two linked consoles ---------------------------------------------------
 * docs/research/phase-14.md, D6, D7, D9, "Step 4 as built". */

/* Sends $A5 on the internal clock (Pan Docs, "Serial Data Transfer (Link
 * Cable)": SB, then SC = $81), sets the motor, as tone_code does, and
 * waits. */
static const uint8_t master_code[] = {
    0x3E, 0xA5, 0xE0, 0x01,       /* ld a,$A5 ; ldh (SB),a */
    0x3E, 0x81, 0xE0, 0x02,       /* ld a,$81 ; ldh (SC),a */
    0x3E, 0x08, 0xEA, 0x00, 0x40, /* ld a,$08 ; ld ($4000),a: motor on */
    0x18, 0xFE,                   /* jr $ */
};

/* Offers $5A on the external clock and waits (SC = $80). */
static const uint8_t slave_code[] = {
    0x3E, 0x5A, 0xE0, 0x01, /* ld a,$5A ; ldh (SB),a */
    0x3E, 0x80, 0xE0, 0x02, /* ld a,$80 ; ldh (SC),a */
    0x18, 0xFE,             /* jr $ */
};

typedef struct pair_fixture {
    fixture master, slave;
    fixture *f[2]; /* the master, then the slave */
    gbf_pair pair;
} pair_fixture;

/* Two loops with the master's and the slave's code, not yet joined; the
 * master is of the model given. */
static int pair_fixture_new_model(pair_fixture *p, gb_model model)
{
    /* Both made before the check, so both can be freed. */
    int made_master = fixture_new_model(&p->master, 0, model);
    int made_slave = fixture_new(&p->slave, 0);

    p->f[0] = &p->master;
    p->f[1] = &p->slave;
    if (!made_master || !made_slave)
        return 0;
    memcpy(p->f[0]->rom + 0x0100, master_code, sizeof master_code);
    memcpy(p->f[1]->rom + 0x0100, slave_code, sizeof slave_code);
    return gbf_loop_load(p->f[0]->loop, p->f[0]->rom, ROM_SIZE, NULL, 0)
               == GB_OK
           && gbf_loop_load(p->f[1]->loop, p->f[1]->rom, ROM_SIZE, NULL, 0)
                  == GB_OK;
}

static int pair_fixture_new(pair_fixture *p)
{
    return pair_fixture_new_model(p, (gb_model)0);
}

static void pair_fixture_free(pair_fixture *p)
{
    fixture_free(&p->master);
    fixture_free(&p->slave);
}

/* Runs the session until the master's clock reaches clock. */
static void pair_run_to(pair_fixture *p, uint64_t clock)
{
    int ended;

    while (gb_clock_count(gbf_loop_core(p->f[0]->loop)) < clock)
        (void)gbf_pair_step(&p->pair, &ended);
}

/* The cable carries a byte each way, and each console's frames reach its
 * own host with their samples, as a console's alone do. */
static void test_a_pair_trades_a_byte_and_ends_its_frames(gbt_ctx *t)
{
    pair_fixture p;
    unsigned frames[2] = {0, 0}, c;
    int ended;

    if (!GBT_CHECK(t, pair_fixture_new(&p))) {
        pair_fixture_free(&p);
        return;
    }
    GBT_CHECK(t, gbf_pair_init(&p.pair, p.f[0]->loop, p.f[1]->loop) == 0);
    while (frames[0] < 3u || frames[1] < 3u) {
        c = gbf_pair_step(&p.pair, &ended);
        if (c > 1u)
            break;
        frames[c] += ended ? 1u : 0u;
    }
    GBT_CHECK(t, gb_peek(gbf_loop_core(p.f[0]->loop), 0xFF01) == 0x5A);
    GBT_CHECK(t, gb_peek(gbf_loop_core(p.f[1]->loop), 0xFF01) == 0xA5);
    for (c = 0; c < 2u; c++) {
        GBT_CHECK(t, p.f[c]->host.frames == frames[c]);
        GBT_CHECK(t, p.f[c]->host.pushed > 2000u);
        /* Up to the frame's end, at most an instruction ago. */
        size_t now = samples_for(gbf_loop_timeline(p.f[c]->loop));

        GBT_CHECK(t, p.f[c]->host.pushed + 2u >= now - samples_for(48u)
                         && p.f[c]->host.pushed <= now + 2u);
    }
    /* The session keeps the two within an instruction of each other. */
    GBT_CHECK(t, frames[0] + frames[1] <= 7u);
    pair_fixture_free(&p);
}

/* An SGB on the NTSC or PAL clock is not joined: it has no port (D8).
 * Nothing changes. */
static void test_a_pair_refuses_an_sgb(gbt_ctx *t)
{
    static const gb_model refused[] = {GB_MODEL_SGB_NTSC, GB_MODEL_SGB_PAL};
    fixture dmg, other;
    gbf_pair pair;
    size_t i;

    if (!GBT_CHECK(t, fixture_new(&dmg, 0))) {
        fixture_free(&dmg);
        return;
    }
    for (i = 0; i < GBT_COUNT(refused); i++) {
        if (GBT_CHECK(t, fixture_new_model(&other, 0, refused[i]))) {
            GBT_CHECK(t, gbf_pair_init(&pair, dmg.loop, other.loop) == -1);
            GBT_CHECK(t, gbf_pair_init(&pair, other.loop, dmg.loop) == -1);
            GBT_CHECK(t, other.loop->link == NULL);
        }
        fixture_free(&other);
    }
    GBT_CHECK(t, dmg.loop->link == NULL);
    fixture_free(&dmg);
}

static unsigned pair_run_the_hold(pair_fixture *p);

/* Runs frames frames of the first console as the player does. */
static unsigned pair_pace(pair_fixture *p, unsigned frames)
{
    unsigned ended[2];

    return gbf_pair_pace(&p->pair, frames, ended);
}

/* No rewind while the cable is plugged, as the linked branch of
 * SameBoy's run has none (Cocoa/Document.m, run; phase-14.md, the
 * addendum of D12, A5): joining a loop that rewinds empties its history
 * and keeps none; unplugging gives the rewind back, empty, and leaves
 * each console with nothing on its port. */
static void test_a_pair_has_no_rewind_until_it_is_unplugged(gbt_ctx *t)
{
    pair_fixture p;
    fixture *m = &p.master;
    unsigned i;

    memset(&p, 0, sizeof p);
    p.f[0] = &p.master;
    p.f[1] = &p.slave;
    if (!GBT_CHECK(t, fixture_new(&p.master, 1))
        || !GBT_CHECK(t, fixture_new(&p.slave, 0))) {
        pair_fixture_free(&p);
        return;
    }
    for (i = 0; i < 4u; i++)
        (void)gbf_loop_frame(m->loop);
    GBT_CHECK(t, gbf_pair_init(&p.pair, m->loop, p.slave.loop) == 0);
    GBT_CHECK(t, gbf_loop_rewind(m->loop, 1) == 0u);
    GBT_CHECK(t, pair_pace(&p, 4) == 4u);
    GBT_CHECK(t, gbf_loop_rewind(m->loop, 1) == 0u);
    gbf_pair_end(&p.pair);
    GBT_CHECK(t, m->loop->link == NULL && p.slave.loop->link == NULL);
    GBT_CHECK(t, m->loop->callbacks.serial_bit_start == NULL);
    GBT_CHECK(t, m->loop->callbacks.serial_bit_end == NULL);
    GBT_CHECK(t, gbf_loop_rewind(m->loop, 1) == 0u);
    for (i = 0; i < 4u; i++)
        (void)gbf_loop_frame(m->loop);
    GBT_CHECK(t, gbf_loop_rewind(m->loop, 10) == 3u);
    pair_fixture_free(&p);
}

/* The cable unplugged, each console's port has nothing on it: a slave
 * armed and a master that then clocks a byte out trade nothing, and the
 * master reads $FF (Pan Docs, "Serial Data Transfer": a disconnected
 * link reads 1 bits). With the callbacks left on the cores the master
 * would read the slave's $5A. */
static void test_an_unplugged_console_transfers_alone(gbt_ctx *t)
{
    pair_fixture p;
    unsigned i;

    if (!GBT_CHECK(t, pair_fixture_new(&p))
        || !GBT_CHECK(t, gbf_pair_init(&p.pair, p.f[0]->loop, p.f[1]->loop)
                             == 0)) {
        pair_fixture_free(&p);
        return;
    }
    GBT_CHECK(t, pair_pace(&p, 2) == 2u);
    GBT_CHECK(t, gb_peek(gbf_loop_core(p.f[0]->loop), 0xFF01) == 0x5A);
    gbf_pair_end(&p.pair);
    gbf_loop_reset(p.f[0]->loop);
    gbf_loop_reset(p.f[1]->loop);
    for (i = 0; i < 2u; i++)
        (void)gbf_loop_frame(p.f[1]->loop);
    GBT_CHECK(t, (gb_peek(gbf_loop_core(p.f[1]->loop), 0xFF02) & 0x81) == 0x80);
    for (i = 0; i < 2u; i++)
        (void)gbf_loop_frame(p.f[0]->loop);
    GBT_CHECK(t, gb_peek(gbf_loop_core(p.f[0]->loop), 0xFF01) == 0xFF);
    GBT_CHECK(t, gb_peek(gbf_loop_core(p.f[1]->loop), 0xFF01) == 0x5A);
    pair_fixture_free(&p);
}

/* The first console's queue paces the pair, as SameBoy paces the master
 * and leaves the slave in turbo behind it (Cocoa/Document.m,
 * connectLinkCable:; A3): a full queue runs nothing, an empty one runs
 * the frames asked for, and the second console's queue stops nothing.
 * The second console stays beside the first (D7). */
static void test_the_first_console_paces_a_pair(gbt_ctx *t)
{
    pair_fixture p;
    unsigned ended[2] = {9, 9};

    if (!GBT_CHECK(t, pair_fixture_new(&p))
        || !GBT_CHECK(t, gbf_pair_init(&p.pair, p.f[0]->loop, p.f[1]->loop)
                             == 0)) {
        pair_fixture_free(&p);
        return;
    }
    p.f[0]->host.queued = GBF_AUDIO_TARGET;
    GBT_CHECK(t, gbf_pair_pace(&p.pair, 10, ended) == 0u);
    GBT_CHECK(t, ended[0] == 0u && ended[1] == 0u);
    p.f[0]->host.queued = 0;
    p.f[1]->host.queued = GBF_AUDIO_CAP;
    GBT_CHECK(t, gbf_pair_pace(&p.pair, 5, ended) == 5u);
    GBT_CHECK(t, ended[0] == 5u && ended[1] >= 4u && ended[1] <= 5u);
    GBT_CHECK(t, p.f[0]->host.frames == 5u);
    GBT_CHECK(t, p.f[1]->host.frames == ended[1]);
    GBT_CHECK(t, gbf_pair_pace(&p.pair, 0, ended) == 0u);
    /* Uncapped fast forward runs whatever the queue holds. */
    p.f[0]->host.queued = GBF_AUDIO_TARGET;
    gbf_pair_set_fast_forward(&p.pair, GBF_FAST_UNCAPPED);
    GBT_CHECK(t, p.f[1]->loop->fast == GBF_FAST_UNCAPPED);
    GBT_CHECK(t, gbf_pair_pace(&p.pair, 3, ended) == 3u);
    pair_fixture_free(&p);
}

/* The pause is the session's: from either console it holds both, as
 * SameBoy's togglePause: of a linked document is its master's
 * (Cocoa/Document.m; A4). */
static void test_a_pause_holds_both_consoles(gbt_ctx *t)
{
    pair_fixture p;
    unsigned c;

    if (!GBT_CHECK(t, pair_fixture_new(&p))
        || !GBT_CHECK(t, gbf_pair_init(&p.pair, p.f[0]->loop, p.f[1]->loop)
                             == 0)) {
        pair_fixture_free(&p);
        return;
    }
    for (c = 0; c < 2u; c++) {
        gbf_loop_set_paused(p.f[c]->loop, GBF_PAUSE_MENU, 1);
        GBT_CHECK(t, pair_pace(&p, 3) == 0u);
        GBT_CHECK(t, p.f[0]->host.frames == 0u && p.f[1]->host.frames == 0u);
        gbf_loop_set_paused(p.f[c]->loop, GBF_PAUSE_MENU, 0);
    }
    gbf_pair_set_paused(&p.pair, GBF_PAUSE_USER, 1);
    GBT_CHECK(t, gbf_loop_paused(p.f[0]->loop, GBF_PAUSE_USER));
    GBT_CHECK(t, gbf_loop_paused(p.f[1]->loop, GBF_PAUSE_USER));
    GBT_CHECK(t, pair_pace(&p, 3) == 0u);
    /* A reset lifts the player's pause (gbf_loop_reset()), and in a pair
     * it lifts the session's. */
    gbf_loop_reset(p.f[1]->loop);
    GBT_CHECK(t, gbf_pair_restart(&p.pair, 1) == 0);
    GBT_CHECK(t, !gbf_loop_paused(p.f[0]->loop, GBF_PAUSE_USER));
    GBT_CHECK(t, pair_pace(&p, 3) == 3u);
    pair_fixture_free(&p);
}

/* A reset is one console's alone and the cable stays plugged, as
 * SameBoy's reset: resets its own document's console (Cocoa/Document.m;
 * A4). An SGB2 reset in the middle of a held frame is held again for
 * 106 whole frames of 616 turns (gb_link_restart(); the review of step
 * 4b, S2), and the cable then carries the byte each way. */
static void test_a_reset_console_stays_plugged_and_is_held_anew(gbt_ctx *t)
{
    pair_fixture p;
    uint64_t timeline, held = 106u * (uint64_t)GB_CLOCKS_PER_FRAME;
    int ended;

    if (!GBT_CHECK(t, pair_fixture_new_model(&p, GB_MODEL_SGB2))
        || !GBT_CHECK(t, gbf_pair_init(&p.pair, p.f[0]->loop, p.f[1]->loop)
                             == 0)) {
        pair_fixture_free(&p);
        return;
    }
    GBT_CHECK(t, pair_pace(&p, 50) == 50u);
    /* Half a frame into the hold. */
    while (p.pair.link.held[0] < GB_CLOCKS_PER_FRAME / 2u)
        (void)gbf_pair_step(&p.pair, &ended);
    gbf_loop_reset(p.f[0]->loop);
    GBT_CHECK(t, gbf_pair_restart(&p.pair, 0) == 0);
    GBT_CHECK(t, p.f[0]->loop->link == &p.pair.link);
    timeline = gbf_loop_timeline(p.f[0]->loop);
    GBT_CHECK(t, pair_run_the_hold(&p) == 106u);
    GBT_CHECK(t, gbf_loop_timeline(p.f[0]->loop) - timeline == held);
    GBT_CHECK(t, gb_clock_count(gbf_loop_core(p.f[0]->loop)) == 0u);
    /* The slave is armed anew, and the two trade. */
    gbf_loop_reset(p.f[1]->loop);
    GBT_CHECK(t, gbf_pair_restart(&p.pair, 1) == 0);
    pair_run_to(&p, 70224u);
    GBT_CHECK(t, gb_peek(gbf_loop_core(p.f[0]->loop), 0xFF01) == 0x5A);
    GBT_CHECK(t, gb_peek(gbf_loop_core(p.f[1]->loop), 0xFF01) == 0xA5);
    pair_fixture_free(&p);
}

/* A state loaded into one console of a paused session leaves the
 * session paused, where a reset lifts the pause (the review of PR #246,
 * S3), and the console's frame starts at the clock the state brought:
 * nothing else starts it in a pair (S1). */
static void
test_a_loaded_console_keeps_the_pause_and_starts_its_frame(gbt_ctx *t)
{
    pair_fixture p;
    gbf_loop *l;
    uint8_t *state;
    size_t size;

    if (!GBT_CHECK(t, pair_fixture_new(&p))
        || !GBT_CHECK(t, gbf_pair_init(&p.pair, p.f[0]->loop, p.f[1]->loop)
                             == 0)) {
        pair_fixture_free(&p);
        return;
    }
    l = p.f[1]->loop;
    GBT_CHECK(t, pair_pace(&p, 3) == 3u);
    size = gb_state_size(gbf_loop_core(l));
    state = malloc(size);
    if (GBT_CHECK(t, state != NULL)
        && GBT_CHECK(t,
                     gb_save_state(gbf_loop_core(l), state, size) == GB_OK)) {
        GBT_CHECK(t, pair_pace(&p, 5) == 5u);
        gbf_pair_set_paused(&p.pair, GBF_PAUSE_USER, 1);
        GBT_CHECK(t, gbf_loop_load_state(l, state, size, NULL, 0) == GB_OK);
        GBT_CHECK(t, l->frame_start != gb_clock_count(gbf_loop_core(l)));
        GBT_CHECK(t, gbf_pair_restart(&p.pair, 1) == 0);
        GBT_CHECK(t, gbf_loop_paused(p.f[0]->loop, GBF_PAUSE_USER));
        GBT_CHECK(t, gbf_loop_paused(l, GBF_PAUSE_USER));
        GBT_CHECK(t, l->frame_start == gb_clock_count(gbf_loop_core(l)));
        GBT_CHECK(t, l->rumble_last == l->frame_start);
        /* A reset lifts the pause, for both. */
        gbf_loop_reset(l);
        GBT_CHECK(t, gbf_pair_restart(&p.pair, 1) == 0);
        GBT_CHECK(t, !gbf_loop_paused(p.f[0]->loop, GBF_PAUSE_USER));
    }
    free(state);
    pair_fixture_free(&p);
}

/* A console set up again as a model with no port cannot stay in the
 * session (D8): the restart says so and the host unplugs the cable. */
static void test_a_console_with_no_port_cannot_restart(gbt_ctx *t)
{
    pair_fixture p;
    fixture *m = &p.master;

    if (!GBT_CHECK(t, pair_fixture_new(&p))
        || !GBT_CHECK(t, gbf_pair_init(&p.pair, p.f[0]->loop, p.f[1]->loop)
                             == 0)) {
        pair_fixture_free(&p);
        return;
    }
    GBT_CHECK(t, gbf_loop_set_model(m->loop, GB_MODEL_SGB_NTSC) == 0);
    GBT_CHECK(t, gbf_loop_load(m->loop, m->rom, ROM_SIZE, NULL, 0) == GB_OK);
    GBT_CHECK(t, gbf_pair_restart(&p.pair, 0) == -1);
    gbf_pair_end(&p.pair);
    GBT_CHECK(t, m->loop->link == NULL);
    GBT_CHECK(t, gbf_loop_frame(m->loop) > 0u);
    pair_fixture_free(&p);
}

/* The three parts of a session's state, saved from p. */
typedef struct session_state {
    uint8_t *core[2];
    size_t size[2];
    uint8_t *host[2]; /* an SGB2's, after its core's */
    size_t host_size[2];
    uint8_t cable[GB_LINK_STATE_SIZE];
} session_state;

static int session_save(pair_fixture *p, session_state *s)
{
    unsigned c;
    int ok =
        gb_link_save_state(gbf_pair_link(&p->pair), s->cable, sizeof s->cable);

    for (c = 0; c < 2u; c++) {
        gb_core_t *gb = gbf_loop_core(p->f[c]->loop);
        const gb_sgb_t *sgb = gbf_loop_sgb(p->f[c]->loop);

        s->size[c] = gb_state_size(gb);
        s->core[c] = malloc(s->size[c]);
        ok = ok && s->core[c] != NULL
             && gb_save_state(gb, s->core[c], s->size[c]) == GB_OK;
        s->host_size[c] = gb_sgb_state_size(sgb);
        if (sgb != NULL) {
            s->host[c] = malloc(s->host_size[c]);
            ok = ok && s->host[c] != NULL
                 && gb_sgb_save_state(sgb, s->host[c], s->host_size[c]);
        }
    }
    return ok;
}

static gb_status session_load(pair_fixture *p, const session_state *s,
                              size_t cable_size)
{
    const uint8_t *core[2], *host[2];

    core[0] = s->core[0];
    core[1] = s->core[1];
    host[0] = s->host[0];
    host[1] = s->host[1];
    return gbf_pair_load_state(&p->pair, core, s->size, host, s->host_size,
                               s->cable, cable_size);
}

static void session_free(session_state *s)
{
    unsigned c;

    for (c = 0; c < 2u; c++) {
        free(s->core[c]);
        free(s->host[c]);
    }
}

/* Runs the session until the master's host lets its CPU go. Returns the
 * frames the master ended on the way. */
static unsigned pair_run_the_hold(pair_fixture *p)
{
    unsigned frames = 0;
    int ended;

    while (gb_sgb_holds_cpu(gbf_loop_sgb(p->f[0]->loop)))
        if (gbf_pair_step(&p->pair, &ended) == 0u && ended)
            frames++;
    return frames;
}

/* An SGB2's host holds its CPU for 106 frames (gb_sgb.h; phase-13.md,
 * D20): in a pair they pass turn by turn, 114 clocks each with no
 * instruction run (gb_link_hold(); SameBoy Core/gb.c:1197-1210), while
 * the other console runs, and each ends as a frame of the SGB2's with
 * its picture. The cable then carries the byte each way. */
static void test_a_pair_holds_an_sgb2_for_106_frames(gbt_ctx *t)
{
    pair_fixture p;
    uint64_t slave, held = 106u * (uint64_t)GB_CLOCKS_PER_FRAME;
    uint64_t timeline;

    if (!GBT_CHECK(t, pair_fixture_new_model(&p, GB_MODEL_SGB2))
        || !GBT_CHECK(t, gbf_pair_init(&p.pair, p.f[0]->loop, p.f[1]->loop)
                             == 0)) {
        pair_fixture_free(&p);
        return;
    }
    timeline = gbf_loop_timeline(p.f[0]->loop);
    GBT_CHECK(t, pair_run_the_hold(&p) == 106u);
    GBT_CHECK(t, p.f[0]->host.frames == 106u);
    GBT_CHECK(t, gbf_loop_sgb_picture(p.f[0]->loop) != NULL);
    GBT_CHECK(t, gb_clock_count(gbf_loop_core(p.f[0]->loop)) == 0u);
    GBT_CHECK(t, gbf_loop_timeline(p.f[0]->loop) - timeline == held);
    /* The slave ran all the while, and is a held step behind at most. */
    slave = gb_clock_count(gbf_loop_core(p.f[1]->loop));
    GBT_CHECK(t, slave + 114u >= held && slave <= held);
    GBT_CHECK(t, p.f[1]->host.frames >= 105u && p.f[1]->host.frames <= 106u);
    GBT_CHECK(t, gb_peek(gbf_loop_core(p.f[1]->loop), 0xFF01) == 0x5A);
    pair_run_to(&p, 70224u);
    GBT_CHECK(t, gb_peek(gbf_loop_core(p.f[0]->loop), 0xFF01) == 0x5A);
    GBT_CHECK(t, gb_peek(gbf_loop_core(p.f[1]->loop), 0xFF01) == 0xA5);
    pair_fixture_free(&p);
}

/* A session saved while the SGB2 is held, part of the way into a frame,
 * and loaded into another pair runs on as the first: the hold ends after
 * the frames that were left, and both end in the same state. The host's
 * block is loaded with the cores'; where the two runs end it is not
 * compared, since the phases of its start's jingle follow the samples
 * each loop has rendered (gb_sgb_jingle()), which a state does not
 * carry. */
static void test_a_session_saved_in_the_hold_runs_on_the_same(gbt_ctx *t)
{
    pair_fixture p, q;
    session_state s, end_p, end_q, loaded;
    int made_p = pair_fixture_new_model(&p, GB_MODEL_SGB2);
    int made_q = pair_fixture_new_model(&q, GB_MODEL_SGB2);
    unsigned c, frames = 0, turns = 0;
    int ended;

    memset(&s, 0, sizeof s);
    memset(&end_p, 0, sizeof end_p);
    memset(&end_q, 0, sizeof end_q);
    memset(&loaded, 0, sizeof loaded);
    if (!GBT_CHECK(t, made_p && made_q)
        || !GBT_CHECK(t,
                      gbf_pair_init(&p.pair, p.f[0]->loop, p.f[1]->loop) == 0)
        || !GBT_CHECK(t, gbf_pair_init(&q.pair, q.f[0]->loop, q.f[1]->loop)
                             == 0)) {
        pair_fixture_free(&p);
        pair_fixture_free(&q);
        return;
    }
    /* 50 frames of the hold and 200 turns of the SGB2 into the next. */
    while (frames < 50u || turns < 200u) {
        c = gbf_pair_step(&p.pair, &ended);
        if (c == 0u && frames == 50u)
            turns++;
        frames += c == 0u && ended ? 1u : 0u;
    }
    GBT_CHECK(t, gbf_pair_link(&p.pair)->held[0] == 200u * 114u);
    GBT_CHECK(t, session_save(&p, &s) && s.host[0] != NULL);
    GBT_CHECK(t, s.host[1] == NULL && s.host_size[1] == 0u);
    /* The other pair is elsewhere when the state arrives. */
    for (frames = 0; frames < 3u;)
        frames += gbf_pair_step(&q.pair, &ended) == 0u && ended ? 1u : 0u;
    GBT_CHECK(t, session_load(&q, &s, sizeof s.cable) == GB_OK);
    GBT_CHECK(t, session_save(&q, &loaded) && loaded.host[0] != NULL
                     && loaded.host_size[0] == s.host_size[0]
                     && memcmp(loaded.host[0], s.host[0], s.host_size[0]) == 0);
    GBT_CHECK(t, memcmp(loaded.cable, s.cable, sizeof s.cable) == 0);
    GBT_CHECK(t, pair_run_the_hold(&q) == 56u);
    GBT_CHECK(t, pair_run_the_hold(&p) == 56u);
    pair_run_to(&p, 70224u);
    pair_run_to(&q, 70224u);
    GBT_CHECK(t, gb_peek(gbf_loop_core(q.f[0]->loop), 0xFF01) == 0x5A);
    GBT_CHECK(t, session_save(&p, &end_p) && session_save(&q, &end_q));
    GBT_CHECK(t, memcmp(end_p.cable, end_q.cable, sizeof end_p.cable) == 0);
    for (c = 0; c < 2u; c++)
        GBT_CHECK(t, end_p.size[c] == end_q.size[c] && end_p.core[c] != NULL
                         && end_q.core[c] != NULL
                         && memcmp(end_p.core[c], end_q.core[c], end_p.size[c])
                                == 0);
    /* A host's block for a console that has no host, and none for the
     * one that has, are refused. */
    s.host[1] = s.host[0];
    s.host_size[1] = s.host_size[0];
    GBT_CHECK(t, session_load(&q, &s, sizeof s.cable) != GB_OK);
    s.host[1] = NULL;
    s.host_size[1] = 0u;
    s.host_size[0] = 0u;
    GBT_CHECK(t, session_load(&q, &s, sizeof s.cable) != GB_OK);
    session_free(&s);
    session_free(&loaded);
    session_free(&end_p);
    session_free(&end_q);
    pair_fixture_free(&p);
    pair_fixture_free(&q);
}

/* A session saved with a byte in flight and loaded into another pair
 * runs on as the first: the same bytes land, on the same clocks. */
static void test_a_session_state_loads_into_another_pair(gbt_ctx *t)
{
    pair_fixture p, q;
    session_state s, end_p, end_q;
    int made_p = pair_fixture_new(&p), made_q = pair_fixture_new(&q);
    unsigned c, rumbles;
    int ended;

    memset(&s, 0, sizeof s);
    memset(&end_p, 0, sizeof end_p);
    memset(&end_q, 0, sizeof end_q);
    if (!GBT_CHECK(t, made_p && made_q)
        || !GBT_CHECK(t,
                      gbf_pair_init(&p.pair, p.f[0]->loop, p.f[1]->loop) == 0)
        || !GBT_CHECK(t, gbf_pair_init(&q.pair, q.f[0]->loop, q.f[1]->loop)
                             == 0)) {
        pair_fixture_free(&p);
        pair_fixture_free(&q);
        return;
    }
    /* Four of the eight bits are 2,048 clocks into the transfer. */
    pair_run_to(&p, 2200u);
    GBT_CHECK(t, (gb_peek(gbf_loop_core(p.f[0]->loop), 0xFF02) & 0x81) == 0x81);
    GBT_CHECK(t, gb_peek(gbf_loop_core(p.f[0]->loop), 0xFF01) != 0xA5);
    GBT_CHECK(t, session_save(&p, &s));
    /* The other pair is elsewhere when the state arrives. */
    pair_run_to(&q, 70224u);
    GBT_CHECK(t, session_load(&q, &s, sizeof s.cable) == GB_OK);
    /* The frame in progress is counted from the state on: the motor,
     * on in the state, is on for the whole of what is left of it. */
    rumbles = q.f[0]->host.rumbles;
    q.f[0]->host.rumble = 0;
    do
        c = gbf_pair_step(&q.pair, &ended);
    while (c != 0u || !ended);
    GBT_CHECK(t, q.f[0]->host.rumbles == rumbles + 1u);
    GBT_CHECK(t, q.f[0]->host.rumble == GBF_RUMBLE_FULL);
    pair_run_to(&p, 2u * 70224u);
    pair_run_to(&q, 2u * 70224u);
    GBT_CHECK(t, gb_peek(gbf_loop_core(q.f[0]->loop), 0xFF01) == 0x5A);
    GBT_CHECK(t, gb_peek(gbf_loop_core(q.f[1]->loop), 0xFF01) == 0xA5);
    GBT_CHECK(t, session_save(&p, &end_p) && session_save(&q, &end_q));
    GBT_CHECK(t, memcmp(end_p.cable, end_q.cable, sizeof end_p.cable) == 0);
    for (c = 0; c < 2u; c++) {
        GBT_CHECK(t, end_p.size[c] == end_q.size[c] && end_p.core[c] != NULL
                         && end_q.core[c] != NULL
                         && memcmp(end_p.core[c], end_q.core[c], end_p.size[c])
                                == 0);
    }
    session_free(&s);
    session_free(&end_p);
    session_free(&end_q);
    pair_fixture_free(&p);
    pair_fixture_free(&q);
}

/* A cable block the link library refuses stops the load before either
 * console takes its state. */
static void test_a_refused_cable_block_leaves_the_pair(gbt_ctx *t)
{
    pair_fixture p, q;
    session_state s;
    int made_p = pair_fixture_new(&p), made_q = pair_fixture_new(&q);
    uint64_t clock[2];
    unsigned c;

    memset(&s, 0, sizeof s);
    if (!GBT_CHECK(t, made_p && made_q)
        || !GBT_CHECK(t,
                      gbf_pair_init(&p.pair, p.f[0]->loop, p.f[1]->loop) == 0)
        || !GBT_CHECK(t, gbf_pair_init(&q.pair, q.f[0]->loop, q.f[1]->loop)
                             == 0)) {
        pair_fixture_free(&p);
        pair_fixture_free(&q);
        return;
    }
    pair_run_to(&p, 2200u);
    GBT_CHECK(t, session_save(&p, &s));
    pair_run_to(&q, 70224u);
    for (c = 0; c < 2u; c++)
        clock[c] = gb_clock_count(gbf_loop_core(q.f[c]->loop));
    GBT_CHECK(t, session_load(&q, &s, sizeof s.cable - 1u) == GB_ERR_BAD_STATE);
    s.cable[0] ^= 0xFF; /* another version */
    GBT_CHECK(t, session_load(&q, &s, sizeof s.cable) == GB_ERR_BAD_STATE);
    for (c = 0; c < 2u; c++) {
        GBT_CHECK(t, gb_clock_count(gbf_loop_core(q.f[c]->loop)) == clock[c]);
    }
    session_free(&s);
    pair_fixture_free(&p);
    pair_fixture_free(&q);
}

/* --- The adapter's session (hub.h; docs/research/phase-17.md, D8) --------- */

/* An SGB has no link port, on any port of the adapter: the loops then keep
 * their rewind, which those plugged in lose. */
static void test_a_hub_refuses_an_sgb(gbt_ctx *t)
{
    fixture dmg, sgb;
    gbf_hub hub;
    int made_dmg = fixture_new(&dmg, 60);
    int made_sgb = fixture_new_model(&sgb, 0, GB_MODEL_SGB_NTSC);

    if (GBT_CHECK(t, made_dmg && made_sgb)) {
        gbf_loop *refused[4] = {dmg.loop, NULL, NULL, sgb.loop};
        gbf_loop *taken[4] = {NULL, NULL, dmg.loop, NULL};
        int ended;

        GBT_CHECK(t, gbf_loop_frame(dmg.loop) != 0u);
        GBT_CHECK(t, gbf_loop_frame(dmg.loop) != 0u);
        GBT_CHECK(t, gbf_hub_init(&hub, refused) == -1);
        GBT_CHECK(t, gbf_loop_rewind(dmg.loop, 1) == 1u);
        /* Two frames, so that there is one to go back to. */
        GBT_CHECK(t, gbf_loop_frame(dmg.loop) != 0u);
        GBT_CHECK(t, gbf_loop_frame(dmg.loop) != 0u);
        GBT_CHECK(t, dmg.loop->frame_start
                         != gb_clock_count(gbf_loop_core(dmg.loop)));
        GBT_CHECK(t, gbf_hub_init(&hub, taken) == 0);
        GBT_CHECK(t, dmg.loop->frame_start
                         == gb_clock_count(gbf_loop_core(dmg.loop)));
        GBT_CHECK(t, gbf_loop_rewind(dmg.loop, 1) == 0u);
        GBT_CHECK(t, gbf_hub_step(&hub, &ended) == 2u);
    }
    fixture_free(&dmg);
    fixture_free(&sgb);
}

/* Puts an SGB2, held by its host, on port 1 of an adapter and a DMG-B on
 * port 3; the others are empty. */
static int hub_new(gbf_hub *hub, pair_fixture *p)
{
    gbf_loop *loop[4] = {NULL, NULL, NULL, NULL};

    if (!pair_fixture_new_model(p, GB_MODEL_SGB2))
        return 0;
    loop[1] = p->f[0]->loop;
    loop[3] = p->f[1]->loop;
    return gbf_hub_init(hub, loop) == 0;
}

/* Runs the SGB2's hold to its end; the frames of it that ended. */
static unsigned hub_run_the_hold(gbf_hub *hub)
{
    unsigned frames = 0;
    int ended;

    while (gb_sgb_holds_cpu(gbf_loop_sgb(hub->loop[1])))
        if (gbf_hub_step(hub, &ended) == 1u && ended)
            frames++;
    return frames;
}

/* The state of such a hub, in parts. */
typedef struct hub_state {
    uint8_t *bytes[3]; /* the SGB2's core and host, the DMG-B's core */
    const uint8_t *core[4], *host[4];
    size_t size[4], host_size[4];
    uint8_t block[GB_DMG07_STATE_SIZE];
} hub_state;

static int hub_save(const gbf_hub *hub, hub_state *s)
{
    const gb_core_t *sgb2 = gbf_loop_core(hub->loop[1]);
    const gb_core_t *dmg = gbf_loop_core(hub->loop[3]);
    const gb_sgb_t *sgb = gbf_loop_sgb(hub->loop[1]);

    s->size[1] = gb_state_size(sgb2);
    s->host_size[1] = gb_sgb_state_size(sgb);
    s->size[3] = gb_state_size(dmg);
    s->core[1] = s->bytes[0] = malloc(s->size[1]);
    s->host[1] = s->bytes[1] = malloc(s->host_size[1]);
    s->core[3] = s->bytes[2] = malloc(s->size[3]);
    return s->bytes[0] != NULL && s->bytes[1] != NULL && s->bytes[2] != NULL
           && gb_save_state(sgb2, s->bytes[0], s->size[1]) == GB_OK
           && gb_sgb_save_state(sgb, s->bytes[1], s->host_size[1])
           && gb_save_state(dmg, s->bytes[2], s->size[3]) == GB_OK
           && gb_dmg07_save_state(gbf_hub_adapter(hub), s->block,
                                  sizeof s->block);
}

static gb_status hub_load(gbf_hub *hub, const hub_state *s, size_t block)
{
    return gbf_hub_load_state(hub, s->core, s->size, s->host, s->host_size,
                              s->block, block);
}

/* Whether hub's adapter is where block says. */
static int hub_stands(const gbf_hub *hub, const uint8_t *block)
{
    uint8_t now[GB_DMG07_STATE_SIZE];

    return gb_dmg07_save_state(gbf_hub_adapter(hub), now, sizeof now)
           && memcmp(now, block, sizeof now) == 0;
}

/* The SGB2's 106 held frames pass in the session, each handed to its
 * host, while the other console runs; and a session saved part of the way
 * into one of them runs on the same in another hub. What is refused leaves
 * the adapter as it was, and its own block the consoles too. */
static void test_a_hub_holds_an_sgb2_and_loads_a_state(gbt_ctx *t)
{
    pair_fixture p, q;
    gbf_hub hub, other;
    hub_state s;
    uint8_t before[GB_DMG07_STATE_SIZE];
    unsigned frames = 0, i;
    int ended, made_p = hub_new(&hub, &p), made_q = hub_new(&other, &q);
    uint64_t clock;

    memset(&s, 0, sizeof s);
    if (GBT_CHECK(t, made_p && made_q)) {
        while (frames < 50u || gbf_hub_adapter(&hub)->held[1] != 200u * 114u)
            frames += gbf_hub_step(&hub, &ended) == 1u && ended ? 1u : 0u;
        GBT_CHECK(t, frames == 50u && p.f[0]->host.frames == 50u);
        GBT_CHECK(t, gb_clock_count(gbf_loop_core(p.f[0]->loop)) == 0u);
        GBT_CHECK(t, p.f[1]->host.frames >= 49u && p.f[1]->host.frames <= 53u);
        /* The held clocks pass on the loop's timeline once. */
        GBT_CHECK(t, gbf_loop_timeline(p.f[0]->loop)
                         == 50u * (uint64_t)GB_CLOCKS_PER_FRAME + 200u * 114u);
        GBT_CHECK(t, hub_save(&hub, &s));

        for (i = 0; i < 5000u; i++)
            (void)gbf_hub_step(&other, &ended);
        GBT_CHECK(t, gb_dmg07_save_state(gbf_hub_adapter(&other), before,
                                         sizeof before));
        clock = gb_clock_count(gbf_loop_core(other.loop[3]));
        GBT_CHECK(t, hub_load(&other, &s, sizeof s.block - 1u)
                         == GB_ERR_BAD_STATE);
        GBT_CHECK(t, gb_clock_count(gbf_loop_core(other.loop[3])) == clock);
        s.host_size[1]--;
        GBT_CHECK(t, hub_load(&other, &s, sizeof s.block) == GB_ERR_BAD_STATE);
        s.host_size[1]++;
        GBT_CHECK(t, hub_stands(&other, before));

        GBT_CHECK(t, hub_load(&other, &s, sizeof s.block) == GB_OK);
        GBT_CHECK(t, hub_stands(&other, s.block));
        GBT_CHECK(t, other.loop[3]->frame_start
                         == gb_clock_count(gbf_loop_core(other.loop[3])));
        GBT_CHECK(t, hub_run_the_hold(&other) == 56u);
        GBT_CHECK(t, hub_run_the_hold(&hub) == 56u);
        GBT_CHECK(t, p.f[0]->host.frames == 106u);
        GBT_CHECK(t, gb_clock_count(gbf_loop_core(hub.loop[3]))
                         == gb_clock_count(gbf_loop_core(other.loop[3])));
        GBT_CHECK(t, gb_dmg07_save_state(gbf_hub_adapter(&hub), before,
                                         sizeof before));
        GBT_CHECK(t, hub_stands(&other, before));
    }
    for (i = 0; i < 3u; i++)
        free(s.bytes[i]);
    pair_fixture_free(&p);
    pair_fixture_free(&q);
}

/* Three consoles of the plain ROM: DMG-Bs on the first two ports of an
 * adapter, and one more, not plugged in, that rewinds. */
typedef struct hub_fixture {
    fixture first, second, late;
    fixture *f[3]; /* the three, in that order */
    gbf_loop *loop[GB_DMG07_PORTS];
    gbf_hub hub;
} hub_fixture;

static int hub_fixture_new(hub_fixture *h)
{
    int made[3];

    memset(h, 0, sizeof *h);
    made[0] = fixture_new(&h->first, 0);
    made[1] = fixture_new(&h->second, 0);
    made[2] = fixture_new(&h->late, 1);
    h->f[0] = &h->first;
    h->f[1] = &h->second;
    h->f[2] = &h->late;
    h->loop[0] = h->f[0]->loop;
    h->loop[1] = h->f[1]->loop;
    return made[0] && made[1] && made[2] && gbf_hub_init(&h->hub, h->loop) == 0;
}

static void hub_fixture_free(hub_fixture *h)
{
    fixture_free(&h->first);
    fixture_free(&h->second);
    fixture_free(&h->late);
}

/* The queue of the console heard paces the session, whichever it is, and
 * the others' stop nothing (docs/research/phase-17.md, B4). All run the
 * same time. */
static void test_the_active_console_paces_a_hub(gbt_ctx *t)
{
    hub_fixture h;
    unsigned ended[GB_DMG07_PORTS] = {9, 9, 9, 9}, active;

    if (!GBT_CHECK(t, hub_fixture_new(&h))) {
        hub_fixture_free(&h);
        return;
    }
    for (active = 0; active < 2u; active++) {
        host_state *own = &h.f[active]->host, *other = &h.f[1u - active]->host;

        own->queued = GBF_AUDIO_TARGET;
        other->queued = 0;
        GBT_CHECK(t, gbf_hub_pace(&h.hub, active, 10, ended) == 0u);
        GBT_CHECK(t, ended[0] == 0u && ended[1] == 0u);
        GBT_CHECK(t, ended[2] == 0u && ended[3] == 0u);
        own->queued = 0;
        other->queued = GBF_AUDIO_CAP;
        own->frames = other->frames = 0;
        GBT_CHECK(t, gbf_hub_pace(&h.hub, active, 5, ended) == 5u);
        GBT_CHECK(t, ended[active] == 5u && own->frames == 5u);
        GBT_CHECK(t, ended[1u - active] >= 4u && ended[1u - active] <= 6u);
        GBT_CHECK(t, other->frames == ended[1u - active]);
        GBT_CHECK(t, gbf_hub_pace(&h.hub, active, 0, ended) == 0u);
    }
    /* Uncapped fast forward runs whatever the queue holds. */
    h.f[1]->host.queued = GBF_AUDIO_TARGET;
    gbf_hub_set_fast_forward(&h.hub, GBF_FAST_UNCAPPED);
    GBT_CHECK(t, h.loop[0]->fast == GBF_FAST_UNCAPPED);
    GBT_CHECK(t, gbf_hub_pace(&h.hub, 1, 3, ended) == 3u);
    /* An empty port hears nothing, so it paces nothing. */
    GBT_CHECK(t, gbf_hub_pace(&h.hub, 2, 3, ended) == 0u);
    hub_fixture_free(&h);
}

/* The pause is the session's, from any console (B4). */
static void test_a_pause_holds_a_hub(gbt_ctx *t)
{
    hub_fixture h;
    unsigned ended[GB_DMG07_PORTS], c;

    if (!GBT_CHECK(t, hub_fixture_new(&h))) {
        hub_fixture_free(&h);
        return;
    }
    for (c = 0; c < 2u; c++) {
        gbf_loop_set_paused(h.loop[c], GBF_PAUSE_MENU, 1);
        GBT_CHECK(t, gbf_hub_pace(&h.hub, 0, 3, ended) == 0u);
        gbf_loop_set_paused(h.loop[c], GBF_PAUSE_MENU, 0);
    }
    GBT_CHECK(t, h.f[0]->host.frames == 0u && h.f[1]->host.frames == 0u);
    gbf_hub_set_paused(&h.hub, GBF_PAUSE_USER, 1);
    GBT_CHECK(t, gbf_loop_paused(h.loop[0], GBF_PAUSE_USER));
    GBT_CHECK(t, gbf_loop_paused(h.loop[1], GBF_PAUSE_USER));
    gbf_hub_set_paused(&h.hub, GBF_PAUSE_USER, 0);
    GBT_CHECK(t, gbf_hub_pace(&h.hub, 0, 3, ended) == 3u);
    hub_fixture_free(&h);
}

/* A console plugged in late joins the session where it stands (B2, D6):
 * the adapter runs on, the console has the session's pause and speed and
 * no rewind. Unplugged, it is out of the session and rewinds again, and
 * those that stay run on; the hub ended, they are all alone. */
static void test_a_console_comes_and_goes_in_a_hub(gbt_ctx *t)
{
    hub_fixture h;
    gbf_loop *late;
    unsigned ended[GB_DMG07_PORTS], i;
    uint8_t before[GB_DMG07_STATE_SIZE];

    if (!GBT_CHECK(t, hub_fixture_new(&h))) {
        hub_fixture_free(&h);
        return;
    }
    late = h.f[2]->loop;
    for (i = 0; i < 3u; i++)
        (void)gbf_loop_frame(late);
    GBT_CHECK(t, gbf_hub_pace(&h.hub, 0, 3, ended) == 3u);
    gbf_hub_set_fast_forward(&h.hub, 4);
    gbf_hub_set_paused(&h.hub, GBF_PAUSE_MENU, 1);
    GBT_CHECK(t, gbf_hub_plug(&h.hub, 3, late) == 0);
    GBT_CHECK(t, late->fast == 4u);
    GBT_CHECK(t, !gbf_loop_paused(late, GBF_PAUSE_USER));
    GBT_CHECK(t, gbf_loop_rewind(late, 1) == 0u);
    GBT_CHECK(t, late->frame_start == gb_clock_count(gbf_loop_core(late)));
    GBT_CHECK(
        t, gb_dmg07_save_state(gbf_hub_adapter(&h.hub), before, sizeof before));
    gbf_hub_set_paused(&h.hub, GBF_PAUSE_MENU, 0);
    GBT_CHECK(t, gbf_hub_pace(&h.hub, 0, 4, ended) == 4u);
    GBT_CHECK(t, ended[2] == 0u && ended[3] >= 3u && ended[3] <= 5u);
    GBT_CHECK(t, !hub_stands(&h.hub, before));

    /* A loop already on a port is not plugged into another. */
    GBT_CHECK(t, gbf_hub_plug(&h.hub, 2, late) == -1);
    GBT_CHECK(t, gbf_loop_rewind(late, 1) == 0u);

    GBT_CHECK(t, gbf_hub_plug(&h.hub, 3, NULL) == 0);
    h.f[2]->host.frames = 0;
    GBT_CHECK(t, gbf_hub_pace(&h.hub, 0, 4, ended) == 4u);
    GBT_CHECK(t, ended[3] == 0u && h.f[2]->host.frames == 0u);
    for (i = 0; i < 3u; i++)
        (void)gbf_loop_frame(late);
    GBT_CHECK(t, gbf_loop_rewind(late, 1) == 1u);

    GBT_CHECK(t, gbf_hub_plug(&h.hub, 2, late) == 0);
    gbf_hub_end(&h.hub);
    GBT_CHECK(t, gb_dmg07_next(gbf_hub_adapter(&h.hub)) == GB_DMG07_PORTS);
    for (i = 0; i < 3u; i++)
        (void)gbf_loop_frame(late);
    GBT_CHECK(t, gbf_loop_rewind(late, 1) == 1u);
    hub_fixture_free(&h);
}

/* A console plugged in does not switch the adapter on again, as port 0's
 * does: the bit and the byte in progress stay. */
static void test_a_late_console_finds_the_adapter_running(gbt_ctx *t)
{
    hub_fixture h;
    gb_dmg07_t was;
    int ended;

    if (!GBT_CHECK(t, hub_fixture_new(&h))) {
        hub_fixture_free(&h);
        return;
    }
    while (gbf_hub_adapter(&h.hub)->position < 2u
           || gbf_hub_adapter(&h.hub)->bit != 3u)
        (void)gbf_hub_step(&h.hub, &ended);
    was = *gbf_hub_adapter(&h.hub);
    GBT_CHECK(t, gbf_hub_plug(&h.hub, 2, h.f[2]->loop) == 0);
    GBT_CHECK(t, gbf_hub_adapter(&h.hub)->position == was.position);
    GBT_CHECK(t, gbf_hub_adapter(&h.hub)->bit == was.bit);
    GBT_CHECK(t, gbf_hub_adapter(&h.hub)->left[0] == was.left[0]);
    hub_fixture_free(&h);
}

/* A console with no link port is refused on a port of a running session,
 * which goes on as it was, and the console keeps its rewind (B2, D6). */
static void test_a_running_hub_refuses_an_sgb(gbt_ctx *t)
{
    hub_fixture h;
    gbf_loop *sgb;
    uint8_t before[GB_DMG07_STATE_SIZE];
    unsigned ended[GB_DMG07_PORTS], i;

    if (!GBT_CHECK(t, hub_fixture_new(&h))) {
        hub_fixture_free(&h);
        return;
    }
    sgb = h.f[2]->loop;
    GBT_CHECK(t, gbf_loop_set_model(sgb, GB_MODEL_SGB_NTSC) == 0);
    GBT_CHECK(t, gbf_loop_load(sgb, h.f[2]->rom, ROM_SIZE, NULL, 0) == GB_OK);
    for (i = 0; i < 3u; i++)
        (void)gbf_loop_frame(sgb);
    GBT_CHECK(t, gbf_hub_pace(&h.hub, 0, 2, ended) == 2u);
    GBT_CHECK(
        t, gb_dmg07_save_state(gbf_hub_adapter(&h.hub), before, sizeof before));
    GBT_CHECK(t, gbf_hub_plug(&h.hub, 2, sgb) == -1);
    GBT_CHECK(t, hub_stands(&h.hub, before));
    GBT_CHECK(t, gbf_loop_rewind(sgb, 1) == 1u);
    GBT_CHECK(t, gbf_hub_pace(&h.hub, 0, 2, ended) == 2u && ended[2] == 0u);
    hub_fixture_free(&h);
}

/* A reset is the whole session's (the maintainer's decision, 2026-12-27;
 * B5): with every console reset, the adapter starts with them, as switched
 * on, and so does an SGB2's hold, in the middle of a held frame. A model
 * with no port cannot stay (D6): the host ends the hub. */
static void test_a_hub_restarts_whole(gbt_ctx *t)
{
    pair_fixture p;
    gbf_hub hub;
    uint8_t fresh[GB_DMG07_STATE_SIZE];
    int ended;

    if (!GBT_CHECK(t, hub_new(&hub, &p))) {
        pair_fixture_free(&p);
        return;
    }
    GBT_CHECK(t,
              gb_dmg07_save_state(gbf_hub_adapter(&hub), fresh, sizeof fresh));
    while (p.f[0]->host.frames < 20u
           || gbf_hub_adapter(&hub)->held[1] < GB_CLOCKS_PER_FRAME / 2u)
        (void)gbf_hub_step(&hub, &ended);
    gbf_hub_set_paused(&hub, GBF_PAUSE_USER, 1);
    gbf_loop_reset(hub.loop[1]);
    gbf_loop_reset(hub.loop[3]);
    GBT_CHECK(t, !hub_stands(&hub, fresh));
    GBT_CHECK(t, gbf_hub_restart(&hub) == 0);
    GBT_CHECK(t, hub_stands(&hub, fresh));
    GBT_CHECK(t, !gbf_loop_paused(hub.loop[1], GBF_PAUSE_USER));
    GBT_CHECK(t, !gbf_loop_paused(hub.loop[3], GBF_PAUSE_USER));
    GBT_CHECK(t, hub.loop[3]->frame_start
                     == gb_clock_count(gbf_loop_core(hub.loop[3])));
    GBT_CHECK(t, hub_run_the_hold(&hub) == 106u);

    GBT_CHECK(t, gbf_loop_set_model(hub.loop[3], GB_MODEL_SGB_PAL) == 0);
    GBT_CHECK(t, gbf_loop_load(hub.loop[3], p.f[1]->rom, ROM_SIZE, NULL, 0)
                     == GB_OK);
    GBT_CHECK(t, gbf_hub_restart(&hub) == -1);
    gbf_hub_end(&hub);
    GBT_CHECK(t, gbf_loop_frame(p.f[1]->loop) > 0u);
    pair_fixture_free(&p);
}

/* The player holds the menu's pause on the loop whose menu is open, and
 * lifts it there: a console plugged in from the menu does not keep a copy,
 * and a restart leaves it where it is. The player's own pause is the
 * session's, and a console that joins takes it. */
static void test_a_menu_pause_stays_with_its_loop(gbt_ctx *t)
{
    hub_fixture h;
    unsigned ended[GB_DMG07_PORTS], c;

    if (!GBT_CHECK(t, hub_fixture_new(&h))) {
        hub_fixture_free(&h);
        return;
    }
    gbf_loop_set_paused(h.loop[0], GBF_PAUSE_MENU, 1);
    GBT_CHECK(t, gbf_hub_plug(&h.hub, 2, h.f[2]->loop) == 0);
    GBT_CHECK(t, gbf_hub_pace(&h.hub, 0, 2, ended) == 0u);
    gbf_loop_set_paused(h.loop[0], GBF_PAUSE_MENU, 0);
    GBT_CHECK(t, gbf_hub_pace(&h.hub, 0, 2, ended) == 2u);

    gbf_loop_set_paused(h.loop[1], GBF_PAUSE_MENU, 1);
    for (c = 0; c < 3u; c++)
        gbf_loop_reset(h.f[c]->loop);
    GBT_CHECK(t, gbf_hub_restart(&h.hub) == 0);
    GBT_CHECK(t, gbf_hub_pace(&h.hub, 0, 2, ended) == 0u);
    gbf_loop_set_paused(h.loop[1], GBF_PAUSE_MENU, 0);
    GBT_CHECK(t, gbf_hub_pace(&h.hub, 0, 2, ended) == 2u);

    GBT_CHECK(t, gbf_hub_plug(&h.hub, 2, NULL) == 0);
    gbf_hub_set_paused(&h.hub, GBF_PAUSE_USER, 1);
    GBT_CHECK(t, gbf_hub_plug(&h.hub, 2, h.f[2]->loop) == 0);
    GBT_CHECK(t, gbf_loop_paused(h.f[2]->loop, GBF_PAUSE_USER));
    hub_fixture_free(&h);
}

/* The first console's pause and speed are the session's from the start,
 * whatever the others had. */
static void test_a_hub_starts_as_its_first_console(gbt_ctx *t)
{
    hub_fixture h;

    if (!GBT_CHECK(t, hub_fixture_new(&h))) {
        hub_fixture_free(&h);
        return;
    }
    gbf_hub_end(&h.hub);
    gbf_loop_set_fast_forward(h.loop[0], 2);
    gbf_loop_set_paused(h.loop[1], GBF_PAUSE_USER, 1);
    GBT_CHECK(t, gbf_hub_init(&h.hub, h.loop) == 0);
    GBT_CHECK(t, h.loop[0]->fast == 2u && h.loop[1]->fast == 2u);
    GBT_CHECK(t, !gbf_loop_paused(h.loop[0], GBF_PAUSE_USER));
    GBT_CHECK(t, !gbf_loop_paused(h.loop[1], GBF_PAUSE_USER));
    hub_fixture_free(&h);
}

/* What a hub does reaches its last port too, and a console that left is no
 * part of it. A port past the last is nobody's. */
static void test_a_hub_reaches_every_port_and_no_other(gbt_ctx *t)
{
    hub_fixture h;
    gbf_loop *late;
    unsigned ended[GB_DMG07_PORTS];

    if (!GBT_CHECK(t, hub_fixture_new(&h))) {
        hub_fixture_free(&h);
        return;
    }
    late = h.f[2]->loop;
    GBT_CHECK(t, gbf_hub_plug(&h.hub, 3, late) == 0);
    gbf_hub_set_fast_forward(&h.hub, 4);
    gbf_hub_set_paused(&h.hub, GBF_PAUSE_USER, 1);
    GBT_CHECK(t, late->fast == 4u && gbf_loop_paused(late, GBF_PAUSE_USER));
    gbf_hub_set_paused(&h.hub, GBF_PAUSE_USER, 0);
    /* Plugged again where it is, it still does not rewind. */
    GBT_CHECK(t, gbf_hub_plug(&h.hub, 3, late) == 0);
    GBT_CHECK(t, !late->rewind_enabled);

    GBT_CHECK(t, gbf_hub_plug(&h.hub, 1, NULL) == 0);
    gbf_loop_set_paused(h.loop[1], GBF_PAUSE_USER, 1);
    GBT_CHECK(t, gbf_hub_pace(&h.hub, 0, 2, ended) == 2u);
    GBT_CHECK(t, gbf_hub_pace(&h.hub, 1, 2, ended) == 0u);

    GBT_CHECK(t, gbf_hub_pace(&h.hub, GB_DMG07_PORTS, 2, ended) == 0u);
    GBT_CHECK(t, gbf_hub_plug(&h.hub, GB_DMG07_PORTS, h.loop[1]) == -1);

    gbf_hub_end(&h.hub);
    GBT_CHECK(t, late->rewind_enabled);
    hub_fixture_free(&h);
}

/* The session's file now, in memory of its own, or NULL. */
static uint8_t *hub_file(const gbf_hub *hub, const uint8_t *rom, size_t *size)
{
    uint8_t *file;

    *size = gbf_hub_file_size(hub);
    file = malloc(*size);
    if (file != NULL && gbf_hub_file_save(hub, rom, file, *size) != 0) {
        free(file);
        return NULL;
    }
    return file;
}

/* Whether the session is, byte for byte, the one file holds. */
static int hub_is(const gbf_hub *hub, const uint8_t *rom, const uint8_t *file,
                  size_t size)
{
    size_t now_size;
    uint8_t *now = hub_file(hub, rom, &now_size);
    int same = now != NULL && now_size == size && memcmp(now, file, size) == 0;

    free(now);
    return same;
}

static void hub_run(gbf_hub *hub, unsigned turns)
{
    int ended;

    while (turns-- > 0u)
        (void)gbf_hub_step(hub, &ended);
}

/* A slot is the whole session (docs/research/phase-17.md, B7): loaded, every
 * console and the adapter are where they were. An SGB2's host goes with it. */
static void test_a_slot_takes_a_whole_session_back(gbt_ctx *t)
{
    static const uint8_t rom[GB_PERSIST_SHA256_SIZE] = {1, 2, 3};
    pair_fixture p;
    gbf_hub hub;
    size_t size = 0;
    uint8_t *file = NULL, *back = NULL;

    if (GBT_CHECK(t, hub_new(&hub, &p))) {
        hub_run(&hub, 30000);
        file = hub_file(&hub, rom, &size);
        back = malloc(size);
    }
    if (GBT_CHECK(t, file != NULL && back != NULL)) {
        hub_run(&hub, 30000);
        GBT_CHECK(t, !hub_is(&hub, rom, file, size));
        GBT_CHECK(t,
                  gbf_hub_file_check(&hub, rom, file, size) == GBF_HUB_FILE_OK);
        GBT_CHECK(t, !hub_is(&hub, rom, file, size));
        GBT_CHECK(t, gbf_hub_file_load(&hub, rom, file, size, back, size)
                         == GBF_HUB_FILE_OK);
        GBT_CHECK(t, hub_is(&hub, rom, file, size));
        GBT_CHECK(t, gbf_hub_file_save(&hub, rom, back, size - 1u) == -1);
    }
    free(file);
    free(back);
    pair_fixture_free(&p);
}

/* A slot that is not this session's is refused and says why, and one that
 * fails when a console has loaded leaves them all where they were (B7). */
static void test_a_refused_slot_leaves_the_session(gbt_ctx *t)
{
    static const uint8_t rom[GB_PERSIST_SHA256_SIZE] = {1}, other[32] = {2};
    /* Where the state of the second console's core starts. */
    const size_t header = GB_PERSIST_SESSION_HEADER_SIZE(GB_DMG07_PORTS);
    hub_fixture h;
    size_t size = 0, now_size = 0, second;
    uint8_t *file = NULL, *now = NULL, *back = NULL;

    if (GBT_CHECK(t, hub_fixture_new(&h))) {
        hub_run(&h.hub, 30000);
        file = hub_file(&h.hub, rom, &size);
        hub_run(&h.hub, 30000);
        now = hub_file(&h.hub, rom, &now_size);
        back = malloc(2u * size);
    }
    if (GBT_CHECK(t, file != NULL && now != NULL && back != NULL)) {
        GBT_CHECK(t, gbf_hub_file_load(&h.hub, other, file, size, back, size)
                         == GBF_HUB_FILE_WRONG_ROM);
        GBT_CHECK(t, gbf_hub_file_check(&h.hub, rom, file, size - 1u)
                         == GBF_HUB_FILE_DAMAGED);
        /* With no room to keep the session, nothing is loaded. */
        GBT_CHECK(t, gbf_hub_file_load(&h.hub, rom, file, size, back, 0)
                         == GBF_HUB_FILE_DAMAGED);
        GBT_CHECK(t, hub_is(&h.hub, rom, now, now_size));

        second = header + GB_DMG07_STATE_SIZE
                 + 2u * GB_PERSIST_STATE_HEADER_SIZE
                 + gb_state_size(gbf_loop_core(h.loop[0]));
        file[second] ^= 0xFFu;
        GBT_CHECK(t, gbf_hub_file_check(&h.hub, rom, file, size)
                         == GBF_HUB_FILE_OK);
        GBT_CHECK(t, gbf_hub_file_load(&h.hub, rom, file, size, back, size)
                         == GBF_HUB_FILE_DAMAGED);
        GBT_CHECK(t, hub_is(&h.hub, rom, now, now_size));
        file[second] ^= 0xFFu;

        /* One console more than it was saved with, then one fewer. */
        GBT_CHECK(t, gbf_hub_plug(&h.hub, 2, h.f[2]->loop) == 0);
        GBT_CHECK(t, gbf_hub_file_check(&h.hub, rom, file, size)
                         == GBF_HUB_FILE_WRONG_PORTS);
        GBT_CHECK(t, gbf_hub_plug(&h.hub, 2, NULL) == 0);
        GBT_CHECK(t, gbf_hub_plug(&h.hub, 1, NULL) == 0);
        GBT_CHECK(t, gbf_hub_file_check(&h.hub, rom, file, size)
                         == GBF_HUB_FILE_WRONG_PORTS);
    }
    free(file);
    free(now);
    free(back);
    hub_fixture_free(&h);
}

int main(void)
{
    static const gbt_case cases[] = {
        {"pacing fills the queue to its target",
         test_pacing_fills_the_queue_to_its_target},
        {"each frame hands over its samples",
         test_each_frame_hands_over_its_samples},
        {"nothing past the cap is queued", test_nothing_past_the_cap_is_queued},
        {"the queue numbers are settings", test_the_queue_numbers_are_settings},
        {"the device sets the pace", test_the_device_sets_the_pace},
        {"fast forward thins the audio", test_fast_forward_thins_the_audio},
        {"rewind restores the state of n frames back",
         test_rewind_restores_the_state_of_n_frames_back},
        {"rewind keeps the audio timeline going",
         test_rewind_keeps_the_audio_timeline_going},
        {"rewinding while paced", test_rewinding_while_paced},
        {"rumble reports each frame's share",
         test_rumble_reports_each_frames_share},
        {"pictures follow the frames", test_pictures_follow_the_frames},
        {"a repeated frame keeps the picture",
         test_a_repeated_frame_keeps_the_picture},
        {"a failed load leaves the loop as it was",
         test_a_failed_load_leaves_the_loop_as_it_was},
        {"loading a ROM empties the rewind buffer",
         test_loading_a_rom_empties_the_rewind_buffer},
        {"a reset takes the module with it",
         test_a_reset_takes_the_module_with_it},
        {"a restore keeps the hidden layers",
         test_a_restore_keeps_the_hidden_layers},
        {"rewinding with fast forward", test_rewinding_with_fast_forward},
        {"reset lifts the player's pause", test_reset_lifts_the_players_pause},
        {"each pause reason holds the loop",
         test_each_pause_reason_holds_the_loop},
        {"a state load takes the core's values",
         test_a_state_load_takes_the_cores_values},
        {"a state load into another loop", test_a_state_load_into_another_loop},
        {"a refused state leaves the loop as it was",
         test_a_refused_state_leaves_the_loop_as_it_was},
        {"the model set starts with the next load",
         test_the_model_set_starts_with_the_next_load},
        {"a failed load keeps the model", test_a_failed_load_keeps_the_model},
        {"a reset takes the boot ROM given",
         test_a_reset_takes_the_boot_rom_given},
        {"a boot ROM is of the model's size",
         test_a_boot_rom_is_of_the_models_size},
        {"a changed model is the model from the start",
         test_a_changed_model_is_the_model_from_the_start},
        {"a state of another model is refused",
         test_a_state_of_another_model_is_refused},
        {"an SGB holds the CPU at the start",
         test_an_sgb_holds_the_cpu_at_the_start},
        {"an SGB is paced at its own rate",
         test_an_sgb_is_paced_at_its_own_rate},
        {"the AGB mixes digitally", test_the_agb_mixes_digitally},
        {"an SGB takes its buttons and hides its sound",
         test_an_sgb_takes_its_buttons_and_hides_its_sound},
        {"the CGB models are told apart", test_the_cgb_models_are_told_apart},
        {"an SGB with no boot ROM gets its header",
         test_an_sgb_with_no_boot_rom_gets_its_header},
        {"an SGB starts again at a reset", test_an_sgb_starts_again_at_a_reset},
        {"the first controller is the joypad on any model",
         test_the_first_controller_is_the_joypad_on_any_model},
        {"an SGB rewinds with its library",
         test_an_sgb_rewinds_with_its_library},
        {"an SGB's state loads core and library as one",
         test_an_sgb_state_loads_core_and_library_as_one},
        {"a pair trades a byte and ends its frames",
         test_a_pair_trades_a_byte_and_ends_its_frames},
        {"a pair refuses an SGB", test_a_pair_refuses_an_sgb},
        {"a pair has no rewind until it is unplugged",
         test_a_pair_has_no_rewind_until_it_is_unplugged},
        {"an unplugged console transfers alone",
         test_an_unplugged_console_transfers_alone},
        {"the first console paces a pair", test_the_first_console_paces_a_pair},
        {"a pause holds both consoles", test_a_pause_holds_both_consoles},
        {"a reset console stays plugged and is held anew",
         test_a_reset_console_stays_plugged_and_is_held_anew},
        {"a loaded console keeps the pause and starts its frame",
         test_a_loaded_console_keeps_the_pause_and_starts_its_frame},
        {"a console with no port cannot restart",
         test_a_console_with_no_port_cannot_restart},
        {"a pair holds an SGB2 for 106 frames",
         test_a_pair_holds_an_sgb2_for_106_frames},
        {"a session saved in the hold runs on the same",
         test_a_session_saved_in_the_hold_runs_on_the_same},
        {"a session's state loads into another pair",
         test_a_session_state_loads_into_another_pair},
        {"a refused cable block leaves the pair",
         test_a_refused_cable_block_leaves_the_pair},
        {"a hub refuses an SGB", test_a_hub_refuses_an_sgb},
        {"a hub holds an SGB2 and loads a state",
         test_a_hub_holds_an_sgb2_and_loads_a_state},
        {"the active console paces a hub", test_the_active_console_paces_a_hub},
        {"a pause holds a hub", test_a_pause_holds_a_hub},
        {"a console comes and goes in a hub",
         test_a_console_comes_and_goes_in_a_hub},
        {"a late console finds the adapter running",
         test_a_late_console_finds_the_adapter_running},
        {"a running hub refuses an SGB", test_a_running_hub_refuses_an_sgb},
        {"a hub restarts whole", test_a_hub_restarts_whole},
        {"a menu pause stays with its loop",
         test_a_menu_pause_stays_with_its_loop},
        {"a hub starts as its first console",
         test_a_hub_starts_as_its_first_console},
        {"a hub reaches every port and no other",
         test_a_hub_reaches_every_port_and_no_other},
        {"a slot takes a whole session back",
         test_a_slot_takes_a_whole_session_back},
        {"a refused slot leaves the session",
         test_a_refused_slot_leaves_the_session},
    };
    return gbt_run(cases, GBT_COUNT(cases));
}
