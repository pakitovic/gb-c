/*
 * four.c - the Four Player Adapter in the player (app.h; docs/research/
 * phase-17.md, "Addendum: the SDL3 player with the adapter", B1 to B7).
 *
 * The console on port 1 is the first one, with its window, stream, menu,
 * settings and gamepads. Each of ports 2 to 4 has a gbs_app with a loop, a
 * core and a .sav of its own and nothing of SDL's: it runs the ROM in the
 * first's buffer (B2), its picture is a cell of the first's window
 * (video.c, B1) and its messages are shown there. The menu, the hotkeys and
 * every event are the first's; what they do to one console they do to the
 * active one (B3), which also has the keyboard and the sound (B4).
 *
 * The session is a gbf_hub (../loop/hub.h), which the main loop runs in
 * place of the first's loop while the adapter is plugged. A reset, another
 * ROM and a save-state slot are the whole session's (B2, B5, B7).
 */
#include "app.h"

#include "loop/hub_file.h"

#include <stdio.h>

gbs_app *gbs_screen(gbs_app *app)
{
    return app->four != NULL ? app->first : app;
}

gbs_app *gbs_active(gbs_app *app)
{
    return app->four != NULL ? app->four->port[app->first->focus] : app;
}

unsigned gbs_consoles(gbs_app *app, gbs_app *of[GB_DMG07_PORTS])
{
    unsigned count = 0, port;

    if (app->four == NULL || app->console != 0u) {
        of[0] = app;
        return 1;
    }
    for (port = 0; port < GB_DMG07_PORTS; port++)
        if (app->four->port[port] != NULL)
            of[count++] = app->four->port[port];
    return count;
}

unsigned gbs_four_plugged(const gbs_four *four)
{
    unsigned plugged = 0, port;

    for (port = 0; port < GB_DMG07_PORTS; port++)
        if (four->port[port] != NULL)
            plugged |= 1u << port;
    return plugged;
}

/* --- Plugging (B2) -------------------------------------------------------- */

/* A console for ports 2 to 4, with none of what the first's stands for.
 * NULL with no memory. */
static gbs_app *port_new(gbs_app *first, unsigned port)
{
    gbs_app *app = SDL_calloc(1, sizeof *app);

    if (app == NULL)
        return NULL;
    app->first = first;
    app->four = first->four;
    app->console = port;
    app->loop = SDL_malloc(sizeof *app->loop);
    app->core_memory = SDL_malloc(gb_core_size());
    app->battery = SDL_malloc(sizeof *app->battery);
    if (app->loop == NULL || app->core_memory == NULL || app->battery == NULL) {
        gbs_app_free(app);
        return NULL;
    }
    gbf_battery_close(app->battery);
    app->rom[0] = first->rom[0];
    app->rom[1] = first->rom[1];
    app->options = first->options;
    gbs_video_apply_options(app);
    return app;
}

static void port_free(gbs_app *app)
{
    app->rom[0] = app->rom[1] = NULL; /* the first's */
    gbs_app_free(app);
}

/* The first console goes into port 1 of an adapter just switched on, with
 * what it was doing, but for the rewind. 0, or -1 with a message. */
static int adapter_open(gbs_app *first)
{
    gbf_loop *loop[GB_DMG07_PORTS] = {NULL};
    gbs_four *four = SDL_calloc(1, sizeof *four);

    if (four == NULL) {
        gbs_error(first, "Out of memory");
        return -1;
    }
    /* Port 1's save is the .sav, and its game is on the .sa2 since a cable:
     * opened again it takes the .sav (B6). */
    if (gbf_battery_player(1, 0, first->second_files) == 0u) {
        SDL_free(four);
        gbs_error(first, "Game on the .sa2:\nopen the ROM again");
        return -1;
    }
    gbs_input_release(first);
    loop[0] = first->loop;
    if (gbf_hub_init(&four->hub, loop) != 0) {
        SDL_free(four);
        gbs_error(first, "No adapter: a model\nwith no link port");
        return -1;
    }
    four->port[0] = first;
    first->focus = 0;
    first->four = four;
    return 0;
}

void gbs_four_close(gbs_app *first, const char *why)
{
    gbs_four *four = first->four;
    unsigned port;

    if (four == NULL)
        return;
    gbf_hub_end(&four->hub);
    for (port = 1; port < GB_DMG07_PORTS; port++) {
        if (four->port[port] != NULL) {
            gbs_flush_battery(four->port[port]);
            port_free(four->port[port]);
        }
    }
    first->four = NULL;
    first->focus = 0;
    SDL_DestroySurface(four->grid);
    SDL_free(four);
    gbs_audio_clear(first);
    if (why != NULL)
        gbs_error(first, why);
    else
        gbs_message(first, "Adapter unplugged");
}

