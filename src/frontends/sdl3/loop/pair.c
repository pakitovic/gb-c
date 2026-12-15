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
        gbf_loop_begin_frame(l);
    }
    return 0;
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
