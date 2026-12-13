/*
 * border.c - the borrowed Super Game Boy border. See border.h.
 */
#include "border.h"

#include <string.h>

/* The throwaway core runs unpaced and its samples are dropped. */
static size_t queue_never_fills(void *user)
{
    (void)user;
    return 0;
}

int gbf_border_borrow(gbf_loop *spare, void *core_memory, const uint8_t *rom,
                      size_t rom_size, const uint8_t *boot, size_t boot_size,
                      uint16_t *picture)
{
    gbf_host host;
    unsigned frame;

    if (rom == NULL || rom_size <= 0x0146u || rom[0x0146u] != 0x03u)
        return 0;
    memset(&host, 0, sizeof host);
    host.audio_queued = queue_never_fills;
    host.model = GB_MODEL_SGB_NTSC;
    if (gbf_loop_init(spare, core_memory, &host, NULL, 0, 0) != 0
        || gbf_loop_load(spare, rom, rom_size, boot, boot_size) != GB_OK)
        return 0;
    for (frame = 0; frame < GBF_BORDER_FRAMES; frame++) {
        (void)gbf_loop_frame(spare);
        /* The first one, the frame its transfer is read, as SameBoy
         * copies its pending border when border_animation starts
         * (Core/gb.c:303-307). */
        if (gb_sgb_border_changing(gbf_loop_sgb(spare))) {
            memset(picture, 0, GBF_SGB_PIXELS * sizeof *picture);
            gb_sgb_border_picture(gbf_loop_sgb(spare), picture);
            return 1;
        }
    }
    return 0;
}
