/*
 * scramble.c - pours garbage into a core for the save-state round trip
 * (scramble.h; docs/research/phase-11.md, D22).
 */
#include "scramble.h"

#include "core.h"

#include <stdlib.h>
#include <string.h>

int gbt_scramble_core(gb_core_t *gb, uint8_t pattern)
{
    struct gb_core *keep = malloc(sizeof *keep);

    if (keep == NULL)
        return 0;
    memcpy(keep, gb, sizeof *keep);
    memset(gb, pattern, sizeof *gb);

    /* What gb_init() chose: a load checks the state's model against it
     * and never sets it (docs/research/phase-12.md, D14). */
    gb->model = keep->model;

    /* What a state leaves out (M2): lent, or not emulated state. */
    gb->callbacks = keep->callbacks;
    gb->framebuffer = keep->framebuffer;
    memcpy(gb->layer_bg_mask, keep->layer_bg_mask, sizeof gb->layer_bg_mask);
    gb->layer_obj_mask = keep->layer_obj_mask;
    gb->power_on_seed = keep->power_on_seed;
    memcpy(gb->boot_rom, keep->boot_rom, sizeof gb->boot_rom);
    gb->boot_rom_loaded = keep->boot_rom_loaded;

    /* What gb_load_rom() reads off the header and the ROM (M2; D15). */
    gb->cart.rom = keep->cart.rom;
    gb->cart.rom_size = keep->cart.rom_size;
    gb->cart.rom_mask = keep->cart.rom_mask;
    gb->cart.ram_size = keep->cart.ram_size;
    gb->cart.mapper = keep->cart.mapper;
    gb->cart.battery = keep->cart.battery;
    gb->cart.rumble = keep->cart.rumble;
    gb->cart.rtc = keep->cart.rtc;
    gb->cart.mbc1m = keep->cart.mbc1m;
    gb->cart.mbc30 = keep->cart.mbc30;
    gb->cart.menu_first = keep->cart.menu_first;

    free(keep);
    return 1;
}
