/*
 * hub.c - one to four loops on a Four Player Adapter (hub.h;
 * docs/research/phase-17.md, D3, D8).
 */
#include "hub.h"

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
    for (port = 0; port < GB_DMG07_PORTS; port++) {
        h->loop[port] = loop[port];
        if (loop[port] == NULL)
            continue;
        gbf_loop_hold_rewind(loop[port], 1);
        gbf_loop_begin_frame(loop[port]);
    }
    return 0;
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
