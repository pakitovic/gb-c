/*
 * hub.c - one to four loops on a Four Player Adapter (hub.h;
 * docs/research/phase-17.md, D3, D8, and B2, B4, B5).
 */
#include "hub.h"

/* l is in the session: no rewind, the player's pause and the speed of with, a
 * loop of the session, and its frame counted from here on. */
static void join(gbf_loop *l, const gbf_loop *with)
{
    gbf_loop_set_paused(l, GBF_PAUSE_USER,
                        gbf_loop_paused(with, GBF_PAUSE_USER));
    gbf_loop_set_fast_forward(l, with->fast);
    gbf_loop_hold_rewind(l, 1);
    gbf_loop_begin_frame(l);
}

/* The loop on the lowest port, or NULL. */
static const gbf_loop *first(const gbf_hub *h)
{
    unsigned port;

    for (port = 0; port < GB_DMG07_PORTS; port++)
        if (h->loop[port] != NULL)
            return h->loop[port];
    return NULL;
}

int gbf_hub_init(gbf_hub *h, gbf_loop *const loop[GB_DMG07_PORTS])
{
    gb_dmg07_t adapter;
    unsigned port;

    gb_dmg07_init(&adapter);
    for (port = 0; port < GB_DMG07_PORTS; port++) {
        if (loop[port] != NULL
            && gb_dmg07_plug(&adapter, port, loop[port]->gb) != GB_OK)
            return -1;
    }
    h->adapter = adapter;
    for (port = 0; port < GB_DMG07_PORTS; port++)
        h->loop[port] = loop[port];
    for (port = 0; port < GB_DMG07_PORTS; port++)
        if (h->loop[port] != NULL)
            join(h->loop[port], first(h));
    return 0;
}

int gbf_hub_plug(gbf_hub *h, unsigned port, gbf_loop *l)
{
    const gbf_loop *with = first(h);
    gbf_loop *was;

    if (port >= GB_DMG07_PORTS
        || gb_dmg07_plug(&h->adapter, port, l != NULL ? l->gb : NULL) != GB_OK)
        return -1;
    was = h->loop[port];
    h->loop[port] = l;
    if (was != NULL)
        gbf_loop_hold_rewind(was, 0);
    if (l != NULL)
        join(l, with != NULL ? with : l);
    return 0;
}

int gbf_hub_restart(gbf_hub *h)
{
    return gbf_hub_init(h, h->loop);
}

void gbf_hub_end(gbf_hub *h)
{
    unsigned port;

    for (port = 0; port < GB_DMG07_PORTS; port++)
        (void)gbf_hub_plug(h, port, NULL);
}

void gbf_hub_set_paused(gbf_hub *h, uint8_t reason, int on)
{
    unsigned port;

    for (port = 0; port < GB_DMG07_PORTS; port++)
        if (h->loop[port] != NULL)
            gbf_loop_set_paused(h->loop[port], reason, on);
}

void gbf_hub_set_fast_forward(gbf_hub *h, uint8_t speed)
{
    unsigned port;

    for (port = 0; port < GB_DMG07_PORTS; port++)
        if (h->loop[port] != NULL)
            gbf_loop_set_fast_forward(h->loop[port], speed);
}

unsigned gbf_hub_pace(gbf_hub *h, unsigned active, unsigned max_frames,
                      unsigned frames[GB_DMG07_PORTS])
{
    const gbf_loop *l = active < GB_DMG07_PORTS ? h->loop[active] : NULL;
    unsigned port;

    for (port = 0; port < GB_DMG07_PORTS; port++)
        frames[port] = 0;
    for (port = 0; port < GB_DMG07_PORTS; port++)
        if (h->loop[port] != NULL && h->loop[port]->paused)
            return 0;
    if (l == NULL)
        return 0;
    while (frames[active] < max_frames
           && (l->fast == GBF_FAST_UNCAPPED
               || l->host.audio_queued(l->host.user) < l->audio_target)) {
        unsigned before = frames[active];

        while (frames[active] == before) {
            int ended;

            port = gbf_hub_step(h, &ended);
            frames[port] += ended ? 1u : 0u;
        }
    }
    return frames[active];
}

unsigned gbf_hub_step(gbf_hub *h, int *frame_ended)
{
    unsigned port = gb_dmg07_next(&h->adapter);
    gbf_loop *l = h->loop[port];

    if (gbf_loop_begin_turn(l))
        gbf_loop_held(l, GB_DMG07_HELD_CLOCKS, gb_dmg07_hold(&h->adapter));
    else
        (void)gb_dmg07_step(&h->adapter);
    *frame_ended = gbf_loop_end_turn(l);
    return port;
}

const gb_dmg07_t *gbf_hub_adapter(const gbf_hub *h)
{
    return &h->adapter;
}

gb_status gbf_hub_load_state(gbf_hub *h,
                             const uint8_t *const state[GB_DMG07_PORTS],
                             const size_t size[GB_DMG07_PORTS],
                             const uint8_t *const host[GB_DMG07_PORTS],
                             const size_t host_size[GB_DMG07_PORTS],
                             const uint8_t *block, size_t block_size)
{
    gb_dmg07_t adapter = h->adapter;
    gb_status status;
    unsigned port;

    if (!gb_dmg07_load_state(&adapter, block, block_size))
        return GB_ERR_BAD_STATE;
    for (port = 0; port < GB_DMG07_PORTS; port++) {
        if (h->loop[port] == NULL)
            continue;
        status = gbf_loop_load_state(h->loop[port], state[port], size[port],
                                     host[port], host_size[port]);
        if (status != GB_OK)
            return status;
        /* The frame in progress is counted from the state on. */
        gbf_loop_begin_frame(h->loop[port]);
    }
    h->adapter = adapter;
    return GB_OK;
}
