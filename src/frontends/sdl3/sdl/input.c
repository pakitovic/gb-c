/*
 * input.c - keyboard, gamepads, hotkeys and rumble (app.h;
 * docs/research/phase-9.md, P5, P6, D13, D24).
 *
 * Every action (app.h, gbs_action) may have a key and a gamepad button
 * (config.c). The Game Boy's eight buttons reach the core once per frame,
 * before it runs, through gbf_loop_set_joypad(), and those of the second
 * to fourth gamepads through gbf_loop_set_buttons() while a Super Game
 * Boy game reads that many controllers (docs/research/phase-13.md, D23);
 * opposite directions held
 * together are passed on as they are, as the DMG's matrix reads them
 * (P5). Fast forward and rewind act while held; the other hotkeys act
 * when pressed.
 *
 * A key bound with modifiers acts only with those modifiers held; one
 * bound without acts whatever is held, so a Game Boy button still works
 * with Shift down. When both kinds match, the one with modifiers wins.
 *
 * Gamepads use SDL's standard layout. The left stick moves the D-pad
 * when pad.directions allows it, with SameBoy's thresholds: a direction
 * is pressed past 0x4000 and released below 0x3000 (JOYSTICK_HIGH and
 * JOYSTICK_LOW, SDL/main.c). The two triggers, which SDL reports as axes
 * from 0 to 32767 (ZL and ZR on a Switch Pro Controller), act as buttons
 * with the same thresholds, so they can be bound like any other.
 *
 * Rumble (D24): the loop reports each frame's share of clocks with the
 * motor on; it plays on every gamepad as SDL_RumbleGamepad(pad, a, a,
 * 100), a the share scaled by the strength (off 0, weak a half, strong
 * whole), so it stops by itself 100 ms after the last frame that drove
 * it. The keyboard has no rumble.
 */
#include "app.h"

#include <stdio.h>

#define STICK_HIGH 0x4000
#define STICK_LOW  0x3000

#ifdef __APPLE__
#define PRIMARY_MOD SDL_KMOD_GUI
#else
#define PRIMARY_MOD SDL_KMOD_CTRL
#endif

unsigned gbs_input_mods(SDL_Keymod m)
{
    return ((m & PRIMARY_MOD) ? GBS_MOD_PRIMARY : 0u)
           | ((m & SDL_KMOD_ALT) ? GBS_MOD_ALT : 0u)
           | ((m & SDL_KMOD_SHIFT) ? GBS_MOD_SHIFT : 0u);
}

/* The action a key press means, or GBS_ACTION_COUNT. */
static gbs_action key_action(const gbs_app *app, SDL_Scancode sc, unsigned mods)
{
    gbs_action best = GBS_ACTION_COUNT;
    unsigned a;

    for (a = 0; a < GBS_ACTION_COUNT; a++) {
        const gbs_key *k = &app->options.keys[a];

        if (k->scancode != sc)
            continue;
        if (k->mods != 0u && k->mods == mods)
            return (gbs_action)a;
        if (k->mods == 0u && best == GBS_ACTION_COUNT)
            best = (gbs_action)a;
    }
    return best;
}

static const char *layer_name(uint8_t layer)
{
    return layer == GB_LAYER_BG       ? "Background"
           : layer == GB_LAYER_WINDOW ? "Window"
                                      : "Objects";
}

void gbs_input_toggle_layer(gbs_app *app, uint8_t layer)
{
    char text[32];

    app = gbs_active(app);
    app->layers ^= layer;
    gbf_loop_set_hidden_layers(app->loop, app->layers);
    (void)snprintf(text, sizeof text, "%s %s", layer_name(layer),
                   (app->layers & layer) ? "Off" : "On");
    gbs_message(app, text);
}

void gbs_input_toggle_channel(gbs_app *app, unsigned ch)
{
    char text[32];
    uint8_t bit = (uint8_t)(1u << ch);

    app = gbs_active(app);
    app->muted ^= bit;
    gbf_loop_set_muted(app->loop, app->muted);
    (void)snprintf(text, sizeof text, "Channel %u %s", ch + 1u,
                   (app->muted & bit) ? "Off" : "On");
    gbs_message(app, text);
}

/* Fast forward and rewind follow the keys and buttons that hold them;
 * fast forward follows a press instead with fast_toggle (the
 * maintainer's choice, 2026-12-10; rewind is always held). */
static int holds(const gbs_app *app, gbs_action a)
{
    return app != NULL && (app->held_key[a] || app->held_pad[a]);
}

