/*
 * loop.c - the frontend's loop with no SDL (loop.h;
 * docs/research/phase-9.md, D18, D19, D20, D24).
 */
#include "loop.h"

#include "model.h"

#include <string.h>

#define FRAME_PIXELS ((size_t)GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT)

static int is_sgb(const gbf_loop *l)
{
    return l->model == GB_MODEL_SGB_NTSC || l->model == GB_MODEL_SGB_PAL
           || l->model == GB_MODEL_SGB2;
}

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

    /* An SGB plays nothing of the Game Boy until it shows it (SameBoy
     * GB_apu_run(), Core/apu.c:384): its start's jingle until then
     * (render_jingle(), Core/sgb.c:870). */
    if (is_sgb(l) && !gb_sgb_shows(&l->sgb))
        left = right = gb_sgb_jingle(&l->sgb, GBF_AUDIO_RATE);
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
    /* An SGB's frame is handed over with the library's picture. */
    if (l->host.frame != NULL && !is_sgb(l))
        l->host.frame(l->host.user, l->frames[l->complete]);
}

/* The ICD interface: the library is the host (gb_sgb.h). It answers a
 * JOYP write on the four lines inside the write, as SameBoy's HLE does
 * (GB_sgb_write() then GB_update_joyp(), Core/memory.c). The core calls
 * these on the SGB models only. */
static void on_joyp_write(void *user, uint8_t value)
{
    gbf_loop *l = user;

    gb_icd_set_joyp(l->gb, gb_sgb_joyp_write(&l->sgb, value));
}

static void on_icd_pixel(void *user, uint8_t pixel)
{
    gb_sgb_pixel(&((gbf_loop *)user)->sgb, pixel);
}

static void on_icd_hreset(void *user)
{
    gb_sgb_hreset(&((gbf_loop *)user)->sgb);
}

static void on_icd_vreset(void *user)
{
    gb_sgb_vreset(&((gbf_loop *)user)->sgb);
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
    return gb_core_size() + GBF_SHADOW_SIZE + sizeof(gb_sgb_t) + extra_size;
}

static void save_snapshot(gbf_loop *l)
{
    uint8_t *s = l->snapshot;

    memcpy(s, (const void *)l->gb, l->core_size);
    s += l->core_size;
    memcpy(s, l->reported, GB_AUDIO_WHAT_COUNT);
    s[GB_AUDIO_WHAT_COUNT] = (uint8_t)l->rumble_on;
    s += GBF_SHADOW_SIZE;
    memcpy(s, &l->sgb, sizeof l->sgb);
    s += sizeof l->sgb;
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
    /* The library's picture before the one shown is of another moment:
     * none to blend with until the next is composed. */
    if (l->sgb_seen > 1u)
        l->sgb_seen = 1u;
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
    memcpy(&l->sgb, s, sizeof l->sgb);
    s += sizeof l->sgb;
    if (l->host.load_extra != NULL)
        l->host.load_extra(l->host.user, s);
    restored(l, timeline);
}

gb_status gbf_loop_load_state(gbf_loop *l, const uint8_t *state, size_t size,
                              const uint8_t *host, size_t host_size)
{
    uint64_t timeline = gbf_loop_timeline(l);
    gb_status status;
    unsigned w;

    /* The library's state first, on a copy: a block refused leaves the
     * core as it was, and the core's refusal the library. */
    if (is_sgb(l)) {
        gb_sgb_t *copy = &l->sgb_copy;

        *copy = l->sgb;
        if (!gb_sgb_load_state(copy, host, host_size))
            return GB_ERR_BAD_STATE;
        status = gb_load_state(l->gb, state, size);
        if (status != GB_OK)
            return status;
        l->sgb = *copy;
    } else {
        if (host_size != 0u)
            return GB_ERR_BAD_STATE;
        status = gb_load_state(l->gb, state, size);
        if (status != GB_OK)
            return status;
    }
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
    if (gb_audio_init(&l->audio, GBF_AUDIO_RATE, on_sample, l) != 0
        || gb_audio_set_clock_rate(&l->audio, gb_clock_rate(l->model)) != 0)
        return -1;
    gb_sgb_reset(&l->sgb);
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
    l->callbacks.joyp_write = on_joyp_write;
    l->callbacks.icd_pixel = on_icd_pixel;
    l->callbacks.icd_hreset = on_icd_hreset;
    l->callbacks.icd_vreset = on_icd_vreset;
    if (host->instruction != NULL)
        l->callbacks.instruction = on_instruction;
    l->drawing = 0;
    l->complete = 1;
    clear_frame(l->frames[0]);
    clear_frame(l->frames[1]);
    return 0;
}

