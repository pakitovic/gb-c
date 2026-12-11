/*
 * loop.c - the frontend's loop with no SDL (loop.h;
 * docs/research/phase-9.md, D18, D19, D20, D24).
 */
#include "loop.h"

#include "model.h"

#include <string.h>

#define FRAME_PIXELS ((size_t)GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT)

static void clear_frame(gb_pixel *pixels)
{
    size_t i;

    for (i = 0; i < FRAME_PIXELS; i++)
        pixels[i] = GBF_PIXEL_UNWRITTEN;
}

/* --- Audio ---------------------------------------------------------------- */

/* Hands the collected samples to the host, thinned for fast forward and
 * cut at GBF_AUDIO_CAP queued (SameBoy, SDL/main.c:820-845). */
static void flush_samples(gbf_loop *l)
{
    size_t queued = l->host.audio_queued(l->host.user);
    size_t i, keep = 0;
    uint32_t share = GBF_AUDIO_BLOCK;

    if (l->fast == GBF_FAST_UNCAPPED)
        share = GBF_AUDIO_BLOCK / 2u;
    else if (l->fast > 1u)
        share = GBF_AUDIO_BLOCK / l->fast;
    for (i = 0; i < l->sample_count; i++) {
        int kept = l->block_pos < share;

        if (l->fast == GBF_FAST_OFF)
            kept = 1;
        if (++l->block_pos == GBF_AUDIO_BLOCK)
            l->block_pos = 0;
        if (!kept || queued + keep >= l->audio_cap)
            continue;
        l->samples[keep * 2u] = l->samples[i * 2u];
        l->samples[keep * 2u + 1u] = l->samples[i * 2u + 1u];
        keep++;
    }
    if (keep > 0u && l->host.audio_push != NULL)
        l->host.audio_push(l->host.user, l->samples, keep);
    l->sample_count = 0;
}

static void on_sample(void *user, int16_t left, int16_t right)
{
    gbf_loop *l = user;

    l->samples[l->sample_count * 2u] = left;
    l->samples[l->sample_count * 2u + 1u] = right;
    if (++l->sample_count == GBF_AUDIO_CHUNK)
        flush_samples(l);
}

uint64_t gbf_loop_timeline(const gbf_loop *l)
{
    return gb_clock_count(l->gb) + l->offset;
}

static void feed(gbf_loop *l, uint64_t timeline, unsigned what, uint8_t value)
{
    l->fed[what] = value;
    gb_audio_change(&l->audio, timeline, (gb_audio_what)what, value);
}

/* --- Core callbacks ------------------------------------------------------- */

static void on_vblank(void *user)
{
    gbf_loop *l = user;
    unsigned next = 3u - l->drawing - l->complete;

    if (l->frames_seen < 2u)
        l->frames_seen++;
    l->complete = l->drawing;
    l->drawing = next;
    l->frame_ended = 1;
    clear_frame(l->frames[next]);
    gb_set_framebuffer(l->gb, l->frames[next]);
    if (l->host.frame != NULL)
        l->host.frame(l->host.user, l->frames[l->complete]);
}

static void on_audio(void *user, uint64_t clock, gb_audio_what what,
                     uint8_t value)
{
    gbf_loop *l = user;

    l->reported[what] = value;
    if (l->host.audio_change != NULL)
        l->host.audio_change(l->host.user, clock, what, value);
    feed(l, clock + l->offset, (unsigned)what, value);
}

static void on_instruction(void *user, uint16_t pc, uint8_t opcode)
{
    gbf_loop *l = user;

    l->host.instruction(l->host.user, pc, opcode);
}

/* SameBoy counts clocks with the motor on and off and reports the share
 * at each VBlank (Core/timing.c:540, Core/rumble.c, GB_handle_rumble());
 * the core reports the edges, so the loop counts (D24). */
static void on_rumble(void *user, int on, uint64_t clock)
{
    gbf_loop *l = user;

    if (clock > l->rumble_last) {
        if (l->rumble_on)
            l->rumble_clocks += clock - l->rumble_last;
        l->rumble_last = clock;
    }
    l->rumble_on = on != 0;
    if (on)
        l->rumble_seen = 1;
}

static void lend(gbf_loop *l)
{
    gb_set_framebuffer(l->gb, l->frames[l->drawing]);
    gb_set_callbacks(l->gb, &l->callbacks);
    gb_set_hidden_layers(l->gb, l->layers);
}

/* --- Snapshots ------------------------------------------------------------ */

