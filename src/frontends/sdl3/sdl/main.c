/*
 * main.c - gb-c, the SDL3 player (app.h; docs/research/phase-9.md, D1,
 * D6, D12, D19, D22, D23).
 *
 *   gb-c [ROM]
 *
 * Opens the ROM given, or waits for one from the open dialog (the open
 * hotkey) or dropped on the window. The main loop handles SDL's events,
 * passes the buttons held to the loop and lets it run frames while the
 * audio queue holds less than its target (gbf_loop_pace(), D6, D19), then
 * shows the last complete frame. When the queue is full, or the loop is
 * paused or has nothing to rewind, it sleeps a millisecond.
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

void gbs_flush_battery(gbs_app *app)
{
    if (app->have_rom
        && gbf_battery_flush(app->battery, gbf_loop_core(app->loop),
                             gbs_unix_time())
               < 0)
        gbs_error(app, "Cannot write\nthe .sav");
}

static const char *file_name(const char *path)
{
    const char *name = path, *p;

    for (p = path; *p != '\0'; p++)
        if (*p == '/' || *p == '\\')
            name = p + 1;
    return name;
}

/* Starts the ROM in buffer index (size bytes, read from path) as the
 * model of the options, with that model's boot ROM, and opens its .sav
 * (D22; docs/research/phase-12.md, D23). The running cartridge's .sav was
 * written before. Returns 0, or -1 when the core refuses the ROM: the
 * previous one, if any, then runs on as before. */