/* With the cable plugged fast forward is the session's, held from
 * either window, and nothing rewinds (link.c; docs/research/phase-14.md,
 * the addendum of D12, A4, A5). */
static void update_held(gbs_app *app)
{
    gbs_app *first = GBS_FIRST(app);
    int fast = app->options.fast_toggle
                   ? first->fast_latched
                   : holds(app, GBS_FAST_FORWARD)
                         || holds(app->peer, GBS_FAST_FORWARD);
    int rewinding = holds(app, GBS_REWIND);

    if (fast != first->fast) {
        first->fast = fast;
        gbs_set_fast_forward(app, fast ? app->options.fast_forward
                                       : (uint8_t)GBF_FAST_OFF);
    }
    if (rewinding != app->rewinding) {
        app->rewinding = rewinding;
        if (app->pair == NULL && app->four == NULL)
            gbf_loop_set_rewinding(app->loop, rewinding);
        else if (rewinding)
            gbs_message(app, app->four != NULL
                                 ? "No rewind with\n4 players"
                                 : "No rewind with\nthe link cable");
    }
}

static void dialog_done(void *user, const char *const *files, int filter)
{
    gbs_app *app = user;
    SDL_Event e;

    (void)filter;
    /* The callback may run on another thread: hand the path over, or
     * code 2 when nothing was chosen and 3 when the dialog failed (SDL
     * passes no list), so the main thread lifts the dialog's pause
     * whatever happened. Should the event be lost (a full queue), the
     * flag lifts it instead (gbs_input_dialog_check()). */
    SDL_zero(e);
    e.type = app->open_event;
    if (files == NULL)
        e.user.code = 3;
    else if (files[0] != NULL)
        e.user.data1 = SDL_strdup(files[0]);
    if (e.user.code == 0 && e.user.data1 == NULL)
        e.user.code = 2;
    if (!SDL_PushEvent(&e)) {
        SDL_free(e.user.data1);
        SDL_SetAtomicInt(&app->dialog_lost, 1);
    }
}

void gbs_input_dialog_closed(gbs_app *app, int failed)
{
    app->dialog_open = 0;
    gbf_loop_set_paused(app->loop, GBF_PAUSE_DIALOG, 0);
    if (failed)
        gbs_error(app, "No file dialog:\ndrop a ROM");
}

void gbs_input_dialog_check(gbs_app *app)
{
    if (app->dialog_open && SDL_GetAtomicInt(&app->dialog_lost) != 0)
        gbs_input_dialog_closed(app, 0);
}

void gbs_input_open_dialog(gbs_app *asking, int link)
{
    /* The first console keeps the dialog's state and takes its answer:
     * the second may be gone by then (link.c). */
    gbs_app *app = GBS_FIRST(asking);
    static const SDL_DialogFileFilter filters[] = {
        {"Game Boy ROMs", "gb;gbc;sgb"},
        {"All files", "*"},
    };
    const char *recent = gbf_settings_recent(app->settings, 1);

    if (app->dialog_open)
        return;
    /* The game waits while the dialog is open, as SameBoy's modal dialog
     * stops its loop, with no "PAUSE" text: the player's own pause is
     * left as it was. Set before the call, which may answer at once. */
    app->dialog_open = 1;
    app->dialog_for = link ? GBS_DIALOG_LINK : (int)asking->console;
    SDL_SetAtomicInt(&app->dialog_lost, 0);
    gbs_input_release(asking);
    /* A pause of either console holds the pair (../loop/pair.h). */
    gbf_loop_set_paused(app->loop, GBF_PAUSE_DIALOG, 1);
    gbs_flush_battery(asking);
    SDL_ShowOpenFileDialog(dialog_done, app, asking->window, filters,
                           (int)SDL_arraysize(filters), recent, false);
}

