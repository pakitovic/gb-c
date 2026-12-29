/*
 * main.c - gb-c, the SDL3 player (app.h; docs/research/phase-9.md, D1,
 * D6, D12, D19, D22, D23).
 *
 *   gb-c [ROM [--link ROM2 | --players N | --printer]]
 *
 * Opens the ROM given, or waits for one from the open dialog (the open
 * hotkey) or dropped on the window. With --link, a second console runs
 * ROM2 in a window of its own, joined to the first by a link cable
 * (link.c; docs/research/phase-14.md, the addendum of D12, A2); events
 * reach the window they name, and a gamepad's the one with the focus. With
 * --players, 2 to 4 consoles run ROM on a Four Player Adapter, all in one
 * window (four.c; docs/research/phase-17.md, B2). With --printer, a Game Boy
 * Printer is on its port (printer.c; docs/research/phase-18.md, C4). The main
 * loop handles SDL's events, passes the buttons held to the loop and lets it
 * run frames while the audio queue holds less than its target (gbf_loop_pace(),
 * D6, D19), then shows the last complete frame. When the queue is full, or the
 * loop is paused or has nothing to rewind, it sleeps a millisecond.
 *
 * The .sav (D22): opened after each ROM is loaded, compared after every
 * frame, written before another ROM, before a reset and on exit. The Unix
 * time read for it (gbs_unix_time()) is the only host time the core sees
 * (D23).
 */
#include "app.h"

#include "gb/gb_persist.h"

#include <SDL3/SDL_main.h>

#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* Frames the loop may run before the window is shown again. */
#define MAX_FRAMES_PER_PASS 8u

uint64_t gbs_unix_time(void)
{
    SDL_Time ns;

    if (!SDL_GetCurrentTime(&ns) || ns < 0)
        return 0;
    return (uint64_t)ns / SDL_NS_PER_SECOND;
}

static uint64_t unix_time_hook(void *user)
{
    (void)user;
    return gbs_unix_time();
}

/* Writes one console's .sav, as gbf_battery_flush(). */
static int flush_one(gbs_app *app)
{
    int written = app->have_rom ? gbf_battery_flush(app->battery,
                                                    gbf_loop_core(app->loop),
                                                    gbs_unix_time())
                                : 0;

    if (written < 0)
        gbs_error(app, "Cannot write\nthe .sav");
    return written;
}

void gbs_flush_battery(gbs_app *app)
{
    gbs_app *of[GB_DMG07_PORTS];
    unsigned count = gbs_consoles(app, of), i;

    for (i = 0; i < count; i++)
        (void)flush_one(of[i]);
}

static const char *file_name(const char *path)
{
    const char *name = path, *p;

    for (p = path; *p != '\0'; p++)
        if (*p == '/' || *p == '\\')
            name = p + 1;
    return name;
}

/* The choice the options give the ROM in buffer index: the one named, or
 * with "Automatic" the one its header asks for (../loop/model.h). */
static gb_model picked_model(const gbs_app *app, unsigned index, size_t size)
{
    return gbf_model_pick(app->options.model, app->rom[index], size);
}

/* Starts the ROM in buffer index (size bytes, read from path) as the
 * model of the options, with that model's boot ROM, and opens its .sav
 * (D22; docs/research/phase-12.md, D23). The running cartridge's .sav was
 * written before. Returns 0, or -1 when the core refuses the ROM: the
 * previous one, if any, then runs on as before. */
int gbs_start_rom(gbs_app *app, unsigned index, size_t size, const char *path)
{
    uint8_t *boot = app->boot;
    gb_persist_status s;
    gb_model model = picked_model(app, index, size);
    int has_boot;

    /* Every model of the options is one the loop takes (config.c). */
    (void)gbf_loop_set_model(app->loop, gbf_model_core(model));
    has_boot = gbs_config_boot_rom(app, model, boot);
    if (gbf_loop_load(app->loop, app->rom[index], size, has_boot ? boot : NULL,
                      has_boot ? gbf_model_boot_size(model) : 0u)
        != GB_OK) {
        gbs_error(app, "Not a supported\nROM");
        return -1;
    }
    if (path != app->rom_path) { /* a reset's own */
        /* The printer's paper is named after the ROM that printed it. */
        (void)gbs_printer_keep(app);
        memcpy(app->rom_path, path, strlen(path) + 1u);
    }
    app->rom_live = index;
    app->rom_size = size;
    app->running = model;
    app->have_rom = 1;
    /* Another ROM, or another model: its border is looked for anew when
     * it is first wanted (video.c). */
    app->border_tried = app->has_border = 0;
    /* The .sav is shared between models (D23); the console that opened
     * the file the other runs keeps the .sa2 (A8), and on the adapter the
     * port says whose it is (phase-17.md, B6). */
    s = gbf_battery_open_player(
        app->battery, gbf_loop_core(app->loop), path,
        app->options.saves_dir[0] != '\0' ? app->options.saves_dir : NULL,
        gbf_battery_player(app->four != NULL, app->console, app->second_files),
        gbs_unix_time());
    if (s != GB_PERSIST_OK)
        gbs_error(app, "Cannot read the\n.sav: kept as is");
    return 0;
}