/* The console on port stops being there. */
static void unplug(gbs_app *first, unsigned port)
{
    gbs_four *four = first->four;
    gbs_app *app = four->port[port];
    char text[32];

    gbs_flush_battery(app);
    (void)gbf_hub_plug(&four->hub, port, NULL);
    if (first->focus == (int)port)
        gbs_four_show(first, 0);
    four->port[port] = NULL;
    port_free(app);
    if (gbs_four_plugged(four) == 1u) {
        gbs_four_close(first, NULL);
        return;
    }
    (void)snprintf(text, sizeof text, "Port %u unplugged", port + 1u);
    gbs_message(first, text);
}

int gbs_four_plug(gbs_app *first, unsigned port)
{
    gbs_app *app;
    char text[32];

    if (!first->have_rom) {
        gbs_error(first, "No ROM loaded");
        return -1;
    }
    if (first->peer != NULL) { /* it is on the same port */
        gbs_error(first, "Unplug the\nlink cable first");
        return -1;
    }
    if (first->printer != NULL) { /* and so is it (phase-18.md, C4) */
        gbs_error(first, "Unplug the\nprinter first");
        return -1;
    }
    if (first->four == NULL && adapter_open(first) != 0)
        return -1;
    app = port_new(first, port);
    /* It is what the first runs as: a "Model" changed since waits for the
     * session's reset (B5). */
    if (app != NULL)
        app->options.model = first->running;
    if (app == NULL || gbs_app_start_loop(app, 0) != 0
        || gbs_start_rom(app, first->rom_live, first->rom_size, first->rom_path)
               != 0
        || gbf_hub_plug(&first->four->hub, port, app->loop) != 0) {
        if (app != NULL)
            port_free(app);
        if (gbs_four_plugged(first->four) == 1u)
            gbs_four_close(first, NULL);
        gbs_error(first, "The console did\nnot start");
        return -1;
    }
    first->four->port[port] = app;
    (void)snprintf(text, sizeof text, "Port %u plugged", port + 1u);
    gbs_message(first, text);
    return 0;
}

void gbs_four_toggle(gbs_app *first, unsigned port)
{
    if (first->four != NULL && first->four->port[port] != NULL)
        unplug(first, port);
    else
        (void)gbs_four_plug(first, port);
}

/* --- The session's own (B2, B5) ------------------------------------------- */

void gbs_four_options(gbs_app *first)
{
    gbs_app *of[GB_DMG07_PORTS];
    unsigned count = gbs_consoles(first, of), i;

    for (i = 1; i < count; i++) {
        of[i]->options = first->options;
        gbs_video_apply_options(of[i]);
    }
}

void gbs_four_rom(gbs_app *first)
{
    gbs_app *of[GB_DMG07_PORTS];
    unsigned count = gbs_consoles(first, of), i;

    gbs_four_options(first);
    /* None is refused: the first took the same ROM as the same model. */
    for (i = 1; i < count; i++)
        (void)gbs_start_rom(of[i], first->rom_live, first->rom_size,
                            first->rom_path);
}

void gbs_four_restarted(gbs_app *first)
{
    if (first->four != NULL && gbf_hub_restart(&first->four->hub) != 0)
        gbs_four_close(first, "Adapter unplugged:\nno link port");
}

/* --- The active console (B1, B3, B4) -------------------------------------- */

void gbs_four_show(gbs_app *first, unsigned port)
{
    char text[32];

    if (first->four == NULL || first->focus == (int)port)
        return;
    first->focus = (int)port;
    /* What the queue holds is the other's sound. */
    gbs_audio_clear(first);
    (void)snprintf(text, sizeof text, "Player %u", port + 1u);
    gbs_message(first, text);
}

void gbs_four_next(gbs_app *first)
{
    if (first->four != NULL)
        gbs_four_show(first, gbf_grid_next(gbs_four_plugged(first->four),
                                           (unsigned)first->focus));
}

void gbs_four_enlarge(gbs_app *first)
{
    if (first->four != NULL)
        first->four->enlarged = !first->four->enlarged;
}