size_t gbf_loop_snapshot_size(size_t extra_size)
{
    return gb_core_size() + GBF_SHADOW_SIZE + extra_size;
}

static void save_snapshot(gbf_loop *l)
{
    uint8_t *s = l->snapshot;

    memcpy(s, (const void *)l->gb, l->core_size);
    s += l->core_size;
    memcpy(s, l->reported, GB_AUDIO_WHAT_COUNT);
    s[GB_AUDIO_WHAT_COUNT] = (uint8_t)l->rumble_on;
    s += GBF_SHADOW_SIZE;
    if (l->host.save_extra != NULL)
        l->host.save_extra(l->host.user, s);
    gbf_rewind_push(&l->rewind, l->snapshot);
}

/* After the core's state was put back: a state is taken where a frame
 * ended, with nothing drawn yet; the module, at the timeline's clock, is
 * fed the restored values that differ from those it holds (D18). */
static void restored(gbf_loop *l, uint64_t timeline)
{
    unsigned w;

    clear_frame(l->frames[l->drawing]);
    lend(l);
    gb_audio_advance(&l->audio, timeline);
    for (w = 0; w < GB_AUDIO_WHAT_COUNT; w++)
        if (l->reported[w] != l->fed[w])
            feed(l, timeline, w, l->reported[w]);
}

/* Puts back the snapshot in l->snapshot (D18). */
static void load_snapshot(gbf_loop *l)
{
    uint64_t timeline = gbf_loop_timeline(l);
    const uint8_t *s = l->snapshot;

    memcpy((void *)l->gb, s, l->core_size);
    s += l->core_size;
    l->offset = timeline - gb_clock_count(l->gb);
    memcpy(l->reported, s, GB_AUDIO_WHAT_COUNT);
    l->rumble_on = s[GB_AUDIO_WHAT_COUNT] != 0u;
    s += GBF_SHADOW_SIZE;
    if (l->host.load_extra != NULL)
        l->host.load_extra(l->host.user, s);
    restored(l, timeline);
}

gb_status gbf_loop_load_state(gbf_loop *l, const uint8_t *state, size_t size)
{
    uint64_t timeline = gbf_loop_timeline(l);
    gb_status status = gb_load_state(l->gb, state, size);
    unsigned w;

    if (status != GB_OK)
        return status;
    /* Modulo 2^64 when the state's clock is ahead of the timeline: the
     * timeline still reads as before and moves on with the core. */
    l->offset = timeline - gb_clock_count(l->gb);
    for (w = 0; w < GB_AUDIO_WHAT_COUNT; w++)
        l->reported[w] = gb_mixer_value(l->gb, (gb_audio_what)w);
    l->rumble_on = gb_motor_line(l->gb);
    l->rumble_seen |= l->rumble_on;
    /* rumble_last needs no setting: gbf_loop_frame() starts it at the
     * core's clock before it runs (review of PR #161, S2). */
    restored(l, timeline);
    return GB_OK;
}

/* --- Set-up --------------------------------------------------------------- */

int gbf_loop_init(gbf_loop *l, void *core_memory, const gbf_host *host,
                  void *rewind_memory, size_t rewind_size, size_t rewind_frames)
{
    memset(l, 0, sizeof *l);
    if (host == NULL || host->audio_queued == NULL)
        return -1;
    l->host = *host;
    l->audio_target = GBF_AUDIO_TARGET;
    l->audio_cap = GBF_AUDIO_CAP;
    l->core_size = gb_core_size();
    l->model = host->model != 0 ? host->model : GB_MODEL_DMG_B;
    l->next_model = l->model;
    if (gb_init(core_memory, l->core_size, l->model, &l->gb) != GB_OK)
        return -1;
    if (gb_audio_init(&l->audio, GBF_AUDIO_RATE, on_sample, l) != 0)
        return -1;
    if (rewind_memory != NULL) {
        size_t snap = gbf_loop_snapshot_size(host->extra_size);
        /* The snapshot buffer after the rewind's memory, aligned as the
         * start: a multiple of the largest alignment of its records. */
        size_t room = rewind_size >= snap ? rewind_size - snap : 0u;
        if (gbf_rewind_init(&l->rewind, rewind_memory, room, snap,
                            rewind_frames)
            != 0)
            return -1;
        l->snapshot = (uint8_t *)rewind_memory + room;
        l->rewind_enabled = 1;
    }
    l->callbacks.user = l;
    l->callbacks.vblank = on_vblank;
    l->callbacks.audio = on_audio;
    l->callbacks.rumble = on_rumble;
    if (host->instruction != NULL)
        l->callbacks.instruction = on_instruction;
    l->drawing = 0;
    l->complete = 1;
    clear_frame(l->frames[0]);
    return 0;
}

