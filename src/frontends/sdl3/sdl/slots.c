/*
 * slots.c - the ten save-state slots of each ROM (app.h;
 * docs/research/phase-11.md, D6; docs/ROADMAP.md, phase 11).
 *
 * Slot N is a file beside the ROM's .sav, its extension .s0 to .s9 in
 * place of .sav (gb_persist_state_path()), as SameBoy's SDL frontend names
 * its slots (SDL/main.c, handle_pending_command()). It holds the
 * persistence library's envelope (magic, version, the ROM's SHA-256 and the
 * length; include/gb/gb_persist.h) around gb_save_state()'s bytes, and is
 * written atomically, so a crash while saving leaves the old state. On a
 * Super Game Boy the library's state follows the core's in the envelope
 * (gb_sgb_save_state(); docs/research/phase-13.md, D15), and the two load
 * as one. A printer on the port is the last part, and a slot loads with or
 * without one there, whichever it was saved with (gbf_printer_load_state();
 * docs/research/phase-18.md, C6).
 *
 * Loading goes through the loop (gbf_loop_load_state()), which restores the
 * frontend's side as the rewind does: the framebuffer, callbacks and layers
 * lent again, the output module fed the mixer values that changed and the
 * rumble line read back (D19). A file of another ROM or version, or a
 * damaged one, is refused and the game runs on untouched. The cartridge RAM
 * and the clock come back as saved (D5); the .sav policy (gbf_battery)
 * then writes the RAM it finds, as it does after any change, so the .sav
 * follows the state loaded, as SameBoy's does. Just before, the RAM the
 * core holds is copied to the .sav's name with ".bak" added
 * (gbf_battery_backup()), so loading an old state by mistake does not
 * lose the game's latest save (the maintainer's choice, 2026-12-11); a
 * copy that cannot be written stops the load, and a second load in a row
 * keeps the copy the first one made.
 *
 * On a Four Player Adapter a slot is the whole session's (four.c).
 */
#include "app.h"

#include "gb/gb_persist.h"
#include "gb/gb_sgb.h"

#include <stdio.h>

static int slot_path(gbs_app *app, unsigned slot, char *path, size_t size)
{
    const char *dir =
        app->options.saves_dir[0] != '\0' ? app->options.saves_dir : NULL;

    /* The console that opened the file the other runs has slots of its
     * own (docs/research/phase-14.md, the addendum of D12, A8). */
    if ((app->second_files
             ? gb_persist_second_state_path
             : gb_persist_state_path)(app->rom_path, dir, slot, path, size)
        != GB_PERSIST_OK) {
        gbs_error(app, "Path too long");
        return -1;
    }
    return 0;
}

void gbs_save_state(gbs_app *app, unsigned slot)
{
    const gb_core_t *gb = gbf_loop_core(app->loop);
    size_t size = gb_state_size(gb), host = gbf_loop_host_state_size(app->loop);
    size_t file_size = GB_PERSIST_STATE_HEADER_SIZE + size + host;
    char path[GBS_PATH];
    char text[32];
    uint8_t *file;

    if (!app->have_rom) {
        gbs_error(app, "No ROM loaded");
        return;
    }
    if (app->four != NULL) {
        gbs_four_save_state(app, slot);
        return;
    }
    if (slot_path(app, slot, path, sizeof path) != 0)
        return;
    file = SDL_malloc(file_size);
    if (file == NULL) {
        gbs_error(app, "Out of memory");
        return;
    }
    if (gb_persist_state_header(app->rom_sha256, size, file, file_size)
            != GB_PERSIST_OK
        || gb_save_state(gb, file + GB_PERSIST_STATE_HEADER_SIZE, size) != GB_OK
        || !gbf_loop_save_host_state(
            app->loop, file + GB_PERSIST_STATE_HEADER_SIZE + size, host)
        || gb_persist_write_file(path, file, file_size) != GB_PERSIST_OK) {
        gbs_error(app, "Cannot write\nthe state");
    } else {
        (void)snprintf(text, sizeof text, "State %u saved", slot);
        gbs_message(app, text);
    }
    SDL_free(file);
}

void gbs_load_state(gbs_app *app, unsigned slot)
{
    /* Room for a state of another ROM with up to 128 KiB more cartridge
     * RAM, the largest a header declares, so the envelope can call it
     * another ROM rather than too large (review of PR #161, S3), and for a
     * printer's part, with a printer here or not. */
    size_t capacity = GB_PERSIST_STATE_HEADER_SIZE
                      + gb_state_size(gbf_loop_core(app->loop)) + 0x20000u
                      + gb_sgb_state_size(gbf_loop_sgb(app->loop))
                      + GB_PRINTER_STATE_SIZE;
    const uint8_t *state = NULL, *host = NULL;
    size_t file_size = 0, state_size = 0, host_size = 0;
    gb_persist_status s;
    char path[GBS_PATH];
    char text[32];
    uint8_t *file;

    if (!app->have_rom) {
        gbs_error(app, "No ROM loaded");
        return;
    }
    if (app->four != NULL) {
        gbs_four_load_state(app, slot);
        return;
    }
    if (slot_path(app, slot, path, sizeof path) != 0)
        return;
    file = SDL_malloc(capacity);
    if (file == NULL) {
        gbs_error(app, "Out of memory");
        return;
    }
    s = gb_persist_read_file(path, file, capacity, &file_size);
    if (s == GB_PERSIST_OK)
        s = gb_persist_state_open(app->rom_sha256, file, file_size, &state,
                                  &state_size, &host, &host_size);
    if (s == GB_PERSIST_NOT_FOUND) {
        (void)snprintf(text, sizeof text, "No state %u", slot);
        gbs_error(app, text);
    } else if (s == GB_PERSIST_WRONG_ROM) {
        gbs_error(app, "State of\nanother ROM");
    } else if (s == GB_PERSIST_OK
               && gbf_battery_backup(app->battery, gbf_loop_core(app->loop),
                                     gbs_unix_time())
                      < 0) {
        gbs_error(app, "Cannot write\nthe .sav.bak");
    } else if (s != GB_PERSIST_OK
               || gbf_printer_load_state(app->loop, state, state_size, host,
                                         host_size)
                      != GB_OK) {
        gbs_error(app, "Damaged state\nor other version");
    } else {
        gbf_battery_state_loaded(app->battery, gbf_loop_core(app->loop));
        /* A6: the console alone moved; the cable stays plugged. */
        gbs_link_restarted(app);
        (void)snprintf(text, sizeof text, "State %u loaded", slot);
        gbs_message(app, text);
    }
    SDL_free(file);
}