gb_core_t *gbf_loop_core(gbf_loop *l)
{
    return l->gb;
}

gb_sgb_t *gbf_loop_sgb(gbf_loop *l)
{
    return is_sgb(l) ? &l->sgb : NULL;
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
        /* Every model's rate is one the module takes at 48 kHz. */
        (void)gb_audio_set_clock_rate(&l->audio, gb_clock_rate(l->model));
    }
    (void)gb_load_boot_rom(l->gb, boot_rom, boot_size);
    l->rom = rom;
    l->rom_size = rom_size;
    l->boot = boot_rom != NULL;
    /* A new ROM starts the module afresh, its values at 0 as the core's
     * (gb_audio_reset(), before gb_reset()), and the rewind buffer empty:
     * its states hold the previous ROM. */
    l->offset = timeline - gb_clock_count(l->gb);
    gb_audio_reset(&l->audio, timeline);
    memset(l->fed, 0, sizeof l->fed);
    l->frames_seen = 0;
    l->rumble_seen = 0;
    gbf_loop_reset(l);
    if (l->rewind_enabled)
        gbf_rewind_clear(&l->rewind);
    return GB_OK;
}

void gbf_loop_reset(gbf_loop *l)
{
    uint64_t timeline = gbf_loop_timeline(l);
    uint8_t held[GB_SGB_PLAYERS_MAX];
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
    /* The console starts with the Game Boy, its 106 held frames included
     * (gb_sgb.h). With no boot ROM to send the header over the wire, the
     * library gets it by hand (docs/research/phase-13.md, D9). */
    memcpy(held, l->sgb.buttons, sizeof held);
    gb_sgb_reset(&l->sgb);
    if (is_sgb(l)) {
        /* The controllers stay as they are held, as the core's buttons
         * do (gb.h) and SameBoy's keys (GB_reset_internal() leaves its
         * unsaved section alone, Core/gb.c:1715). */
        for (w = 0; w < GB_SGB_PLAYERS_MAX; w++)
            gb_sgb_set_buttons(&l->sgb, w, held[w]);
        /* The frames handed over while the console holds the CPU are
         * ones the core never wrote, and the library's pictures start
         * again with it. */
        clear_frame(l->frames[l->drawing]);
        clear_frame(l->frames[l->complete]);
        l->sgb_seen = 0;
        if (!l->boot && l->rom_size >= 0x0104u + GB_SGB_HEADER_SIZE)
            gb_sgb_set_header(&l->sgb, l->rom + 0x0104u);
        gb_icd_set_joyp(l->gb, gb_sgb_lines(&l->sgb));
    }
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
    l->boot = boot_rom != NULL;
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
            gbf_loop_set_joypad(l, pressed);
        if (gb_step(l->gb) == 0u)
            break;
    }
}

/* A frame begins: what its end reports is counted from here. */
static void begin_frame(gbf_loop *l)
{
    l->frame_start = gb_clock_count(l->gb);
    l->rumble_clocks = 0;
    l->rumble_last = l->frame_start;
    l->frame_ended = 0;
}

/* The core has run to a frame's end, or as far as it was asked to: the
 * samples go to the host, an SGB's picture is composed, the motor's share
 * is reported and the rewind takes its snapshot. */
static void end_frame(gbf_loop *l)
{
    uint64_t start = l->frame_start, end = gb_clock_count(l->gb);

    gb_audio_advance(&l->audio, end + l->offset);
    flush_samples(l);
    if (is_sgb(l) && l->frame_ended) {
        /* After the step in which the frame ended (gb_sgb.h), and after
         * the frame's samples: SameBoy counts its start where it renders
         * the picture, at the frame's end (GB_sgb_render(), Core/sgb.c:
         * 590), so the frame whose picture is the first shown is still
         * silent. */
        l->sgb_complete ^= 1u;
        gb_sgb_frame(&l->sgb, l->sgb_pictures[l->sgb_complete]);
        if (l->sgb_seen < 2u)
            l->sgb_seen++;
        if (l->host.frame != NULL)
            l->host.frame(l->host.user, l->frames[l->complete]);
    }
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
}