gb_core_t *gbf_loop_core(gbf_loop *l)
{
    return l->gb;
}

int gbf_loop_set_model(gbf_loop *l, gb_model model)
{
    if (gbf_model_label(model) == NULL)
        return -1;
    l->next_model = model;
    return 0;
}

gb_model gbf_loop_model(const gbf_loop *l)
{
    return l->model;
}

gb_status gbf_loop_load(gbf_loop *l, const uint8_t *rom, size_t rom_size,
                        const uint8_t *boot_rom, size_t boot_size)
{
    uint64_t timeline = gbf_loop_timeline(l);
    gb_status status;

    /* A boot ROM the core would refuse is refused before the cartridge
     * changes, so a failed load leaves the loop as it was. */
    if (boot_rom != NULL && boot_size != GB_DMG_BOOT_ROM_SIZE)
        return GB_ERR_BAD_ROM;
    /* As gb-romtest: the callbacks are lent after the ROM, so the core
     * reports the values it starts with at the reset (gb_audio.h). */
    gb_set_callbacks(l->gb, NULL);
    status = gb_load_rom(l->gb, rom, rom_size);
    if (status != GB_OK) {
        lend(l); /* the previous ROM, if any, runs on as before */
        return status;
    }
    if (l->next_model != l->model) {
        /* Another model is another core (docs/research/phase-12.md, D7,
         * D23): gb_init() again on the same memory, then the ROM the
         * core above has just accepted, which no model refuses. Every
         * model gbf_loop_set_model() takes is one gb_init() runs
         * (tests/frontend/test_model.c), so neither call fails here. */
        (void)gb_init(l->gb, l->core_size, l->next_model, &l->gb);
        (void)gb_load_rom(l->gb, rom, rom_size);
        l->model = l->next_model;
    }
    (void)gb_load_boot_rom(l->gb, boot_rom, boot_size);
    /* A new ROM starts the module afresh, its values at 0 as the core's
     * (gb_audio_reset(), before gb_reset()), and the rewind buffer empty:
     * its states hold the previous ROM. */
    l->offset = timeline - gb_clock_count(l->gb);
    gb_audio_reset(&l->audio, timeline);
    memset(l->fed, 0, sizeof l->fed);
    l->frames_seen = 0;
    l->rumble_seen = 0;
    clear_frame(l->frames[l->drawing]);
    gbf_loop_reset(l);
    if (l->rewind_enabled)
        gbf_rewind_clear(&l->rewind);
    return GB_OK;
}

void gbf_loop_reset(gbf_loop *l)
{
    uint64_t timeline = gbf_loop_timeline(l);
    unsigned w;

    lend(l);
    gb_audio_advance(&l->audio, timeline);
    /* The core starts its values at 0 and reports those its state holds,
     * at clock 0 (gb.h): the module follows from the same point. */
    for (w = 0; w < GB_AUDIO_WHAT_COUNT; w++) {
        l->reported[w] = 0;
        if (l->fed[w] != 0u)
            feed(l, timeline, w, 0);
    }
    l->rumble_on = 0;
    gb_reset(l->gb);
    l->offset = timeline - gb_clock_count(l->gb);
    l->rumble_last = gb_clock_count(l->gb);
    /* The player's pause ends, as SameBoy's Mod+R ends it
     * (SDL/main.c:569-573); the menu's and the dialog's stay. */
    gbf_loop_set_paused(l, GBF_PAUSE_USER, 0);
}

gb_status gbf_loop_reset_boot(gbf_loop *l, const uint8_t *boot_rom,
                              size_t boot_size)
{
    if (boot_rom != NULL && boot_size != GB_DMG_BOOT_ROM_SIZE)
        return GB_ERR_BAD_ROM;
    (void)gb_load_boot_rom(l->gb, boot_rom, boot_size);
    gbf_loop_reset(l);
    return GB_OK;
}

/* --- Running -------------------------------------------------------------- */

static void step_frame(gbf_loop *l)
{
    l->frame_ended = 0;
    while (!l->frame_ended) {
        gb_cpu_regs regs;
        uint8_t pressed;

        gb_get_cpu_regs(l->gb, &regs);
        if (l->host.boundary(l->host.user, regs.pc, gb_clock_count(l->gb),
                             &pressed))
            gb_set_joypad(l->gb, pressed);
        if (gb_step(l->gb) == 0u)
            break;
    }
}