/* A reset that keeps the model still reads the boot ROM anew, so the
 * folder and the "Boot ROM" setting are those of this reset, as
 * SameBoy's reset loads its boot ROM again (Core/gb.c, GB_reset(),
 * request_boot_rom()). */
static void reset_same_model(gbs_app *app)
{
    gb_model model = app->running;
    int has_boot = gbs_config_boot_rom(app, model, app->boot);

    (void)gbf_loop_reset_boot(app->loop, has_boot ? app->boot : NULL,
                              has_boot ? gbf_model_boot_size(model) : 0u);
}

/* Resets one console, as the model of its options but with keep, which
 * leaves the one it has. */
static void reset_one(gbs_app *app, int keep)
{
    char text[32];

    if (!app->have_rom) {
        gbf_loop_reset(app->loop);
    } else if (picked_model(app, app->rom_live, app->rom_size)
               == app->running) {
        reset_same_model(app);
    } else if (keep) {
        reset_same_model(app);
        gbs_error(app, "Model kept:\nno .sav written");
    } else if (gbs_start_rom(app, app->rom_live, app->rom_size, app->rom_path)
               == 0) {
        (void)snprintf(text, sizeof text, "Model: %s",
                       gbf_model_label(app->running));
        gbs_message(app, text);
    }
}

/* The loop's reset lifts the player's pause (gbf_loop_reset()). With
 * another model in the options the reset is the cartridge taken out and
 * put into that model (D23): the core is set up again, so the ROM is
 * loaded anew with that model's boot ROM, and the cartridge RAM and the
 * clock go through the .sav just written, as when the ROM is opened.
 * When a cartridge with a battery has no .sav written (it failed, or the
 * file is one the player keeps as it is, ../loop/battery.h), the RAM
 * would be lost on the way: the reset then keeps the model, and says so.
 * On the adapter it is every console's, and one that must keep its model
 * keeps the others' too (docs/research/phase-17.md, B5). */
void gbs_reset(gbs_app *app)
{
    gbs_app *of[GB_DMG07_PORTS];
    unsigned count, i;
    int keep = 0;

    if (app->four != NULL)
        gbs_four_options(app);
    count = gbs_consoles(app, of);
    for (i = 0; i < count; i++)
        if (flush_one(of[i]) != 1 && of[i]->have_rom
            && gb_battery_size(gbf_loop_core(of[i]->loop)) != 0u)
            keep = 1;
    for (i = 0; i < count; i++)
        reset_one(of[i], keep);
    gbs_link_restarted(app);
    gbs_four_restarted(app);
    gbs_printer_restarted(app);
}

int gbs_open_rom(gbs_app *app, const char *path)
{
    unsigned next = app->rom_live ^ 1u;
    size_t size = 0;
    gb_persist_status s;
    char title[GBS_PATH + 24];
    int second = app->second_files;

    if (strlen(path) >= sizeof app->rom_path) {
        gbs_error(app, "Path too long");
        return -1;
    }
    s = gb_persist_read_file(path, app->rom[next], GBS_MAX_ROM, &size);
    if (s != GB_PERSIST_OK) {
        gbs_error(app, s == GB_PERSIST_TOO_LARGE ? "ROM too large"
                                                 : "Cannot read the ROM");
        return -1;
    }
    /* D22: the running cartridge's .sav is written before another ROM. */
    gbs_flush_battery(app);
    /* A8: the same .sav as the other console's, unless that one is on
     * the .sa2 already. */
    app->second_files =
        app->peer != NULL
        && gbf_battery_is_second(
            path, app->peer->rom_path,
            app->options.saves_dir[0] != '\0' ? app->options.saves_dir : NULL,
            app->peer->second_files);
    if (gbs_start_rom(app, next, size, path) != 0) {
        app->second_files = second;
        return -1;
    }
    /* The ROM's fingerprint for the save-state slots (slots.c, D18). */
    gb_persist_sha256(app->rom[next], size, app->rom_sha256);
    if (app->four != NULL) /* another ROM is the session's (B2) */
        gbs_four_rom(app);
    if (app->menu.open) /* a ROM dropped on the menu */
        gbs_menu_close(app);
    (void)gbf_settings_push_recent(app->settings, path);
    gbs_config_save(app);
    (void)snprintf(title, sizeof title, "gb-c - %s%s", file_name(path),
                   app->console != 0u ? " (link)" : "");
    (void)SDL_SetWindowTitle(app->window, title);
    gbs_link_restarted(app);
    gbs_four_restarted(app);
    gbs_printer_restarted(app);
    return 0;
}

