/*
 * link.c - the second console's window and the cable (app.h;
 * docs/research/phase-14.md, the addendum of D12, A2 to A8).
 *
 * The second console is a second gbs_app: its own window, audio stream,
 * loop with no rewind, cartridge, .sav policy, menu and on-screen text,
 * as each of SameBoy's linked documents has its own (Cocoa/Document.m).
 * The first console keeps what there is one of: the gamepads, the open
 * dialog, the settings file and the main loop (main.c), which runs the
 * pair (../loop/pair.h) in place of its own loop while the cable is
 * plugged.
 *
 * Each window acts on its own console: its ROM, reset, slots, layers,
 * channels, volume and mute. The pause and fast forward are the
 * session's, and nothing rewinds (A4, A5). Closing the second window
 * unplugs the cable; closing the first quits (A2).
 */
#include "app.h"

#include <string.h>

void gbs_set_paused(gbs_app *app, int on)
{
    if (app->four != NULL)
        gbf_hub_set_paused(&app->four->hub, GBF_PAUSE_USER, on);
    else if (app->pair != NULL)
        gbf_pair_set_paused(app->pair, GBF_PAUSE_USER, on);
    else
        gbf_loop_set_paused(app->loop, GBF_PAUSE_USER, on);
}

void gbs_set_fast_forward(gbs_app *app, uint8_t speed)
{
    if (app->four != NULL)
        gbf_hub_set_fast_forward(&app->four->hub, speed);
    else if (app->pair != NULL)
        gbf_pair_set_fast_forward(app->pair, speed);
    else
        gbf_loop_set_fast_forward(app->loop, speed);
    gbs_audio_clear(app);
    if (app->peer != NULL)
        gbs_audio_clear(app->peer);
}

void gbs_link_settings(gbs_app *app)
{
    gbs_app *peer = app->peer;
    gbs_options old;

    if (peer == NULL)
        return;
    old = peer->options;
    *peer->settings = *app->settings;
    peer->options = app->options;
    /* Its volume and mute stay its own, in its copy of the settings
     * too, which its menu shows; the file holds the first console's
     * (gbs_config_save()). */
    peer->options.volume = old.volume;
    peer->options.mute = old.mute;
    (void)gbf_settings_set_int(peer->settings, "volume", (long)old.volume);
    (void)gbf_settings_set_int(peer->settings, "mute", old.mute);
    if (peer->options.scale != old.scale)
        gbs_video_resize(peer);
    if (peer->options.palette != old.palette
        || peer->options.blending != old.blending
        || peer->options.colour != old.colour)
        gbs_video_apply_options(peer);
}

static void second_free(gbs_app *second)
{
    gbs_audio_quit(second);
    gbs_video_quit(second);
    gbs_app_free(second);
}

int gbs_link_open(gbs_app *first, const char *path)
{
    gbs_app *second;
    gbf_pair *pair;
    const char *why = "No second window";

    if (first->peer != NULL || !first->have_rom)
        return -1;
    if (first->four != NULL) { /* it is on the same port (B2) */
        gbs_error(first, "Unplug the\n4 players first");
        return -1;
    }
    if (first->printer != NULL) { /* and so is it (phase-18.md, C4) */
        gbs_error(first, "Unplug the\nprinter first");
        return -1;
    }
    second = gbs_app_new();
    pair = SDL_malloc(sizeof *pair);
    if (second == NULL || second->settings == NULL || second->loop == NULL
        || second->core_memory == NULL || second->rom[1] == NULL
        || second->battery == NULL || pair == NULL) {
        gbs_app_free(second);
        SDL_free(pair);
        gbs_error(first, "Out of memory");
        return -1;
    }
    second->console = 1;
    second->first = first;
    *second->settings = *first->settings;
    second->options = first->options;
    /* Two consoles sounding at once tire the ear: the second window
     * starts silent, its mute hotkey away from sounding (the
     * maintainer's decision, 2026-12-15; A3). */
    second->options.mute = 1;
    (void)gbf_settings_set_int(second->settings, "mute", 1);
    memcpy(second->settings_path, first->settings_path,
           sizeof second->settings_path);
    second->open_event = first->open_event;
    gbs_menu_init(second);
    if (gbs_video_init(second) != 0)
        goto failed;
    gbs_audio_init(second);
    /* The peers know each other before the ROM loads, so that the same
     * file gets the second console's names (gbs_open_rom(), A8). */
    second->peer = first;
    first->peer = second;
    why = "No link: the ROM\ndid not load";
    if (gbs_app_start_loop(second, 0) != 0 || gbs_open_rom(second, path) != 0)
        goto failed;
    /* An SGB on the NTSC or PAL clock, on either side, has no port (D8). */
    why = "No link: a model\nwith no link port";
    if (gbf_pair_init(pair, first->loop, second->loop) != 0)
        goto failed;
    first->pair = second->pair = pair;
    /* What the first console was doing is the session's now. */
    gbs_input_release(first);
    gbs_set_paused(first, gbf_loop_paused(first->loop, GBF_PAUSE_USER));
    gbs_set_fast_forward(first, first->fast ? first->options.fast_forward
                                            : (uint8_t)GBF_FAST_OFF);
    if (first->menu.open)
        gbs_menu_close(first);
    gbs_message(first, "Link cable\nplugged");
    gbs_message(second, "Link cable\nplugged\nSound off");
    return 0;

failed:
    first->peer = NULL;
    gbs_flush_battery(second);
    second_free(second);
    SDL_free(pair);
    gbs_error(first, why);
    return -1;
}

void gbs_link_unplug(gbs_app *app, const char *why)
{
    gbs_app *first = GBS_FIRST(app);

    if (first->peer == NULL)
        return;
    first->unplug = 1;
    if (why != NULL)
        gbs_error(first, why);
    else
        gbs_message(first, "Link cable\nunplugged");
}

void gbs_link_close(gbs_app *first)
{
    gbs_app *second = first->peer;

    first->unplug = 0;
    if (second == NULL)
        return;
    gbs_flush_battery(second);
    /* What either window held, fast forward among it, is let go. */
    gbs_input_release(second);
    gbs_input_release(first);
    if (first->pair != NULL)
        gbf_pair_end(first->pair);
    SDL_free(first->pair);
    first->pair = NULL;
    first->peer = NULL;
    first->focus = 0;
    second_free(second);
}

void gbs_link_restarted(gbs_app *app)
{
    if (app->pair != NULL && gbf_pair_restart(app->pair, app->console) != 0)
        gbs_link_unplug(app, "Link unplugged:\nno link port");
}