/* A hotkey pressed (the held ones are handled by update_held()). */
static void act(gbs_app *app, gbs_action a)
{
    switch (a) {
    case GBS_PAUSE:
        if (!app->have_rom)
            break;
        gbs_set_paused(app, !gbf_loop_paused(app->loop, GBF_PAUSE_USER));
        /* SameBoy writes the .sav on pausing (SDL/main.c:590-595): a
         * pause is often followed by closing the program. */
        if (gbf_loop_paused(app->loop, GBF_PAUSE_USER)) {
            gbs_flush_battery(app);
            if (app->peer != NULL)
                gbs_flush_battery(app->peer);
        }
        break;
    case GBS_RESET:
        if (app->have_rom) {
            /* First, so what the reset itself reports stays on screen:
             * the model it took, or a .sav it could not write. */
            gbs_message(app, "Reset");
            gbs_reset(app);
        }
        break;
    case GBS_OPEN:
        gbs_input_open_dialog(app, 0);
        break;
    case GBS_FULLSCREEN:
        gbs_video_toggle_fullscreen(app);
        break;
    case GBS_SCREENSHOT:
        gbs_video_screenshot(app);
        break;
    case GBS_MUTE:
        app->options.mute = !app->options.mute;
        gbs_audio_apply_options(app);
        /* Kept in this console's settings; the file takes the first
         * console's alone (gbs_config_save(); A3). */
        gbs_config_set_int(app, "mute", app->options.mute);
        gbs_message(app, app->options.mute ? "Sound off" : "Sound on");
        break;
    case GBS_LAYER_BG:
        gbs_input_toggle_layer(app, GB_LAYER_BG);
        break;
    case GBS_LAYER_WINDOW:
        gbs_input_toggle_layer(app, GB_LAYER_WINDOW);
        break;
    case GBS_LAYER_OBJ:
        gbs_input_toggle_layer(app, GB_LAYER_OBJ);
        break;
    case GBS_CH1:
    case GBS_CH2:
    case GBS_CH3:
    case GBS_CH4:
        gbs_input_toggle_channel(app, (unsigned)(a - GBS_CH1));
        break;
    case GBS_QUIT:
        GBS_FIRST(app)->quit = 1;
        break;
    case GBS_MENU:
        gbs_menu_open(app);
        break;
    case GBS_NEXT_PLAYER:
        gbs_four_next(app);
        break;
    case GBS_ENLARGE:
        gbs_four_enlarge(app);
        break;
    default:
        if (a >= GBS_SAVE_STATE_0 && a <= GBS_SAVE_STATE_9)
            gbs_save_state(app, (unsigned)(a - GBS_SAVE_STATE_0));
        else if (a >= GBS_LOAD_STATE_0 && a <= GBS_LOAD_STATE_9)
            gbs_load_state(app, (unsigned)(a - GBS_LOAD_STATE_0));
        break;
    }
}

static void key_event(gbs_app *app, const SDL_KeyboardEvent *k)
{
    unsigned a;

    if (k->down) {
        gbs_action act_on;

        /* Escape always opens the menu, whatever is bound, as SameBoy's
         * (SDL/main.c:559), so the menu cannot be lost to a binding. */
        if (k->scancode == SDL_SCANCODE_ESCAPE
            && gbs_input_mods(k->mod) == 0u) {
            if (!k->repeat)
                gbs_menu_open(app);
            return;
        }
        act_on = key_action(app, k->scancode, gbs_input_mods(k->mod));

        if (act_on == GBS_ACTION_COUNT)
            return;
        app->held_key[act_on] = 1;
        if (!k->repeat && act_on == GBS_FAST_FORWARD)
            GBS_FIRST(app)->fast_latched = !GBS_FIRST(app)->fast_latched;
        if (!k->repeat && act_on >= GBS_PAUSE)
            act(app, act_on);
    } else {
        /* A release lets go of whatever the key holds, whatever the
         * modifiers are now. */
        for (a = 0; a < GBS_ACTION_COUNT; a++)
            if (app->options.keys[a].scancode == k->scancode)
                app->held_key[a] = 0;
    }
    update_held(app);
}

/* The slot of the gamepad an event names; the first for one not open. */
static unsigned pad_slot(const gbs_app *console, SDL_JoystickID id)
{
    const gbs_app *app = GBS_FIRST(console); /* which keeps the gamepads */
    unsigned i;

    for (i = 0; i < GBS_MAX_PADS; i++)
        if (app->pads[i] != NULL && SDL_GetGamepadID(app->pads[i]) == id)
            return i;
    return 0;
}

static void pad_button(gbs_app *app, unsigned pad, int b, int down)
{
    gbs_app *first = GBS_FIRST(app); /* which keeps what the gamepads hold */
    unsigned a;

    for (a = 0; a < GBS_ACTION_COUNT; a++) {
        int press;

        if (app->options.pad[a] != b)
            continue;
        if (a <= GBS_DOWN && app->options.directions == GBS_DIRECTIONS_STICK)
            continue;
        if (a < GBS_BUTTON_COUNT) { /* a Game Boy button: this gamepad's */
            uint8_t bit = (uint8_t)(1u << a);

            first->pad_buttons[pad] =
                (uint8_t)(down ? first->pad_buttons[pad] | bit
                               : first->pad_buttons[pad] & ~bit);
            continue;
        }
        press = down && !app->held_pad[a];

        /* Held before acting: the menu that an action opens lets go of
         * what is held, this button included, and takes its release. */
        app->held_pad[a] = (uint8_t)down;
        if (press && a == GBS_FAST_FORWARD)
            GBS_FIRST(app)->fast_latched = !GBS_FIRST(app)->fast_latched;
        if (press && a >= GBS_PAUSE) {
            act(app, (gbs_action)a);
            if (app->menu.open)
                return; /* the menu takes the rest */
        }
    }
    update_held(app);
}