/* --- Start-up ------------------------------------------------------------- */

int gbs_app_start_loop(gbs_app *app, int rewind)
{
    gbf_host host;
    size_t snapshot = gbf_loop_snapshot_size(GBF_PAPER_MARK);
    size_t frames = rewind ? (size_t)app->options.rewind_seconds * 60u : 0u;

    SDL_zero(host);
    host.user = app;
    host.audio_queued = gbs_audio_queued;
    host.audio_push = gbs_audio_push;
    host.rumble = gbs_input_rumble;
    host.extra_size = GBF_PAPER_MARK;
    host.save_extra = gbs_printer_save_mark;
    host.load_extra = gbs_printer_load_mark;
    /* The rewind pool (D18): the memory cap of the settings, in decimal
     * megabytes of 1,000,000 bytes (the maintainer's choice, as the menu
     * shows them), or less when the system will not give it; none at all
     * with a cap of 0. Computed in 64 bits and kept within size_t, which
     * is 32 bits on ILP32 hosts. */
    {
        uint64_t bytes = (uint64_t)app->options.rewind_megabytes * 1000000u;

        app->rewind_size = bytes > SIZE_MAX ? SIZE_MAX : (size_t)bytes;
    }
    while (frames > 0u && app->rewind_size >= 2u * snapshot) {
        app->rewind_memory = SDL_malloc(app->rewind_size);
        if (app->rewind_memory != NULL)
            break;
        app->rewind_size /= 2u;
    }
    /* A pool too small for the frames asked holds fewer: halved until it
     * fits, or the player runs with no rewind rather than not at all. */
    while (app->rewind_memory != NULL
           && gbf_loop_init(app->loop, app->core_memory, &host,
                            app->rewind_memory, app->rewind_size, frames)
                  != 0) {
        frames /= 2u;
        if (frames == 0u) {
            SDL_free(app->rewind_memory);
            app->rewind_memory = NULL;
        }
    }
    if (app->rewind_memory == NULL) {
        if (gbf_loop_init(app->loop, app->core_memory, &host, NULL, 0, 0) != 0)
            return -1;
        if (rewind && app->options.rewind_seconds > 0u
            && app->options.rewind_megabytes > 0u)
            gbs_error(app, "Rewind off:\nnot enough memory");
    } else if (frames < (size_t)app->options.rewind_seconds * 60u) {
        SDL_Log("gb-c: rewind holds %lu frames", (unsigned long)frames);
    }
    gbf_loop_set_audio_queue(app->loop, app->options.audio_target,
                             app->options.audio_cap);
    gbf_loop_set_muted(app->loop, app->muted);
    return 0;
}

gbs_app *gbs_app_new(void)
{
    gbs_app *app = SDL_calloc(1, sizeof *app);

    if (app == NULL)
        return NULL;
    app->first = app;
    app->loop = SDL_malloc(sizeof *app->loop);
    app->core_memory = SDL_malloc(gb_core_size());
    app->rom[0] = SDL_malloc(GBS_MAX_ROM);
    app->rom[1] = SDL_malloc(GBS_MAX_ROM);
    app->battery = SDL_malloc(sizeof *app->battery);
    app->settings = SDL_malloc(sizeof *app->settings);
    if (app->loop == NULL || app->core_memory == NULL || app->rom[0] == NULL
        || app->rom[1] == NULL || app->battery == NULL || app->settings == NULL)
        return app; /* checked by the caller through app->settings etc. */
    gbf_battery_close(app->battery);
    return app;
}