uint32_t gbf_loop_frame(gbf_loop *l)
{
    uint64_t before = gbf_loop_timeline(l);

    begin_frame(l);
    if (is_sgb(l) && gb_sgb_holds_cpu(&l->sgb)) {
        /* No core runs (SameBoy GB_run(), Core/gb.c:1197-1205): the
         * frame's time passes on the timeline alone. */
        l->offset += GB_CLOCKS_PER_FRAME;
        l->frame_ended = 1;
    } else if (l->host.boundary != NULL) {
        step_frame(l);
    } else {
        (void)gb_run_frame(l->gb);
    }
    end_frame(l);
    return (uint32_t)(gbf_loop_timeline(l) - before);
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

/* --- Two linked consoles ---------------------------------------------------
 */

/* The cable's two moments (gb/gb_link.h), from each core's callbacks. */
static void on_serial_bit_start(void *user, int bit)
{
    gbf_loop *l = user;

    gb_link_bit_start(l->link, l->console, bit);
}

static int on_serial_bit_end(void *user)
{
    gbf_loop *l = user;

    return gb_link_bit_end(l->link, l->console);
}

int gbf_pair_init(gbf_pair *p, gbf_loop *first, gbf_loop *second)
{
    gb_link_t link;
    unsigned c;

    if (first->rewind_enabled || second->rewind_enabled
        || gb_link_init(&link, first->gb, second->gb) != GB_OK)
        return -1;
    p->link = link;
    p->loop[0] = first;
    p->loop[1] = second;
    for (c = 0; c < GB_LINK_CONSOLES; c++) {
        gbf_loop *l = p->loop[c];

        l->link = &p->link;
        l->console = c;
        l->callbacks.serial_bit_start = on_serial_bit_start;
        l->callbacks.serial_bit_end = on_serial_bit_end;
        gb_set_callbacks(l->gb, &l->callbacks);
        begin_frame(l);
    }
    return 0;
}

unsigned gbf_pair_step(gbf_pair *p, int *frame_ended)
{
    unsigned console = gb_link_next(&p->link);
    gbf_loop *l = p->loop[console];

    if (is_sgb(l) && gb_sgb_holds_cpu(&l->sgb)) {
        /* No instruction runs, as in gbf_loop_frame(): the console's
         * turn passes on the timeline and in the session alone, and a
         * frame's worth of turns ends a frame. */
        l->offset += GB_LINK_HELD_CLOCKS;
        l->frame_ended = gb_link_hold(&p->link);
        *frame_ended = l->frame_ended;
        if (l->frame_ended) {
            end_frame(l);
            begin_frame(l);
        }
        return console;
    }
    if (l->host.boundary != NULL) {
        gb_cpu_regs regs;
        uint8_t pressed;

        gb_get_cpu_regs(l->gb, &regs);
        if (l->host.boundary(l->host.user, regs.pc, gb_clock_count(l->gb),
                             &pressed))
            gbf_loop_set_joypad(l, pressed);
    }
    (void)gb_link_step(&p->link);
    *frame_ended = l->frame_ended;
    if (l->frame_ended) {
        end_frame(l);
        begin_frame(l);
    }
    return console;
}

gb_link_t *gbf_pair_link(gbf_pair *p)
{
    return &p->link;
}

gb_status gbf_pair_load_state(gbf_pair *p,
                              const uint8_t *const state[GB_LINK_CONSOLES],
                              const size_t size[GB_LINK_CONSOLES],
                              const uint8_t *const host[GB_LINK_CONSOLES],
                              const size_t host_size[GB_LINK_CONSOLES],
                              const uint8_t *cable, size_t cable_size)
{
    gb_link_t link = p->link;
    gb_status status;
    unsigned c;

    if (!gb_link_load_state(&link, cable, cable_size))
        return GB_ERR_BAD_STATE;
    for (c = 0; c < GB_LINK_CONSOLES; c++) {
        status = gbf_loop_load_state(p->loop[c], state[c], size[c], host[c],
                                     host_size[c]);
        if (status != GB_OK)
            return status;
        /* The frame in progress is counted from the state on. */
        begin_frame(p->loop[c]);
    }
    p->link = link;
    return GB_OK;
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

const uint16_t *gbf_loop_sgb_picture(const gbf_loop *l)
{
    return is_sgb(l) && l->sgb_seen > 0u ? l->sgb_pictures[l->sgb_complete]
                                         : NULL;
}

const uint16_t *gbf_loop_sgb_previous_picture(const gbf_loop *l)
{
    return is_sgb(l) && l->sgb_seen > 1u ? l->sgb_pictures[!l->sgb_complete]
                                         : NULL;
}

void gbf_loop_set_joypad(gbf_loop *l, uint8_t pressed)
{
    gbf_loop_set_buttons(l, 0u, pressed);
}

void gbf_loop_set_buttons(gbf_loop *l, unsigned player, uint8_t pressed)
{
    if (!is_sgb(l)) {
        if (player == 0u)
            gb_set_joypad(l->gb, pressed);
        return;
    }
    gb_sgb_set_buttons(&l->sgb, player, pressed);
    gb_icd_set_joyp(l->gb, gb_sgb_lines(&l->sgb));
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