int gbs_input_trigger(gbs_app *app, SDL_GamepadAxis axis, int value, int *down)
{
    unsigned i;

    if (axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER)
        i = 0;
    else if (axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER)
        i = 1;
    else
        return GBS_PAD_NONE;
    if (!gbf_pad_trigger(&app->trigger[i], value))
        return GBS_PAD_NONE;
    *down = app->trigger[i];
    return GBS_PAD_LEFT_TRIGGER + (int)i;
}

/* The left stick with hysteresis: one axis, its two directions; the
 * triggers as buttons. */
static void pad_axis(gbs_app *app, unsigned pad, SDL_GamepadAxis axis,
                     int value)
{
    uint8_t minus, plus, stick = GBS_FIRST(app)->pad_stick[pad];
    int down;
    int trigger = gbs_input_trigger(app, axis, value, &down);

    if (trigger != GBS_PAD_NONE) {
        /* Behind the open dialog a press is dropped, as a button's
         * (main.c, handle_event()), and a release still lets go. */
        if (!down || !app->dialog_open)
            pad_button(app, pad, trigger, down);
        return;
    }
    if (app->options.directions == GBS_DIRECTIONS_DPAD)
        return;
    if (axis == SDL_GAMEPAD_AXIS_LEFTX) {
        minus = GB_BUTTON_LEFT;
        plus = GB_BUTTON_RIGHT;
    } else if (axis == SDL_GAMEPAD_AXIS_LEFTY) {
        minus = GB_BUTTON_UP;
        plus = GB_BUTTON_DOWN;
    } else {
        return;
    }
    if (value > STICK_HIGH)
        stick = (uint8_t)((stick & ~minus) | plus);
    else if (value < -STICK_HIGH)
        stick = (uint8_t)((stick & ~plus) | minus);
    else if (value < STICK_LOW && value > -STICK_LOW)
        stick = (uint8_t)(stick & ~(minus | plus));
    GBS_FIRST(app)->pad_stick[pad] = stick;
}

/* Lets go of what every gamepad holds. */
static void release_pads(gbs_app *app)
{
    gbs_app *first = GBS_FIRST(app);

    SDL_memset(app->held_pad, 0, sizeof app->held_pad);
    SDL_memset(first->pad_buttons, 0, sizeof first->pad_buttons);
    SDL_memset(first->pad_stick, 0, sizeof first->pad_stick);
}

static void pad_added(gbs_app *app, SDL_JoystickID id)
{
    unsigned i;

    for (i = 0; i < GBS_MAX_PADS; i++)
        if (app->pads[i] != NULL && SDL_GetGamepadID(app->pads[i]) == id)
            return;
    for (i = 0; i < GBS_MAX_PADS; i++) {
        if (app->pads[i] == NULL) {
            app->pads[i] = SDL_OpenGamepad(id);
            return;
        }
    }
}

static void pad_removed(gbs_app *app, SDL_JoystickID id)
{
    unsigned i;

    for (i = 0; i < GBS_MAX_PADS; i++) {
        if (app->pads[i] != NULL && SDL_GetGamepadID(app->pads[i]) == id) {
            SDL_CloseGamepad(app->pads[i]);
            app->pads[i] = NULL;
            /* What it held is let go; the other players' gamepads keep
             * theirs. */
            app->pad_buttons[i] = 0;
            app->pad_stick[i] = 0;
        }
    }
    SDL_memset(app->held_pad, 0, sizeof app->held_pad);
    SDL_memset(app->trigger, 0, sizeof app->trigger);
    if (app->peer != NULL) {
        SDL_memset(app->peer->held_pad, 0, sizeof app->peer->held_pad);
        SDL_memset(app->peer->trigger, 0, sizeof app->peer->trigger);
    }
    update_held(app);
}