void gbs_app_free(gbs_app *app)
{
    if (app == NULL)
        return;
    SDL_free(app->settings);
    SDL_free(app->battery);
    SDL_free(app->rom[1]);
    SDL_free(app->rom[0]);
    SDL_free(app->core_memory);
    SDL_free(app->loop);
    SDL_free(app->rewind_memory);
    SDL_free(app);
}

/* --- The main loop -------------------------------------------------------- */

/* The console an event is for: the one whose window it names; a
 * gamepad's, which names none, the one whose window has the focus, for
 * its hotkeys and the menu; whose its Game Boy buttons are is the
 * players' setting's to say (input.c, gbs_input_buttons(); A7). */
static gbs_app *event_app(gbs_app *first, const SDL_Event *e)
{
    gbs_app *peer = first->peer;
    const SDL_Window *window;

    if (peer == NULL)
        return first;
    if (e->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN
        || e->type == SDL_EVENT_GAMEPAD_BUTTON_UP
        || e->type == SDL_EVENT_GAMEPAD_AXIS_MOTION)
        return first->focus ? peer : first;
    window = SDL_GetWindowFromEvent(e);
    return window != NULL && window == peer->window ? peer : first;
}

static void handle_event(gbs_app *first, SDL_Event *e)
{
    gbs_app *app = event_app(first, e);

    /* Nothing acts behind the open dialog: a hotkey or the menu would
     * (Reset), and SameBoy's modal dialog takes every input while it is
     * up (SDL/open_dialog/cocoa.m, gtk.c, windows.c). Releases still
     * pass, to let go of what is held, and the stick moves no menu. */
    if (first->dialog_open
        && (e->type == SDL_EVENT_KEY_DOWN
            || e->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN
            || e->type == SDL_EVENT_WINDOW_CLOSE_REQUESTED))
        return;
    if (gbs_printer_event(first, e))
        return;
    if (e->type == SDL_EVENT_QUIT) {
        first->quit = 1;
    } else if (e->type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
        /* The second window unplugs the cable; the first quits (A2). */
        if (app != first)
            gbs_link_unplug(first, NULL);
        else
            first->quit = 1;
    } else if (e->type == SDL_EVENT_DROP_FILE && e->drop.data != NULL) {
        (void)gbs_open_rom(app, e->drop.data);
    } else if (e->type == first->open_event) {
        if (e->user.code == 1) { /* a folder for the menu */
            gbs_menu_folder(first, e->user.data2, e->user.data1);
        } else { /* the open dialog closed: 0 a ROM chosen, 2 none,
                    3 it could not be shown */
            gbs_app *asked = first->dialog_for == 0 ? first : first->peer;

            if (e->user.code == 0 && first->dialog_for == GBS_DIALOG_LINK)
                (void)gbs_link_open(first, e->user.data1);
            else if (e->user.code == 0 && asked != NULL)
                (void)gbs_open_rom(asked, e->user.data1);
            gbs_input_dialog_closed(first, e->user.code == 3);
        }
        SDL_free(e->user.data1);
    } else if (e->type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
        /* A click on a console of the adapter's grid makes it the active
         * one (four.c). */
        if (e->button.button == SDL_BUTTON_LEFT && !first->dialog_open
            && !first->menu.open && gbs_video_to_picture(app, e))
            gbs_four_click(first, e->button.x, e->button.y);
    } else {
        /* The window that lost the focus lets go of what it held
         * (input.c): the releases go to this one. */
        if (e->type == SDL_EVENT_WINDOW_FOCUS_GAINED && first->peer != NULL)
            first->focus = app != first;
        if ((first->dialog_open && e->type == SDL_EVENT_GAMEPAD_AXIS_MOTION)
            || !gbs_menu_event(app, e))
            gbs_input_event(app, e);
    }
}

static void set_buttons(gbs_app *app)
{
    unsigned i;

    for (i = 0; i < GBS_MAX_PADS; i++)
        gbf_loop_set_buttons(app->loop, i, gbs_input_buttons(app, i));
}

/* The .sav policy after each of the frames a console ended (D22). */
static void battery_frames(gbs_app *app, unsigned frames)
{
    while (frames-- > 0u)
        if (gbf_battery_frame(app->battery, gbf_loop_core(app->loop),
                              unix_time_hook, app)
            < 0)
            gbs_error(app, "Cannot write\nthe .sav");
}

/* Runs the consoles on the adapter for the frames the active one's sound
 * needs (four.c, B4). Returns how many it ended. */
