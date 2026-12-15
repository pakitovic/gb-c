/*
 * pair.c - two loops joined by a cable (pair.h;
 * docs/research/phase-14.md, D6, D7, D9).
 */
#include "pair.h"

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

/* Plugs l's port into the cable: its core's two serial callbacks. */
static void plug(gbf_loop *l, gb_link_t *link, unsigned console)
{
    l->link = link;
    l->console = console;
    l->callbacks.serial_bit_start = link != NULL ? on_serial_bit_start : NULL;
    l->callbacks.serial_bit_end = link != NULL ? on_serial_bit_end : NULL;
    gb_set_callbacks(l->gb, &l->callbacks);
}

int gbf_pair_init(gbf_pair *p, gbf_loop *first, gbf_loop *second)
{
    gb_link_t link;
    unsigned c;

    if (gb_link_init(&link, first->gb, second->gb) != GB_OK)
        return -1;
    p->link = link;
    p->loop[0] = first;
    p->loop[1] = second;
    for (c = 0; c < GB_LINK_CONSOLES; c++) {
        gbf_loop_hold_rewind(p->loop[c], 1);
        plug(p->loop[c], &p->link, c);
        gbf_loop_begin_frame(p->loop[c]);
    }
    return 0;
}

void gbf_pair_end(gbf_pair *p)
{
    unsigned c;

    for (c = 0; c < GB_LINK_CONSOLES; c++) {
        plug(p->loop[c], NULL, 0);
        gbf_loop_hold_rewind(p->loop[c], 0);
    }
}

int gbf_pair_restart(gbf_pair *p, unsigned console)
{
    gbf_loop *l = p->loop[console & 1u], *other = p->loop[~console & 1u];
    gb_link_t probe;

    if (gb_link_init(&probe, p->loop[0]->gb, p->loop[1]->gb) != GB_OK)
        return -1;
    /* The loop's reset and loads lend its callbacks again, the cable's
     * two among them, and its rewind stays held: neither needs redoing.
     * The frame does: a pair never calls gbf_loop_frame(), which starts
     * one for a console alone after a state is loaded. */
    gb_link_restart(&p->link, console & 1u);
    gbf_loop_begin_frame(l);
    gbf_loop_set_paused(other, GBF_PAUSE_USER,
                        gbf_loop_paused(l, GBF_PAUSE_USER));
    return 0;
}

void gbf_pair_set_paused(gbf_pair *p, uint8_t reason, int on)
{
    gbf_loop_set_paused(p->loop[0], reason, on);
    gbf_loop_set_paused(p->loop[1], reason, on);
}

void gbf_pair_set_fast_forward(gbf_pair *p, uint8_t speed)
{
    gbf_loop_set_fast_forward(p->loop[0], speed);
    gbf_loop_set_fast_forward(p->loop[1], speed);
}

unsigned gbf_pair_pace(gbf_pair *p, unsigned max_frames,
                       unsigned frames[GB_LINK_CONSOLES])
{
    gbf_loop *first = p->loop[0];

    frames[0] = frames[1] = 0;
    if (first->paused || p->loop[1]->paused)
        return 0;
    while (frames[0] < max_frames
           && (first->fast == GBF_FAST_UNCAPPED
               || first->host.audio_queued(first->host.user)
                      < first->audio_target)) {
        unsigned before = frames[0];

        while (frames[0] == before) {
            int ended;
            unsigned c = gbf_pair_step(p, &ended);

            frames[c] += ended ? 1u : 0u;
        }
    }
    return frames[0];
}

unsigned gbf_pair_step(gbf_pair *p, int *frame_ended)
{
    unsigned console = gb_link_next(&p->link);
    gbf_loop *l = p->loop[console];

    if (gbf_loop_sgb(l) != NULL && gb_sgb_holds_cpu(&l->sgb)) {
        /* No instruction runs, as in gbf_loop_frame(): the console's
         * turn passes on the timeline and in the session alone, and a
         * frame's worth of turns ends a frame. */
        l->offset += GB_LINK_HELD_CLOCKS;
        l->frame_ended = gb_link_hold(&p->link);
        *frame_ended = l->frame_ended;
        if (l->frame_ended) {
            gbf_loop_end_frame(l);
            gbf_loop_begin_frame(l);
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
        gbf_loop_end_frame(l);
        gbf_loop_begin_frame(l);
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
        gbf_loop_begin_frame(p->loop[c]);
    }
    p->link = link;
    return GB_OK;
}