void gbs_input_event(gbs_app *app, const SDL_Event *e)
{
    switch (e->type) {
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP:
        key_event(app, &e->key);
        break;
    case SDL_EVENT_GAMEPAD_ADDED:
        pad_added(app, e->gdevice.which);
        break;
    case SDL_EVENT_GAMEPAD_REMOVED:
        pad_removed(app, e->gdevice.which);
        break;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
    case SDL_EVENT_GAMEPAD_BUTTON_UP:
        pad_button(app, pad_slot(app, e->gbutton.which), (int)e->gbutton.button,
                   e->gbutton.down);
        break;
    case SDL_EVENT_GAMEPAD_AXIS_MOTION:
        pad_axis(app, pad_slot(app, e->gaxis.which),
                 (SDL_GamepadAxis)e->gaxis.axis, e->gaxis.value);
        break;
    case SDL_EVENT_WINDOW_FOCUS_LOST:
        /* Keys released while the window is away never arrive. With a
         * second window the gamepads' events go to it (main.c), where a
         * release may never be seen as one: its trigger state is its
         * own, and its open menu takes the event. So what the gamepads
         * hold is let go, for every player, and pressed again to count
         * (review of PR #248, B1). */
        SDL_memset(app->held_key, 0, sizeof app->held_key);
        if (app->peer != NULL) {
            release_pads(app);
            SDL_memset(app->trigger, 0, sizeof app->trigger);
        }
        update_held(app);
        break;
    default:
        break;
    }
}

void gbs_input_release(gbs_app *app)
{
    SDL_memset(app->held_key, 0, sizeof app->held_key);
    release_pads(app);
    update_held(app);
}

/* The console a device plays now, and at which of its controllers
 * (loop/menu.h, gbf_player_of()). On the adapter it may be the number of
 * an empty port, which is no console's: the device then plays nothing. */
static unsigned device_seat(const gbs_app *first, unsigned device,
                            unsigned *controller)
{
    const gbs_app *second = first->peer;
    const gb_sgb_t *sgb = gbf_loop_sgb(first->loop);
    int linked = first->pair != NULL;
    int join = first->four != NULL ? GBF_JOIN_ADAPTER
               : linked            ? GBF_JOIN_CABLE
                                   : GBF_JOIN_NONE;
    /* The console whose third and fourth players' controllers are: the
     * first unless only the second is a Super Game Boy. */
    unsigned sgb_console =
        sgb == NULL && linked && gbf_loop_sgb(second->loop) != NULL;
    unsigned players = sgb != NULL ? gb_sgb_players(sgb) : 1u;
    unsigned player = gbf_player_of(first->options.player, device, join,
                                    (unsigned)first->focus, players);

    *controller = gbf_player_controller(player, join);
    return gbf_player_console(player, join, sgb_console);
}

_Static_assert(GBF_DEVICES == GBS_MAX_PADS + 1u,
               "a device is the keyboard or one of the gamepads");

uint8_t gbs_input_buttons(const gbs_app *app, unsigned controller)
{
    const gbs_app *first = GBS_FIRST(app), *second = first->peer;
    uint8_t pressed = 0;
    unsigned device, b;

    for (device = 0; device < GBF_DEVICES; device++) {
        unsigned at = 0;
        uint8_t held = 0;

        if (device_seat(first, device, &at) != app->console || at != controller)
            continue;
        /* The keyboard's keys reach the window with the focus, whoever
         * they play. */
        for (b = 0; device == 0u && b < GBS_BUTTON_COUNT; b++)
            if (first->held_key[b] || (second != NULL && second->held_key[b]))
                held = (uint8_t)(held | (1u << b));
        if (device > 0u)
            held = (uint8_t)(first->pad_buttons[device - 1u]
                             | first->pad_stick[device - 1u]);
        pressed = (uint8_t)(pressed | held);
    }
    return pressed;
}

void gbs_input_rumble(void *user, uint32_t share)
{
    gbs_app *console = user;
    gbs_app *app = GBS_FIRST(console); /* which keeps the gamepads */
    /* Strong plays the share whole, weak a half (D24). */
    uint32_t a = app->options.rumble == 2u   ? share
                 : app->options.rumble == 1u ? share / 2u
                                             : 0u;
    Uint16 level = (Uint16)(a >= GBF_RUMBLE_FULL ? 0xFFFFu : a);
    unsigned i, at;

    /* A console's motor shakes the gamepads that play it: all of them
     * with no cable, as a cartridge shakes the hands that hold it. */
    for (i = 0; i < GBS_MAX_PADS; i++)
        if (app->pads[i] != NULL
            && device_seat(app, i + 1u, &at) == console->console)
            (void)SDL_RumbleGamepad(app->pads[i], level, level, 100);
}

void gbs_input_quit(gbs_app *app)
{
    unsigned i;

    for (i = 0; i < GBS_MAX_PADS; i++)
        if (app->pads[i] != NULL)
            SDL_CloseGamepad(app->pads[i]);
}