uint32_t gbf_loop_frame(gbf_loop *l)
{
    uint64_t start = gb_clock_count(l->gb);
    uint64_t end;

    l->rumble_clocks = 0;
    l->rumble_last = start;
    if (l->host.boundary != NULL)
        step_frame(l);
    else
        (void)gb_run_frame(l->gb);
    end = gb_clock_count(l->gb);
    gb_audio_advance(&l->audio, end + l->offset);
    flush_samples(l);
    if (l->rumble_on && end > l->rumble_last)
        l->rumble_clocks += end - l->rumble_last;
    /* As SameBoy, only for a cartridge whose motor has run (its
     * GB_handle_rumble() reports only for one with a motor). */
    if (l->host.rumble != NULL && l->rumble_seen && end > start)
        l->host.rumble(
            l->host.user,
            (uint32_t)(l->rumble_clocks * GBF_RUMBLE_FULL / (end - start)));
    if (l->rewind_enabled)
        save_snapshot(l);
    return (uint32_t)(end - start);
}

unsigned gbf_loop_rewind(gbf_loop *l, unsigned frames)
{
    unsigned gone = 0;

    if (!l->rewind_enabled || gbf_rewind_count(&l->rewind) == 0u)
        return 0;
    /* The newest state is the present: going back n frames restores the
     * one n before it. */
    (void)gbf_rewind_pop(&l->rewind, l->snapshot);
    while (gone < frames && gbf_rewind_pop(&l->rewind, l->snapshot))
        gone++;
    load_snapshot(l);
    return gone;
}

unsigned gbf_loop_pace(gbf_loop *l, unsigned max_frames)
{
    unsigned run = 0;

    if (l->paused || max_frames == 0u)
        return 0;
    if (l->rewinding) {
        /* SameBoy's loop (SDL/main.c:1276-1290) pops the present and the
         * frame before it (and one more with fast forward), and runs one
         * frame, which stores the present again: the buffer loses the
         * frame it went back to, so from the second call on each call
         * shows the frame before the last one shown (two before). */
        if (gbf_loop_rewind(l, l->fast != GBF_FAST_OFF ? 2u : 1u) == 0u)
            return 0;
        (void)gbf_loop_frame(l);
        return 1;
    }
    while (run < max_frames
           && (l->fast == GBF_FAST_UNCAPPED
               || l->host.audio_queued(l->host.user) < l->audio_target)) {
        (void)gbf_loop_frame(l);
        run++;
    }
    return run;
}

const gb_pixel *gbf_loop_picture(const gbf_loop *l)
{
    return l->frames_seen > 0u ? l->frames[l->complete] : NULL;
}

const gb_pixel *gbf_loop_previous_picture(const gbf_loop *l)
{
    unsigned previous = 3u - l->drawing - l->complete;

    return l->frames_seen > 1u ? l->frames[previous] : NULL;
}

/* --- Settings ------------------------------------------------------------- */

void gbf_loop_set_joypad(gbf_loop *l, uint8_t pressed)
{
    gb_set_joypad(l->gb, pressed);
}

void gbf_loop_set_fast_forward(gbf_loop *l, uint8_t speed)
{
    l->fast = speed;
    l->block_pos = 0;
}

void gbf_loop_set_audio_queue(gbf_loop *l, size_t target, size_t cap)
{
    /* Past the cap samples are dropped: with less room than a frame's
     * samples above the target, the queue would never reach the target
     * and the loop would run unthrottled. A chunk, more than two frames'
     * worth, is the least room left. */
    l->audio_target = target;
    l->audio_cap =
        cap > target + GBF_AUDIO_CHUNK ? cap : target + GBF_AUDIO_CHUNK;
}

void gbf_loop_set_rewinding(gbf_loop *l, int on)
{
    l->rewinding = on != 0;
}

int gbf_loop_paused(const gbf_loop *l, uint8_t reason)
{
    return (l->paused & reason) != 0u;
}

void gbf_loop_set_paused(gbf_loop *l, uint8_t reason, int on)
{
    if (on)
        l->paused = (uint8_t)(l->paused | reason);
    else
        l->paused = (uint8_t)(l->paused & ~(unsigned)reason);
}

void gbf_loop_set_hidden_layers(gbf_loop *l, uint8_t layers)
{
    l->layers = layers;
    gb_set_hidden_layers(l->gb, layers);
}

void gbf_loop_set_muted(gbf_loop *l, uint8_t channels)
{
    gb_audio_advance(&l->audio, gbf_loop_timeline(l));
    gb_audio_set_muted(&l->audio, channels);
}