static int start_rom(gbs_app *app, unsigned index, size_t size,
                     const char *path)
{
    uint8_t *boot = app->boot;
    gb_persist_status s;
    int has_boot;

    /* Every model of the options is one the loop takes (config.c). */
    (void)gbf_loop_set_model(app->loop, app->options.model);
    has_boot = gbs_config_boot_rom(app, app->options.model, boot);
    if (gbf_loop_load(app->loop, app->rom[index], size, has_boot ? boot : NULL,
                      has_boot ? sizeof app->boot : 0u)
        != GB_OK) {
        gbs_error(app, "Not a supported\nROM");
        return -1;
    }
    app->rom_live = index;
    app->rom_size = size;
    app->have_rom = 1;
    /* Another ROM, or another model: its border is looked for anew when
     * it is first wanted (video.c). */
    app->border_tried = app->has_border = 0;
    /* The .sav is shared between models (D23). */
    s = gbf_battery_open(
        app->battery, gbf_loop_core(app->loop), path,
        app->options.saves_dir[0] != '\0' ? app->options.saves_dir : NULL,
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
    int has_boot =
        gbs_config_boot_rom(app, gbf_loop_model(app->loop), app->boot);

    (void)gbf_loop_reset_boot(app->loop, has_boot ? app->boot : NULL,
                              has_boot ? sizeof app->boot : 0u);
}

/* The loop's reset lifts the player's pause (gbf_loop_reset()). With
 * another model in the options the reset is the cartridge taken out and
 * put into that model (D23): the core is set up again, so the ROM is
 * loaded anew with that model's boot ROM, and the cartridge RAM and the
 * clock go through the .sav just written, as when the ROM is opened.
 * When a cartridge with a battery has no .sav written (it failed, or the
 * file is one the player keeps as it is, ../loop/battery.h), the RAM
 * would be lost on the way: the reset then keeps the model, and says so. */
void gbs_reset(gbs_app *app)
{
    gb_core_t *gb = gbf_loop_core(app->loop);
    char text[32];
    int written = 0;

    if (app->have_rom) {
        written = gbf_battery_flush(app->battery, gb, gbs_unix_time());
        if (written < 0)
            gbs_error(app, "Cannot write\nthe .sav");
    }
    if (!app->have_rom) {
        gbf_loop_reset(app->loop);
    } else if (app->options.model == gbf_loop_model(app->loop)) {
        reset_same_model(app);
    } else if (written != 1 && gb_battery_size(gb) != 0u) {
        reset_same_model(app);
        gbs_error(app, "Model kept:\nno .sav written");
    } else if (start_rom(app, app->rom_live, app->rom_size, app->rom_path)
               == 0) {
        (void)snprintf(text, sizeof text, "Model: %s",
                       gbf_model_label(app->options.model));
        gbs_message(app, text);
    }
}

int gbs_open_rom(gbs_app *app, const char *path)
{
    unsigned next = app->rom_live ^ 1u;
    size_t size = 0;
    gb_persist_status s;
    char title[GBS_PATH + 16];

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
    if (start_rom(app, next, size, path) != 0)
        return -1;
    /* The ROM's fingerprint for the save-state slots (slots.c, D18). */
    gb_persist_sha256(app->rom[next], size, app->rom_sha256);
    memcpy(app->rom_path, path, strlen(path) + 1u);
    if (app->menu.open) /* a ROM dropped on the menu */
        gbs_menu_close(app);
    (void)gbf_settings_push_recent(app->settings, path);
    gbs_config_save(app);
    (void)snprintf(title, sizeof title, "gb-c - %s", file_name(path));
    (void)SDL_SetWindowTitle(app->window, title);
    return 0;
}

/* --- Start-up ------------------------------------------------------------- */

static int start_loop(gbs_app *app)
{
    gbf_host host;
    size_t snapshot = gbf_loop_snapshot_size(0);
    size_t frames = (size_t)app->options.rewind_seconds * 60u;

    SDL_zero(host);
    host.user = app;
    host.audio_queued = gbs_audio_queued;
    host.audio_push = gbs_audio_push;
    host.rumble = gbs_input_rumble;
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
        if (app->options.rewind_seconds > 0u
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

static gbs_app *app_new(void)
{
    gbs_app *app = SDL_calloc(1, sizeof *app);

    if (app == NULL)
        return NULL;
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

static void app_free(gbs_app *app)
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

static void handle_event(gbs_app *app, SDL_Event *e)
{
    /* Nothing acts behind the open dialog: a hotkey or the menu would
     * (Reset), and SameBoy's modal dialog takes every input while it is
     * up (SDL/open_dialog/cocoa.m, gtk.c, windows.c). Releases still
     * pass, to let go of what is held, and the stick moves no menu. */
    if (app->dialog_open
        && (e->type == SDL_EVENT_KEY_DOWN
            || e->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN))
        return;
    if (e->type == SDL_EVENT_QUIT) {
        app->quit = 1;
    } else if (e->type == SDL_EVENT_DROP_FILE && e->drop.data != NULL) {
        (void)gbs_open_rom(app, e->drop.data);
    } else if (e->type == app->open_event) {
        if (e->user.code == 1) { /* a folder for the menu */
            gbs_menu_folder(app, e->user.data2, e->user.data1);
        } else { /* the open dialog closed: 0 a ROM chosen, 2 none,
                    3 it could not be shown */
            if (e->user.code == 0)
                (void)gbs_open_rom(app, e->user.data1);
            gbs_input_dialog_closed(app, e->user.code == 3);
        }
        SDL_free(e->user.data1);
    } else if ((app->dialog_open && e->type == SDL_EVENT_GAMEPAD_AXIS_MOTION)
               || !gbs_menu_event(app, e)) {
        gbs_input_event(app, e);
    }
}

static void run(gbs_app *app)
{
    uint64_t last_present = 0;

    while (!app->quit) {
        SDL_Event e;
        unsigned frames = 0, i;
        uint64_t now;

        while (SDL_PollEvent(&e))
            handle_event(app, &e);
        gbs_input_dialog_check(app);
        if (app->have_rom) {
            for (i = 0; i < GBS_MAX_PADS; i++)
                gbf_loop_set_buttons(app->loop, i, gbs_input_buttons(app, i));
            frames = gbf_loop_pace(app->loop, MAX_FRAMES_PER_PASS);
            for (i = 0; i < frames; i++)
                if (gbf_battery_frame(app->battery, gbf_loop_core(app->loop),
                                      unix_time_hook, app)
                    < 0)
                    gbs_error(app, "Cannot write\nthe .sav");
        }
        now = SDL_GetTicks();
        /* A new frame is shown at once; otherwise the window is redrawn
         * now and then, for the text and a resized window. */
        if (frames > 0u || now - last_present >= 50u) {
            gbs_video_present(app);
            last_present = now;
        }
        if (frames == 0u)
            SDL_DelayNS(SDL_NS_PER_MS);
    }
}

int main(int argc, char **argv)
{
    gbs_app *app = NULL;
    int status = 1;

    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMEPAD)) {
        SDL_Log("gb-c: %s", SDL_GetError());
        return 1;
    }
    app = app_new();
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
    if (start_loop(app) != 0) {
        SDL_Log("gb-c: the loop did not start");
        goto done;
    }
    if (argc > 1)
        (void)gbs_open_rom(app, argv[1]);
    run(app);
    gbs_flush_battery(app); /* D22: on exit */
    status = 0;

done:
    if (app != NULL) {
        gbs_input_quit(app);
        gbs_audio_quit(app);
        gbs_video_quit(app);
    }
    app_free(app);
    SDL_Quit();
    return status;
}