void gbs_four_click(gbs_app *first, float x, float y)
{
    unsigned port;

    if (first->four == NULL || first->four->enlarged)
        return;
    port = gbf_grid_at(gbs_four_plugged(first->four), (int)SDL_floorf(x),
                       (int)SDL_floorf(y));
    if (port < GBF_GRID_CELLS)
        gbs_four_show(first, port);
}

/* --- Slots (B7) ----------------------------------------------------------- */

static int slot_path(gbs_app *first, unsigned slot, char *path, size_t size)
{
    const char *dir =
        first->options.saves_dir[0] != '\0' ? first->options.saves_dir : NULL;

    if (gb_persist_session_state_path(first->rom_path, dir, slot, path, size)
        == GB_PERSIST_OK)
        return 0;
    gbs_error(first, "Path too long");
    return -1;
}

void gbs_four_save_state(gbs_app *first, unsigned slot)
{
    const gbf_hub *hub = &first->four->hub;
    size_t size = gbf_hub_file_size(hub);
    char path[GBS_PATH], text[32];
    uint8_t *file;

    if (slot_path(first, slot, path, sizeof path) != 0)
        return;
    file = SDL_malloc(size);
    if (file == NULL) {
        gbs_error(first, "Out of memory");
    } else if (gbf_hub_file_save(hub, first->rom_sha256, file, size) != 0
               || gb_persist_write_file(path, file, size) != GB_PERSIST_OK) {
        gbs_error(first, "Cannot write\nthe state");
    } else {
        (void)snprintf(text, sizeof text, "State %u saved", slot);
        gbs_message(first, text);
    }
    SDL_free(file);
}

/* Each .sav goes to its .bak before a slot takes its place, as one
 * console's (slots.c). */
static int backup(gbs_app *first)
{
    gbs_app *of[GB_DMG07_PORTS];
    unsigned count = gbs_consoles(first, of), i;

    for (i = 0; i < count; i++)
        if (gbf_battery_backup(of[i]->battery, gbf_loop_core(of[i]->loop),
                               gbs_unix_time())
            < 0)
            return -1;
    return 0;
}

void gbs_four_load_state(gbs_app *first, unsigned slot)
{
    static const char *const refusals[] = {
        [GBF_HUB_FILE_OK] = NULL,
        [GBF_HUB_FILE_DAMAGED] = "Damaged state\nor other version",
        [GBF_HUB_FILE_WRONG_ROM] = "State of\nanother ROM",
        [GBF_HUB_FILE_WRONG_PORTS] = "State saved with\nother ports",
    };
    gbf_hub *hub = &first->four->hub;
    /* Room for four consoles of a ROM with more cartridge RAM, so that a
     * file refused is refused for what it is (slots.c). */
    size_t size = gbf_hub_file_size(hub), read = 0;
    size_t capacity = GB_DMG07_PORTS * (size + 0x20000u);
    gbf_hub_file_status status = GBF_HUB_FILE_DAMAGED;
    gb_persist_status s;
    gbs_app *of[GB_DMG07_PORTS];
    unsigned count = gbs_consoles(first, of), i;
    char path[GBS_PATH], text[32];
    uint8_t *file, *back;

    if (slot_path(first, slot, path, sizeof path) != 0)
        return;
    file = SDL_malloc(capacity);
    back = SDL_malloc(size);
    if (file == NULL || back == NULL) {
        gbs_error(first, "Out of memory");
        goto done;
    }
    s = gb_persist_read_file(path, file, capacity, &read);
    if (s == GB_PERSIST_NOT_FOUND) {
        (void)snprintf(text, sizeof text, "No state %u", slot);
        gbs_error(first, text);
        goto done;
    }
    if (s == GB_PERSIST_OK)
        status = gbf_hub_file_check(hub, first->rom_sha256, file, read);
    if (status == GBF_HUB_FILE_OK && backup(first) != 0) {
        gbs_error(first, "Cannot write\nthe .sav.bak");
        goto done;
    }
    if (status == GBF_HUB_FILE_OK)
        status =
            gbf_hub_file_load(hub, first->rom_sha256, file, read, back, size);
    if (status != GBF_HUB_FILE_OK) {
        gbs_error(first, refusals[status]);
        goto done;
    }
    for (i = 0; i < count; i++)
        gbf_battery_state_loaded(of[i]->battery, gbf_loop_core(of[i]->loop));
    (void)snprintf(text, sizeof text, "State %u loaded", slot);
    gbs_message(first, text);

done:
    SDL_free(back);
    SDL_free(file);
}