static unsigned run_four(gbs_app *first)
{
    gbs_four *four = first->four;
    unsigned frames[GB_DMG07_PORTS], ended, port;

    for (port = 0; port < GB_DMG07_PORTS; port++)
        if (four->port[port] != NULL)
            set_buttons(four->port[port]);
    ended = gbf_hub_pace(&four->hub, (unsigned)first->focus,
                         MAX_FRAMES_PER_PASS, frames);
    for (port = 0; port < GB_DMG07_PORTS; port++)
        if (four->port[port] != NULL)
            battery_frames(four->port[port], frames[port]);
    return ended;
}

static void run(gbs_app *app)
{
    uint64_t last_present = 0;

    while (!app->quit) {
        SDL_Event e;
        unsigned frames[GB_LINK_CONSOLES] = {0, 0};
        uint64_t now;

        while (SDL_PollEvent(&e))
            handle_event(app, &e);
        gbs_input_dialog_check(app);
        if (app->unplug)
            gbs_link_close(app);
        if (app->four != NULL) {
            frames[0] = run_four(app);
        } else if (app->pair != NULL) {
            /* Console 1's queue paces both (../loop/pair.h; A3). */
            set_buttons(app);
            set_buttons(app->peer);
            (void)gbf_pair_pace(app->pair, MAX_FRAMES_PER_PASS, frames);
            battery_frames(app->peer, frames[1]);
            battery_frames(app, frames[0]);
        } else if (app->have_rom) {
            set_buttons(app);
            frames[0] = gbf_loop_pace(app->loop, MAX_FRAMES_PER_PASS);
            battery_frames(app, frames[0]);
            gbs_printer_frames(app, frames[0]);
        }
        now = SDL_GetTicks();
        /* A new frame is shown at once; otherwise the windows are redrawn
         * now and then, for the text and a resized window. */
        if (frames[0] > 0u || frames[1] > 0u || now - last_present >= 50u) {
            gbs_video_present(app);
            if (app->peer != NULL)
                gbs_video_present(app->peer);
            gbs_printer_present(app);
            last_present = now;
        }
        if (frames[0] == 0u)
            SDL_DelayNS(SDL_NS_PER_MS);
    }
}

/* --players N: consoles on ports 2 to N as well. */
static void plug_players(gbs_app *app, const char *n)
{
    unsigned port;

    if (n[0] < '2' || n[0] > '4' || n[1] != '\0') {
        gbs_error(app, "--players: 2, 3\nor 4");
        return;
    }
    for (port = 1; port < (unsigned)(n[0] - '0'); port++)
        if (gbs_four_plug(app, port) != 0)
            break;
}

int main(int argc, char **argv)
{
    gbs_app *app = NULL;
    int status = 1;

    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMEPAD)) {
        SDL_Log("gb-c: %s", SDL_GetError());
        return 1;
    }
    app = gbs_app_new();
    if (app == NULL || app->settings == NULL || app->loop == NULL
        || app->core_memory == NULL || app->rom[1] == NULL
        || app->battery == NULL) {
        SDL_Log("gb-c: out of memory");
        goto done;
    }
    gbs_config_load(app);
    gbs_menu_init(app);
    app->open_event = SDL_RegisterEvents(1);
    if (gbs_video_init(app) != 0) {
        SDL_Log("gb-c: no window: %s", SDL_GetError());
        goto done;
    }
    gbs_audio_init(app);
    if (gbs_app_start_loop(app, 1) != 0) {
        SDL_Log("gb-c: the loop did not start");
        goto done;
    }
    if (argc > 1 && gbs_open_rom(app, argv[1]) == 0 && argc > 2) {
        if (strcmp(argv[2], "--printer") == 0)
            (void)gbs_printer_plug(app);
        else if (argc > 3 && strcmp(argv[2], "--link") == 0)
            (void)gbs_link_open(app, argv[3]);
        else if (argc > 3 && strcmp(argv[2], "--players") == 0)
            plug_players(app, argv[3]);
    }
    run(app);
    gbs_link_close(app); /* the second console's .sav with it */
    gbs_four_close(app, NULL);
    gbs_printer_quit(app);
    gbs_flush_battery(app); /* D22: on exit */
    status = 0;

done:
    if (app != NULL) {
        gbs_input_quit(app);
        gbs_audio_quit(app);
        gbs_video_quit(app);
    }
    gbs_app_free(app);
    SDL_Quit();
    return status;
}
